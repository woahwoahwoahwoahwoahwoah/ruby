#include "ScreenCapture.h"
#include "screenshot.h"
#include <iostream>
#include <chrono>

namespace {
constexpr RECT place{120,120,360,360};
int red(const cv::Mat& pixels) {
    int count=0;
    for(int y=0;y<pixels.rows;++y) for(int x=0;x<pixels.cols;++x) {
        auto p=pixels.ptr(y)+x*4;
        count+=p[2]>250 && p[1]<5 && p[0]<5;
    }
    return count;
}
void settle(int milliseconds) {
    for(auto end=GetTickCount64()+milliseconds;GetTickCount64()<end;Sleep(5)) {
        MSG msg;
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessage(&msg);
    }
}
}

int main() try {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    sight::ScreenCapture capture;
    const cv::Rect area(80,80,320,320),beside(80,80,40,320);
    WNDCLASS wc{};
    wc.lpfnWndProc=DefWindowProc;
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=L"CaptureCheck";
    wc.hbrBackground=CreateSolidBrush(RGB(255,0,0));
    RegisterClass(&wc);
    const HWND own=CreateWindowEx(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"",WS_POPUP|WS_VISIBLE,
        place.left,place.top,place.right-place.left,place.bottom-place.top,nullptr,nullptr,wc.hInstance,nullptr);
    UpdateWindow(own);
    settle(300);
    capture.wait(100);
    const int window=(place.right-place.left)*(place.bottom-place.top);
    const int ordinary=red(screenshot(area)),through=red(capture.grab(area).pixels),around=red(capture.grab(area,{beside}).pixels);
    std::cout<<"Own window of "<<window<<" px: ordinary screenshot "<<ordinary<<", see-through capture "<<through
             <<", direct capture "<<around<<std::endl;
    auto time=[&](const std::vector<cv::Rect>& essential) {
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<60;++i) capture.grab(area,essential);
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/60;
    };
    std::cout<<"See-through "<<time({})<<" ms, direct "<<time({beside})<<" ms"<<std::endl;
    DestroyWindow(own);
    const bool ok=ordinary>=window*.98 && through<window*.02 && around<window*.02;
    std::cout<<(ok?"PASS":"FAIL")<<std::endl;
    return ok?0:1;
} catch(const std::exception& e) {std::cerr<<e.what();return 1;}
