// pulsarctl — native controller and battery RGB sync daemon for Hator Pulsar 3 Wireless.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QKeySequence>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include <cstdio>

#include "backend.h"
#include "mousehid.h"
#include "theme.h"
#include "translator.h"

namespace {

int runStatusJson() {
    QLockFile lock(Backend::lockFilePath());
    lock.setStaleLockTime(5000);
    lock.tryLock(1500);
    const MouseSnapshot snap = MouseHid::readBattery();
    const QByteArray out = QJsonDocument(snap.toJson()).toJson(QJsonDocument::Compact);
    std::fwrite(out.constData(), 1, static_cast<size_t>(out.size()), stdout);
    std::fputc('\n', stdout);
    return snap.ok ? 0 : 1;
}

int runApplyBatteryColor() {
    QLockFile lock(Backend::lockFilePath());
    lock.setStaleLockTime(5000);
    lock.tryLock(1500);
    const MouseSnapshot snap = MouseHid::readAll();
    if (!snap.ok || !snap.connected) {
        std::fprintf(stderr, "Mouse not connected (%s)\n", snap.error.toUtf8().constData());
        return 1;
    }
    const QColor c = MouseHid::batteryColorForPercent(snap.level);
    QString err;
    const bool ok = MouseHid::writeLight(snap.devicePath, 3, c, snap.lightSpeed, snap.lightBrightness, true, true, snap.lightEnabled, &err);
    if (!ok) {
        std::fprintf(stderr, "Failed to update light (%s)\n", err.toUtf8().constData());
        return 1;
    }
    std::printf("{\"ok\":true,\"level\":%d,\"color\":\"%s\"}\n", snap.level, c.name(QColor::HexRgb).toUtf8().constData());
    return 0;
}

} // namespace

int main(int argc, char *argv[]) {
    bool daemonMode = false;
    bool statusJson = false;
    bool applyColor = false;
    bool printHelp = false;

    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == "--sync-daemon" || arg == "--daemon")
            daemonMode = true;
        else if (arg == "--status" || arg == "--json")
            statusJson = true;
        else if (arg == "--apply-battery-color")
            applyColor = true;
        else if (arg == "-h" || arg == "--help")
            printHelp = true;
    }

    if (printHelp) {
        std::puts("Usage: pulsarctl [--sync-daemon | --status | --apply-battery-color | --help]");
        return 0;
    }
    if (statusJson)
        return runStatusJson();
    if (applyColor)
        return runApplyBatteryColor();
    if (daemonMode) {
        QCoreApplication app(argc, argv);
        app.setApplicationName("pulsarctl");
        app.setApplicationVersion("0.1.0");
        Backend backend(nullptr, true);
        return app.exec();
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("pulsarctl");
    app.setApplicationVersion("0.1.0");
    app.setDesktopFileName("pulsarctl");
    app.setWindowIcon(QIcon::fromTheme("pulsarctl", QIcon(":/pulsarctl.svg")));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
