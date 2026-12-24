#include "PieceMarks.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
constexpr int Steps = 48;
constexpr int Corner = 14;
constexpr int Reach[2]{14, 9};
constexpr int Slack = 2;
constexpr int WholeSquare = 44;
constexpr int Fragment = 22;

// Sites print coordinates into the corners of the outer squares, where they can touch a piece and end up in
// its outline. Pieces stand in the middle of their square, so what sticks out on one side only is cut off.
QPolygon withoutCoordinates(const QPolygon& outline, int square)
{
    const int column = square % 8, row = square / 8;
    if (column > 0 && column < 7 && row > 0 && row < 7)
        return outline;
    int left[2]{Steps, Steps}, right[2]{-1, -1};
    const auto band = [](const QPoint& p) { return p.y() < Corner ? 0 : p.y() >= Steps - Corner ? 1 : -1; };
    for (const QPoint& p : outline) {
        const int at = band(p);
        if (at < 0)
            continue;
        left[at] = std::min(left[at], p.x());
        right[at] = std::max(right[at], p.x());
    }
    const auto held = [&](QPoint p) {
        const int at = band(p);
        if (at < 0)
            return p;
        if (p.x() >= Steps - Reach[at])
            p.setX(std::min(p.x(), std::max(Steps - Reach[at], Steps - 1 - left[at] + Slack)));
        else if (p.x() < Reach[at])
            p.setX(std::max(p.x(), std::min(Reach[at], Steps - 1 - right[at] - Slack)));
        return p;
    };
    QPolygon result;
    const qsizetype count = outline.size();
    const auto cut = [&](qsizetype i) { return held(outline[i % count]) != outline[i % count]; };
    for (qsizetype i = 0; i < count; ++i)
        if (!cut(i) || !cut(i + 1) || !cut(i + count - 1))
            result << held(outline[i]);
    return result;
}

// On a hatched square the hatching joins or cuts up the piece, which leaves no shape to trace.
QPolygon traceable(const QPolygon& outline, int square)
{
    const QRect box = outline.boundingRect();
    if (box.height() >= Fragment && std::min(box.width(), box.height()) < WholeSquare)
        return withoutCoordinates(outline, square);
    constexpr int a = 3, b = Steps - 1 - a, cut = 6;
    return QPolygon({{a + cut, a}, {b, a}, {b, b - cut}, {b - cut, b}, {a, b}, {a, a + cut}});
}

QPolygonF rounded(const QPolygonF& shape, double reach)
{
    QPolygonF result;
    result.reserve(shape.size() * 2);
    for (qsizetype i = 0; i < shape.size(); ++i) {
        const QPointF a = shape[i], b = shape[(i + 1) % shape.size()], way = b - a;
        const QPointF cut = way * std::min(0.25, reach / std::max(std::hypot(way.x(), way.y()), 1e-6));
        result << a + cut << b - cut;
    }
    return result;
}
}

PieceMarks::PieceMarks(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &PieceMarks::changed, this, [this] { update(); });
    connect(this, &QQuickItem::visibleChanged, this, &PieceMarks::refresh);
}

void PieceMarks::setSession(Session* session)
{
    if (m_session == session)
        return;
    if (m_session)
        m_session->disconnect(this);
    m_session = session;
    if (session)
        connect(session, &Session::observed, this, &PieceMarks::refresh);
    refresh();
    emit changed();
}

void PieceMarks::setBoard(int board)
{
    if (m_board == board)
        return;
    m_board = board;
    refresh();
    emit changed();
}

void PieceMarks::setPlane(const QMatrix4x4& plane)
{
    if (m_plane == plane)
        return;
    m_plane = plane;
    emit changed();
}

void PieceMarks::setOwnOnly(bool ownOnly)
{
    if (m_ownOnly == ownOnly)
        return;
    m_ownOnly = ownOnly;
    emit changed();
}

void PieceMarks::refresh()
{
    if (!m_session || !isVisible())
        return;
    Session::Lineup lineup = m_session->lineup(m_board);
    if (lineup == m_lineup)
        return;
    m_lineup = std::move(lineup);
    update();
}

void PieceMarks::paint(QPainter* painter)
{
    const auto at = [this](double x, double y) { return m_plane.map(QPointF(x, y)); };
    const QPointF side = at(8, 0) - at(0, 0);
    const double cell = std::hypot(side.x(), side.y()) / 8, line = std::clamp(cell * 0.03, 1.5, 3.);

    QPainterPath shapes[2];
    for (int i = 0; i < 64; ++i) {
        const char label = m_lineup.labels[i];
        const bool white = label >= 'A' && label <= 'Z';
        if (label == '.' || m_lineup.outlines[i].size() < 3
            || (m_ownOnly && m_lineup.whiteBelow && white != *m_lineup.whiteBelow))
            continue;
        QPolygonF shape;
        for (const QPoint& p : traceable(m_lineup.outlines[i], i))
            shape << at(i % 8 + (p.x() + 0.5) / Steps, i / 8 + (p.y() + 0.5) / Steps);
        shapes[white].addPolygon(rounded(rounded(shape, cell * 0.04), cell * 0.02));
        shapes[white].closeSubpath();
    }
    const auto trace = [painter](const QPainterPath& shape, const QColor& color, double width) {
        painter->strokePath(shape, QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };
    for (const auto& shape : shapes)
        trace(shape, m_edgeColor, line + 1.8);
    trace(shapes[true], m_whiteColor, line);
    trace(shapes[false], m_blackColor, line);
}
