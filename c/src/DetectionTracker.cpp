#include "DetectionTracker.h"
#include <algorithm>
#include <opencv2/imgproc.hpp>

namespace sight {
namespace {
// A displacement of even a few pixels changes which side of a seam is sampled.
bool aligned(const cv::Mat& frame,const Geometry& grid,double reach=1.65) {
    int tested=0,good=0;
    for(int y=1;y<=7;++y) for(int x=1;x<=7;++x) {
        auto center=grid.at(float(x),float(y));
        Point dx=grid.at(x+.1f,float(y))-center;
        Point dy=grid.at(float(x),y+.1f)-center;
        dx*=float(reach/cv::norm(dx));
        dy*=float(reach/cv::norm(dy));
        auto read=[&](Point p){
            cv::Point q=p;
            auto v=frame.ptr(q.y)+q.x*frame.channels();
            return cv::Vec3f(float(v[0]),float(v[1]),float(v[2]));
        };
        if(center.x<9 || center.y<9 || center.x>frame.cols-10 || center.y>frame.rows-10) continue;
        auto a=read(center+dx+dy),b=read(center+dx-dy);
        auto c=read(center-dx-dy),d=read(center-dx+dy);
        double contrast=cv::norm(a+c-b-d);
        ++tested;
        if(contrast>35 && cv::norm(a-c)+cv::norm(b-d)<contrast*.7) ++good;
    }
    return tested>=20 && good>=tested*.62;
}
double distance(const Geometry& a,const Geometry& b) {
    auto p=a.corners(),q=b.corners();
    double d=0;
    for(int i=0;i<4;++i) d=std::max(d,cv::norm(p[i]-q[i]));
    return d;
}
Geometry moved(Geometry g,cv::Point offset) {
    g.toScreen=Transform(1,0,offset.x,0,1,offset.y,0,0,1)*g.toScreen;
    return g;
}
cv::Rect bounds(const Geometry& g) {
    auto c=g.corners();
    return cv::boundingRect(std::vector<Point>(c.begin(),c.end()));
}
bool sameBoard(const Geometry& a,const Geometry& b) {
    return cv::norm(b.at(4,4)-a.at(4,4))<cv::norm(a.at(2,2)-a.at(6,6))*.5;
}
void trim(Board& b) {
    for(auto m:{&b.gray,&b.source,&b.belief,&b.shapes}) m->release();
}
bool holds(const cv::Rect& area,const cv::Rect& box) {return (area&box).area()>=box.area()*.98;}
}

std::vector<cv::Rect> DetectionTracker::regions() const {
    std::vector<cv::Rect> result;
    for(auto& t:tracks) result.push_back(bounds(t.grid));
    return result;
}

void DetectionTracker::shift(cv::Rect region,cv::Point offset) {
    for(auto& t:tracks) if(bounds(t.grid)==region) {
        t.grid=moved(t.grid,offset);
        t.last.geometry=moved(t.last.geometry,offset);
        return;
    }
}

std::vector<Geometry> DetectionTracker::steady(const Frame& frame) const {
    std::vector<Geometry> grids;
    for(auto& t:tracks) {
        const auto local=moved(t.grid,-frame.origin);
        bool holding=aligned(frame.pixels,local) && detector.verify(frame.pixels,local)>=.66f;
        if(!holding) {
            // Hatched squares have no flat color at a seam until they are averaged.
            const auto box=(bounds(local)+cv::Size(24,24)-cv::Point(12,12))&cv::Rect({},frame.pixels.size());
            if(box.empty()) continue;
            cv::Mat soft;
            cv::GaussianBlur(frame.pixels(box),soft,{0,0},2.2);
            const auto inner=moved(local,-box.tl());
            holding=aligned(soft,inner,4.5) && detector.verify(soft,inner)>=.72f;
        }
        if(holding) grids.push_back(t.grid);
    }
    return grids;
}

std::vector<Board> DetectionTracker::update(const cv::Mat& pixels,ChessPieceRecognizer& recognizer,
                                             bool forceScan) {
    const Frame frame{{},pixels.clone()};
    const auto now=Clock::now();
    auto grids=steady(frame);
    if(forceScan || tracks.empty() || grids.size()<tracks.size() || now-lastScan>std::chrono::milliseconds(750)) {
        lastScan=now;
        return adopt(frame,detector.find(frame.pixels),recognizer);
    }
    return advance(frame,grids,recognizer);
}

std::vector<Board> DetectionTracker::adopt(const Frame& frame,std::vector<Geometry> found,
                                            ChessPieceRecognizer& recognizer) {
    for(auto& g:found) g=moved(g,frame.origin);
    for(auto& g:steady(frame))
        if(std::none_of(found.begin(),found.end(),[&](auto& b){return sameBoard(g,b);})) found.push_back(g);
    return advance(frame,found,recognizer);
}

std::vector<Board> DetectionTracker::follow(const Frame& frame,ChessPieceRecognizer& recognizer,bool& lost) {
    auto grids=steady(frame);
    const auto expected=std::count_if(tracks.begin(),tracks.end(),[&](auto& t){return holds(frame.area(),bounds(t.grid));});
    auto present=[&] {
        return std::count_if(grids.begin(),grids.end(),[&](auto& g){return holds(frame.area(),bounds(g));});
    };
    if(present()<expected) {
        for(auto& g:detector.find(frame.pixels)) {
            auto place=moved(g,frame.origin);
            if(std::none_of(grids.begin(),grids.end(),[&](auto& b){return sameBoard(place,b);})) grids.push_back(place);
        }
    }
    lost=present()<expected;
    return advance(frame,grids,recognizer);
}

bool DetectionTracker::introduce(const Frame& frame,const std::vector<Geometry>& found,ChessPieceRecognizer& recognizer) {
    bool added=false;
    for(auto g:found) {
        g=moved(g,frame.origin);
        auto known=std::find_if(tracks.begin(),tracks.end(),[&](auto& t){return sameBoard(t.grid,g);});
        if(known!=tracks.end()) {
            known->grid.score=g.score;
            continue;
        }
        auto board=recognizer.read(frame.pixels,moved(g,-frame.origin));
        board.geometry=moved(board.geometry,frame.origin);
        tracks.push_back({g,std::move(board),0,false});
        added=true;
    }
    return added;
}

std::vector<Board> DetectionTracker::advance(const Frame& frame,const std::vector<Geometry>& grids,
                                              ChessPieceRecognizer& recognizer) {
    pending=false;
    std::vector<Board> visible;
    std::vector<Track> next;
    std::vector<bool> used(tracks.size());
    for(auto g:grids) {
        double closest=cv::norm(g.at(0,0)-g.at(8,8))*.24;
        Track* old=nullptr;
        for(size_t i=0;i<tracks.size();++i) if(!used[i]) {
            double d=distance(g,tracks[i].grid);
            if(d<closest) {
                closest=d;
                old=&tracks[i];
            }
        }
        if(old) {
            used[old-tracks.data()]=true;
            if(closest<1.1) {
                const float score=g.score;
                g=old->grid;
                g.score=score;
            }
        }
        Board current=recognizer.read(frame.pixels,moved(g,-frame.origin),old?&old->last:nullptr);
        current.geometry=moved(current.geometry,frame.origin);
        if(old) {
            Board display=current;
            trim(display);
            for(int i=0;i<64;++i) {
                auto& piece=display.squares[i];
                if(piece.label!='.' && old->last.squares[i].label!=piece.label) {
                    piece={};
                    pending=true;
                }
            }
            visible.push_back(std::move(display));
        } else pending=true;
        next.push_back({g,std::move(current),0,old!=nullptr});
    }
    for(size_t i=0;i<tracks.size();++i) if(!used[i]) {
        auto& track=tracks[i];
        if(!holds(frame.area(),bounds(track.grid))) {
            Board display=track.last;
            trim(display);
            if(track.confirmed) visible.push_back(std::move(display));
            next.push_back(std::move(track));
        } else if(track.confirmed && !track.misses) {
            ++track.misses;
            pending=true;
            next.push_back(std::move(track));
        }
    }
    tracks=std::move(next);
    return visible;
}
}
