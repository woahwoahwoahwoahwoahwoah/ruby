#pragma once
#include <QObject>
#include <QRectF>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <qt_windows.h>

// Ruby's icon in the notification area. What it opens is up to QML.
class TrayIcon : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY wantedChanged)
    Q_PROPERTY(bool present READ present NOTIFY presentChanged)
public:
    explicit TrayIcon(QObject* parent = nullptr);
    ~TrayIcon() override;

    bool wanted() const { return m_wanted; }
    void setWanted(bool wanted);
    bool present() const { return m_present; }

signals:
    void wantedChanged();
    void presentChanged();
    void clicked();
    void menuRequested(const QRectF& icon, const QRectF& room);

private:
    static LRESULT CALLBACK receive(HWND window, UINT message, WPARAM w, LPARAM l);
    void add();
    void remove();
    void setPresent(bool present);
    void requestMenu(QPoint anchor);

    HWND m_window = nullptr;
    QTimer m_retry;
    bool m_wanted = false;
    bool m_present = false;
};
