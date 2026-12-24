#include "CaptureShield.h"
#include <QOperatingSystemVersion>
#include <QPlatformSurfaceEvent>
#include <qt_windows.h>

// Before this version Windows would put a black box into captures instead of leaving the window out.
bool CaptureShield::supported()
{
    return QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 19041);
}

void CaptureShield::setWindow(QQuickWindow* window)
{
    if (m_window == window)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    if (window)
        window->installEventFilter(this);
    apply();
    emit windowChanged();
}

void CaptureShield::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    apply();
    emit activeChanged();
}

// The setting belongs to the native window, which exists before it is first shown.
bool CaptureShield::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::PlatformSurface
        && static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated)
        apply();
    return QObject::eventFilter(object, event);
}

void CaptureShield::apply()
{
    if (!m_window || !m_window->handle())
        return;
    const HWND window = reinterpret_cast<HWND>(m_window->winId());
    const DWORD wanted = m_active && supported() ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    DWORD set = WDA_NONE;
    SetWindowDisplayAffinity(window, wanted);
    GetWindowDisplayAffinity(window, &set);
    const bool refused = m_active && set != WDA_EXCLUDEFROMCAPTURE;
    if (m_refused == refused)
        return;
    m_refused = refused;
    emit refusedChanged();
}
