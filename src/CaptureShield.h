#pragma once
#include <QPointer>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

// Asks Windows to leave one window out of everything that captures the screen.
class CaptureShield : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow* window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool refused READ refused NOTIFY refusedChanged)
    Q_PROPERTY(bool supported READ supported CONSTANT)
public:
    using QObject::QObject;

    QQuickWindow* window() const { return m_window; }
    void setWindow(QQuickWindow* window);
    bool active() const { return m_active; }
    void setActive(bool active);
    bool refused() const { return m_refused; }
    static bool supported();

    bool eventFilter(QObject* object, QEvent* event) override;

signals:
    void windowChanged();
    void activeChanged();
    void refusedChanged();

private:
    void apply();

    QPointer<QQuickWindow> m_window;
    bool m_active = false;
    bool m_refused = false;
};
