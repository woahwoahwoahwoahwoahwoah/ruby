#include "Vision.h"
#include <opencv2/calib3d.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>

namespace sight {
namespace {
int saddle(int a,int b,int c,int d) {
    return std::abs(a+c-b-d)-2*(std::abs(a-c)+std::abs(b-d));
}

// At grid crossings, opposite sectors on a small ring have the same color.
std::vector<Point> crossings(const cv::Mat& gray) {
    cv::Mat blurred;
    cv::blur(gray,blurred,{3,3});
    cv::Mat response=cv::Mat::zeros(gray.size(),CV_8U);
    const int w=int(blurred.step);
    for(int y=5;y<gray.rows-5;++y) {
        auto p=blurred.ptr(y);
        auto r=response.ptr(y);
        for(int x=5;x<gray.cols-5;++x) {
            auto s=p+x;
            int a=saddle(s[-3*w-3],s[-3*w+3],s[3*w+3],s[3*w-3]);
            int b=saddle(s[-4*w],s[4],s[4*w],s[-4]);
            int best=std::max(a,b);
            if(best<32) continue;
            int c=saddle(s[-4*w-2],s[-2*w+4],s[4*w+2],s[2*w-4]);
            int d=saddle(s[-4*w+2],s[2*w+4],s[4*w-2],s[-2*w-4]);
            int score=best+std::max(0,c)+std::max(0,d);
            if(score>=64 && score>best*1.6) r[x]=uchar(std::min(255,score/5));
        }
    }
    cv::Mat peak;
    cv::dilate(response,peak,cv::Mat(),{-1,-1},3);
    cv::Mat mask=(peak==response)&(response>0);
    std::vector<cv::Point> pts;
    cv::findNonZero(mask,pts);
    std::sort(pts.begin(),pts.end(),[&](auto a,auto b){return response.at<uchar>(a)>response.at<uchar>(b);});
    std::vector<Point> result;
    for(auto pt:pts) {
        if(!mask.at<uchar>(pt)) continue;
        mask(cv::Rect(pt.x-4,pt.y-4,9,9)).setTo(0);
        if(pt.x<7 || pt.y<7 || pt.x+7>=gray.cols || pt.y+7>=gray.rows) continue;
        const auto p=blurred.ptr(pt.y)+pt.x;
        const int offset[]={6,6+2*w,4+4*w,2+6*w,6*w,6*w-2,4*w-4,2*w-6};
        int ring[16];
        for(int i=0;i<8;++i) {
            ring[i]=p[offset[i]];
            ring[i+8]=p[-offset[i]];
        }
        bool ok=false;
        for(int start=0;start<4;++start) {
            int lo[2]={255,255},hi[2]={};
            for(int i=0;i<16;++i) {
                if(i%4==3) continue;
                int k=i/4%2;
                int value=ring[(i+start)%16];
                lo[k]=std::min(lo[k],value);
                hi[k]=std::max(hi[k],value);
            }
            if(std::max(lo[0]-hi[1],lo[1]-hi[0])>=10 &&
                hi[0]-lo[0]+hi[1]-lo[1]<.8*std::abs(hi[0]+lo[0]-hi[1]-lo[1])) ok=true;
        }
        if(!ok) continue;
        if(pt.x>=9 && pt.y>=9 && pt.x+9<gray.cols && pt.y+9<gray.rows) {
            int large=saddle(p[-6*w-6],p[-6*w+6],p[6*w+6],p[6*w-6]);
            int tilted=saddle(p[-8*w],p[8],p[8*w],p[-8]);
            if(std::max(large,tilted)<15) continue;
        }
        result.push_back(pt);
        if(result.size()>=600) break;
    }
    if(!result.empty()) cv::cornerSubPix(gray,result,{3,3},{-1,-1},{3,8,.05});
    return result;
}

struct Matches {
    std::vector<Point> grid, screen;
    void collect(Transform h, const std::vector<Point>& pts, int range, float tolerance) {
        Geometry inv{h.inv()};
        grid.clear();
        screen.clear();
        int ids[169]={};
        for(auto p:pts) {
            auto& a=inv.toScreen;
            double z=1./(a(2,0)*p.x+a(2,1)*p.y+a(2,2));
            Point q(float((a(0,0)*p.x+a(0,1)*p.y+a(0,2))*z),
                    float((a(1,0)*p.x+a(1,1)*p.y+a(1,2))*z));
            if(!(std::abs(q.x)<range+.4f && std::abs(q.y)<range+.4f)) continue;
            Point g(std::round(q.x),std::round(q.y));
            auto d=g-q;
            if(d.dot(d)>tolerance*tolerance) continue;
            int& id=ids[int(g.y+6)*13+int(g.x+6)];
            if(id) continue;
            grid.push_back(g);
            screen.push_back(p);
            id=int(grid.size());
        }
    }
    bool fit(Transform& h) const {
        if(grid.size()<7) return false;
        auto fit=cv::findHomography(grid,screen,0);
        if(fit.empty() || !cv::checkRange(fit)) return false;
        h=fit;
        return std::abs(h(2,0))+std::abs(h(2,1))<.14;
    }
};

// Neighboring crossings of a chessboard have opposite light and dark corners. Text and interface
// lattices do not, so this rejects them before any fitting.
bool alternates(const cv::Mat& frame,const Matches& m,Point u,Point v,float reach) {
    u*=float(reach/cv::norm(u));
    v*=float(reach/cv::norm(v));
    const cv::Rect area({},frame.size());
    int balance=0,seen=0;
    for(size_t i=0;i<m.grid.size();++i) {
        int light[4],k=0;
        for(auto d:{u+v,u-v,-u-v,v-u}) {
            const cv::Point q=m.screen[i]+d;
            if(!area.contains(q)) break;
            const auto p=frame.ptr(q.y)+q.x*frame.channels();
            light[k++]=p[0]+2*p[1]+p[2];
        }
        if(k<4) continue;
        const bool odd=(int(m.grid[i].x)+int(m.grid[i].y))&1;
        balance+=(light[0]+light[2]>light[1]+light[3])!=odd?1:-1;
        ++seen;
    }
    return seen>=7 && std::abs(balance)>=seen*.7;
}

bool inside(const Geometry& b,Point p) {
    auto q=Geometry{b.toScreen.inv()}.at(p.x,p.y);
    return q.x>0 && q.y>0 && q.x<8 && q.y<8;
}

bool upright(const Geometry& b) {
    const auto c=b.corners();
    const auto across=c[1]-c[0]+c[2]-c[3],down=c[3]-c[0]+c[2]-c[1];
    return std::abs(across.y)<.03f*across.x && std::abs(down.x)<.03f*down.y && std::abs(across.x-down.y)<.06f*across.x;
}

bool valid(const Geometry& b, cv::Size size) {
    Quad c=b.corners();
    double shortest=1e9,longest=0;
    for(int i=0;i<4;++i) {
        auto p=c[i];
        if(!(p.x>=-size.width*.22f && p.y>=-size.height*.22f &&
             p.x<=size.width*1.22f && p.y<=size.height*1.22f)) return false;
        auto u=c[(i+1)%4]-p,v=c[(i+3)%4]-p;
        if(u.cross(v)<.54*cv::norm(u)*cv::norm(v)) return false;
        shortest=std::min(shortest,cv::norm(u));
        longest=std::max(longest,cv::norm(u));
    }
    return shortest>92 && shortest>.42*longest;
}
}

// Sample close to each square's corners to avoid the piece in its center.
float ChessboardDetector::verify(const cv::Mat& frame,const Geometry& board) const {
    cv::Vec3f colors[64]{};
    std::vector<float> samples[2][3];
    bool visible[64]={};
    for(int i=0;i<64;++i) {
        cv::Vec3f v[4];
        int n=0;
        for(float y:{.105f,.895f}) for(float x:{.105f,.895f}) {
            cv::Point p=board.at(i%8+x,i/8+y);
            if(!cv::Rect({},frame.size()).contains(p)) continue;
            const auto s=frame.ptr(p.y)+p.x*frame.channels();
            cv::Vec3f sum{};
            if(p.x>2 && p.y>2 && p.x+2<frame.cols && p.y+2<frame.rows) {
                for(int j=-2;j<=2;++j) {
                    const auto row=frame.ptr(p.y+j)+p.x*frame.channels();
                    for(int l=-2;l<=2;++l) {
                        auto t=row+l*frame.channels();
                        sum+=cv::Vec3f(float(t[0]),float(t[1]),float(t[2]));
                    }
                }
                v[n++]=sum*(1.f/25);
            } else v[n++]={float(s[0]),float(s[1]),float(s[2])};
        }
        if(n<3) continue;
        visible[i]=true;
        for(int k=0;k<3;++k) {
            float a=v[0][k],b=v[1][k],c=v[2][k],d=v[n-1][k];
            auto mid=(a+b+c+d-std::min({a,b,c,d})-std::max({a,b,c,d}))*.5f;
            colors[i][k]=mid;
            samples[(i+i/8)%2][k].push_back(mid);
        }
    }
    cv::Vec3f means[2];
    for(int j=0;j<2;++j) for(int k=0;k<3;++k) {
        auto& s=samples[j][k];
        if(s.size()<21) return 0;
        auto mid=s.begin()+s.size()/2;
        std::nth_element(s.begin(),mid,s.end());
        means[j][k]=*mid;
    }
    float contrast=float(cv::norm(means[0]-means[1]));
    if(contrast<22) return 0;
    float good=0;
    for(int i=0;i<64;++i) if(visible[i]) {
        int j=(i+i/8)%2;
        double err=cv::norm(colors[i]-means[j]);
        if(err<std::max(20.f,contrast*.48f) && err<cv::norm(colors[i]-means[1-j]))
            good+=1;
    }
    return good/64;
}

std::vector<Geometry> ChessboardDetector::find(const cv::Mat& frame) const {
    CV_Assert(frame.type()==CV_8UC3 || frame.type()==CV_8UC4);
    double scale=std::min(1.,1152./std::max(frame.cols,frame.rows));
    cv::Mat small,gray;
    if(scale<1) cv::resize(frame,small,{},scale,scale,cv::INTER_LINEAR);
    else small=frame;
    cv::cvtColor(small,gray,cv::COLOR_BGR2GRAY);
    auto found=search(frame,crossings(gray),scale);
    if(std::any_of(found.begin(),found.end(),[](auto& b){return b.score>=.8f;})) return found;

    // Hatched print diagrams only show clean crossings once their texture is averaged out.
    cv::Mat smooth,averaged;
    cv::GaussianBlur(gray,smooth,{9,9},2.2);
    auto pts=crossings(smooth);
    if(pts.size()<16) return found;
    cv::GaussianBlur(frame,averaged,{0,0},2.2/scale);
    for(auto& b:search(averaged,pts,scale)) {
        if(b.score<.79f) continue;
        auto same=std::find_if(found.begin(),found.end(),[&](auto& f){return inside(f,b.at(4,4)) || inside(b,f.at(4,4));});
        if(same==found.end()) found.push_back(b);
        else if(b.score>same->score) *same=b;
    }
    return found;
}

std::vector<Geometry> ChessboardDetector::search(const cv::Mat& frame,std::vector<Point> pts,double scale) const {
    for(auto& p:pts) p=(p+Point(.5f,.5f))/float(scale)-Point(.5f,.5f);
    std::vector<Geometry> found;
    if(pts.size()<16) return found;

    Matches m;
    std::vector<Point> near;
    int attempts=0;
    for(auto origin:pts) {
        if(std::any_of(found.begin(),found.end(),[&](auto& b){return inside(b,origin);})) continue;
        near.clear();
        for(auto pt:pts) {
            auto delta=pt-origin;
            double len=cv::norm(delta);
            if(len>=11/scale && len<std::min(frame.cols,frame.rows)*.22) near.push_back(delta);
        }
        if(near.size()<3) continue;
        auto count=std::min(size_t(18),near.size());
        std::partial_sort(near.begin(),near.begin()+count,near.end(),
                          [](auto a,auto b){return a.dot(a)<b.dot(b);});
        near.resize(count);
        Geometry best{};
        float quality=0;
        for(auto u:near) {
            if(u.x<=0 || std::abs(u.y)>1.25f*u.x) continue;
            for(auto v:near) {
                if(v.y<=0 || std::abs(v.x)>1.45f*v.y) continue;
                double ratio=u.dot(u)/v.dot(v);
                if(ratio<.32 || ratio>3.1 || u.cross(v)<.85*cv::norm(u)*cv::norm(v)) continue;
                int hits=0;
                for(auto d:near) {
                    float dx=d.dot(u)/u.dot(u),dy=d.dot(v)/v.dot(v);
                    if(std::abs(dx)>2.7f || std::abs(dy)>2.7f) continue;
                    double det=u.cross(v);
                    float a=float(d.cross(v)/det),b=float(u.cross(d)/det);
                    if(std::abs(a-std::round(a))<.13f && std::abs(b-std::round(b))<.13f) ++hits;
                }
                if(hits<5) continue;
                Transform h(u.x,v.x,origin.x,u.y,v.y,origin.y,0,0,1);
                m.collect(h,pts,2,.14f);
                if(m.grid.size()<8 || !alternates(frame,m,u,v,float(2.5/scale))) continue;
                if(++attempts>150) return found;
                if(!m.fit(h)) continue;
                m.collect(h,pts,4,.135f);
                if(m.grid.size()<13 || !m.fit(h)) continue;
                m.collect(h,pts,6,.10f);
                if(m.grid.size()<16) continue;

                // Choose a 7x7 interior lattice. Missing crossings may be hidden by UI.
                int votes[7][7]={},maxVotes=0;
                for(auto g:m.grid)
                    for(int y=std::max(0,-int(g.y));y<=std::min(6,6-int(g.y));++y)
                        for(int x=std::max(0,-int(g.x));x<=std::min(6,6-int(g.x));++x)
                            maxVotes=std::max(maxVotes,++votes[y][x]);
                if(maxVotes<16) continue;
                for(int y=0;y<7;++y) for(int x=0;x<7;++x) {
                    if(votes[y][x]<maxVotes-1) continue;
                    Matches board;
                    for(size_t i=0;i<m.grid.size();++i) {
                        Point q=m.grid[i]+Point(float(x+1),float(y+1));
                        if(q.x>=1 && q.x<=7 && q.y>=1 && q.y<=7) {
                            board.grid.push_back(q);
                            board.screen.push_back(m.screen[i]);
                        }
                    }
                    Geometry b;
                    if(!board.fit(b.toScreen) || !valid(b,frame.size())) continue;
                    float color=verify(frame,b);
                    float score=color*.75f+.25f*votes[y][x]/49;
                    if(color>=.72f && score>quality) {
                        quality=score;
                        b.score=score;
                        best=b;
                    }
                }
                if(quality>.78f) break;
            }
            if(quality>.78f) break;
        }
        // Boards on a display are upright; a tilted grid needs stronger evidence.
        if(quality>(upright(best)?.70f:.80f) && !std::any_of(found.begin(),found.end(),
            [&](auto& b){return inside(b,best.at(4,4));})) found.push_back(best);
    }
    return found;
}
}
