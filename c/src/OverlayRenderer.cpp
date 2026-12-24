#include "OverlayRenderer.h"
#include <opencv2/imgproc.hpp>
#include <stdexcept>

namespace sight {
namespace {
constexpr wchar_t overlayClass[]=L"BoardSightOverlay";
constexpr int margin=6;
constexpr int gap=3;
LRESULT CALLBACK overlayProc(HWND wnd,UINT msg,WPARAM w,LPARAM l) {
    if(msg==WM_NCHITTEST) return HTTRANSPARENT;
    if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProc(wnd,msg,w,l);
}
bool sameDrawing(const Board& a,const Board& b) {
    if(a.whiteBelow!=b.whiteBelow) return false;
    auto p=a.geometry.corners(),q=b.geometry.corners();
    for(int i=0;i<4;++i) if(cv::norm((p[i]-p[0])-(q[i]-q[0]))>.01) return false;
    for(int i=0;i<64;i++)
        if(a.squares[i].label!=b.squares[i].label || a.squares[i].outline!=b.squares[i].outline) return false;
    return true;
}
cv::Rect frameOf(const Board& b) {
    auto corners=b.geometry.corners();
    auto box=cv::boundingRect(std::vector<Point>(corners.begin(),corners.end()));
    return box+cv::Size(margin*2,margin*2)-cv::Point(margin,margin);
}
}

struct OverlayRenderer::Layer {
    HWND window{};
    HDC dc{};
    HBITMAP bitmap{};
    HGDIOBJ previous{};
    cv::Mat pixels;
    std::optional<Board> last;
    cv::Rect place;
    bool showLabels=false,showPieces=true;

    Layer() {
        window=CreateWindowEx(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            overlayClass,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        if(!window) throw std::runtime_error("Overlay creation failed");
        dc=CreateCompatibleDC(nullptr);
    }
    void releaseBitmap() {
        if(bitmap) {
            SelectObject(dc,previous);
            DeleteObject(bitmap);
            bitmap=nullptr;
            pixels.release();
        }
    }
    ~Layer() {
        DestroyWindow(window);
        releaseBitmap();
        DeleteDC(dc);
    }
    void resize(cv::Size size) {
        if(pixels.size()==size) return;
        releaseBitmap();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=size.width;
        bi.bmiHeader.biHeight=-size.height;
        bi.bmiHeader.biPlanes=1;
        bi.bmiHeader.biBitCount=32;
        bi.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr;
        bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) throw std::runtime_error("Overlay allocation failed");
        previous=SelectObject(dc,bitmap);
        pixels=cv::Mat(size,CV_8UC4,bits);
    }
    // Black, transparent pixels make OpenCV's antialiasing produce premultiplied alpha.
    void paint(const Board& b,cv::Point origin,bool labels,bool pieces) {
        GdiFlush();
        pixels.setTo(cv::Scalar::all(0));
        std::vector<std::vector<cv::Point>> polygons;
        for(int i=0;i<64 && pieces;++i) {
            const auto& piece=b.squares[i];
            if(piece.label=='.' || piece.outline.empty()) continue;
            std::vector<cv::Point> polygon;
            for(auto p:piece.outline)
                polygon.push_back(cv::Point(b.geometry.at(i%8+(p.x+.5f)/48,i/8+(p.y+.5f)/48))-origin);
            polygons.push_back(std::move(polygon));
        }
        const int weight=pixels.cols>=480?2:1;
        cv::polylines(pixels,polygons,true,{40,40,235,255},2*(weight+2),cv::LINE_AA);
        std::vector<cv::Point> frame;
        std::vector<cv::Point> inner;
        const auto corners=b.geometry.corners();
        const auto center=(corners[0]+corners[1]+corners[2]+corners[3])*.25f;
        for(auto p:corners) {
            const auto out=Point(p.x<center.x?-1.f:1.f,p.y<center.y?-1.f:1.f);
            frame.push_back(cv::Point(p+out*float(gap))-origin);
            inner.push_back(cv::Point(p+out)-origin);
        }
        if(labels) for(int i=0;i<64;++i) {
            if(b.squares[i].label=='.') continue;
            auto pos=cv::Point(b.geometry.at(i%8+.05f,i/8+.29f))-origin;
            std::string text(1,b.squares[i].label);
            if(b.whiteBelow && pixels.cols>=460) {
                int index=*b.whiteBelow?i:63-i;
                text+=' ';
                text+=char('a'+index%8);
                text+=char('8'-index/8);
            }
            cv::putText(pixels,text,pos,cv::FONT_HERSHEY_SIMPLEX,.4,{0,0,0,255},3,cv::LINE_AA);
            cv::putText(pixels,text,pos,cv::FONT_HERSHEY_SIMPLEX,.4,{255,255,255,255},1,cv::LINE_AA);
        }
        cv::Mat keep=cv::Mat::zeros(pixels.size(),CV_8U);
        cv::fillPoly(keep,polygons,255);
        cv::dilate(keep,keep,cv::getStructuringElement(cv::MORPH_ELLIPSE,{5,5}));
        pixels.setTo(cv::Scalar::all(0),keep);
        cv::polylines(pixels,frame,true,{45,215,60,255},2,cv::LINE_AA);
        HRGN shape=nullptr;
        if(!pieces && !labels) {
            shape=CreateRectRgn(0,0,pixels.cols,pixels.rows);
            std::vector<POINT> points;
            for(auto p:inner) points.push_back({p.x,p.y});
            HRGN hole=CreatePolygonRgn(points.data(),int(points.size()),WINDING);
            CombineRgn(shape,shape,hole,RGN_DIFF);
            DeleteObject(hole);
        }
        SetWindowRgn(window,shape,FALSE);
    }
    void render(const Board& b,bool labels,bool pieces) {
        const auto box=frameOf(b);
        const bool same=last && labels==showLabels && pieces==showPieces && box.size()==place.size() && sameDrawing(*last,b);
        if(same && box==place) return;
        POINT at{box.x,box.y},zero{};
        SIZE size{box.width,box.height};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        BOOL ok;
        if(same) ok=SetWindowPos(window,HWND_TOPMOST,box.x,box.y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOREDRAW);
        else {
            resize(box.size());
            paint(b,box.tl(),labels,pieces);
            ok=UpdateLayeredWindow(window,nullptr,&at,&size,dc,&zero,0,&blend,ULW_ALPHA);
        }
        if(!ok) throw std::runtime_error("Overlay update failed");
        if(!last) SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
        last=b;
        place=box;
        showLabels=labels;
        showPieces=pieces;
    }
};

OverlayRenderer::OverlayRenderer() {
    WNDCLASS wc{};
    wc.lpfnWndProc=overlayProc;
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpszClassName=overlayClass;
    if(!RegisterClass(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Overlay registration failed");
}
OverlayRenderer::~OverlayRenderer()=default;
void OverlayRenderer::draw(const std::vector<Board>& boards,bool labels,bool pieces) {
    while(layers.size()<boards.size()) layers.push_back(std::make_unique<Layer>());
    layers.resize(boards.size());
    for(size_t i=0;i<boards.size();++i) layers[i]->render(boards[i],labels,pieces);
}
}
