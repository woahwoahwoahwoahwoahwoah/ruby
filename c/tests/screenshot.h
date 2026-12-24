#pragma once
#include <windows.h>
#include <opencv2/core.hpp>

inline cv::Mat screenshot(cv::Rect area) {
    cv::Mat pixels(area.size(),CV_8UC4);
    HDC screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,area.width,area.height);
    auto old=SelectObject(memory,bitmap);
    BitBlt(memory,0,0,area.width,area.height,screen,area.x,area.y,SRCCOPY|CAPTUREBLT);
    SelectObject(memory,old);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),area.width,-area.height,1,32,BI_RGB};
    GetDIBits(memory,bitmap,0,area.height,pixels.data,&info,DIB_RGB_COLORS);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr,screen);
    return pixels;
}
