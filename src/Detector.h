#pragma once
#include "Displays.h"
#include <QImage>
#include <QObject>
#include <QPolygon>
#include <QPolygonF>
#include <QRgb>
#include <QTimer>
#include <array>
#include <atomic>
#include <future>
#include <memory>
#include <optional>

namespace sight {
class ApplicationController;
struct Options;
}

struct DetectorConfig {
    QString display;
    double updateRate = 60;
    double matchThreshold = 0.7;
    int rescanInterval = 1000;
    bool yieldToOthers = false;
    int previewWidth = 0;

    bool operator==(const DetectorConfig&) const = default;
};

struct BoardReading {
    QPolygonF corners;
    float match = 0;
    std::array<char, 64> labels{};
    std::array<float, 64> confidence{};
    std::array<QRgb, 64> ground{};
    std::array<QPolygon, 64> outlines; // 48 steps to a square
    std::optional<bool> whiteBelow;
};

struct Timing {
    double rate = 0;
    double captureMs = 0;
    double locateMs = 0;
    double readMs = 0;
};

// Owns the engine and hands its results to the UI thread. The engine runs on threads of its own.
class Detector : public QObject {
    Q_OBJECT
public:
    explicit Detector(QObject* parent = nullptr);
    ~Detector() override;

    void configure(const DetectorConfig& config);
    void setActive(bool active);
    void rescan();

signals:
    void capturing(bool available);
    void reported(const DisplayInfo& display, const QList<BoardReading>& boards);
    void previewed(const QImage& image);
    void timed(const Timing& timing);
    void failed(const QString& reason);

private:
    void open();
    void close();
    void collect();
    sight::Options options() const;

    DetectorConfig m_config;
    std::unique_ptr<sight::ApplicationController> m_engine;
    std::future<void> m_closing;
    std::atomic<bool> m_queued = false;
    QTimer m_pulse;
    bool m_active = false;
    std::optional<bool> m_available;
    unsigned long long m_serial = 0;
    unsigned long long m_previewSerial = 0;
};
