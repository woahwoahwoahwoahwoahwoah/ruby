#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <qt_windows.h>
#include "WindowChrome.h"

namespace {
// Two Rubys would read each other's overlay, so a second one only opens the window of the first.
bool alreadyRunning(QCoreApplication* app)
{
    const QString name = "Local\\Running " + QCoreApplication::applicationName();
    const HANDLE lock = CreateMutexW(nullptr, FALSE, qUtf16Printable(name));
    const DWORD error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS || (!lock && error == ERROR_ACCESS_DENIED)) {
        AllowSetForegroundWindow(ASFW_ANY);
        PostMessageW(HWND_BROADCAST, WindowChrome::openMessage(), 0, 0);
        return true;
    }
    QObject::connect(app, &QCoreApplication::aboutToQuit, app, [lock] { CloseHandle(lock); });
    return false;
}
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("Ruby");
    QGuiApplication::setApplicationName("Ruby");
    QGuiApplication::setApplicationDisplayName("Ruby");
    QGuiApplication::setWindowIcon(QIcon(":/qt/qml/Ruby/assets/ruby.ico"));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    if (alreadyRunning(&app))
        return 0;

    QFont font;
    font.setFamilies({"Segoe UI Variable Text", "Segoe UI"});
    font.setPixelSize(13);
    QGuiApplication::setFont(font);
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
    QQuickStyle::setStyle("Basic");

    QQmlApplicationEngine engine;
    engine.addPluginPath(QCoreApplication::applicationDirPath() + "/runtime");
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Ruby", "Main");
    return app.exec();
}
