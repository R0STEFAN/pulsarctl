#pragma once

#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QVector>

struct MouseDeviceInfo {
    QString path;
    QString vid;
    QString pid;
    bool wired = false;
};

struct MouseSnapshot {
    bool ok = false;
    bool connected = false;
    bool wired = false;
    QString vid;
    QString pid;
    QString devicePath;

    int level = -1;
    bool charging = false;
    int chargingRaw = 0;
    int voltageMv = 0;

    QString firmwareVersion;
    int reportRate = 1000;
    int maxDpiStage = 6;
    int currentDpiStage = 0;

    int lightMode = 3; // 0=Off, 1=Wave, 2=Breath, 3=AlwaysOn, 4=Neon, 5=Dazzing, 6=Laser
    bool lightEnabled = true;
    QColor lightColor = QColor(0, 255, 255);
    int lightSpeed = 6;      // 0..9 (EEPROM offset +4)
    int lightBrightness = 6; // 0..9 (EEPROM offset +5)

    int debounceMs = 8;
    bool motionSync = false;
    int sleepSeconds = 60;
    bool movingOffLight = true;

    QString error;

    QJsonObject toJson() const;
};

class MouseHid {
public:
    static constexpr int ReportId = 0x08;
    static constexpr int PacketSize = 17;

    static constexpr int CmdBatteryLevel = 0x04;
    static constexpr int CmdWriteFlash = 0x07;
    static constexpr int CmdReadFlash = 0x08;
    static constexpr int CmdReadVersion = 0x12;

    static constexpr int AddrReportRate = 0;
    static constexpr int AddrMaxDpiStage = 2;
    static constexpr int AddrCurrentDpi = 4;
    static constexpr int AddrLight = 160;
    static constexpr int AddrLightState = 167;
    static constexpr int AddrDebounce = 169;
    static constexpr int AddrMotionSync = 171;
    static constexpr int AddrSleepTime = 173;
    static constexpr int AddrMovingOffLight = 179;

    // Pure protocol helpers (unit-tested without hardware).
    static quint8 checksum(const QByteArray &bytes, int count);
    static QByteArray buildPacket(quint8 cmd, const QByteArray &payload = {});
    static QByteArray buildBatteryQuery();
    static QByteArray buildReadVersionQuery();
    static QByteArray buildReadEepromQuery(int addr, int length);
    static QByteArray buildWriteEepromPacket(int addr, const QByteArray &data);
    static QByteArray buildLightBlock(int mode, const QColor &color, int speed, int brightness);

    static bool parseBatteryResponse(const QByteArray &data, int *level, bool *charging, int *chargingRaw, int *voltageMv);
    static bool parseLightBlock(const QByteArray &block, int *mode, QColor *color, int *speed, int *brightness);
    static int encodeReportRate(int hz);
    static int decodeReportRate(int raw);
    static QColor batteryColorForPercent(int percent);
    static bool colorsClose(const QColor &a, const QColor &b, int tolerance = 8);

    // Hardware I/O (safe to call from worker thread or headless CLI).
    static QVector<MouseDeviceInfo> findDevices();
    static MouseSnapshot readBattery(const QString &preferredPath = {});
    static MouseSnapshot readAll(const QString &preferredPath = {});

    static bool writeLight(const QString &devicePath, int mode, const QColor &color, int speed, int brightness, bool enabled, bool knownEnabledState, bool currentEnabledState, QString *error = nullptr);
    static bool writeReportRate(const QString &devicePath, int hz, QString *error = nullptr);
    static bool writeDebounce(const QString &devicePath, int ms, QString *error = nullptr);
    static bool writeMotionSync(const QString &devicePath, bool enabled, QString *error = nullptr);
    static bool writeSleepSeconds(const QString &devicePath, int seconds, QString *error = nullptr);
    static bool writeMovingOffLight(const QString &devicePath, bool enabled, QString *error = nullptr);
    static bool writeCurrentDpiStage(const QString &devicePath, int stage, QString *error = nullptr);

private:
    static bool sendCommand(int fd, quint8 cmd, const QByteArray &payload, QByteArray *reply, int timeoutMs = 600);
    static bool readEepromBytes(int fd, int addr, int length, QByteArray *out);
    static bool writeEepromBytes(int fd, int addr, const QByteArray &data);
    static bool writeSingleValue(int fd, int addr, int value);
    static int openDevice(const QString &path, QString *error);
    static QString resolveActivePath(const QString &preferredPath, MouseDeviceInfo *infoOut = nullptr);
};
