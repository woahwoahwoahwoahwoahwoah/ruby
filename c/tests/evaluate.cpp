#include "DetectionTracker.h"
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <iostream>
#include <algorithm>
#include <iomanip>
#include <numeric>

using namespace sight;
std::string expand(std::string fen,bool flip) {
    std::string s;
    for(char c:fen) {
        if(c>='1' && c<='8') s.append(c-'0','.');
        else if(c!='/') s+=c;
    }
    if(flip) std::reverse(s.begin(),s.end());
    return s;
}

struct Metrics {
    int expected{},detected{},extra{},pieces{},correct{},empty{},falsePieces{},wrong{};
    void compare(std::string truth,const Board* b) {
        CV_Assert(truth.size()==64);
        ++expected;
        if(b) ++detected;
        int missed=0;
        for(int i=0;i<64;++i) {
            char p=b?b->squares[i].label:'.';
            if(truth[i]=='.') {
                ++empty;
                if(p!='.') ++falsePieces;
            } else {
                ++pieces;
                if(p==truth[i]) ++correct;
                else {
                    if(p!='.') ++wrong;
                    ++missed;
                }
            }
        }
        if(missed) std::cout<<" missed or wrong "<<missed;
    }
    void print() const {
        std::cout<<"\nBoards "<<detected<<"/"<<expected<<", extra "<<extra
                 <<", correct pieces "<<correct<<"/"<<pieces<<", wrong labels "<<wrong
                 <<", empty squares marked "<<falsePieces<<"/"<<empty<<"\n";
    }
};
int main() try {
    cv::setNumThreads(2);
    ChessPieceRecognizer recognizer("assets/chess-tiles-v2.onnx");
    ChessboardDetector detector;
    cv::FileStorage data("tests/testset-manifest.json",cv::FileStorage::READ);
    CV_Assert(data.isOpened());
    Metrics stats;
    bool ok=true;
    std::cout<<std::fixed<<std::setprecision(1);
    std::vector<double> times;
    for(auto& f:std::filesystem::directory_iterator("tests/fixtures")) {
        auto name=f.path().filename().string();
        auto frame=cv::imread(f.path().string());
        CV_Assert(!frame.empty());
        auto meta=data[name];
        bool black=meta["orientation"].string()=="black";
        auto expected=expand(meta["fen"].string(),black);
        cv::TickMeter t;
        t.start();
        auto boards=detector.find(frame);
        std::vector<Board> read;
        for(auto& b:boards) read.push_back(recognizer.read(frame,b));
        t.stop();
        times.push_back(t.getTimeMilli());
        std::cout<<name<<" "<<times.back()<<" ms, boards "<<read.size();
        std::sort(read.begin(),read.end(),[](auto& a,auto& b){return a.geometry.at(4,4).x<b.geometry.at(4,4).x;});
        bool pair=name=="whole-screen-two-boards.png";
        int count=pair?2:expected.empty()?0:1;
        stats.extra+=std::max(0,int(read.size())-count);
        for(int i=0;i<count;++i) {
            Board* b=nullptr;
            for(auto& r:read) if(!pair || (r.geometry.at(4,4).x>700)==(i==1)) b=&r;
            stats.compare(i==0?expected:std::string(64,'.'),b);
            if(b && i==0 && b->whiteBelow && *b->whiteBelow==black) std::cout<<" orientation mismatch";
        }
        std::cout<<std::endl;
    }
    stats.print();
    double avg=std::accumulate(times.begin(),times.end(),0.)/times.size();
    std::cout<<"Full search + classification "<<avg<<" ms, "<<1000/avg<<" FPS\n";
    ok=stats.expected==11 && stats.detected==11 && stats.extra==0 && stats.falsePieces==0 &&
       stats.wrong==0 && stats.correct>=243 && stats.empty==460 && times.size()==11;

    auto source=cv::imread("tests/fixtures/chesscom-italian-white.png")(cv::Rect(222,66,768,768)).clone();
    std::string truth=expand(data["chesscom-italian-white.png"]["fen"].string(),false);
    Metrics transforms;
    auto project=[&](cv::Size size,Quad corners) {
        Quad from={Point(0,0),Point(767,0),Point(767,767),Point(0,767)};
        cv::Mat frame;
        cv::warpPerspective(source,frame,cv::getPerspectiveTransform(from.data(),corners.data()),size,cv::INTER_LINEAR,
                            cv::BORDER_CONSTANT,{150,150,150});
        auto grids=detector.find(frame);
        std::cout<<"Transform "<<size<<" boards "<<grids.size();
        if(grids.size()==1) {
            auto b=recognizer.read(frame,grids[0]);
            transforms.compare(truth,&b);
            double err=0;
            for(int i=0;i<4;++i) err=std::max(err,cv::norm(b.geometry.corners()[i]-corners[i]));
            std::cout<<" max error "<<err<<" px";
            if(err>6) ok=false;
        } else transforms.compare(truth,nullptr);
        std::cout<<std::endl;
    };
    project({800,600},{Point(30,45),Point(269,45),Point(269,284),Point(30,284)});
    project({1280,720},{Point(380,25),Point(910,148),Point(798,660),Point(235,532)});
    project({1920,1080},{Point(312,108),Point(1050,146),Point(1174,978),Point(174,933)});
    project({1024,768},{Point(739,60),Point(739,619),Point(180,619),Point(180,60)});
    transforms.print();
    ok=ok && transforms.detected==4 && transforms.correct==128 && transforms.wrong==0 && transforms.falsePieces==0;

    DetectionTracker tracker;
    cv::Mat frame(768,1366,CV_8UC3,cv::Scalar::all(20));
    auto paste=[&](int x,int sz) {
        frame.setTo(cv::Scalar::all(20));
        cv::resize(source,frame(cv::Rect(x,32,sz,sz)),{sz,sz});
    };
    paste(64,512);
    CV_Assert(tracker.update(frame,recognizer).empty());
    auto stable=tracker.update(frame,recognizer);
    CV_Assert(stable.size()==1 && stable[0].whiteBelow.value_or(false));
    cv::TickMeter timer;
    timer.start();
    for(int i=0;i<20;++i) {
        auto result=tracker.update(frame,recognizer);
        CV_Assert(result.size()==1);
    }
    timer.stop();
    std::cout<<"Tracked "<<timer.getTimeMilli()/20<<" ms/frame\n";
    auto region=frame(cv::Rect(64,32,512,512));
    cv::rotate(region,region,cv::ROTATE_90_CLOCKWISE);
    tracker.update(frame,recognizer);
    auto turned=tracker.update(frame,recognizer);
    CV_Assert(turned.size()==1 && turned[0].squares[0].label=='r' && turned[0].squares[60].label=='K');
    paste(132,464);
    auto moved=tracker.update(frame,recognizer);
    CV_Assert(moved.size()==1 && cv::norm(moved[0].geometry.at(0,0)-Point(132,32))<3);
    auto a=frame(cv::Rect(132+58*5,32+58*5,58,58)),b=frame(cv::Rect(132+58*3,32+58*4,58,58));
    auto temp=a.clone();
    b.copyTo(a);
    temp.copyTo(b);
    tracker.update(frame,recognizer);
    auto after=tracker.update(frame,recognizer);
    CV_Assert(after.size()==1 && after[0].squares[45].label=='.' && after[0].squares[35].label=='N');
    frame(cv::Rect(240,32,110,145)).setTo(cv::Scalar::all(63));
    auto covered=tracker.update(frame,recognizer);
    CV_Assert(covered.size()==1 && covered[0].squares[2].label=='.');
    frame.setTo(cv::Scalar::all(240));
    CV_Assert(tracker.update(frame,recognizer).empty());
    for(int i=0;i<50;++i)
        cv::putText(frame,"00:15  B C D E F G H   12345",cv::Point(i%3*400,i/3*42+25),
                    cv::FONT_HERSHEY_SIMPLEX,.63,{25,25,25},2);
    CV_Assert(detector.find(frame).empty());
    std::cout<<(ok?"PASS":"FAIL")<<std::endl;
    return ok?0:1;
} catch(std::exception& e){std::cerr<<e.what();return 1;}
