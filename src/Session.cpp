#include "Session.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QLineF>
#include <QMatrix4x4>
#include <QTransform>
#include <algorithm>
#include <cstdlib>

namespace {
constexpr qint64 LostAfter = 250;
constexpr qint64 SettledAfter = 150;
constexpr int SameGame = 8;

QString pieceName(char label)
{
    switch (QChar(QLatin1Char(label)).toLower().unicode()) {
    case 'k': return Session::tr("King");
    case 'q': return Session::tr("Queen");
    case 'r': return Session::tr("Rook");
    case 'b': return Session::tr("Bishop");
    case 'n': return Session::tr("Knight");
    default: return Session::tr("Pawn");
    }
}

bool isWhite(char label)
{
    return label >= 'A' && label <= 'Z';
}
}

Session::Session(QObject* parent) : QObject(parent)
{
    m_display = DisplayInfo::resolve({});
    m_clock.start();
    m_review.setSingleShot(true);
    connect(&m_review, &QTimer::timeout, this, &Session::review);
    connect(&m_detector, &Detector::reported, this, &Session::receive);
    connect(&m_detector, &Detector::failed, this, &Session::fail);
    connect(&m_detector, &Detector::timed, this, [this](const Timing& timing) {
        m_timing = timing;
        emit timingChanged();
    });
    connect(&m_detector, &Detector::previewed, this, [this](const QImage& image) {
        m_preview = image;
        emit previewChanged();
    });
    connect(&m_detector, &Detector::capturing, this, [this](bool available) {
        if (available) {
            setState(Searching);
            return;
        }
        clearReadings();
        setState(Starting);
        m_activity.record(ActivityModel::System, tr("Screen capture interrupted"), tr("Trying again every second"));
    });
    // Windows takes a while to close windows on a busy computer. Nothing should go on unseen until then.
    connect(qGuiApp, &QGuiApplication::aboutToQuit, this, &Session::stop);
    const auto screensChanged = [this] { refreshDisplay(DisplayInfo::resolve(m_config.value("display").toString())); };
    connect(qGuiApp, &QGuiApplication::screenAdded, this, screensChanged);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, screensChanged);
}

void Session::setConfig(const QVariantMap& config)
{
    if (m_config == config)
        return;
    m_config = config;
    m_detection.display = config.value("display").toString();
    m_detection.updateRate = config.value("updateRate", 60).toDouble();
    m_detection.matchThreshold = config.value("matchThreshold", 0.7).toDouble();
    m_detection.rescanInterval = config.value("rescanInterval", 1000).toInt();
    m_detection.yieldToOthers = config.value("yieldToOthers", false).toBool();
    m_detector.configure(m_detection);
    m_reviewBelow = config.value("reviewBelow", 0.9).toDouble();
    m_orientation = config.value("orientation", Automatic).toInt();
    refreshDisplay(DisplayInfo::resolve(m_detection.display));
    refreshBoards();
    refreshPosition();
    emit configChanged();
    emit observed();
}

void Session::setPreviewWidth(int width)
{
    if (m_detection.previewWidth == width)
        return;
    m_detection.previewWidth = width;
    m_detector.configure(m_detection);
    if (width == 0) {
        m_preview = {};
        emit previewChanged();
    }
    emit previewWidthChanged();
}

QVariantList Session::displays() const
{
    QVariantList result;
    const auto all = DisplayInfo::all();
    for (int i = 0; i < all.size(); ++i) {
        const auto& display = all[i];
        const QString name = tr("Display %1, %2 × %3").arg(i + 1).arg(display.area.width()).arg(display.area.height());
        result << QVariantMap{{"text", display.primary ? tr("%1 (primary)").arg(name) : name}, {"value", display.device}};
    }
    return result;
}

QString Session::source() const
{
    const auto all = DisplayInfo::all();
    for (int i = 0; i < all.size(); ++i)
        if (all[i].device == m_display.device)
            return tr("Display %1").arg(i + 1);
    return tr("No display");
}

void Session::refreshDisplay(const DisplayInfo& display)
{
    m_display = display;
    emit displaysChanged();
}

void Session::setCurrentBoard(int index)
{
    if (m_current == index || index < 0 || index >= std::max<qsizetype>(1, m_sightings.size()))
        return;
    m_current = index;
    emit currentBoardChanged();
    emit boardsChanged();
    refreshPosition();
    emit observed();
}

double Session::match() const
{
    return hasBoard() ? m_sightings[m_current].reading.match : 0;
}

Session::Focus Session::focus() const
{
    Focus focus;
    if (m_orientation != Automatic)
        focus.fixedSide = m_orientation == WhiteBelow;
    if (hasBoard()) {
        const auto& sighting = m_sightings[m_current];
        focus.board = sighting.id;
        focus.reading = sighting.reading;
        focus.apparentSide = apparentSide(sighting.reading);
        focus.shownSide = whiteBelow(sighting);
        focus.present = sighting.missingSince < 0;
        focus.steady = focus.present && sighting.known && sighting.settled == sighting.reading.labels;
    }
    return focus;
}

Session::Lineup Session::lineup(int board) const
{
    Lineup lineup;
    lineup.labels.fill('.');
    for (const auto& sighting : m_sightings) {
        if (sighting.id != board || !sighting.known)
            continue;
        for (int i = 0; i < 64; ++i)
            if (sighting.reading.labels[i] == sighting.settled[i])
                lineup.labels[i] = sighting.settled[i];
        lineup.outlines = sighting.reading.outlines;
        lineup.whiteBelow = m_orientation != Automatic ? m_orientation == WhiteBelow
                          : sighting.whiteBelow ? sighting.whiteBelow : sighting.seenBelow;
    }
    return lineup;
}

void Session::setSide(int board, bool whiteBelow)
{
    for (auto& sighting : m_sightings) {
        if (sighting.id != board || sighting.whiteBelow == whiteBelow)
            continue;
        sighting.whiteBelow = whiteBelow;
        refreshBoards();
        refreshPosition();
    }
}

void Session::forgetSides()
{
    for (auto& sighting : m_sightings)
        sighting.whiteBelow.reset();
    refreshBoards();
    refreshPosition();
}

void Session::start()
{
    if (running())
        return;
    m_failure.clear();
    setState(Starting);
    m_activity.record(ActivityModel::System, tr("Detection started"), source());
    m_detector.setActive(true);
}

void Session::stop()
{
    if (!running())
        return;
    m_detector.setActive(false);
    clearReadings();
    setState(Stopped);
    m_activity.record(ActivityModel::System, tr("Detection stopped"), {});
}

void Session::rescan()
{
    if (!running())
        return;
    m_detector.rescan();
    m_activity.record(ActivityModel::System, tr("Rescan requested"), {});
}

void Session::clearActivity()
{
    m_activity.clear();
}

void Session::copy(const QString& text, const QString& what)
{
    QGuiApplication::clipboard()->setText(text);
    emit notice(Good, tr("%1 copied").arg(what), {});
}

void Session::fail(const QString& reason)
{
    clearReadings();
    m_failure = reason;
    setState(Failed);
    m_activity.record(ActivityModel::System, tr("Detection failed"), reason);
    emit notice(Problem, tr("Detection failed"), reason);
}

void Session::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

bool Session::whiteBelow(const Sighting& sighting) const
{
    if (m_orientation != Automatic)
        return m_orientation == WhiteBelow;
    return sighting.whiteBelow.value_or(sighting.reading.whiteBelow.value_or(true));
}

// Each side mostly stands in its own half, its pawns above all. The fewer pieces are left, the clearer that
// has to be: in endings the sides change places.
std::optional<bool> Session::apparentSide(const BoardReading& reading)
{
    int pieces = 0, lean = 0;
    for (int i = 0; i < 64; ++i) {
        const char label = reading.labels[i];
        if (label == '.')
            continue;
        ++pieces;
        lean += (isWhite(label) ? 1 : -1) * (i / 8 * 2 - 7) * ((label | 0x20) == 'p' ? 3 : 1);
    }
    if (pieces < 9 || std::abs(lean) < (pieces < 13 ? 30 : 10))
        return {};
    return lean > 0;
}

void Session::clearReadings()
{
    m_review.stop();
    m_sightings.clear();
    m_timing = {};
    m_preview = {};
    refreshBoards();
    refreshPosition();
    emit timingChanged();
    emit previewChanged();
    emit observed();
}

void Session::receive(const DisplayInfo& display, const QList<BoardReading>& boards)
{
    if (!running())
        return;
    if (display.device != m_display.device || display.area != m_display.area)
        refreshDisplay(display);

    const qint64 now = m_clock.elapsed();
    QList<bool> matched(boards.size(), false);
    for (auto& sighting : m_sightings) {
        const QRectF box = sighting.reading.corners.boundingRect();
        int nearest = -1;
        double reach = box.width() / 2;
        for (int i = 0; i < boards.size(); ++i) {
            const double distance = QLineF(box.center(), boards[i].corners.boundingRect().center()).length();
            if (matched[i] || distance >= reach)
                continue;
            nearest = i;
            reach = distance;
        }
        if (nearest < 0) {
            if (sighting.missingSince < 0)
                sighting.missingSince = now;
            continue;
        }
        matched[nearest] = true;
        sighting.missingSince = -1;
        sighting.reading = boards[nearest];
    }
    for (int i = 0; i < boards.size(); ++i) {
        if (matched[i])
            continue;
        if (m_sightings.isEmpty())
            m_nextId = 1;
        Sighting sighting;
        sighting.id = m_nextId++;
        sighting.reading = boards[i];
        sighting.pending = sighting.reading.labels;
        sighting.changedAt = now;
        m_sightings << sighting;
        const auto box = sighting.reading.corners.boundingRect().toRect();
        const QString where = tr("%1 × %2 px at %3, %4").arg(box.width()).arg(box.height()).arg(box.x()).arg(box.y());
        m_activity.record(ActivityModel::Boards, tr("Board %1 found").arg(sighting.id), where);
        emit notice(Good, tr("Board %1 found").arg(sighting.id), where);
    }
    review();
}

// The engine reports only when the display changes, so anything still waiting is looked at again by timer.
void Session::review()
{
    const qint64 now = m_clock.elapsed();
    bool waiting = false;
    for (int i = int(m_sightings.size()) - 1; i >= 0; --i) {
        auto& sighting = m_sightings[i];
        if (sighting.missingSince < 0) {
            waiting |= !settle(sighting, now);
            continue;
        }
        if (now - sighting.missingSince < LostAfter) {
            waiting = true;
            continue;
        }
        const int id = sighting.id;
        m_sightings.removeAt(i);
        if (i < m_current)
            --m_current;
        m_activity.record(ActivityModel::Boards, tr("Board %1 left the screen").arg(id), {});
        emit notice(Neutral, tr("Board %1 left the screen").arg(id), {});
    }
    if (waiting && !m_review.isActive())
        m_review.start(50);
    setState(m_sightings.isEmpty() ? Searching : Reading);
    refreshBoards();
    refreshPosition();
    emit observed();
}

// A position counts once it has held still for a moment, which hides pieces caught mid-animation.
bool Session::settle(Sighting& sighting, qint64 now)
{
    const auto& labels = sighting.reading.labels;
    if (labels != sighting.pending) {
        sighting.pending = labels;
        sighting.changedAt = now;
    }
    if (sighting.known && labels == sighting.settled)
        return true;
    if (now - sighting.changedAt < SettledAfter)
        return false;
    const bool first = !sighting.known;
    const QString change = first ? QString() : describeChange(sighting);
    for (int i = 0; i < 64; ++i)
        sighting.recent[i] = !first && labels[i] != sighting.settled[i];
    if (sighting.whiteBelow && std::count(sighting.recent.begin(), sighting.recent.end(), true) > SameGame)
        sighting.whiteBelow = apparentSide(sighting.reading).value_or(*sighting.whiteBelow);
    if (const auto side = apparentSide(sighting.reading))
        sighting.seenBelow = side;
    sighting.settled = labels;
    sighting.known = true;
    const QString placement = placementOf(labels, whiteBelow(sighting));
    m_activity.record(ActivityModel::Positions,
                      first ? tr("Board %1 position read").arg(sighting.id) : tr("Board %1: %2").arg(sighting.id).arg(change),
                      placement);
    return true;
}

QString Session::describeChange(const Sighting& sighting) const
{
    const auto& now = sighting.reading.labels;
    QList<int> left, entered;
    for (int i = 0; i < 64; ++i) {
        if (now[i] == sighting.settled[i])
            continue;
        (now[i] == '.' ? left : entered) << i;
    }
    const bool white = whiteBelow(sighting);
    if (left.size() == 1 && entered.size() == 1 && sighting.settled[left[0]] == now[entered[0]])
        return tr("%1 %2 to %3").arg(pieceName(now[entered[0]]), BoardModel::squareName(left[0], white),
                                     BoardModel::squareName(entered[0], white));
    const auto count = left.size() + entered.size();
    return count == 1 ? tr("1 square changed") : tr("%1 squares changed").arg(count);
}

QString Session::placementOf(const std::array<char, 64>& labels, bool whiteBelow)
{
    QString text;
    for (int row = 0; row < 8; ++row) {
        int empty = 0;
        for (int column = 0; column < 8; ++column) {
            const int at = row * 8 + column;
            const char label = labels[whiteBelow ? at : 63 - at];
            if (label == '.') {
                ++empty;
                continue;
            }
            if (empty)
                text += QString::number(std::exchange(empty, 0));
            text += QLatin1Char(label);
        }
        if (empty)
            text += QString::number(empty);
        if (row < 7)
            text += u'/';
    }
    return text;
}

QVariantMap Session::summary(const Sighting& sighting) const
{
    const QRectF box = sighting.reading.corners.boundingRect();
    const QSizeF frame = m_display.area.size();
    QVariantList outline;
    for (const auto& corner : sighting.reading.corners)
        outline << QPointF(corner.x() / frame.width(), corner.y() / frame.height());
    const auto* screen = DisplayInfo::screen(m_display.handle);
    const double ratio = screen->devicePixelRatio();
    const QRectF onScreen(screen->geometry().topLeft() + box.topLeft() / ratio, box.size() / ratio);
    QPolygonF frameOnScreen;
    for (const auto& corner : sighting.reading.corners)
        frameOnScreen << (corner - box.topLeft()) / ratio;
    QTransform plane;
    QTransform::quadToQuad(QPolygonF({{0, 0}, {8, 0}, {8, 8}, {0, 8}}), frameOnScreen, plane);
    const auto& labels = sighting.reading.labels;
    return {{"id", sighting.id},
            {"box", box.toRect()},
            {"screenBox", onScreen},
            {"plane", QMatrix4x4(plane)},
            {"outline", outline},
            {"match", qRound(sighting.reading.match * 1000) / 1000.},
            {"pieces", int(64 - std::count(labels.begin(), labels.end(), '.'))},
            {"whiteBelow", whiteBelow(sighting)},
            {"certain", m_orientation != Automatic || sighting.whiteBelow || apparentSide(sighting.reading)}};
}

void Session::refreshBoards()
{
    QVariantList boards;
    for (const auto& sighting : std::as_const(m_sightings))
        boards << summary(sighting);
    const int current = std::clamp(m_current, 0, std::max(0, int(m_sightings.size()) - 1));
    if (current != m_current) {
        m_current = current;
        emit currentBoardChanged();
    }
    if (boards == m_boards)
        return;
    m_boards = boards;
    emit boardsChanged();
}

void Session::refreshPosition()
{
    BoardModel::Cells cells{};
    bool below = true;
    QString placement;
    QVariantList census;
    QStringList uncertain;
    int pieces = 0;
    double total = 0;

    if (hasBoard()) {
        const auto& sighting = m_sightings[m_current];
        const auto& reading = sighting.reading;
        below = whiteBelow(sighting);
        placement = placementOf(reading.labels, below);
        for (int i = 0; i < 64; ++i) {
            cells[i] = {reading.labels[i], reading.confidence[i], sighting.recent[i]};
            if (reading.confidence[i] < m_reviewBelow)
                uncertain << BoardModel::squareName(i, below);
            if (reading.labels[i] != '.') {
                ++pieces;
                total += reading.confidence[i];
            }
        }
    }
    for (const char kind : {'K', 'Q', 'R', 'B', 'N', 'P'}) {
        int white = 0, black = 0;
        double sum = 0;
        for (const auto& cell : cells) {
            if (cell.label == '.' || (cell.label & ~0x20) != kind)
                continue;
            ++(isWhite(cell.label) ? white : black);
            sum += cell.confidence;
        }
        census << QVariantMap{{"kind", QString(QLatin1Char(kind))}, {"name", pieceName(kind)}, {"white", white},
                              {"black", black}, {"confidence", white + black ? sum / (white + black) : 0.}};
    }
    m_squares.update(cells, below);
    const double confidence = pieces ? total / pieces : 0;
    if (placement == m_placement && census == m_census && uncertain == m_uncertain && pieces == m_pieceCount
        && confidence == m_pieceConfidence)
        return;
    m_placement = placement;
    m_census = census;
    m_uncertain = uncertain;
    m_pieceCount = pieces;
    m_pieceConfidence = confidence;
    emit positionChanged();
}
