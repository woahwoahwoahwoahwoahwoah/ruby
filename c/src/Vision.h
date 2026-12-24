#pragma once
#include <opencv2/core.hpp>
#include <memory>
#include <array>
#include <filesystem>
#include <optional>

namespace sight {
using Point = cv::Point2f;
using Quad = std::array<Point,4>;
using Transform = cv::Matx33d;
struct Geometry {
    Transform toScreen;
    float score{};
    Point at(float x, float y) const;
    Quad corners() const;
    cv::Mat rectify(const cv::Mat& frame, int pixelsPerSquare) const;
};

class ChessboardDetector {
    std::vector<Geometry> search(const cv::Mat& frame,std::vector<Point> crossings,double scale) const;
public:
    std::vector<Geometry> find(const cv::Mat& frame) const;
    float verify(const cv::Mat& frame, const Geometry& board) const;
};

struct Piece {
    char label = '.';
    float confidence{};
    std::vector<cv::Point> outline; // Local 48x48 tile coordinates
};
struct Board {
    Geometry geometry;
    std::array<Piece,64> squares;
    std::optional<bool> whiteBelow;
    cv::Mat gray;
    int turns{};
    cv::Mat belief; // 64x13 class probabilities
    cv::Mat shapes; // 64x576 normalized silhouettes
    std::array<float,64> tone{};
    std::array<cv::Vec3b,64> ground{}; // color of each square around its piece
    cv::Mat source; // frame this reading came from
    Transform located;
};

class ChessPieceRecognizer {
    struct Network;
    std::unique_ptr<Network> net;
public:
    explicit ChessPieceRecognizer(const std::filesystem::path& model);
    ~ChessPieceRecognizer();
    int rotation(const cv::Mat& gray);
    Board read(const cv::Mat& frame, Geometry geometry, const Board* prior=nullptr);
};
}
