#include "mousehid.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace {

constexpr const char *kVendorHex = "379a";
constexpr const char *kReceiverPid = "3907";
constexpr int kMaxAttempts = 2;

bool hasVendorReportDescriptor(const QString &hidrawName) {
    QFile file(QStringLiteral("/sys/class/hidraw/%1/device/report_descriptor").arg(hidrawName));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray desc = file.read(512);
    // Usage Page 0xFF02 (06 02 ff) and Report ID 0x08 (85 08) identify the CompX config interface.
    const QByteArray usagePage("\x06\x02\xff", 3);
    const QByteArray reportId("\x85\x08", 2);
    return desc.contains(usagePage) && desc.contains(reportId);
}

void drainInput(int fd) {
    char buf[64];
    for (int i = 0; i < 16; ++i) {
        struct pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLIN;
        if (::poll(&pfd, 1, 15) <= 0)
            break;
        if (::read(fd, buf, sizeof(buf)) <= 0)
            break;
    }
}

} // namespace

QJsonObject MouseSnapshot::toJson() const {
    QJsonObject obj;
    obj["ok"] = ok;
    obj["connected"] = connected;
    obj["wired"] = wired;
    obj["vid"] = vid;
    obj["pid"] = pid;
    obj["level"] = level;
    obj["charging"] = charging;
    obj["chargingRaw"] = chargingRaw;
    if (voltageMv > 0)
        obj["voltageMv"] = voltageMv;
    if (!firmwareVersion.isEmpty())
        obj["firmwareVersion"] = firmwareVersion;
    obj["reportRate"] = reportRate;
    obj["maxDpiStage"] = maxDpiStage;
    obj["currentDpiStage"] = currentDpiStage;
    obj["lightMode"] = lightMode;
    obj["lightEnabled"] = lightEnabled;
    obj["lightColor"] = lightColor.name(QColor::HexRgb);
    obj["lightSpeed"] = lightSpeed;
    obj["lightBrightness"] = lightBrightness;
    obj["debounceMs"] = debounceMs;
    obj["motionSync"] = motionSync;
    obj["sleepSeconds"] = sleepSeconds;
    obj["movingOffLight"] = movingOffLight;
    if (!error.isEmpty())
        obj["error"] = error;
    return obj;
}

quint8 MouseHid::checksum(const QByteArray &bytes, int count) {
    int sum = 0;
    const int n = std::min<int>(count, bytes.size());
    for (int i = 0; i < n; ++i)
        sum += static_cast<unsigned char>(bytes.at(i));
    return static_cast<quint8>((0x55 - sum) & 0xFF);
}

QByteArray MouseHid::buildPacket(quint8 cmd, const QByteArray &payload) {
    QByteArray pkt(PacketSize, '\0');
    pkt[0] = static_cast<char>(ReportId);
    pkt[1] = static_cast<char>(cmd);
    const int copyLen = std::min<int>(payload.size(), PacketSize - 3);
    for (int i = 0; i < copyLen; ++i)
        pkt[2 + i] = payload[i];
    pkt[PacketSize - 1] = static_cast<char>(checksum(pkt, PacketSize - 1));
    return pkt;
}

QByteArray MouseHid::buildBatteryQuery() {
    return buildPacket(CmdBatteryLevel);
}

QByteArray MouseHid::buildReadVersionQuery() {
    return buildPacket(CmdReadVersion);
}

QByteArray MouseHid::buildReadEepromQuery(int addr, int length) {
    QByteArray payload(4, '\0');
    payload[0] = 0;
    payload[1] = static_cast<char>((addr >> 8) & 0xFF);
    payload[2] = static_cast<char>(addr & 0xFF);
    payload[3] = static_cast<char>(std::clamp(length, 1, 10));
    return buildPacket(CmdReadFlash, payload);
}

QByteArray MouseHid::buildWriteEepromPacket(int addr, const QByteArray &data) {
    const int len = std::min<int>(data.size(), 10);
    QByteArray payload(4 + len, '\0');
    payload[0] = 0;
    payload[1] = static_cast<char>((addr >> 8) & 0xFF);
    payload[2] = static_cast<char>(addr & 0xFF);
    payload[3] = static_cast<char>(len);
    for (int i = 0; i < len; ++i)
        payload[4 + i] = data[i];
    return buildPacket(CmdWriteFlash, payload);
}

QByteArray MouseHid::buildLightBlock(int mode, const QColor &color, int speed, int brightness) {
    QByteArray block(7, '\0');
    block[0] = static_cast<char>(std::clamp(mode, 0, 6));
    block[1] = static_cast<char>(std::clamp(color.red(), 0, 255));
    block[2] = static_cast<char>(std::clamp(color.green(), 0, 255));
    block[3] = static_cast<char>(std::clamp(color.blue(), 0, 255));
    // Confirmed from SyncHUB: EEPROM Light+4 is speed, Light+5 is brightness (both 0..9).
    block[4] = static_cast<char>(std::clamp(speed, 0, 9));
    block[5] = static_cast<char>(std::clamp(brightness, 0, 9));
    block[6] = static_cast<char>(checksum(block, 6));
    return block;
}

bool MouseHid::parseBatteryResponse(const QByteArray &data, int *level, bool *charging, int *chargingRaw, int *voltageMv) {
    if (data.size() < PacketSize)
        return false;
    if (static_cast<unsigned char>(data[0]) != ReportId || static_cast<unsigned char>(data[1]) != CmdBatteryLevel)
        return false;
    if (static_cast<unsigned char>(data[PacketSize - 1]) != checksum(data, PacketSize - 1))
        return false;

    const int lvl = static_cast<unsigned char>(data[6]);
    const int chgRaw = static_cast<unsigned char>(data[7]);
    const int mv = (static_cast<unsigned char>(data[8]) << 8) | static_cast<unsigned char>(data[9]);
    if (lvl < 0 || lvl > 100)
        return false;

    if (level)
        *level = lvl;
    if (chargingRaw)
        *chargingRaw = chgRaw;
    if (charging)
        *charging = (chgRaw != 0);
    if (voltageMv)
        *voltageMv = (mv >= 2500 && mv <= 5000) ? mv : 0;
    return true;
}

bool MouseHid::parseLightBlock(const QByteArray &block, int *mode, QColor *color, int *speed, int *brightness) {
    if (block.size() < 7)
        return false;
    if (static_cast<unsigned char>(block[6]) != checksum(block, 6))
        return false;
    if (mode)
        *mode = static_cast<unsigned char>(block[0]);
    if (color)
        *color = QColor(static_cast<unsigned char>(block[1]),
                        static_cast<unsigned char>(block[2]),
                        static_cast<unsigned char>(block[3]));
    if (speed)
        *speed = std::clamp<int>(static_cast<unsigned char>(block[4]), 0, 9);
    if (brightness)
        *brightness = std::clamp<int>(static_cast<unsigned char>(block[5]), 0, 9);
    return true;
}

int MouseHid::encodeReportRate(int hz) {
    if (hz <= 125)
        return 8;
    if (hz <= 250)
        return 4;
    if (hz <= 500)
        return 2;
    return 1;
}

int MouseHid::decodeReportRate(int raw) {
    if (raw <= 0)
        return 1000;
    if (raw <= 8)
        return 1000 / raw;
    return raw * 125;
}

QColor MouseHid::batteryColorForPercent(int percent) {
    const int p = std::clamp(percent, 0, 100);
    if (p >= 50) {
        const double t = (p - 50) / 50.0;
        const int r = static_cast<int>(std::lround(255.0 * (1.0 - t)));
        return QColor(std::clamp(r, 0, 255), 255, 0);
    }
    const double t = p / 50.0;
    const int g = static_cast<int>(std::lround(255.0 * t));
    return QColor(255, std::clamp(g, 0, 255), 0);
}

bool MouseHid::colorsClose(const QColor &a, const QColor &b, int tolerance) {
    return std::abs(a.red() - b.red()) <= tolerance
        && std::abs(a.green() - b.green()) <= tolerance
        && std::abs(a.blue() - b.blue()) <= tolerance;
}

QVector<MouseDeviceInfo> MouseHid::findDevices() {
    QVector<MouseDeviceInfo> wired;
    QVector<MouseDeviceInfo> receivers;

    QDir dir(QStringLiteral("/sys/class/hidraw"));
    QStringList entries = dir.entryList(QStringList{QStringLiteral("hidraw*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    entries.sort();

    for (const QString &name : entries) {
        QFile ueventFile(QStringLiteral("/sys/class/hidraw/%1/device/uevent").arg(name));
        if (!ueventFile.open(QIODevice::ReadOnly))
            continue;
        const QString uevent = QString::fromUtf8(ueventFile.read(2048));
        QString hidId;
        for (const QString &line : uevent.split('\n')) {
            if (line.startsWith(QLatin1String("HID_ID="))) {
                hidId = line.mid(7).trimmed();
                break;
            }
        }
        const QStringList parts = hidId.split(':');
        if (parts.size() != 3 || parts[1].size() < 4 || parts[2].size() < 4)
            continue;
        const QString vid = parts[1].right(4).toLower();
        const QString pid = parts[2].right(4).toLower();
        if (vid != QLatin1String(kVendorHex))
            continue;
        if (!hasVendorReportDescriptor(name))
            continue;

        MouseDeviceInfo info;
        info.path = QStringLiteral("/dev/%1").arg(name);
        info.vid = vid;
        info.pid = pid;
        info.wired = (pid != QLatin1String(kReceiverPid));
        if (info.wired)
            wired.append(info);
        else
            receivers.append(info);
    }

    return wired + receivers;
}

int MouseHid::openDevice(const QString &path, QString *error) {
    const QByteArray localPath = path.toLocal8Bit();
    const int fd = ::open(localPath.constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0 && error) {
        if (errno == EACCES || errno == EPERM)
            *error = QStringLiteral("permission_denied");
        else
            *error = QStringLiteral("open_failed");
    }
    return fd;
}

bool MouseHid::sendCommand(int fd, quint8 cmd, const QByteArray &payload, QByteArray *reply, int timeoutMs) {
    const QByteArray pkt = buildPacket(cmd, payload);
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        if (attempt > 0)
            ::usleep(120000);
        drainInput(fd);
        const ssize_t written = ::write(fd, pkt.constData(), pkt.size());
        if (written != pkt.size())
            continue;

        for (int reads = 0; reads < 8; ++reads) {
            struct pollfd pfd{};
            pfd.fd = fd;
            pfd.events = POLLIN;
            const int pr = ::poll(&pfd, 1, timeoutMs);
            if (pr <= 0)
                break;
            QByteArray buf(64, '\0');
            const ssize_t n = ::read(fd, buf.data(), buf.size());
            if (n < PacketSize)
                continue;
            buf.resize(static_cast<int>(n));
            if (static_cast<unsigned char>(buf[0]) != ReportId || static_cast<unsigned char>(buf[1]) != cmd)
                continue;
            if (static_cast<unsigned char>(buf[PacketSize - 1]) != checksum(buf, PacketSize - 1))
                continue;
            if (reply)
                *reply = buf.left(PacketSize);
            return true;
        }
    }
    return false;
}

bool MouseHid::readEepromBytes(int fd, int addr, int length, QByteArray *out) {
    if (!out || length <= 0 || length > 10)
        return false;
    QByteArray payload(4, '\0');
    payload[0] = 0;
    payload[1] = static_cast<char>((addr >> 8) & 0xFF);
    payload[2] = static_cast<char>(addr & 0xFF);
    payload[3] = static_cast<char>(length);
    QByteArray reply;
    if (!sendCommand(fd, CmdReadFlash, payload, &reply))
        return false;
    *out = reply.mid(6, length);
    return out->size() == length;
}

bool MouseHid::writeEepromBytes(int fd, int addr, const QByteArray &data) {
    for (int offset = 0; offset < data.size(); offset += 10) {
        const QByteArray chunk = data.mid(offset, 10);
        const int target = addr + offset;
        QByteArray payload(4 + chunk.size(), '\0');
        payload[0] = 0;
        payload[1] = static_cast<char>((target >> 8) & 0xFF);
        payload[2] = static_cast<char>(target & 0xFF);
        payload[3] = static_cast<char>(chunk.size());
        for (int i = 0; i < chunk.size(); ++i)
            payload[4 + i] = chunk[i];
        if (!sendCommand(fd, CmdWriteFlash, payload, nullptr))
            return false;
    }
    return true;
}

bool MouseHid::writeSingleValue(int fd, int addr, int value) {
    const quint8 v = static_cast<quint8>(value & 0xFF);
    const quint8 c = static_cast<quint8>((0x55 - v) & 0xFF);
    QByteArray bytes(2, '\0');
    bytes[0] = static_cast<char>(v);
    bytes[1] = static_cast<char>(c);
    return writeEepromBytes(fd, addr, bytes);
}

QString MouseHid::resolveActivePath(const QString &preferredPath, MouseDeviceInfo *infoOut) {
    const QVector<MouseDeviceInfo> devices = findDevices();
    if (!preferredPath.isEmpty()) {
        for (const auto &dev : devices) {
            if (dev.path == preferredPath) {
                if (infoOut)
                    *infoOut = dev;
                return dev.path;
            }
        }
    }
    if (!devices.isEmpty()) {
        if (infoOut)
            *infoOut = devices.first();
        return devices.first().path;
    }
    return {};
}

MouseSnapshot MouseHid::readBattery(const QString &preferredPath) {
    MouseSnapshot snap;
    QVector<MouseDeviceInfo> devices = findDevices();
    if (!preferredPath.isEmpty()) {
        std::stable_partition(devices.begin(), devices.end(), [&](const MouseDeviceInfo &d) {
            return d.path == preferredPath;
        });
    }
    if (devices.isEmpty()) {
        snap.error = QStringLiteral("device_not_found");
        return snap;
    }

    QString lastError = QStringLiteral("no_response");
    for (const auto &dev : devices) {
        QString openErr;
        const int fd = openDevice(dev.path, &openErr);
        if (fd < 0) {
            lastError = openErr;
            continue;
        }
        QByteArray reply;
        const bool ok = sendCommand(fd, CmdBatteryLevel, {}, &reply);
        ::close(fd);
        if (!ok) {
            lastError = QStringLiteral("no_response");
            continue;
        }
        if (parseBatteryResponse(reply, &snap.level, &snap.charging, &snap.chargingRaw, &snap.voltageMv)) {
            snap.ok = true;
            snap.connected = !(snap.level == 0 && snap.voltageMv == 0 && snap.chargingRaw == 0);
            snap.wired = dev.wired;
            snap.vid = dev.vid;
            snap.pid = dev.pid;
            snap.devicePath = dev.path;
            return snap;
        }
    }
    snap.error = lastError;
    return snap;
}

MouseSnapshot MouseHid::readAll(const QString &preferredPath) {
    MouseSnapshot snap = readBattery(preferredPath);
    if (!snap.ok || !snap.connected)
        return snap;

    QString openErr;
    const int fd = openDevice(snap.devicePath, &openErr);
    if (fd < 0)
        return snap;

    QByteArray verReply;
    if (sendCommand(fd, CmdReadVersion, {}, &verReply)) {
        snap.firmwareVersion = QStringLiteral("v%1.%2")
                                   .arg(static_cast<unsigned char>(verReply[6]))
                                   .arg(static_cast<unsigned char>(verReply[7]), 2, 16, QLatin1Char('0'))
                                   .toUpper();
    }

    QByteArray buf;
    if (readEepromBytes(fd, AddrReportRate, 2, &buf))
        snap.reportRate = decodeReportRate(static_cast<unsigned char>(buf[0]));
    if (readEepromBytes(fd, AddrMaxDpiStage, 2, &buf))
        snap.maxDpiStage = std::clamp<int>(static_cast<unsigned char>(buf[0]), 1, 8);
    if (readEepromBytes(fd, AddrCurrentDpi, 2, &buf))
        snap.currentDpiStage = std::clamp<int>(static_cast<unsigned char>(buf[0]), 0, 7);
    if (readEepromBytes(fd, AddrLight, 7, &buf))
        parseLightBlock(buf, &snap.lightMode, &snap.lightColor, &snap.lightSpeed, &snap.lightBrightness);
    if (readEepromBytes(fd, AddrLightState, 2, &buf))
        snap.lightEnabled = (static_cast<unsigned char>(buf[0]) != 0);
    if (readEepromBytes(fd, AddrDebounce, 2, &buf))
        snap.debounceMs = std::clamp<int>(static_cast<unsigned char>(buf[0]), 0, 20);
    if (readEepromBytes(fd, AddrMotionSync, 2, &buf))
        snap.motionSync = (static_cast<unsigned char>(buf[0]) != 0);
    if (readEepromBytes(fd, AddrSleepTime, 2, &buf))
        snap.sleepSeconds = std::max(10, static_cast<int>(static_cast<unsigned char>(buf[0])) * 10);
    if (readEepromBytes(fd, AddrMovingOffLight, 2, &buf))
        snap.movingOffLight = (static_cast<unsigned char>(buf[0]) != 0);

    ::close(fd);
    return snap;
}

bool MouseHid::writeLight(const QString &devicePath, int mode, const QColor &color, int speed, int brightness, bool enabled, bool knownEnabledState, bool currentEnabledState, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;

    bool ok = true;
    const bool wantEnabled = enabled && mode != 0;
    if (!knownEnabledState || currentEnabledState != wantEnabled)
        ok = writeSingleValue(fd, AddrLightState, wantEnabled ? 1 : 0);
    if (ok && wantEnabled) {
        const QByteArray block = buildLightBlock(mode, color, speed, brightness);
        ok = writeEepromBytes(fd, AddrLight, block);
    } else if (ok && mode == 0) {
        const QByteArray block = buildLightBlock(0, color, speed, brightness);
        ok = writeEepromBytes(fd, AddrLight, block);
    }
    ::close(fd);
    if (!ok && error)
        *error = QStringLiteral("write_failed");
    return ok;
}

bool MouseHid::writeReportRate(const QString &devicePath, int hz, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const bool ok = writeSingleValue(fd, AddrReportRate, encodeReportRate(hz));
    ::close(fd);
    return ok;
}

bool MouseHid::writeDebounce(const QString &devicePath, int ms, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const bool ok = writeSingleValue(fd, AddrDebounce, std::clamp(ms, 0, 20));
    ::close(fd);
    return ok;
}

bool MouseHid::writeMotionSync(const QString &devicePath, bool enabled, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const bool ok = writeSingleValue(fd, AddrMotionSync, enabled ? 1 : 0);
    ::close(fd);
    return ok;
}

bool MouseHid::writeSleepSeconds(const QString &devicePath, int seconds, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const int raw = std::clamp(static_cast<int>(std::lround(seconds / 10.0)), 1, 255);
    const bool ok = writeSingleValue(fd, AddrSleepTime, raw);
    ::close(fd);
    return ok;
}

bool MouseHid::writeMovingOffLight(const QString &devicePath, bool enabled, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const bool ok = writeSingleValue(fd, AddrMovingOffLight, enabled ? 1 : 0);
    ::close(fd);
    return ok;
}

bool MouseHid::writeCurrentDpiStage(const QString &devicePath, int stage, QString *error) {
    const QString path = resolveActivePath(devicePath);
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("device_not_found");
        return false;
    }
    const int fd = openDevice(path, error);
    if (fd < 0)
        return false;
    const bool ok = writeSingleValue(fd, AddrCurrentDpi, std::clamp(stage, 0, 7));
    ::close(fd);
    return ok;
}
