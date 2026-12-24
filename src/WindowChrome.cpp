#include "WindowChrome.h"
#include <QCoreApplication>
#include <dwmapi.h>
#include <qt_windows.h>
#include <windowsx.h>

namespace {
int frameThickness(HWND window)
{
    const UINT dpi = GetDpiForWindow(window);
    return GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}
}

WindowChrome::WindowChrome(QObject* parent) : QObject(parent) {}

WindowChrome::~WindowChrome()
{
    if (qApp)
        qApp->removeNativeEventFilter(this);
}

void WindowChrome::componentComplete()
{
    if (!m_window)
        return;
    m_handle = m_window->winId();
    qApp->installNativeEventFilter(this);
    const HWND window = reinterpret_cast<HWND>(m_handle);
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    SetWindowLongPtrW(window, GWL_STYLE,
                      style | WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU);
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    const COLORREF border = RGB(m_borderColor.red(), m_borderColor.green(), m_borderColor.blue());
    DwmSetWindowAttribute(window, DWMWA_BORDER_COLOR, &border, sizeof(border));
    const MARGINS shadow{0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(window, &shadow);
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    ChangeWindowMessageFilterEx(window, openMessage(), MSGFLT_ALLOW, nullptr);
    applyStayOnTop();
}

unsigned WindowChrome::openMessage()
{
    static const UINT message = RegisterWindowMessageW(qUtf16Printable("Open " + QCoreApplication::applicationName()));
    return message;
}

void WindowChrome::setStayOnTop(bool stay)
{
    if (m_stayOnTop == stay)
        return;
    m_stayOnTop = stay;
    applyStayOnTop();
    emit stayOnTopChanged();
}

void WindowChrome::applyStayOnTop()
{
    if (m_handle)
        SetWindowPos(reinterpret_cast<HWND>(m_handle), m_stayOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void WindowChrome::minimize()
{
    if (m_hides)
        m_window->hide();
    else
        ShowWindow(reinterpret_cast<HWND>(m_handle), SW_MINIMIZE);
}

void WindowChrome::close()
{
    if (m_hides)
        m_window->hide();
    else
        m_window->close();
}

void WindowChrome::open()
{
    const HWND window = reinterpret_cast<HWND>(m_handle);
    m_window->setVisible(true);
    if (IsIconic(window))
        ShowWindow(window, SW_RESTORE);
    m_window->raise();
    m_window->requestActivate();
}

void WindowChrome::toggleMaximized()
{
    const HWND window = reinterpret_cast<HWND>(m_handle);
    ShowWindow(window, IsZoomed(window) ? SW_RESTORE : SW_MAXIMIZE);
}

void WindowChrome::setMaximizeHovered(bool hovered)
{
    if (m_maximizeHovered == hovered)
        return;
    m_maximizeHovered = hovered;
    emit maximizeHoveredChanged();
}

bool WindowChrome::contains(const QQuickItem* item, QPointF scene) const
{
    return item && item->isVisible() && item->contains(item->mapFromScene(scene));
}

qintptr WindowChrome::hitTest(QPoint screen) const
{
    const HWND window = reinterpret_cast<HWND>(m_handle);
    RECT r{};
    GetWindowRect(window, &r);
    if (!IsZoomed(window)) {
        const int edge = frameThickness(window);
        const bool left = screen.x() < r.left + edge, right = screen.x() >= r.right - edge;
        const bool top = screen.y() < r.top + edge / 2, bottom = screen.y() >= r.bottom - edge;
        if (top)
            return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        if (bottom)
            return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left || right)
            return left ? HTLEFT : HTRIGHT;
    }
    POINT client{screen.x(), screen.y()};
    ScreenToClient(window, &client);
    const QPointF scene = QPointF(client.x, client.y) / m_window->devicePixelRatio();
    if (contains(m_maximizeButton, scene))
        return HTMAXBUTTON;
    if (!contains(m_caption, scene))
        return HTCLIENT;
    for (const auto* item : m_controls)
        if (contains(item, scene))
            return HTCLIENT;
    return HTCAPTION;
}

bool WindowChrome::nativeEventFilter(const QByteArray&, void* message, qintptr* result)
{
    const MSG* msg = static_cast<MSG*>(message);
    // Posted messages come without a result to fill in.
    const auto answer = [result](qintptr value) {
        if (result)
            *result = value;
        return true;
    };
    if (!m_window || !m_handle || msg->hwnd != reinterpret_cast<HWND>(m_handle))
        return false;
    if (msg->message == openMessage()) {
        open();
        return answer(0);
    }
    switch (msg->message) {
    case WM_CLOSE:
        // Nobody can close a hidden window by hand. Windows or a setup program wants Ruby to end.
        if (!m_hides || !m_window->isVisible())
            return false;
        m_window->hide();
        return answer(0);
    case WM_SYSCOMMAND:
        if (!m_hides || (msg->wParam & 0xFFF0) != SC_MINIMIZE)
            return false;
        m_window->hide();
        return answer(0);
    case WM_NCCALCSIZE:
        if (!msg->wParam)
            return false;
        if (IsZoomed(msg->hwnd)) {
            RECT& r = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0];
            InflateRect(&r, -frameThickness(msg->hwnd), -frameThickness(msg->hwnd));
        }
        return answer(0);
    case WM_NCHITTEST: {
        const qintptr hit = hitTest({GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)});
        setMaximizeHovered(hit == HTMAXBUTTON);
        return answer(hit);
    }
    case WM_NCMOUSELEAVE:
        setMaximizeHovered(false);
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (msg->wParam != HTMAXBUTTON)
            return false;
        return answer(0);
    case WM_NCLBUTTONUP:
        if (msg->wParam != HTMAXBUTTON)
            return false;
        toggleMaximized();
        return answer(0);
    case WM_SIZE:
        if (msg->wParam != SIZE_MINIMIZED && m_maximized != (msg->wParam == SIZE_MAXIMIZED)) {
            m_maximized = !m_maximized;
            emit maximizedChanged();
        }
        return false;
    }
    return false;
}
