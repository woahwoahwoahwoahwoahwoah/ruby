#include "ApplicationController.h"
#include "OverlayRenderer.h"
#include <future>
#include <sstream>
#include <iomanip>

namespace {
using namespace sight;
constexpr int startId=101,stopId=102,labelsId=103;
constexpr UINT updated=WM_APP+1;
std::filesystem::path modelPath() {
    std::wstring file(32768,L'\0');
    file.resize(GetModuleFileName(nullptr,file.data(),DWORD(file.size())));
    return std::filesystem::path(file).parent_path()/L"chess-tiles-v2.onnx";
}

struct MainWindow {
    HWND window{},start{},stop{},labels{},stats{};
    HFONT font{};
    std::unique_ptr<ApplicationController> app;
    std::future<void> closing;
    OverlayRenderer renderer;
    unsigned long long serial{};
    std::wstring shown;
    ~MainWindow(){if(font) DeleteObject(font);}

    void layout() {
        int dpi=GetDpiForWindow(window);
        auto scale=[&](int x){return MulDiv(x,dpi,96);};
        RECT box{0,0,scale(300),scale(187)};
        AdjustWindowRectExForDpi(&box,DWORD(GetWindowLongPtr(window,GWL_STYLE)),FALSE,0,dpi);
        SetWindowPos(window,nullptr,0,0,box.right-box.left,box.bottom-box.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        auto old=font;
        font=CreateFont(-scale(15),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,0,0,L"Segoe UI");
        auto place=[&](HWND h,int x,int y,int w,int height) {
            SendMessage(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
            MoveWindow(h,scale(x),scale(y),scale(w),scale(height),TRUE);
        };
        place(start,12,12,134,30);
        place(stop,154,12,134,30);
        place(labels,14,48,270,23);
        place(stats,14,77,280,106);
        if(old) DeleteObject(old);
    }
    void create(HWND h) {
        window=h;
        auto button=[&](int id,LPCWSTR text,DWORD style) {
            return CreateWindow(L"BUTTON",text,WS_VISIBLE|WS_CHILD|WS_TABSTOP|style,
                0,0,1,1,h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandle(nullptr),nullptr);
        };
        start=button(startId,L"Start Detection",BS_PUSHBUTTON);
        stop=button(stopId,L"Stop Detection",BS_PUSHBUTTON);
        labels=button(labelsId,L"Show piece labels and squares",BS_AUTOCHECKBOX);
        stats=CreateWindow(L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,0,1,1,h,nullptr,GetModuleHandle(nullptr),nullptr);
        EnableWindow(stop,FALSE);
        layout();
        update({{},L"Stopped"});
        SetTimer(window,1,250,nullptr);
    }
    void update(const Snapshot& state) {
        int count=0;
        double confidence=0;
        for(auto& b:state.boards) {
            confidence+=b.geometry.score;
            for(auto& piece:b.squares) if(piece.label!='.') {
                ++count;
                confidence+=piece.confidence;
            }
        }
        std::wostringstream text;
        text<<state.status<<L"\r\nBoards    "<<state.boards.size()<<L"\r\nPieces    "<<count
            <<L"\r\nConfidence    ";
        if(!state.boards.empty()) text<<std::lround(100*confidence/(count+state.boards.size()))<<L"%";
        else text<<L"\u2014";
        text<<L"\r\nDetection FPS    "<<std::fixed<<std::setprecision(1)<<state.fps;
        if(text.str()!=shown) {
            shown=text.str();
            SetWindowText(stats,shown.c_str());
        }
    }
    void halt(std::wstring status=L"Stopped") {
        renderer.draw({},false);
        if(app) closing=std::async(std::launch::async,[p=std::move(app)]() mutable {p.reset();});
        EnableWindow(stop,FALSE);
        update({{},status});
    }
    void tick() {
        if(closing.valid() && closing.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            closing.get();
            EnableWindow(start,TRUE);
        }
        if(!app) return;
        auto state=app->latest();
        if(serial!=state.serial) {
            renderer.draw(state.boards,SendMessage(labels,BM_GETCHECK,0,0)==BST_CHECKED);
            serial=state.serial;
        }
        update(state);
    }
    void command(int id) {
        if(id==startId && !app && !closing.valid()) {
            app=std::make_unique<ApplicationController>(modelPath(),Options{},[h=window]{PostMessage(h,updated,0,0);});
            EnableWindow(start,FALSE);
            EnableWindow(stop,TRUE);
        } else if(id==stopId) halt();
        serial=~0ULL;
        tick();
    }
};

LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    auto ui=reinterpret_cast<MainWindow*>(GetWindowLongPtr(hwnd,GWLP_USERDATA));
    if(msg==WM_CREATE) {
        ui=static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCT*>(l)->lpCreateParams);
        SetWindowLongPtr(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(ui));
        ui->create(hwnd);
        return 0;
    }
    if(ui) try {
        switch(msg) {
        case WM_COMMAND: ui->command(LOWORD(w)); return 0;
        case updated:
        case WM_TIMER: ui->tick(); return 0;
        case WM_DISPLAYCHANGE: if(ui->app) ui->app->refresh(); return 0;
        case WM_DPICHANGED: {
            auto pos=reinterpret_cast<RECT*>(l);
            SetWindowPos(hwnd,nullptr,pos->left,pos->top,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE);
            ui->layout();
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd,1);
            ui->halt();
            PostQuitMessage(0);
            return 0;
        }
    } catch(const std::exception& e) {
        auto message=std::string(e.what());
        ui->halt(std::wstring(message.begin(),message.end()).substr(0,60));
        return 0;
    }
    return DefWindowProc(hwnd,msg,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) try {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASS wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=instance;
    wc.lpszClassName=L"BoardSight";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
    if(!RegisterClass(&wc)) return 1;
    MainWindow ui;
    HWND hwnd=CreateWindow(wc.lpszClassName,L"BoardSight",WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT,CW_USEDEFAULT,320,240,nullptr,nullptr,instance,&ui);
    if(!hwnd) return 1;
    ShowWindow(hwnd,show);
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0) {
        if(!IsDialogMessage(hwnd,&msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    return 0;
} catch(const std::exception&) {
    MessageBox(nullptr,L"Unable to initialize BoardSight.",L"BoardSight",MB_ICONERROR);
    return 1;
}
