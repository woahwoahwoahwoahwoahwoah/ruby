#pragma once
#include <opencv2/core.hpp>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace sight {
struct Frame {
    cv::Point origin;
    cv::Mat pixels;
    cv::Rect area() const {return {origin,pixels.size()};}
};

// Desktop Duplication reports changes and supplies pixels directly. When one of this process's
// windows covers the part being read, the Magnification API is used instead: it leaves those
// windows out of this capture only, so ordinary screenshots still show them.
class ScreenCapture {
    struct Output;
    struct Magnifier;
    std::vector<std::unique_ptr<Output>> monitors;
    std::unique_ptr<Magnifier> magnifier;
    std::array<cv::Mat,4> pool;
public:
    explicit ScreenCapture(const std::wstring& device={});
    ~ScreenCapture();
    std::vector<cv::Rect> displays() const;
    std::vector<cv::Rect> wait(int milliseconds);
    // Only essential has to be free of this process's windows. It defaults to the whole area.
    Frame grab(cv::Rect area,const std::vector<cv::Rect>& essential={});
};
}
