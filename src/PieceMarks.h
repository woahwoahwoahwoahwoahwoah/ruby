#pragma once
#include "Session.h"
#include <QColor>
#include <QMatrix4x4>
#include <QPointer>
#include <QQuickPaintedItem>

// Traces the pieces of one board, each side in a color of its own.
class PieceMarks : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Session* session READ session WRITE setSession NOTIFY changed)
    Q_PROPERTY(int board READ board WRITE setBoard NOTIFY changed)
    Q_PROPERTY(QMatrix4x4 plane READ plane WRITE setPlane NOTIFY changed)
    Q_PROPERTY(bool ownOnly READ ownOnly WRITE setOwnOnly NOTIFY changed)
    Q_PROPERTY(QColor whiteColor MEMBER m_whiteColor NOTIFY changed)
    Q_PROPERTY(QColor blackColor MEMBER m_blackColor NOTIFY changed)
    Q_PROPERTY(QColor edgeColor MEMBER m_edgeColor NOTIFY changed)
public:
    explicit PieceMarks(QQuickItem* parent = nullptr);

    Session* session() const { return m_session; }
    void setSession(Session* session);
    int board() const { return m_board; }
    void setBoard(int board);
    QMatrix4x4 plane() const { return m_plane; }
    void setPlane(const QMatrix4x4& plane);
    bool ownOnly() const { return m_ownOnly; }
    void setOwnOnly(bool ownOnly);

    void paint(QPainter* painter) override;

signals:
    void changed();

private:
    void refresh();

    QPointer<Session> m_session;
    int m_board = 0;
    QMatrix4x4 m_plane;
    bool m_ownOnly = false;
    QColor m_whiteColor, m_blackColor, m_edgeColor;
    Session::Lineup m_lineup;
};
