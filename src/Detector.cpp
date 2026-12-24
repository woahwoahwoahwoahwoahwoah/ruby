#include "Detector.h"
#include "ApplicationController.h"
#include <QCoreApplication>
#include <QFileInfo>

namespace {
BoardReading describe(const sight::Board& board, QPoint origin)
{
    BoardReading reading;
    for (const auto& corner : board.geometry.corners())
        reading.corners << QPointF(corner.x, corner.y) - origin;
    reading.match = board.geometry.score;
    reading.whiteBelow = board.whiteBelow;
    for (int i = 0; i < 64; ++i) {
        reading.labels[i] = board.squares[i].label;
        reading.confidence[i] = board.squares[i].confidence;
        reading.ground[i] = qRgb(board.ground[i][2], board.ground[i][1], board.ground[i][0]);
        for (const auto& point : board.squares[i].outline)
            reading.outlines[i] << QPoint(point.x, point.y);
    }
    return reading;
}
}

Detector::Detector(QObject* parent) : QObject(parent)
{
    m_pulse.setInterval(250);
    connect(&m_pulse, &QTimer::timeout, this, &Detector::collect);
}

Detector::~Detector()
{
    m_active = false;
    m_engine.reset();
    if (m_closing.valid())
        m_closing.wait();
}

sight::Options Detector::options() const
{
    sight::Options options;
    options.device = DisplayInfo::resolve(m_config.display).device.toStdWString();
    options.rate = m_config.updateRate;
    options.match = float(m_config.matchThreshold);
    options.searchInterval = m_config.rescanInterval;
    options.previewWidth = m_config.previewWidth;
    options.background = m_config.yieldToOthers;
    return options;
}

void Detector::configure(const DetectorConfig& config)
{
    if (m_config == config)
        return;
    m_config = config;
    if (m_engine)
        m_engine->configure(options());
}

void Detector::setActive(bool active)
{
    m_active = active;
    active ? open() : close();
}

void Detector::rescan()
{
    if (m_engine)
        m_engine->rescan();
}

void Detector::open()
{
    if (!m_active || m_engine || m_closing.valid())
        return;
    const QString model = QCoreApplication::applicationDirPath() + "/runtime/chess-tiles-v2.onnx";
    if (!QFileInfo::exists(model)) {
        m_active = false;
        emit failed(tr("The recognition model chess-tiles-v2.onnx is missing from Ruby's folder."));
        return;
    }
    m_available.reset();
    m_serial = 0;
    m_previewSerial = 0;
    m_engine = std::make_unique<sight::ApplicationController>(model.toStdWString(), options(), [this] {
        if (!m_queued.exchange(true))
            QMetaObject::invokeMethod(this, &Detector::collect, Qt::QueuedConnection);
    });
    m_pulse.start();
}

// Stopping waits for the engine's threads, so it happens away from the UI. Windows lets a process
// duplicate a display only once, so a restart has to wait for the old engine to be gone.
void Detector::close()
{
    m_pulse.stop();
    if (!m_engine)
        return;
    m_closing = std::async(std::launch::async, [this, engine = std::move(m_engine)]() mutable {
        engine.reset();
        QMetaObject::invokeMethod(this, [this] {
            m_closing.get();
            open();
        }, Qt::QueuedConnection);
    });
}

void Detector::collect()
{
    const bool pulse = sender() == &m_pulse;
    if (!pulse)
        m_queued = false;
    if (!m_engine)
        return;
    const auto snapshot = m_engine->latest();
    if (snapshot.failed) {
        m_active = false;
        close();
        emit failed(QString::fromStdWString(snapshot.status));
        return;
    }
    const bool available = snapshot.status == L"Detecting";
    if (snapshot.status != L"Starting" && m_available != available) {
        m_available = available;
        emit capturing(available);
    }
    if (pulse)
        emit timed({snapshot.fps, snapshot.captureMs, snapshot.searchMs, snapshot.readMs});
    if (m_config.previewWidth > 0 && snapshot.previewSerial != m_previewSerial) {
        m_previewSerial = snapshot.previewSerial;
        const auto& image = snapshot.preview;
        emit previewed(QImage(image.data, image.cols, image.rows, qsizetype(image.step), QImage::Format_RGB32).copy());
    }
    if (!available || snapshot.serial == m_serial)
        return;
    m_serial = snapshot.serial;
    DisplayInfo display = DisplayInfo::resolve(m_config.display);
    display.area = QRect(snapshot.display.x, snapshot.display.y, snapshot.display.width, snapshot.display.height);
    QList<BoardReading> boards;
    for (const auto& board : snapshot.boards)
        boards << describe(board, display.area.topLeft());
    emit reported(display, boards);
}
