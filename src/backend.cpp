#include "backend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QMetaObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <functional>

namespace {

QString serviceUnitPath() {
    return QDir::homePath() + QStringLiteral("/.config/systemd/user/pulsarctl.service");
}

bool acquireHidLock(QLockFile &lock) {
    lock.setStaleLockTime(5000);
    return lock.tryLock(1500);
}

} // namespace

Backend::Backend(QObject *parent, bool daemonMode, const QString &configPath)
    : QObject(parent)
    , m_daemonMode(daemonMode)
    , m_configPath(configPath.isEmpty() ? defaultConfigPath() : configPath) {
    loadConfig();

    m_pollTimer.setInterval(30000);
    connect(&m_pollTimer, &QTimer::timeout, this, &Backend::refresh);

    m_hotplugDebounce.setSingleShot(true);
    m_hotplugDebounce.setInterval(700);
    connect(&m_hotplugDebounce, &QTimer::timeout, this, [this] {
        // Re-read config in case the GUI changed battery-sync options while the daemon runs.
        if (m_daemonMode)
            loadConfig();
        refresh();
    });

    m_monitorRestart.setSingleShot(true);
    m_monitorRestart.setInterval(5000);
    connect(&m_monitorRestart, &QTimer::timeout, this, [this] {
        if (m_alive && m_udevMonitor.state() == QProcess::NotRunning)
            startHotplugMonitor();
    });

    if (!qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO")) {
        startHotplugMonitor();
        m_pollTimer.start();
        checkServiceState();
        QTimer::singleShot(100, this, &Backend::refresh);
    }
}

Backend::~Backend() {
    m_alive = false;
    m_pollTimer.stop();
    m_hotplugDebounce.stop();
    m_monitorRestart.stop();
    if (m_udevMonitor.state() != QProcess::NotRunning) {
        m_udevMonitor.terminate();
        m_udevMonitor.waitForFinished(500);
    }
}

QString Backend::defaultConfigPath() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return base + QStringLiteral("/pulsarctl/config.json");
}

QString Backend::lockFilePath() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return base + QStringLiteral("/pulsarctl-hid.lock");
}

void Backend::loadConfig() {
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.read(8192));
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    if (obj.contains("batterySyncEnabled"))
        m_batterySyncEnabled = obj["batterySyncEnabled"].toBool(true);
    if (obj.contains("chargingBreath"))
        m_chargingBreath = obj["chargingBreath"].toBool(true);
    if (obj.contains("chargingUseCustomColor"))
        m_chargingUseCustomColor = obj["chargingUseCustomColor"].toBool(false);
    if (obj.contains("chargingColor")) {
        const QColor c(obj["chargingColor"].toString());
        if (c.isValid())
            m_chargingColor = c;
    }
    if (obj.contains("lightBrightness"))
        m_lightBrightness = std::clamp(obj["lightBrightness"].toInt(6), 0, 9);
    if (obj.contains("lightSpeed"))
        m_lightSpeed = std::clamp(obj["lightSpeed"].toInt(6), 0, 9);
    if (obj.contains("lastAppliedColor")) {
        const QColor c(obj["lastAppliedColor"].toString());
        if (c.isValid()) {
            m_lastAppliedColor = c;
            m_lastAppliedMode = obj["lastAppliedMode"].toInt(3);
            m_lastAppliedEnabled = obj["lastAppliedEnabled"].toBool(true);
            m_lastAppliedBrightness = obj["lastAppliedBrightness"].toInt(m_lightBrightness);
            m_lastAppliedSpeed = obj["lastAppliedSpeed"].toInt(m_lightSpeed);
            m_hasAppliedLight = true;
        }
    }
}

void Backend::saveConfig() const {
    QDir().mkpath(QFileInfo(m_configPath).absolutePath());
    QJsonObject obj;
    obj["batterySyncEnabled"] = m_batterySyncEnabled;
    obj["chargingBreath"] = m_chargingBreath;
    obj["chargingUseCustomColor"] = m_chargingUseCustomColor;
    obj["chargingColor"] = m_chargingColor.name(QColor::HexRgb);
    obj["lightBrightness"] = m_lightBrightness;
    obj["lightSpeed"] = m_lightSpeed;
    if (m_hasAppliedLight && m_lastAppliedColor.isValid()) {
        obj["lastAppliedColor"] = m_lastAppliedColor.name(QColor::HexRgb);
        obj["lastAppliedMode"] = m_lastAppliedMode;
        obj["lastAppliedEnabled"] = m_lastAppliedEnabled;
        obj["lastAppliedBrightness"] = m_lastAppliedBrightness;
        obj["lastAppliedSpeed"] = m_lastAppliedSpeed;
    }

    QSaveFile file(m_configPath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.commit();
}

void Backend::startHotplugMonitor() {
    connect(&m_udevMonitor, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_udevMonitor.canReadLine()) {
            const QString line = QString::fromUtf8(m_udevMonitor.readLine()).toUpper();
            if (!line.contains(QLatin1String("379A")))
                continue;
            if (line.contains(QLatin1String(" ADD ")) || line.contains(QLatin1String(" REMOVE ")) || line.contains(QLatin1String("CHANGE")))
                m_hotplugDebounce.start();
        }
    });
    connect(&m_udevMonitor, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this] {
        if (m_alive)
            m_monitorRestart.start();
    });
    m_udevMonitor.start(QStringLiteral("/usr/bin/stdbuf"),
                        {QStringLiteral("-oL"), QStringLiteral("/usr/bin/udevadm"),
                         QStringLiteral("monitor"), QStringLiteral("--udev"),
                         QStringLiteral("--subsystem-match=hidraw")});
}

void Backend::checkServiceState() {
    if (m_daemonMode)
        return;
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int exitCode) {
        const bool enabled = (exitCode == 0);
        if (m_backgroundServiceEnabled != enabled) {
            m_backgroundServiceEnabled = enabled;
            emit serviceChanged();
        }
        proc->deleteLater();
    });
    proc->start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("is-enabled"), QStringLiteral("pulsarctl.service")});
}

void Backend::runTask(std::function<void()> task) {
    if (m_busy || !m_alive)
        return;
    m_busy = true;
    emit busyChanged();

    QThread *thread = QThread::create([this, task = std::move(task)] {
        QLockFile lock(lockFilePath());
        if (acquireHidLock(lock))
            task();
        QMetaObject::invokeMethod(this, [this] {
            m_busy = false;
            emit busyChanged();
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void Backend::refresh() {
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    if (m_daemonMode)
        loadConfig();
    const QString preferred = m_devicePath;
    const bool readFull = !m_daemonMode;
    runTask([this, preferred, readFull] {
        const MouseSnapshot snap = readFull ? MouseHid::readAll(preferred) : MouseHid::readBattery(preferred);
        QMetaObject::invokeMethod(this, [this, snap] {
            applySnapshot(snap);
        }, Qt::QueuedConnection);
    });
}

void Backend::applySnapshot(const MouseSnapshot &snap) {
    if (snap.ok && snap.connected) {
        m_missCount = 0;
        m_connected = true;
        m_hasReading = true;
        m_wired = snap.wired;
        m_devicePath = snap.devicePath;
        m_level = snap.level;
        m_charging = snap.charging;
        m_voltageMv = snap.voltageMv;
        m_errorCode.clear();

        if (!m_daemonMode) {
            if (!snap.firmwareVersion.isEmpty())
                m_firmwareVersion = snap.firmwareVersion;
            m_reportRate = snap.reportRate;
            m_maxDpiStage = snap.maxDpiStage;
            m_currentDpiStage = snap.currentDpiStage;
            m_debounceMs = snap.debounceMs;
            m_motionSync = snap.motionSync;
            m_sleepSeconds = snap.sleepSeconds;
            m_movingOffLight = snap.movingOffLight;
            m_lightMode = snap.lightMode;
            m_lightEnabled = snap.lightEnabled;
            m_lightColor = snap.lightColor;
            m_lightSpeed = snap.lightSpeed;
            m_lightBrightness = snap.lightBrightness;

            m_lastAppliedMode = snap.lightMode;
            m_lastAppliedEnabled = snap.lightEnabled;
            m_lastAppliedColor = snap.lightColor;
            m_lastAppliedSpeed = snap.lightSpeed;
            m_lastAppliedBrightness = snap.lightBrightness;
            m_hasAppliedLight = true;

            emit settingsChanged();
            emit lightChanged();
        }

        m_pollTimer.setInterval(m_charging ? 15000 : 30000);
        emit stateChanged();

        if (m_batterySyncEnabled)
            maybeSyncBatteryColor(false);
        return;
    }

    if (snap.error == QLatin1String("permission_denied") || snap.error == QLatin1String("device_not_found")) {
        m_missCount = 2;
        m_connected = false;
        m_errorCode = snap.error;
    } else {
        m_missCount = std::min(m_missCount + 1, 10);
        if (m_missCount >= 2 || !m_hasReading)
            m_connected = false;
        m_errorCode = snap.error;
    }
    emit stateChanged();
}

void Backend::maybeSyncBatteryColor(bool force) {
    if (!m_batterySyncEnabled || !m_connected || !m_hasReading || m_level < 0)
        return;
    const bool useCustomCharging = m_charging && m_chargingBreath && m_chargingUseCustomColor && m_chargingColor.isValid();
    const QColor targetColor = useCustomCharging ? m_chargingColor : MouseHid::batteryColorForPercent(m_level);
    const int targetMode = (m_charging && m_chargingBreath) ? 2 : 3; // Breath when charging, else solid.
    const bool targetEnabled = true;

    const bool unchanged = m_hasAppliedLight
        && m_lastAppliedEnabled == targetEnabled
        && m_lastAppliedMode == targetMode
        && m_lastAppliedBrightness == m_lightBrightness
        && m_lastAppliedSpeed == m_lightSpeed
        && MouseHid::colorsClose(m_lastAppliedColor, targetColor, 8);

    if (unchanged && !force)
        return;

    m_lightMode = targetMode;
    m_lightEnabled = targetEnabled;
    m_lightColor = targetColor;
    emit lightChanged();
    writeCurrentLight(force);
}

void Backend::writeCurrentLight(bool force) {
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    const int mode = m_lightMode;
    const QColor color = m_lightColor;
    const int speed = m_lightSpeed;
    const int brightness = m_lightBrightness;
    const bool enabled = m_lightEnabled;
    const bool knownEnabled = !force && m_hasAppliedLight;
    const bool prevEnabled = m_lastAppliedEnabled;

    // Defer slightly if another HID operation is still running so sliders never drop updates.
    if (m_busy) {
        QTimer::singleShot(250, this, [this, force] { writeCurrentLight(force); });
        return;
    }

    runTask([this, path, mode, color, speed, brightness, enabled, knownEnabled, prevEnabled] {
        QString err;
        const bool ok = MouseHid::writeLight(path, mode, color, speed, brightness, enabled, knownEnabled, prevEnabled, &err);
        QMetaObject::invokeMethod(this, [this, ok, mode, color, speed, brightness, enabled, err] {
            if (ok) {
                m_hasAppliedLight = true;
                m_lastAppliedMode = mode;
                m_lastAppliedEnabled = enabled && mode != 0;
                m_lastAppliedColor = color;
                m_lastAppliedSpeed = speed;
                m_lastAppliedBrightness = brightness;
                saveConfig();
            } else if (!err.isEmpty()) {
                m_errorCode = err;
                emit stateChanged();
            }
        }, Qt::QueuedConnection);
    });
}

void Backend::setBatterySyncEnabled(bool enabled) {
    if (m_batterySyncEnabled == enabled)
        return;
    m_batterySyncEnabled = enabled;
    saveConfig();
    emit configChanged();
    if (enabled)
        maybeSyncBatteryColor(true);
}

void Backend::setChargingBreath(bool enabled) {
    if (m_chargingBreath == enabled)
        return;
    m_chargingBreath = enabled;
    saveConfig();
    emit configChanged();
    if (m_batterySyncEnabled)
        maybeSyncBatteryColor(true);
}

void Backend::setChargingUseCustomColor(bool enabled) {
    if (m_chargingUseCustomColor == enabled)
        return;
    m_chargingUseCustomColor = enabled;
    saveConfig();
    emit configChanged();
    if (m_batterySyncEnabled && m_charging && m_chargingBreath)
        maybeSyncBatteryColor(true);
}

void Backend::setChargingColor(const QColor &color) {
    if (!color.isValid())
        return;
    m_chargingColor = color;
    m_chargingUseCustomColor = true;
    saveConfig();
    emit configChanged();
    if (m_batterySyncEnabled && m_charging && m_chargingBreath)
        maybeSyncBatteryColor(true);
}

void Backend::applyBatteryColorNow() {
    maybeSyncBatteryColor(true);
}

void Backend::setLightMode(int mode) {
    const int clamped = std::clamp(mode, 0, 6);
    m_batterySyncEnabled = false;
    m_lightMode = clamped;
    m_lightEnabled = (clamped != 0);
    saveConfig();
    emit configChanged();
    emit lightChanged();
    writeCurrentLight(true);
}

void Backend::setLightColor(const QColor &color) {
    if (!color.isValid())
        return;
    m_batterySyncEnabled = false;
    m_lightColor = color;
    if (m_lightMode == 0)
        m_lightMode = 3;
    m_lightEnabled = true;
    saveConfig();
    emit configChanged();
    emit lightChanged();
    writeCurrentLight(false);
}

void Backend::setLightBrightness(int brightness) {
    const int clamped = std::clamp(brightness, 0, 9);
    if (m_lightBrightness == clamped)
        return;
    m_lightBrightness = clamped;
    saveConfig();
    emit lightChanged();
    writeCurrentLight(false);
}

void Backend::setLightSpeed(int speed) {
    const int clamped = std::clamp(speed, 0, 9);
    if (m_lightSpeed == clamped)
        return;
    m_lightSpeed = clamped;
    saveConfig();
    emit lightChanged();
    writeCurrentLight(false);
}

void Backend::setMovingOffLight(bool enabled) {
    if (m_movingOffLight == enabled)
        return;
    m_movingOffLight = enabled;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, enabled] { MouseHid::writeMovingOffLight(path, enabled); });
}

void Backend::setReportRate(int hz) {
    if (hz != 125 && hz != 250 && hz != 500 && hz != 1000)
        return;
    if (m_reportRate == hz)
        return;
    m_reportRate = hz;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, hz] { MouseHid::writeReportRate(path, hz); });
}

void Backend::setDebounceMs(int ms) {
    const int clamped = std::clamp(ms, 0, 20);
    if (m_debounceMs == clamped)
        return;
    m_debounceMs = clamped;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, clamped] { MouseHid::writeDebounce(path, clamped); });
}

void Backend::setMotionSync(bool enabled) {
    if (m_motionSync == enabled)
        return;
    m_motionSync = enabled;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, enabled] { MouseHid::writeMotionSync(path, enabled); });
}

void Backend::setSleepSeconds(int seconds) {
    const int clamped = std::clamp(seconds, 10, 600);
    if (m_sleepSeconds == clamped)
        return;
    m_sleepSeconds = clamped;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, clamped] { MouseHid::writeSleepSeconds(path, clamped); });
}

void Backend::setCurrentDpiStage(int stage) {
    const int clamped = std::clamp(stage, 0, std::max(0, m_maxDpiStage - 1));
    if (m_currentDpiStage == clamped)
        return;
    m_currentDpiStage = clamped;
    emit settingsChanged();
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO"))
        return;
    const QString path = m_devicePath;
    runTask([path, clamped] { MouseHid::writeCurrentDpiStage(path, clamped); });
}

void Backend::setBackgroundServiceEnabled(bool enabled) {
    if (qEnvironmentVariableIsSet("PULSARCTL_DISABLE_IO")) {
        m_backgroundServiceEnabled = enabled;
        emit serviceChanged();
        return;
    }

    const QString unit = serviceUnitPath();
    if (enabled) {
        QDir().mkpath(QFileInfo(unit).absolutePath());
        const QString exe = QCoreApplication::applicationFilePath();
        const QString contents = QStringLiteral(
            "[Unit]\n"
            "Description=Pulsar 3 battery RGB sync daemon\n"
            "After=default.target\n"
            "\n"
            "[Service]\n"
            "ExecStart=%1 --sync-daemon\n"
            "Restart=on-failure\n"
            "RestartSec=3\n"
            "\n"
            "[Install]\n"
            "WantedBy=default.target\n").arg(exe);
        QSaveFile f(unit);
        f.setDirectWriteFallback(false);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(contents.toUtf8());
            f.commit();
        }
    }

    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc] {
        proc->deleteLater();
        checkServiceState();
    });
    if (enabled) {
        proc->start(QStringLiteral("bash"), {QStringLiteral("-c"),
            QStringLiteral("systemctl --user daemon-reload && systemctl --user enable --now pulsarctl.service")});
    } else {
        proc->start(QStringLiteral("bash"), {QStringLiteral("-c"),
            QStringLiteral("systemctl --user disable --now pulsarctl.service")});
    }
}
