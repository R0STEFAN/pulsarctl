#pragma once

#include <QColor>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

#include "mousehid.h"

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(bool hasReading READ hasReading NOTIFY stateChanged)
    Q_PROPERTY(bool wired READ wired NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int level READ level NOTIFY stateChanged)
    Q_PROPERTY(bool charging READ charging NOTIFY stateChanged)
    Q_PROPERTY(double voltageV READ voltageV NOTIFY stateChanged)
    Q_PROPERTY(QString firmwareVersion READ firmwareVersion NOTIFY stateChanged)
    Q_PROPERTY(QString errorCode READ errorCode NOTIFY stateChanged)

    Q_PROPERTY(int reportRate READ reportRate NOTIFY settingsChanged)
    Q_PROPERTY(int maxDpiStage READ maxDpiStage NOTIFY settingsChanged)
    Q_PROPERTY(int currentDpiStage READ currentDpiStage NOTIFY settingsChanged)
    Q_PROPERTY(int debounceMs READ debounceMs NOTIFY settingsChanged)
    Q_PROPERTY(bool motionSync READ motionSync NOTIFY settingsChanged)
    Q_PROPERTY(int sleepSeconds READ sleepSeconds NOTIFY settingsChanged)
    Q_PROPERTY(bool movingOffLight READ movingOffLight NOTIFY settingsChanged)

    Q_PROPERTY(int lightMode READ lightMode NOTIFY lightChanged)
    Q_PROPERTY(bool lightEnabled READ lightEnabled NOTIFY lightChanged)
    Q_PROPERTY(QColor lightColor READ lightColor NOTIFY lightChanged)
    Q_PROPERTY(QColor batteryGradientColor READ batteryGradientColor NOTIFY stateChanged)
    Q_PROPERTY(int lightSpeed READ lightSpeed NOTIFY lightChanged)
    Q_PROPERTY(int lightBrightness READ lightBrightness NOTIFY lightChanged)

    Q_PROPERTY(bool batterySyncEnabled READ batterySyncEnabled NOTIFY configChanged)
    Q_PROPERTY(bool chargingBreath READ chargingBreath NOTIFY configChanged)
    Q_PROPERTY(bool chargingUseCustomColor READ chargingUseCustomColor NOTIFY configChanged)
    Q_PROPERTY(QColor chargingColor READ chargingColor NOTIFY configChanged)
    Q_PROPERTY(bool backgroundServiceEnabled READ backgroundServiceEnabled NOTIFY serviceChanged)

public:
    explicit Backend(QObject *parent = nullptr, bool daemonMode = false, const QString &configPath = {});
    ~Backend() override;

    bool connected() const { return m_connected; }
    bool hasReading() const { return m_hasReading; }
    bool wired() const { return m_wired; }
    bool busy() const { return m_busy; }
    int level() const { return m_level; }
    bool charging() const { return m_charging; }
    double voltageV() const { return m_voltageMv / 1000.0; }
    QString firmwareVersion() const { return m_firmwareVersion; }
    QString errorCode() const { return m_errorCode; }

    int reportRate() const { return m_reportRate; }
    int maxDpiStage() const { return m_maxDpiStage; }
    int currentDpiStage() const { return m_currentDpiStage; }
    int debounceMs() const { return m_debounceMs; }
    bool motionSync() const { return m_motionSync; }
    int sleepSeconds() const { return m_sleepSeconds; }
    bool movingOffLight() const { return m_movingOffLight; }

    int lightMode() const { return m_lightMode; }
    bool lightEnabled() const { return m_lightEnabled; }
    QColor lightColor() const { return m_lightColor; }
    QColor batteryGradientColor() const { return MouseHid::batteryColorForPercent(m_level >= 0 ? m_level : 50); }
    int lightSpeed() const { return m_lightSpeed; }
    int lightBrightness() const { return m_lightBrightness; }

    bool batterySyncEnabled() const { return m_batterySyncEnabled; }
    bool chargingBreath() const { return m_chargingBreath; }
    bool chargingUseCustomColor() const { return m_chargingUseCustomColor; }
    QColor chargingColor() const { return m_chargingColor; }
    bool backgroundServiceEnabled() const { return m_backgroundServiceEnabled; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setBatterySyncEnabled(bool enabled);
    Q_INVOKABLE void setChargingBreath(bool enabled);
    Q_INVOKABLE void setChargingUseCustomColor(bool enabled);
    Q_INVOKABLE void setChargingColor(const QColor &color);
    Q_INVOKABLE void setLightMode(int mode);
    Q_INVOKABLE void setLightColor(const QColor &color);
    Q_INVOKABLE void setLightBrightness(int brightness);
    Q_INVOKABLE void setLightSpeed(int speed);
    Q_INVOKABLE void setMovingOffLight(bool enabled);
    Q_INVOKABLE void setReportRate(int hz);
    Q_INVOKABLE void setDebounceMs(int ms);
    Q_INVOKABLE void setMotionSync(bool enabled);
    Q_INVOKABLE void setSleepSeconds(int seconds);
    Q_INVOKABLE void setCurrentDpiStage(int stage);
    Q_INVOKABLE void setBackgroundServiceEnabled(bool enabled);
    Q_INVOKABLE void applyBatteryColorNow();

    static QString defaultConfigPath();
    static QString lockFilePath();

signals:
    void stateChanged();
    void settingsChanged();
    void lightChanged();
    void configChanged();
    void serviceChanged();
    void busyChanged();

private:
    void loadConfig();
    void saveConfig() const;
    void startHotplugMonitor();
    void checkServiceState();
    void runTask(std::function<void()> task);
    void applySnapshot(const MouseSnapshot &snap);
    void maybeSyncBatteryColor(bool force = false);
    void writeCurrentLight(bool force = false);

    bool m_daemonMode = false;
    QString m_configPath;
    bool m_alive = true;
    bool m_busy = false;
    int m_missCount = 0;

    bool m_connected = false;
    bool m_hasReading = false;
    bool m_wired = false;
    QString m_devicePath;
    int m_level = -1;
    bool m_charging = false;
    int m_voltageMv = 0;
    QString m_firmwareVersion;
    QString m_errorCode;

    int m_reportRate = 1000;
    int m_maxDpiStage = 6;
    int m_currentDpiStage = 0;
    int m_debounceMs = 8;
    bool m_motionSync = false;
    int m_sleepSeconds = 60;
    bool m_movingOffLight = true;

    int m_lightMode = 3;
    bool m_lightEnabled = true;
    QColor m_lightColor = QColor(0, 255, 255);
    int m_lightSpeed = 6;
    int m_lightBrightness = 6;

    // Remember what is actually stored in EEPROM so auto-sync avoids unnecessary writes.
    bool m_hasAppliedLight = false;
    int m_lastAppliedMode = -1;
    bool m_lastAppliedEnabled = true;
    QColor m_lastAppliedColor;
    int m_lastAppliedBrightness = -1;
    int m_lastAppliedSpeed = -1;

    bool m_batterySyncEnabled = true;
    bool m_chargingBreath = true;
    bool m_chargingUseCustomColor = false;
    QColor m_chargingColor = QColor(0, 255, 255);
    bool m_backgroundServiceEnabled = false;

    QTimer m_pollTimer;
    QTimer m_hotplugDebounce;
    QTimer m_monitorRestart;
    QProcess m_udevMonitor;
};
