#pragma once
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

class FrameMask : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow* window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(QRectF opening READ opening WRITE setOpening NOTIFY openingChanged)
public:
    using QObject::QObject;

    QQuickWindow* window() const { return m_window; }
    void setWindow(QQuickWindow* window);
    QRectF opening() const { return m_opening; }
    void setOpening(const QRectF& opening);

signals:
    void windowChanged();
    void openingChanged();

private:
    void apply();

    QPointer<QQuickWindow> m_window;
    QRectF m_opening;
};
