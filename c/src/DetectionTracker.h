#pragma once
#include "ScreenCapture.h"
#include "Vision.h"
#include <chrono>

namespace sight {
using Clock=std::chrono::steady_clock;

class DetectionTracker {
    struct Track {
        Geometry grid;
        Board last;
        int misses{};
        bool confirmed{};
    };
    ChessboardDetector detector;
    std::vector<Track> tracks;
    Clock::time_point lastScan{};
    std::vector<Geometry> steady(const Frame& frame) const;
    std::vector<Board> advance(const Frame& frame,const std::vector<Geometry>& grids,ChessPieceRecognizer& recognizer);
public:
    bool pending=false;
    bool tracking() const {return !tracks.empty();}
    void clear() {tracks.clear(); pending=false;}
    std::vector<cv::Rect> regions() const;
    void shift(cv::Rect region,cv::Point offset);
    std::vector<Board> update(const cv::Mat& frame,ChessPieceRecognizer& recognizer,
                              bool forceScan=false);
    // Follows known boards inside a partial frame. Sets lost when one needs a full search.
    std::vector<Board> follow(const Frame& frame,ChessPieceRecognizer& recognizer,bool& lost);
    // Adds boards from a full search without touching the ones already followed.
    bool introduce(const Frame& frame,const std::vector<Geometry>& found,ChessPieceRecognizer& recognizer);
    std::vector<Board> adopt(const Frame& frame,std::vector<Geometry> found,ChessPieceRecognizer& recognizer);
};
}
