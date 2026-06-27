#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml/qqml.h>

#include "script/gamescriptcontroller.h"
#include "screencast/screencastcontroller.h"
#include "screencast/screencastitem.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("VisionTouch"));
    QGuiApplication::setApplicationName(QStringLiteral("VisionTouch"));

    qmlRegisterType<ScreenCastController>("VisionTouch.ScreenCast", 1, 0, "ScreenCastController");
    qmlRegisterType<ScreenCastItem>("VisionTouch.ScreenCast", 1, 0, "ScreenCastItem");
    qmlRegisterType<GameScriptController>("VisionTouch.Script", 1, 0, "GameScriptController");

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.loadFromModule("VisionTouch", "Main");

    return app.exec();
}
