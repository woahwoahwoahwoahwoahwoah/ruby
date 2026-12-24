#include "FrameMask.h"
#include <QRegion>

void FrameMask::setWindow(QQuickWindow* window)
{
    if (m_window == window)
        return;
    m_window = window;
    if (window) {
        connect(window, &QWindow::widthChanged, this, &FrameMask::apply);
        connect(window, &QWindow::heightChanged, this, &FrameMask::apply);
    }
    apply();
    emit windowChanged();
}

void FrameMask::setOpening(const QRectF& opening)
{
    if (m_opening == opening)
        return;
    m_opening = opening;
    apply();
    emit openingChanged();
}

void FrameMask::apply()
{
    if (m_window)
        m_window->setMask(QRegion(QRect({}, m_window->size())) - QRegion(m_opening.toAlignedRect()));
}
