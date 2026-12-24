#include "Vision.h"
#include <opencv2/imgproc.hpp>

namespace sight {
Point Geometry::at(float x, float y) const {
    auto v = toScreen * cv::Vec3d(x,y,1);
    return Point(float(v[0]/v[2]),float(v[1]/v[2]));
}
Quad Geometry::corners() const {
    return {at(0,0),at(8,0),at(8,8),at(0,8)};
}
cv::Mat Geometry::rectify(const cv::Mat& frame, int pixelsPerSquare) const {
    double step = 1./pixelsPerSquare;
    Transform sample(step,0,step*.5, 0,step,step*.5, 0,0,1);
    cv::Mat result;
    int size = 8*pixelsPerSquare;
    cv::warpPerspective(frame,result,toScreen*sample,{size,size},
                        cv::INTER_LINEAR|cv::WARP_INVERSE_MAP,cv::BORDER_REPLICATE);
    return result;
}
}
