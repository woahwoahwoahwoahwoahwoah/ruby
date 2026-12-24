#pragma once
#include "Vision.h"
#include <windows.h>

namespace sight {
class OverlayRenderer {
    struct Layer;
    std::vector<std::unique_ptr<Layer>> layers;
public:
    OverlayRenderer();
    ~OverlayRenderer();
    void draw(const std::vector<Board>& boards,bool labels,bool pieces=true);
};
}
