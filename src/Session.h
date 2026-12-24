#pragma once
#include "ActivityModel.h"
#include "BoardModel.h"
#include "Detector.h"
#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Session : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString failure READ failure NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap config READ config WRITE setConfig NOTIFY configChanged)
    Q_PROPERTY(int previewWidth READ previewWidth WRITE setPreviewWidth NOTIFY previewWidthChanged)
    Q_PROPERTY(QVariantList displays READ displays NOTIFY displaysChanged)
    Q_PROPERTY(QString source READ source NOTIFY displaysChanged)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY displaysChanged)
    Q_PROPERTY(QVariantList boards READ boards NOTIFY boardsChanged)
    Q_PROPERTY(int currentBoard READ currentBoard WRITE setCurrentBoard NOTIFY currentBoardChanged)
    Q_PROPERTY(bool hasBoard READ hasBoard NOTIFY boardsChanged)
    Q_PROPERTY(QString placement READ placement NOTIFY positionChanged)
    Q_PROPERTY(QVariantList census READ census NOTIFY positionChanged)
    Q_PROPERTY(QStringList uncertain READ uncertain NOTIFY positionChanged)
    Q_PROPERTY(int pieceCount READ pieceCount NOTIFY positionChanged)
    Q_PROPERTY(double pieceConfidence READ pieceConfidence NOTIFY positionChanged)
    Q_PROPERTY(double match READ match NOTIFY boardsChanged)
    Q_PROPERTY(double rate READ rate NOTIFY timingChanged)
    Q_PROPERTY(double captureMs READ captureMs NOTIFY timingChanged)
    Q_PROPERTY(double locateMs READ locateMs NOTIFY timingChanged)
    Q_PROPERTY(double readMs READ readMs NOTIFY timingChanged)
    Q_PROPERTY(QImage preview READ preview NOTIFY previewChanged)
    Q_PROPERTY(BoardModel* squares READ squares CONSTANT)
    Q_PROPERTY(ActivityModel* activity READ activity CONSTANT)
public:
    enum State { Stopped, Starting, Searching, Reading, Failed };
    Q_ENUM(State)
    enum Tone { Neutral, Good, Problem };
    Q_ENUM(Tone)
    enum Orientation { Automatic, WhiteBelow, BlackBelow };
    Q_ENUM(Orientation)

    // The current board as it was last seen. true stands for White at the bottom: fixedSide is what the user
    // has set, apparentSide what the pieces show, and shownSide what Ruby displays.
    struct Focus {
        int board = 0;
        BoardReading reading;
        bool present = false;
        bool steady = false;
        std::optional<bool> fixedSide;
        std::optional<bool> apparentSide;
        bool shownSide = true;
    };

    // The pieces of a board that are holding still, and which side is at the bottom, if that is known.
    struct Lineup {
        std::array<char, 64> labels{};
        std::array<QPolygon, 64> outlines;
        std::optional<bool> whiteBelow;

        bool operator==(const Lineup&) const = default;
    };

    explicit Session(QObject* parent = nullptr);

    State state() const { return m_state; }
    bool running() const { return m_state == Starting || m_state == Searching || m_state == Reading; }
    QString failure() const { return m_failure; }
    QVariantMap config() const { return m_config; }
    void setConfig(const QVariantMap& config);
    int previewWidth() const { return m_detection.previewWidth; }
    void setPreviewWidth(int width);
    QVariantList displays() const;
    QString source() const;
    QSize frameSize() const { return m_display.area.size(); }
    QVariantList boards() const { return m_boards; }
    int currentBoard() const { return m_current; }
    void setCurrentBoard(int index);
    bool hasBoard() const { return !m_sightings.isEmpty(); }
    QString placement() const { return m_placement; }
    QVariantList census() const { return m_census; }
    QStringList uncertain() const { return m_uncertain; }
    int pieceCount() const { return m_pieceCount; }
    double pieceConfidence() const { return m_pieceConfidence; }
    double match() const;
    double rate() const { return m_timing.rate; }
    double captureMs() const { return m_timing.captureMs; }
    double locateMs() const { return m_timing.locateMs; }
    double readMs() const { return m_timing.readMs; }
    QImage preview() const { return m_preview; }
    BoardModel* squares() { return &m_squares; }
    ActivityModel* activity() { return &m_activity; }
    Focus focus() const;
    Lineup lineup(int board) const;
    // Settles which side is at the bottom of a board until another game shows on it.
    void setSide(int board, bool whiteBelow);
    void forgetSides();

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void clearActivity();
    Q_INVOKABLE void copy(const QString& text, const QString& what);

signals:
    void stateChanged();
    void configChanged();
    void previewWidthChanged();
    void displaysChanged();
    void boardsChanged();
    void currentBoardChanged();
    void positionChanged();
    void observed();
    void timingChanged();
    void previewChanged();
    void notice(Session::Tone tone, const QString& title, const QString& detail);

private:
    struct Sighting {
        int id = 0;
        qint64 missingSince = -1;
        qint64 changedAt = 0;
        BoardReading reading;
        std::array<char, 64> settled{};
        std::array<char, 64> pending{};
        std::array<bool, 64> recent{};
        bool known = false;
        std::optional<bool> whiteBelow;
        std::optional<bool> seenBelow;
    };

    void receive(const DisplayInfo& display, const QList<BoardReading>& boards);
    void review();
    void clearReadings();
    void fail(const QString& reason);
    void setState(State state);
    bool settle(Sighting& sighting, qint64 now);
    void refreshBoards();
    void refreshPosition();
    void refreshDisplay(const DisplayInfo& display);
    bool whiteBelow(const Sighting& sighting) const;
    static std::optional<bool> apparentSide(const BoardReading& reading);
    QVariantMap summary(const Sighting& sighting) const;
    QString describeChange(const Sighting& sighting) const;
    static QString placementOf(const std::array<char, 64>& labels, bool whiteBelow);

    State m_state = Stopped;
    QString m_failure;
    QVariantMap m_config;
    DetectorConfig m_detection;
    double m_reviewBelow = 0.9;
    int m_orientation = Automatic;
    DisplayInfo m_display;
    QList<Sighting> m_sightings;
    int m_nextId = 1;
    int m_current = 0;
    QVariantList m_boards;
    QString m_placement;
    QVariantList m_census;
    QStringList m_uncertain;
    int m_pieceCount = 0;
    double m_pieceConfidence = 0;
    Timing m_timing;
    QImage m_preview;
    BoardModel m_squares;
    ActivityModel m_activity;
    QElapsedTimer m_clock;
    QTimer m_review;
    Detector m_detector;
};
