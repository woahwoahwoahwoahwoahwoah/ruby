#pragma once
#include <QAbstractNativeEventFilter>
#include <QColor>
#include <QPointer>
#include <QQmlParserStatus>
#include <QQuickItem>
#include <QQuickWindow>

class WindowChrome : public QObject, public QQmlParserStatus, public QAbstractNativeEventFilter {
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QQuickWindow* window MEMBER m_window)
    Q_PROPERTY(QQuickItem* caption MEMBER m_caption)
    Q_PROPERTY(QQuickItem* maximizeButton MEMBER m_maximizeButton)
    Q_PROPERTY(QList<QQuickItem*> controls MEMBER m_controls)
    Q_PROPERTY(QColor borderColor MEMBER m_borderColor)
    Q_PROPERTY(bool hides MEMBER m_hides)
    Q_PROPERTY(bool stayOnTop READ stayOnTop WRITE setStayOnTop NOTIFY stayOnTopChanged)
    Q_PROPERTY(bool maximized READ maximized NOTIFY maximizedChanged)
    Q_PROPERTY(bool maximizeHovered READ maximizeHovered NOTIFY maximizeHoveredChanged)
public:
    explicit WindowChrome(QObject* parent = nullptr);
    ~WindowChrome() override;

    bool stayOnTop() const { return m_stayOnTop; }
    void setStayOnTop(bool stay);
    bool maximized() const { return m_maximized; }
    bool maximizeHovered() const { return m_maximizeHovered; }

    // With hides set, the window leaves the taskbar and Ruby goes on without it.
    Q_INVOKABLE void minimize();
    Q_INVOKABLE void close();
    Q_INVOKABLE void open();
    Q_INVOKABLE void toggleMaximized();

    // Sent by a Ruby that finds another one running, which then opens its window.
    static unsigned openMessage();

    void classBegin() override {}
    void componentComplete() override;
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;

signals:
    void stayOnTopChanged();
    void maximizedChanged();
    void maximizeHoveredChanged();

private:
    void applyStayOnTop();
    void setMaximizeHovered(bool hovered);
    bool contains(const QQuickItem* item, QPointF scene) const;
    qintptr hitTest(QPoint screen) const;

    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_caption;
    QPointer<QQuickItem> m_maximizeButton;
    QList<QQuickItem*> m_controls;
    QColor m_borderColor;
    quintptr m_handle = 0;
    bool m_hides = false;
    bool m_stayOnTop = false;
    bool m_maximized = false;
    bool m_maximizeHovered = false;
};
