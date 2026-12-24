#include <windows.h>
#include <psapi.h>
#include "screenshot.h"
#include "Vision.h"
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <filesystem>
#include <thread>

namespace {
cv::Mat board;
LRESULT CALLBACK paint(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if(msg==WM_PAINT) {
        PAINTSTRUCT paint{};
        auto dc=BeginPaint(h,&paint);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=board.cols;
        bi.bmiHeader.biHeight=-board.rows;
        bi.bmiHeader.biPlanes=1;
        bi.bmiHeader.biBitCount=24;
        bi.bmiHeader.biCompression=BI_RGB;
        SetDIBitsToDevice(dc,0,0,board.cols,board.rows,0,0,0,board.rows,board.data,&bi,DIB_RGB_COLORS);
        EndPaint(h,&paint);
        return 0;
    }
    return DefWindowProc(h,msg,w,l);
}
struct App {
    PROCESS_INFORMATION pi{};
    HWND main{};
    ~App() {
        if(main) PostMessage(main,WM_CLOSE,0,0);
        WaitForSingleObject(pi.hProcess,4000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    HWND find(const wchar_t* name) const {
        HWND h=nullptr;
        while((h=FindWindowEx(nullptr,h,name,nullptr))) {
            DWORD id{};
            GetWindowThreadProcessId(h,&id);
            if(id==pi.dwProcessId) return h;
        }
        return nullptr;
    }
    double cpu() const {
        FILETIME a,b,k,u;
        GetProcessTimes(pi.hProcess,&a,&b,&k,&u);
        auto ticks=[](FILETIME f){return (double(f.dwHighDateTime)*4294967296.+f.dwLowDateTime)/1e7;};
        return ticks(k)+ticks(u);
    }
};
template<class Test> bool until(int milliseconds,Test test) {
    auto begin=GetTickCount64();
    while(GetTickCount64()-begin<ULONGLONG(milliseconds)) {
        MSG msg;
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessage(&msg);
        if(test()) return true;
        Sleep(20);
    }
    return false;
}
}
int main(int argc,char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    auto image=cv::imread("tests/fixtures/chesscom-italian-white.png");
    cv::resize(image(cv::Rect(222,66,768,768)),board,{480,480},0,0,cv::INTER_AREA);
    WNDCLASS wc{};
    wc.lpfnWndProc=paint;
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=L"BoardSightFixture";
    RegisterClass(&wc);
    App app;
    STARTUPINFO si{};
    si.cb=sizeof(si);
    si.dwFlags=STARTF_USESHOWWINDOW;
    si.wShowWindow=SW_HIDE;
    std::wstring exe=argc>1?std::filesystem::path(argv[1]).wstring():L"build\\Release\\BoardSight.exe";
    if(!CreateProcess(exe.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&app.pi)) return 1;
    if(!until(6000,[&]{return (app.main=app.find(L"BoardSight"))!=nullptr;})) return 2;
    auto fixture=CreateWindowEx(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"",
        WS_POPUP|WS_VISIBLE,80,75,480,480,nullptr,nullptr,wc.hInstance,nullptr);
    auto status=[&] {
        wchar_t text[512]{};
        SendMessage(FindWindowEx(app.main,nullptr,L"Static",nullptr),WM_GETTEXT,512,LPARAM(text));
        return std::wstring(text);
    };
    auto matched=[&](int x) {
        auto layer=app.find(L"BoardSightOverlay");
        RECT r{};
        DWORD affinity=0;
        return layer && IsWindowVisible(layer) && GetWindowRect(layer,&r)
            && std::abs(r.left-(x-5))<=4 && std::abs(r.top-70)<=4 && std::abs(r.right-(x+485))<=4
            && (GetWindowLongPtr(layer,GWL_EXSTYLE)&WS_EX_TRANSPARENT)
            && GetWindowDisplayAffinity(layer,&affinity) && affinity==WDA_NONE
            && status().find(L"Pieces    32")!=std::wstring::npos;
    };
    auto click=[&](int id){SendMessage(GetDlgItem(app.main,id),BM_CLICK,0,0);};
    auto start=GetTickCount64();
    auto cpu=app.cpu();
    click(101);
    bool ok=until(5000,[&]{return matched(80);});
    std::wcout<<L"Start "<<GetTickCount64()-start<<L" ms, match "<<ok<<L"\n"<<status()<<std::endl;
    if(ok) {
        click(103);
        auto move=GetTickCount64();
        SetWindowPos(fixture,nullptr,230,75,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        ok=until(3000,[&]{return matched(230);});
        std::cout<<"Move "<<GetTickCount64()-move<<" ms, match "<<ok<<std::endl;
        until(1200,[]{return false;});
        {
            // Another program's capture has to show the overlay, and show it clear of every piece.
            sight::ChessPieceRecognizer recognizer("assets/chess-tiles-v2.onnx");
            sight::Geometry whole;
            whole.toScreen=sight::Transform(60,0,0,0,60,0,0,0,1);
            const auto expected=recognizer.read(board,whole);
            cv::Mat pieces=cv::Mat::zeros(board.size(),CV_8U);
            for(int i=0;i<64;++i) {
                auto& piece=expected.squares[i];
                if(piece.label=='.' || piece.outline.empty()) continue;
                std::vector<cv::Point> outline;
                for(auto p:piece.outline) outline.push_back({int(60*(i%8+(p.x+.5f)/48)),int(60*(i/8+(p.y+.5f)/48))});
                cv::fillPoly(pieces,std::vector<std::vector<cv::Point>>{outline},255);
            }
            cv::erode(pieces,pieces,cv::Mat());
            cv::Mat seen,changed;
            cv::cvtColor(screenshot({230,75,480,480}),seen,cv::COLOR_BGRA2BGR);
            cv::absdiff(seen,board,changed);
            cv::cvtColor(changed,changed,cv::COLOR_BGR2GRAY);
            const cv::Mat overlay=changed>8;
            cv::Mat covered;
            cv::bitwise_and(overlay,pieces,covered);
            std::cout<<"Overlay pixels in a screenshot "<<cv::countNonZero(overlay)<<", over pieces "<<cv::countNonZero(covered)
                     <<" of "<<cv::countNonZero(pieces)<<std::endl;
            if(cv::countNonZero(overlay)<500 || cv::countNonZero(covered)>0) ok=false;
            ok=ok && WindowFromPoint({470,315})==fixture;
        }
        ok=ok && matched(230);
        auto original=board.clone();
        auto animated=board.clone();
        auto a=animated(cv::Rect(300,300,60,60));
        auto b=animated(cv::Rect(180,240,60,60));
        auto temp=a.clone();
        b.copyTo(a);
        temp.copyTo(b);
        auto motion=GetTickCount64();
        int frames=0;
        while(GetTickCount64()-motion<2600) {
            int step=int((GetTickCount64()-motion)/400)%2;
            board=(step?animated:original).clone();
            cv::circle(board,{40+frames%360,200},5,{255,180,0},-1);
            RedrawWindow(fixture,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
            until(35,[]{return false;});
            frames+=4;
        }
        std::wcout<<L"Moving piece test\n"<<status()<<std::endl;
        board=original;
        RedrawWindow(fixture,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
        ok=ok && until(1500,[&]{return matched(230);});
        PROCESS_MEMORY_COUNTERS counters{};
        GetProcessMemoryInfo(app.pi.hProcess,&counters,sizeof(counters));
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        std::cout<<"CPU "<<(app.cpu()-cpu)*100000/(GetTickCount64()-start)/info.dwNumberOfProcessors
                 <<"% working set "<<counters.WorkingSetSize/1048576.<<" MiB"<<std::endl;
        std::wcout<<status()<<std::endl;
        click(102);
        ok=ok && until(1500,[&]{return !app.find(L"BoardSightOverlay") && IsWindowEnabled(GetDlgItem(app.main,101));});
        click(101);
        ok=ok && until(4000,[&]{return matched(230);});
    }
    DestroyWindow(fixture);
    PostMessage(app.main,WM_CLOSE,0,0);
    ok=ok && WaitForSingleObject(app.pi.hProcess,4000)==WAIT_OBJECT_0;
    std::cout<<(ok?"PASS":"FAIL")<<std::endl;
    return ok?0:3;
}
