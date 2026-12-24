#pragma once
#include "DetectionTracker.h"
#include "ScreenCapture.h"
#include <windows.h>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace sight {
struct Options {
    std::wstring device;
    double rate=60;
    float match=.70f;
    int searchInterval=800;
    int previewWidth=0;
    bool background=false;
};

struct Snapshot {
    std::vector<Board> boards;
    std::wstring status=L"Starting";
    bool failed=false;
    double fps{};
    double captureMs{},searchMs{},readMs{};
    cv::Rect display;
    cv::Mat preview;
    unsigned long long serial{},previewSerial{};
};

class ApplicationController {
    struct Region {
        cv::Rect box;
        HWND window{};
        cv::Point corner;
    };
    struct Live {
        Frame frame;
        std::vector<Region> regions;
        std::vector<cv::Point> offsets;
    };
    struct Search {
        Frame frame;
        std::vector<Geometry> found;
    };
    std::mutex mutex;
    std::condition_variable wake;
    std::function<void()> notify;
    Options options;
    Snapshot result;
    std::deque<Clock::time_point> updates;
    std::vector<Region> regions;
    std::vector<Live> live;
    std::optional<Frame> searchable;
    std::optional<Search> searched;
    bool restart=false,lookAgain=false,searchNow=false,searching=false;
    unsigned generation{};
    std::jthread captureThread,searchThread,visionThread;

    void capture(std::stop_token stop);
    void watch(std::stop_token stop,ScreenCapture& source);
    void search(std::stop_token stop);
    void detect(std::stop_token stop,const std::filesystem::path& model);
    void fail(std::wstring status);
    void reset();
public:
    explicit ApplicationController(const std::filesystem::path& model,Options initial={},std::function<void()> changed={});
    ~ApplicationController();
    Snapshot latest();
    void refresh();
    void rescan();
    void configure(const Options& next);
};
}
