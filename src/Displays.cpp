#include "Displays.h"
#include <QGuiApplication>

namespace {
BOOL CALLBACK collect(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        const RECT& r = info.rcMonitor;
        reinterpret_cast<QList<DisplayInfo>*>(data)->append(
            {QString::fromWCharArray(info.szDevice), QRect(r.left, r.top, r.right - r.left, r.bottom - r.top),
             (info.dwFlags & MONITORINFOF_PRIMARY) != 0, monitor});
    }
    return TRUE;
}
}

QList<DisplayInfo> DisplayInfo::all()
{
    QList<DisplayInfo> result;
    EnumDisplayMonitors(nullptr, nullptr, collect, reinterpret_cast<LPARAM>(&result));
    return result;
}

DisplayInfo DisplayInfo::resolve(const QString& device)
{
    DisplayInfo fallback;
    for (const auto& display : all()) {
        if (display.device == device)
            return display;
        if (display.primary || fallback.device.isEmpty())
            fallback = display;
    }
    return fallback;
}

QScreen* DisplayInfo::screen(HMONITOR monitor)
{
    const auto screens = QGuiApplication::screens();
    for (auto* screen : screens)
        if (const auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>())
            if (native->handle() == monitor)
                return screen;
    return QGuiApplication::primaryScreen();
}
