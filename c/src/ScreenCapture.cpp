#include "ScreenCapture.h"
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <magnification.h>
#include <wrl/client.h>
#include <algorithm>
#include <stdexcept>

namespace sight {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr) {
    if(FAILED(hr)) throw std::runtime_error("Desktop duplication unavailable");
}
cv::Rect convert(const RECT& r) {return {r.left,r.top,r.right-r.left,r.bottom-r.top};}

thread_local cv::Mat* target=nullptr;
BOOL CALLBACK receive(HWND,void* data,MAGIMAGEHEADER header,void*,MAGIMAGEHEADER,RECT,RECT,HRGN) {
    if(!target || int(header.width)!=target->cols || int(header.height)!=target->rows) return FALSE;
    cv::Mat(int(header.height),int(header.width),CV_8UC4,static_cast<uchar*>(data)+header.offset,header.stride)
        .copyTo(*target);
    target=nullptr;
    return TRUE;
}
}

namespace {
bool blank(const cv::Mat& pixels) {
    for(int y=0;y<pixels.rows;y+=4) {
        const auto row=pixels.ptr<cv::Vec4b>(y);
        for(int x=0;x<pixels.cols;x+=4) if(row[x][0] | row[x][1] | row[x][2]) return false;
    }
    return true;
}
}

struct ScreenCapture::Output {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> desktop,staging;
    cv::Size stagingSize;
    cv::Rect area;
    bool upright=true;
    std::vector<uchar> buffer;

    Output(IDXGIAdapter1* adapter,IDXGIOutput* output,const DXGI_OUTPUT_DESC& info) {
        area=convert(info.DesktopCoordinates);
        upright=info.Rotation<=DXGI_MODE_ROTATION_IDENTITY;
        check(D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
        ComPtr<IDXGIOutput1> output1;
        check(output->QueryInterface(IID_PPV_ARGS(&output1)));
        check(output1->DuplicateOutput(device.Get(),&duplication));
    }
    void keep(ID3D11Texture2D* texture) {
        if(!desktop) {
            D3D11_TEXTURE2D_DESC desc{};
            texture->GetDesc(&desc);
            desc.Usage=D3D11_USAGE_DEFAULT;
            desc.BindFlags=desc.MiscFlags=desc.CPUAccessFlags=0;
            check(device->CreateTexture2D(&desc,nullptr,&desktop));
        }
        context->CopyResource(desktop.Get(),texture);
    }
    bool read(cv::Rect part,cv::Mat& pixels) {
        if(!upright || !desktop || (part&area)!=part) return false;
        part-=area.tl();
        if(stagingSize!=part.size()) {
            D3D11_TEXTURE2D_DESC desc{};
            desktop->GetDesc(&desc);
            if(desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) return false;
            desc.Width=UINT(part.width);
            desc.Height=UINT(part.height);
            desc.Usage=D3D11_USAGE_STAGING;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            staging.Reset();
            check(device->CreateTexture2D(&desc,nullptr,&staging));
            stagingSize=part.size();
        }
        const D3D11_BOX box{UINT(part.x),UINT(part.y),0,UINT(part.br().x),UINT(part.br().y),1};
        context->CopySubresourceRegion(staging.Get(),0,0,0,0,desktop.Get(),0,&box);
        D3D11_MAPPED_SUBRESOURCE map{};
        check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map));
        cv::Mat(part.size(),CV_8UC4,map.pData,map.RowPitch).copyTo(pixels);
        context->Unmap(staging.Get(),0);
        return true;
    }
    void collect(int milliseconds,std::vector<cv::Rect>& changed) {
        DXGI_OUTDUPL_FRAME_INFO meta{};
        ComPtr<IDXGIResource> resource;
        HRESULT result=duplication->AcquireNextFrame(UINT(milliseconds),&meta,&resource);
        if(result==DXGI_ERROR_WAIT_TIMEOUT) return;
        check(result);
        if(meta.LastPresentTime.QuadPart!=0) {
            // Until something is presented the duplicated surface is blank.
            ComPtr<ID3D11Texture2D> texture;
            if(SUCCEEDED(resource.As(&texture))) keep(texture.Get());
            UINT size=0;
            buffer.resize(std::max<size_t>(meta.TotalMetadataBufferSize,sizeof(RECT)));
            auto rects=reinterpret_cast<RECT*>(buffer.data());
            if(!upright || meta.TotalMetadataBufferSize==0 ||
               FAILED(duplication->GetFrameDirtyRects(UINT(buffer.size()),rects,&size))) changed.push_back(area);
            else {
                for(UINT i=0;i<size/sizeof(RECT);++i) changed.push_back(convert(rects[i])+area.tl());
                auto moves=reinterpret_cast<DXGI_OUTDUPL_MOVE_RECT*>(buffer.data());
                if(SUCCEEDED(duplication->GetFrameMoveRects(UINT(buffer.size()),moves,&size)))
                    for(UINT i=0;i<size/sizeof(*moves);++i) changed.push_back(convert(moves[i].DestinationRect)+area.tl());
            }
        }
        duplication->ReleaseFrame();
    }
};

namespace {
// Collects this process's solid windows and tells whether any of its windows covers essential.
bool ownPixelsIn(const std::vector<cv::Rect>& essential,std::vector<cv::Rect>& solid) {
    struct Query {
        const std::vector<cv::Rect>& essential;
        std::vector<cv::Rect>& solid;
        HRGN region;
        bool hit;
    } query{essential,solid,CreateRectRgn(0,0,0,0),false};
    EnumWindows([](HWND window,LPARAM data)->BOOL {
        auto& q=*reinterpret_cast<Query*>(data);
        DWORD process{};
        GetWindowThreadProcessId(window,&process);
        if(process!=GetCurrentProcessId() || !IsWindowVisible(window) || IsIconic(window)) return TRUE;
        RECT r{};
        GetWindowRect(window,&r);
        const auto place=convert(r);
        if(!(GetWindowLongPtr(window,GWL_EXSTYLE)&WS_EX_TRANSPARENT)) q.solid.push_back(place);
        const int shaped=GetWindowRgn(window,q.region);
        for(auto& part:q.essential) {
            const auto overlap=(part&place)-place.tl();
            if(overlap.empty()) continue;
            const RECT local{overlap.x,overlap.y,overlap.br().x,overlap.br().y};
            if(shaped==ERROR || RectInRegion(q.region,&local)) q.hit=true;
        }
        return !q.hit;
    },reinterpret_cast<LPARAM>(&query));
    DeleteObject(query.region);
    return query.hit;
}
}

struct ScreenCapture::Magnifier {
    HWND host{},view{};
    cv::Size size;
    std::vector<HWND> hidden;

    Magnifier() {
        if(!MagInitialize()) throw std::runtime_error("Screen capture filter unavailable");
        constexpr wchar_t name[]=L"BoardSightCapture";
        WNDCLASS wc{};
        wc.lpfnWndProc=DefWindowProc;
        wc.hInstance=GetModuleHandle(nullptr);
        wc.lpszClassName=name;
        RegisterClass(&wc);
        host=CreateWindowEx(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,name,L"",WS_POPUP,
            0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
        if(host) view=CreateWindow(WC_MAGNIFIER,L"",WS_CHILD|WS_VISIBLE,0,0,1,1,host,nullptr,wc.hInstance,nullptr);
#pragma warning(suppress: 4996)
        if(!view || !MagSetImageScalingCallback(view,receive)) {
            release();
            throw std::runtime_error("Screen capture filter unavailable");
        }
    }
    ~Magnifier() {release();}
    void release() {
        if(host) DestroyWindow(host);
        MagUninitialize();
    }
    // Hidden windows are listed too, so a window is already filtered when it first appears.
    void hideOwnWindows() {
        std::pair<std::vector<HWND>,HWND> list{{},host};
        EnumWindows([](HWND window,LPARAM data)->BOOL {
            auto& [windows,skip]=*reinterpret_cast<std::pair<std::vector<HWND>,HWND>*>(data);
            DWORD process{};
            GetWindowThreadProcessId(window,&process);
            if(process==GetCurrentProcessId() && window!=skip) windows.push_back(window);
            return TRUE;
        },reinterpret_cast<LPARAM>(&list));
        std::sort(list.first.begin(),list.first.end());
        if(list.first==hidden) return;
        if(!MagSetWindowFilterList(view,MW_FILTERMODE_EXCLUDE,int(list.first.size()),list.first.data()))
            throw std::runtime_error("Screen capture filter rejected");
        hidden=std::move(list.first);
    }
    bool grab(const cv::Rect& area,cv::Mat& pixels) {
        MSG msg;
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessage(&msg);
        hideOwnWindows();
        if(size!=area.size()) {
            size=area.size();
            SetWindowPos(host,nullptr,0,0,size.width,size.height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            SetWindowPos(view,nullptr,0,0,size.width,size.height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        pixels.create(area.size(),CV_8UC4);
        // Windows now and then reports success for a frame it has not drawn yet.
        for(int attempt=0;attempt<4;++attempt) {
            target=&pixels;
            const BOOL ok=MagSetWindowSource(view,{area.x,area.y,area.br().x,area.br().y});
            const bool received=ok && !target;
            target=nullptr;
            if(!received) return false;
            if(!blank(pixels)) break;
        }
        return true;
    }
};

ScreenCapture::ScreenCapture(const std::wstring& device) {
    ComPtr<IDXGIFactory1> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    for(UINT i=0;;++i) {
        ComPtr<IDXGIAdapter1> adapter;
        HRESULT hr=factory->EnumAdapters1(i,&adapter);
        if(hr==DXGI_ERROR_NOT_FOUND) break;
        check(hr);
        for(UINT j=0;;++j) {
            ComPtr<IDXGIOutput> output;
            hr=adapter->EnumOutputs(j,&output);
            if(hr==DXGI_ERROR_NOT_FOUND) break;
            check(hr);
            DXGI_OUTPUT_DESC info{};
            check(output->GetDesc(&info));
            if(info.AttachedToDesktop && (device.empty() || device==info.DeviceName))
                monitors.push_back(std::make_unique<Output>(adapter.Get(),output.Get(),info));
        }
    }
    if(monitors.empty()) throw std::runtime_error("No screen");
    magnifier=std::make_unique<Magnifier>();
}
ScreenCapture::~ScreenCapture()=default;

std::vector<cv::Rect> ScreenCapture::displays() const {
    std::vector<cv::Rect> result;
    for(auto& output:monitors) result.push_back(output->area);
    return result;
}

std::vector<cv::Rect> ScreenCapture::wait(int milliseconds) {
    std::vector<cv::Rect> changed;
    for(auto& output:monitors) output->collect(milliseconds/int(monitors.size()),changed);
    return changed;
}

Frame ScreenCapture::grab(cv::Rect area,const std::vector<cv::Rect>& essential) {
    auto slot=std::find_if(pool.begin(),pool.end(),[](const cv::Mat& m){
        return m.empty() || CV_XADD(&m.u->refcount,0)==1;
    });
    cv::Mat pixels;
    if(slot!=pool.end() && slot->size()==area.size()) pixels=*slot;
    bool done=false;
    std::vector<cv::Rect> solid;
    if(!ownPixelsIn(essential.empty()?std::vector<cv::Rect>{area}:essential,solid)) {
        for(auto& output:monitors) done=done || output->read(area,pixels);
        for(auto& window:solid) if(done && !(window&area).empty())
            pixels((window&area)-area.tl()).setTo(cv::Scalar::all(0));
    }
    if(!done && !magnifier->grab(area,pixels)) throw std::runtime_error("Screen capture failed");
    if(slot!=pool.end()) *slot=pixels;
    return {area.tl(),pixels};
}
}
