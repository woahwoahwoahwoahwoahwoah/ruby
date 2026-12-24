#include "TrayIcon.h"
#include "Displays.h"
#include <QCoreApplication>
#include <shellapi.h>
#include <windowsx.h>
#include <iterator>

namespace {
constexpr UINT IconId = 1;
constexpr UINT IconMessage = WM_APP + 1;
constexpr int TryAgain = 2000;

UINT taskbarCreated()
{
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}
}

TrayIcon::TrayIcon(QObject* parent) : QObject(parent)
{
    WNDCLASSW kind{};
    kind.lpfnWndProc = receive;
    kind.hInstance = GetModuleHandleW(nullptr);
    kind.lpszClassName = L"RubyTray";
    RegisterClassW(&kind);
    m_window = CreateWindowExW(WS_EX_TOOLWINDOW, kind.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                               kind.hInstance, this);
    ChangeWindowMessageFilterEx(m_window, taskbarCreated(), MSGFLT_ALLOW, nullptr);
    m_retry.setSingleShot(true);
    m_retry.setInterval(TryAgain);
    connect(&m_retry, &QTimer::timeout, this, &TrayIcon::add);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &TrayIcon::remove);
}

TrayIcon::~TrayIcon()
{
    remove();
    DestroyWindow(m_window);
}

void TrayIcon::setWanted(bool wanted)
{
    if (m_wanted == wanted)
        return;
    m_wanted = wanted;
    wanted ? add() : remove();
    emit wantedChanged();
}

void TrayIcon::setPresent(bool present)
{
    if (m_present == present)
        return;
    m_present = present;
    emit presentChanged();
}

void TrayIcon::add()
{
    const HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    const int size = GetSystemMetricsForDpi(SM_CXSMICON, taskbar ? GetDpiForWindow(taskbar) : GetDpiForSystem());
    NOTIFYICONDATAW icon{sizeof(icon)};
    icon.hWnd = m_window;
    icon.uID = IconId;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    icon.uCallbackMessage = IconMessage;
    icon.uVersion = NOTIFYICON_VERSION_4;
    icon.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), L"IDI_ICON1", IMAGE_ICON, size, size, 0));
    QCoreApplication::applicationName().left(int(std::size(icon.szTip)) - 1).toWCharArray(icon.szTip);
    // Windows can report a failure although it has added the icon, when it is busy.
    const bool shown = (Shell_NotifyIconW(NIM_ADD, &icon) || Shell_NotifyIconW(NIM_MODIFY, &icon))
                    && Shell_NotifyIconW(NIM_SETVERSION, &icon);
    DestroyIcon(icon.hIcon);
    if (!shown)
        m_retry.start();
    setPresent(shown);
}

void TrayIcon::remove()
{
    m_retry.stop();
    NOTIFYICONDATAW icon{sizeof(icon)};
    icon.hWnd = m_window;
    icon.uID = IconId;
    Shell_NotifyIconW(NIM_DELETE, &icon);
    setPresent(false);
}

void TrayIcon::requestMenu(QPoint anchor)
{
    NOTIFYICONIDENTIFIER id{sizeof(id)};
    id.hWnd = m_window;
    id.uID = IconId;
    RECT icon{};
    if (FAILED(Shell_NotifyIconGetRect(&id, &icon)))
        icon = {anchor.x(), anchor.y(), anchor.x(), anchor.y()};
    const HMONITOR monitor = MonitorFromRect(&icon, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const QScreen* screen = DisplayInfo::screen(monitor);
    const double ratio = screen->devicePixelRatio();
    const QPointF place = screen->geometry().topLeft() + QPointF(icon.left - info.rcMonitor.left, icon.top - info.rcMonitor.top) / ratio;
    emit menuRequested(QRectF(place, QSizeF(icon.right - icon.left, icon.bottom - icon.top) / ratio), screen->availableGeometry());
}

LRESULT CALLBACK TrayIcon::receive(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_CLOSE)
        return 0;
    if (message == IconMessage) {
        switch (LOWORD(l)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
            emit self->clicked();
            break;
        case WM_CONTEXTMENU:
            self->requestMenu({GET_X_LPARAM(w), GET_Y_LPARAM(w)});
            break;
        }
        return 0;
    }
    // Explorer has started again or the size of icons has changed, so the icon has to be added anew.
    if (message == taskbarCreated()) {
        if (self->m_wanted)
            self->add();
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
