#include "ApplicationController.h"
#include <opencv2/core/utility.hpp>
#include <opencv2/imgproc.hpp>
#include <dwmapi.h>
#include <algorithm>
#include <map>

namespace sight {
using namespace std::chrono_literals;
namespace {
double since(Clock::time_point start) {
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
void average(double& value,double sample) {value=value>0?value*.85+sample*.15:sample;}

cv::Rect rectOf(HWND window) {
    RECT r{};
    GetWindowRect(window,&r);
    return {r.left,r.top,r.right-r.left,r.bottom-r.top};
}
bool own(HWND window) {
    DWORD process{};
    GetWindowThreadProcessId(window,&process);
    return process==GetCurrentProcessId();
}
HWND windowUnder(cv::Point point) {
    for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)) {
        if(!IsWindowVisible(w) || IsIconic(w) || own(w) || (GetWindowLongPtr(w,GWL_EXSTYLE)&WS_EX_TRANSPARENT)) continue;
        DWORD cloaked{};
        DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
        if(!cloaked && rectOf(w).contains(point)) return w;
    }
    return nullptr;
}
struct OwnWindow {
    HWND window;
    cv::Rect place;
    bool solid;
};
std::vector<OwnWindow> ownWindows() {
    std::vector<OwnWindow> result;
    EnumWindows([](HWND window,LPARAM data)->BOOL {
        if(IsWindowVisible(window) && !IsIconic(window) && own(window))
            reinterpret_cast<std::vector<OwnWindow>*>(data)->push_back(
                {window,rectOf(window),!(GetWindowLongPtr(window,GWL_EXSTYLE)&WS_EX_TRANSPARENT)});
        return TRUE;
    },reinterpret_cast<LPARAM>(&result));
    return result;
}
std::map<HWND,cv::Size> shapesOf(const std::vector<OwnWindow>& windows) {
    std::map<HWND,cv::Size> result;
    for(auto& w:windows) if(w.solid) result[w.window]=w.place.size();
    return result;
}
cv::Rect padded(const cv::Rect& box) {
    const int pad=std::max(24,box.width/8);
    return box+cv::Size(pad*2,pad*2)-cv::Point(pad,pad);
}
bool identical(const Frame& a,const Frame& b) {
    if(a.area()!=b.area() || a.pixels.empty()) return false;
    for(int y=0;y<a.pixels.rows;++y)
        if(memcmp(a.pixels.ptr(y),b.pixels.ptr(y),a.pixels.cols*a.pixels.elemSize())) return false;
    return true;
}
}

ApplicationController::ApplicationController(const std::filesystem::path& model,Options initial,std::function<void()> changed)
    : notify(std::move(changed)),options(std::move(initial)) {
    if(!notify) notify=[]{};
    cv::setNumThreads(1);
    captureThread=std::jthread([this](std::stop_token stop){capture(stop);});
    searchThread=std::jthread([this](std::stop_token stop){search(stop);});
    visionThread=std::jthread([this,model](std::stop_token stop){detect(stop,model);});
}
ApplicationController::~ApplicationController() {
    captureThread.request_stop();
    searchThread.request_stop();
    visionThread.request_stop();
    std::lock_guard lock(mutex);
    wake.notify_all();
}

Snapshot ApplicationController::latest() {
    std::lock_guard lock(mutex);
    while(!updates.empty() && Clock::now()-updates.front()>1s) updates.pop_front();
    result.fps=double(updates.size());
    return result;
}
void ApplicationController::refresh() {
    std::lock_guard lock(mutex);
    restart=true;
    wake.notify_all();
}
void ApplicationController::rescan() {
    std::lock_guard lock(mutex);
    searchNow=true;
    wake.notify_all();
}
void ApplicationController::configure(const Options& next) {
    std::lock_guard lock(mutex);
    if(next.device!=options.device || next.match!=options.match) restart=true;
    options=next;
    wake.notify_all();
}
void ApplicationController::reset() {
    ++generation;
    regions.clear();
    live.clear();
    searchable.reset();
    searched.reset();
    searching=false;
    searchNow=true;
    result.boards.clear();
    ++result.serial;
}
void ApplicationController::fail(std::wstring status) {
    {
        std::lock_guard lock(mutex);
        reset();
        result.status=std::move(status);
        result.failed=true;
        captureThread.request_stop();
        searchThread.request_stop();
        wake.notify_all();
    }
    notify();
}

void ApplicationController::capture(std::stop_token stop) {
    while(!stop.stop_requested()) {
        try {
            std::wstring device;
            {
                std::lock_guard lock(mutex);
                device=options.device;
                restart=false;
            }
            ScreenCapture source(device);
            {
                std::lock_guard lock(mutex);
                if(stop.stop_requested()) return;
                reset();
                result.status=L"Detecting";
                result.display=source.displays().front();
                wake.notify_all();
            }
            notify();
            watch(stop,source);
        } catch(const std::exception&) {
            {
                std::lock_guard lock(mutex);
                if(stop.stop_requested()) return;
                reset();
                result.status=L"Capture unavailable, retrying";
            }
            notify();
            std::unique_lock lock(mutex);
            wake.wait_for(lock,1s,[&]{return stop.stop_requested();});
        }
    }
}

void ApplicationController::watch(std::stop_token stop,ScreenCapture& source) {
    const auto displays=source.displays();
    std::vector<bool> elsewhere(displays.size(),true),touched(displays.size(),false);
    std::vector<Frame> previous(displays.size());
    auto hidden=ownWindows();
    auto shapes=shapesOf(hidden);
    std::vector<Region> current;
    Clock::time_point nextSearch{},nextLive{},nextPreview{},nextCovered{},settled{},lastSearch{};
    size_t searchDisplay=0;
    int previewWidth=0;
    double rate=60;

    while(!stop.stop_requested()) {
        bool again=false,force=false,liveFree=false,searchFree=false;
        int interval=800;
        {
            std::unique_lock lock(mutex);
            if(restart) return;
            again=lookAgain;
            force=searchNow;
            liveFree=live.empty();
            searchFree=!searchable && !searching && !searched;
            current=regions;
            interval=options.searchInterval;
            previewWidth=options.previewWidth;
            rate=std::clamp(options.rate,1.,240.);
        }
        const bool ready=liveFree && Clock::now()>=nextLive && std::find(touched.begin(),touched.end(),true)!=touched.end();
        const auto changes=source.wait(Clock::now()>=settled && (again || ready)?0:12);
        auto now=Clock::now();
        hidden=ownWindows();
        // Windows animates a window that is maximized, minimized or shown as an image of its own, which
        // no filter leaves out, so nothing is read until that has finished.
        if(auto shown=shapesOf(hidden);shown!=shapes) {
            shapes=std::move(shown);
            settled=now+350ms;
        }
        const bool settling=now<settled;

        std::vector<cv::Point> offsets;
        std::vector<cv::Rect> boxes;
        for(auto& r:current) {
            const cv::Point corner=IsWindow(r.window)?rectOf(r.window).tl():r.corner;
            offsets.push_back(corner-r.corner);
            boxes.push_back(r.box+offsets.back());
        }
        const bool poll=now>=nextCovered;
        if(poll) nextCovered=now+100ms;
        for(size_t d=0;d<displays.size();++d) {
            for(auto& change:changes) {
                if((change&displays[d]).empty()) continue;
                bool onBoard=false;
                for(auto& box:boxes) {
                    if((change&box).empty()) continue;
                    touched[d]=true;
                    onBoard=onBoard || (change&box)==change;
                }
                if(!onBoard && std::none_of(hidden.begin(),hidden.end(),[&](auto& w){return (w.place&change)==change;}))
                    elsewhere[d]=true;
            }
            for(size_t i=0;i<boxes.size();++i) if(!(boxes[i]&displays[d]).empty()) {
                if(again || settling || offsets[i]!=cv::Point()) touched[d]=true;
                // Changes behind this process's windows are never reported, so those boards are polled.
                if(poll && std::any_of(hidden.begin(),hidden.end(),[&](auto& w){
                    return w.solid && !(w.place&boxes[i]).empty();})) touched[d]=true;
            }
        }

        if(settling) continue;

        if(liveFree && now>=nextLive) {
            std::vector<Live> batch;
            for(size_t d=0;d<displays.size();++d) {
                if(!touched[d]) continue;
                touched[d]=false;
                cv::Rect area;
                for(auto& box:boxes) if(!(box&displays[d]).empty()) area=area.empty()?padded(box):area|padded(box);
                area&=displays[d];
                if(area.empty()) continue;
                const auto start=Clock::now();
                Live next{source.grab(area,boxes),current,offsets};
                const double took=since(start);
                if(shapesOf(ownWindows())!=shapes) {
                    touched[d]=true;
                    continue;
                }
                const bool same=identical(next.frame,previous[d]);
                previous[d]=next.frame;
                {
                    std::lock_guard lock(mutex);
                    average(result.captureMs,took);
                }
                if(!same || again) batch.push_back(std::move(next));
            }
            if(!batch.empty() || again) {
                nextLive=now+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(.9/rate));
                std::lock_guard lock(mutex);
                lookAgain=false;
                live=std::move(batch);
                wake.notify_all();
            }
        }

        now=Clock::now();
        const bool due=now>=nextSearch && (std::any_of(elsewhere.begin(),elsewhere.end(),[](bool b){return b;}) || now-lastSearch>4s);
        Frame full;
        if(searchFree && (due || force)) {
            for(size_t k=0;k<displays.size();++k) {
                searchDisplay=(searchDisplay+1)%displays.size();
                if(elsewhere[searchDisplay]) break;
            }
            elsewhere[searchDisplay]=false;
            full=source.grab(displays[searchDisplay]);
            lastSearch=now;
            nextSearch=now+std::chrono::milliseconds(current.empty()?120:interval);
            std::lock_guard lock(mutex);
            searchNow=false;
            searchable=full;
            wake.notify_all();
        }
        if(previewWidth>0 && now>=nextPreview) {
            nextPreview=now+200ms;
            if(full.pixels.empty() || full.origin!=displays[0].tl()) full=source.grab(displays[0]);
            const double scale=std::min(1.,double(previewWidth)/full.pixels.cols);
            cv::Mat preview;
            cv::resize(full.pixels,preview,{},scale,scale,cv::INTER_AREA);
            {
                std::lock_guard lock(mutex);
                result.preview=preview;
                ++result.previewSerial;
            }
            notify();
        }
        std::unique_lock lock(mutex);
        if(!live.empty() || (touched!=std::vector<bool>(displays.size(),false) && Clock::now()<nextLive))
            wake.wait_until(lock,std::max(nextLive,Clock::now()+2ms),[&]{return restart || stop.stop_requested();});
    }
}

void ApplicationController::search(std::stop_token stop) try {
    ChessboardDetector detector;
    while(!stop.stop_requested()) {
        Frame frame;
        unsigned active{};
        float match{};
        {
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{return searchable || stop.stop_requested();});
            if(stop.stop_requested()) return;
            frame=std::move(*searchable);
            searchable.reset();
            searching=true;
            active=generation;
            match=options.match;
            SetThreadPriority(GetCurrentThread(),options.background?THREAD_PRIORITY_BELOW_NORMAL:THREAD_PRIORITY_NORMAL);
        }
        const auto start=Clock::now();
        auto found=detector.find(frame.pixels);
        std::erase_if(found,[&](auto& g){return g.score<match;});
        std::lock_guard lock(mutex);
        if(active!=generation) continue;
        searching=false;
        average(result.searchMs,since(start));
        searched=Search{std::move(frame),std::move(found)};
        wake.notify_all();
    }
} catch(const std::exception&) {
    fail(L"Board search failed.");
}

void ApplicationController::detect(std::stop_token stop,const std::filesystem::path& model) try {
    ChessPieceRecognizer recognizer(model);
    DetectionTracker tracker;
    unsigned active=0;
    bool background=false;
    while(!stop.stop_requested()) {
        std::vector<Live> batch;
        std::optional<Search> fresh;
        {
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{return !live.empty() || searched || stop.stop_requested();});
            if(stop.stop_requested()) return;
            if(active!=generation) {
                tracker.clear();
                active=generation;
            }
            batch=std::move(live);
            live.clear();
            fresh=std::move(searched);
            searched.reset();
            if(background!=options.background) {
                background=options.background;
                SetThreadPriority(GetCurrentThread(),background?THREAD_PRIORITY_BELOW_NORMAL:THREAD_PRIORITY_NORMAL);
            }
        }
        const auto start=Clock::now();
        std::vector<Board> visible;
        std::vector<Region> anchors;
        bool lost=false;
        for(auto& item:batch) {
            for(size_t i=0;i<item.regions.size();++i) if(item.offsets[i]!=cv::Point()) {
                tracker.shift(item.regions[i].box,item.offsets[i]);
                item.regions[i].box+=item.offsets[i];
                item.regions[i].corner+=item.offsets[i];
            }
            bool missing=false;
            visible=tracker.follow(item.frame,recognizer,missing);
            lost=lost || missing;
            anchors=item.regions;
        }
        const bool added=fresh && tracker.introduce(fresh->frame,fresh->found,recognizer);
        std::vector<Region> next;
        for(auto& box:tracker.regions()) {
            const cv::Point center=(box.tl()+box.br())/2;
            const HWND window=windowUnder(center);
            auto known=std::find_if(anchors.begin(),anchors.end(),[&](auto& r){return r.window==window && r.box.contains(center);});
            next.push_back({box,window,known!=anchors.end()?known->corner:window?rectOf(window).tl():cv::Point()});
        }
        {
            std::lock_guard lock(mutex);
            if(active!=generation) continue;
            regions=std::move(next);
            if(tracker.pending || added) lookAgain=true;
            if(lost) searchNow=true;
            if(batch.empty()) continue;
            result.boards=std::move(visible);
            average(result.readMs,since(start));
            updates.push_back(Clock::now());
            ++result.serial;
        }
        notify();
    }
} catch(const std::exception&) {
    fail(L"Detection failed. Check model file.");
}
}
