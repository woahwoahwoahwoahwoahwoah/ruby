#include "Vision.h"
#include <onnxruntime_cxx_api.h>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sight {
struct ChessPieceRecognizer::Network {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR,"BoardSight"};
    Ort::Session session{nullptr};
    Ort::MemoryInfo cpu = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    std::string input,output;
    explicit Network(const std::filesystem::path& path) {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.AddConfigEntry("session.intra_op.allow_spinning","0");
        session = Ort::Session(env,path.c_str(),options);
        Ort::AllocatorWithDefaultOptions allocator;
        input = session.GetInputNameAllocated(0,allocator).get();
        output = session.GetOutputNameAllocated(0,allocator).get();
    }
    cv::Mat run(cv::Mat tiles) {
        int64_t shape[] = {tiles.rows,1024};
        auto tensor=Ort::Value::CreateTensor<float>(cpu,tiles.ptr<float>(),tiles.total(),shape,2);
        auto in=input.c_str(), out=output.c_str();
        auto result=session.Run(Ort::RunOptions{nullptr},&in,&tensor,1,&out,1);
        CV_Assert(result[0].GetTensorTypeAndShapeInfo().GetElementCount()==size_t(tiles.rows)*13);
        return cv::Mat(tiles.rows,13,CV_32F,result[0].GetTensorMutableData<float>()).clone();
    }
};
ChessPieceRecognizer::ChessPieceRecognizer(const std::filesystem::path& model)
    : net(std::make_unique<Network>(model)) {}
ChessPieceRecognizer::~ChessPieceRecognizer()=default;

namespace {
constexpr int side=48;
cv::Rect tile(int i,int size) { return {i%8*size,i/8*size,size,size}; }

cv::Vec3b groundOf(const cv::Mat& color) {
    cv::Vec3b result;
    for(int k=0;k<3;++k) {
        std::vector<uchar> samples;
        for(int i=3;i<side-3;++i) for(int j:{2,side-3}) {
            samples.push_back(color.at<cv::Vec3b>(i,j)[k]);
            samples.push_back(color.at<cv::Vec3b>(j,i)[k]);
        }
        auto median=samples.begin()+samples.size()/2;
        std::nth_element(samples.begin(),median,samples.end());
        result[k]=*median;
    }
    return result;
}

std::vector<cv::Point> silhouette(const cv::Mat& color,bool white,const cv::Vec3b& bg) {
    cv::Mat ring(side,side,CV_8U,cv::Scalar(255));
    ring(cv::Rect(3,3,side-6,side-6)).setTo(0);
    const auto borderMean=cv::mean(color,ring);
    cv::Mat mask=cv::Mat::zeros(side,side,CV_8U);
    for(int y=1;y<side-1;++y) for(int x=1;x<side-1;++x) {
        auto p=color.at<cv::Vec3b>(y,x);
        int diff=0;
        for(int k=0;k<3;++k) diff=std::max(diff,std::abs(int(p[k])-bg[k]));
        if(diff>27) mask.at<uchar>(y,x)=255;
    }
    cv::morphologyEx(mask,mask,cv::MORPH_CLOSE,cv::Mat());
    std::vector<std::vector<cv::Point>> shapes;
    double best=0;
    std::vector<cv::Point> outline;
    auto select=[&] {
        cv::findContours(mask,shapes,cv::RETR_EXTERNAL,cv::CHAIN_APPROX_SIMPLE);
        for(auto& c:shapes) {
            auto box=cv::boundingRect(c);
            double area=cv::contourArea(c);
            if(box.height<14 || box.width<10 || area<95 || area>side*side*.78 ||
               !box.contains(cv::Point(side/2,side/2))) continue;
            if(area>best) {
                best=area;
                cv::approxPolyDP(c,outline,.72,true);
            }
        }
    };
    select();
    if(outline.empty() && cv::countNonZero(mask)>side*side/2) {
        cv::Mat gray;
        cv::cvtColor(color,gray,cv::COLOR_BGR2GRAY);
        for(int threshold:{235,212,248}) {
            cv::threshold(gray,mask,white?threshold:255-threshold,255,white?cv::THRESH_BINARY:cv::THRESH_BINARY_INV);
            cv::morphologyEx(mask,mask,cv::MORPH_OPEN,cv::Mat());
            cv::morphologyEx(mask,mask,cv::MORPH_CLOSE,cv::Mat());
            select();
            if(!outline.empty()) break;
        }
    }
    if(outline.empty()) {
        cv::Mat soft;
        cv::GaussianBlur(color,soft,{0,0},2);
        cv::Vec3b flat;
        for(int k=0;k<3;++k) flat[k]=cv::saturate_cast<uchar>(borderMean[k]);
        cv::Mat diff;
        cv::absdiff(soft,cv::Scalar(flat[0],flat[1],flat[2]),diff);
        std::vector<cv::Mat> planes;
        cv::split(diff,planes);
        mask=cv::max(cv::max(planes[0],planes[1]),planes[2])>24;
        select();
    }
    return outline;
}

constexpr char names[]=".KQRBNPkqrbnp";
constexpr int shapeSide=24;

cv::Mat filled(const std::vector<cv::Point>& outline) {
    cv::Mat mask=cv::Mat::zeros(side,side,CV_8U);
    cv::fillPoly(mask,std::vector<std::vector<cv::Point>>{outline},255);
    return mask;
}

// Position-independent so the same artwork matches wherever it sits in its square.
void describe(const cv::Mat& mask,const cv::Mat& gray,cv::Mat shape,float& tone) {
    auto box=cv::boundingRect(mask);
    int extent=std::max(box.width,box.height);
    cv::Mat square=cv::Mat::zeros(extent,extent,CV_8U),small,core;
    mask(box).copyTo(square(cv::Rect((extent-box.width)/2,extent-box.height,box.width,box.height)));
    cv::resize(square,small,{shapeSide,shapeSide},0,0,cv::INTER_AREA);
    small.reshape(1,1).convertTo(shape,CV_32F);
    shape-=cv::mean(shape)[0];
    shape/=std::max(1e-3,cv::norm(shape));
    cv::erode(mask,core,cv::Mat(),{-1,-1},2);
    if(cv::countNonZero(core)<20) core=mask;
    tone=float(cv::mean(gray,core)[0]);
}

void append(cv::Mat& batch,const cv::Mat& patch) {
    cv::Mat row(1,1024,CV_32F),dest(32,32,CV_32F,row.ptr<float>());
    patch.convertTo(dest,CV_32F,1./255);
    batch.push_back(row);
}

cv::Mat variants(const cv::Mat& tile48,const cv::Mat& mask) {
    cv::Mat batch;
    auto crop=[&](const cv::Mat& source,float zoom,float dx,float dy) {
        float scale=32.f*zoom/side,shift=16-24*scale;
        cv::Matx23f m(scale,0,shift+dx,0,scale,shift+dy);
        cv::Mat patch;
        cv::warpAffine(source,patch,m,{32,32},cv::INTER_AREA,cv::BORDER_REPLICATE);
        append(batch,patch);
    };
    for(auto d:{Point(0,0),Point(-1,0),Point(1,0),Point(0,-1),Point(0,1)}) crop(tile48,1,d.x,d.y);
    crop(tile48,1.08f,0,0);
    crop(tile48,.93f,0,0);
    if(!mask.empty()) {
        cv::Mat keep;
        cv::dilate(mask,keep,cv::Mat());
        for(int level:{150,210}) {
            cv::Mat clean(side,side,CV_8U,cv::Scalar(level));
            tile48.copyTo(clean,keep);
            crop(clean,1,0,0);
            crop(clean,1.08f,0,0);
        }
    }
    return batch;
}

// Pools evidence across the board: identical artwork shares a type, and piece
// brightness is judged against the other pieces instead of in isolation.
void decide(Board& b) {
    std::vector<int> occupied;
    for(int i=0;i<64;++i) if(!b.squares[i].outline.empty()) occupied.push_back(i);
    const int n=int(occupied.size());
    std::vector<std::array<float,6>> type(n);
    std::vector<float> white(n);
    double sum[2]{},weight[2]{},square[2]{};
    for(int a=0;a<n;++a) {
        auto p=b.belief.ptr<float>(occupied[a]);
        float w=0,all=1e-6f;
        for(int k=0;k<6;++k) {
            type[a][k]=p[1+k]+p[7+k];
            w+=p[1+k];
            all+=type[a][k];
        }
        for(auto& t:type[a]) t/=all;
        white[a]=w/all;
        for(int k=0;k<2;++k) {
            double share=std::pow(k?1-white[a]:white[a],2),tone=b.tone[occupied[a]];
            sum[k]+=share*tone;
            square[k]+=share*tone*tone;
            weight[k]+=share;
        }
    }
    double mean[2],spread[2];
    for(int k=0;k<2;++k) {
        mean[k]=sum[k]/std::max(1e-6,weight[k]);
        spread[k]=std::max(14.,std::sqrt(std::max(0.,square[k]/std::max(1e-6,weight[k])-mean[k]*mean[k])));
    }
    const bool contrast=weight[0]>.8 && weight[1]>.8 && mean[0]-mean[1]>30;
    cv::Mat posterior=b.belief.clone();
    for(int a=0;a<n;++a) {
        const int i=occupied[a];
        std::array<float,6> pooled{};
        float total=0;
        for(int c=0;c<n;++c) {
            float match=a==c?1.f:float(b.shapes.row(i).dot(b.shapes.row(occupied[c])));
            float w=std::exp((match-1)/.035f);
            if(w<.03f) continue;
            total+=w;
            for(int k=0;k<6;++k) pooled[k]+=w*type[c][k];
        }
        float w=white[a];
        if(contrast) {
            auto density=[&](int k){double z=(b.tone[i]-mean[k])/spread[k]; return std::exp(-.5*z*z)/spread[k]+1e-4;};
            double lit=w*density(0),dark=(1-w)*density(1);
            w=float(lit/(lit+dark));
        }
        auto q=posterior.ptr<float>(i);
        const float present=1-q[0];
        for(int k=0;k<6;++k) {
            q[1+k]=present*w*pooled[k]/total;
            q[7+k]=present*(1-w)*pooled[k]/total;
        }
        if(i<8 || i>=56) {
            float pawns=q[6]+q[12];
            q[6]=q[12]=0;
            for(int k=0;k<13 && pawns<1;++k) q[k]/=1-pawns;
        }
    }
    auto top=[&](int i,int skip=0) {
        auto q=posterior.ptr<float>(i);
        int best=0;
        for(int k=1;k<13;++k) if(k!=skip && (!best || q[k]>q[best])) best=k;
        return best;
    };
    std::array<int,64> choice{};
    for(int i:occupied) choice[i]=top(i);
    for(int king:{1,7}) {
        std::vector<int> kings;
        for(int i:occupied) if(choice[i]==king) kings.push_back(i);
        std::sort(kings.begin(),kings.end(),[&](int x,int y){return posterior.at<float>(x,king)>posterior.at<float>(y,king);});
        for(size_t k=1;k<kings.size();++k) if(posterior.at<float>(kings[k],king)<.8f) choice[kings[k]]=top(kings[k],king);
        if(kings.empty() && n>=4) {
            int best=-1;
            float ratio=.12f;
            for(int i:occupied) {
                auto q=posterior.ptr<float>(i);
                if(choice[i]%6!=2 || (choice[i]>6)!=(king>6) || q[king]/q[choice[i]]<ratio) continue;
                ratio=q[king]/q[choice[i]];
                best=i;
            }
            if(best>=0) choice[best]=king;
        }
    }
    for(int i=0;i<64;++i) {
        auto& piece=b.squares[i];
        auto q=posterior.ptr<float>(i);
        piece.label='.';
        piece.confidence=q[0];
        if(piece.outline.empty()) continue;
        const int best=choice[i];
        if(q[0]>.5f || q[best]<.30f) continue;
        piece.label=names[best];
        piece.confidence=q[best];
    }
}

std::optional<bool> orientation(const Board& b) {
    int weight=0;
    for(int i=0;i<64;++i) {
        const char c=b.squares[i].label;
        if(c=='.') continue;
        int factor=(c=='p' || c=='P')?3:1;
        weight+=(c<'a'?1:-1)*(i/8*2-7)*factor;
    }
    if(std::abs(weight)<10) return {};
    return weight>0;
}
}

int ChessPieceRecognizer::rotation(const cv::Mat& gray) {
    std::vector<std::pair<double,int>> samples;
    for(int i=0;i<64;++i) {
        cv::Scalar mean,stddev;
        cv::meanStdDev(gray(tile(i,32))(cv::Rect(4,4,24,24)),mean,stddev);
        if(stddev[0]>15) samples.emplace_back(stddev[0],i);
    }
    if(samples.empty()) return 0;
    std::sort(samples.rbegin(),samples.rend());
    int n=std::min(16,int(samples.size()));
    cv::Mat inputs(n*4,1024,CV_32F);
    for(int i=0;i<n;++i) {
        auto patch=gray(tile(samples[i].second,32)).clone();
        for(int j=0;j<4;++j) {
            cv::Mat dest(32,32,CV_32F,inputs.ptr<float>(i*4+j));
            patch.convertTo(dest,CV_32F,1./255);
            cv::rotate(patch,patch,cv::ROTATE_90_CLOCKWISE);
        }
    }
    auto scores=net->run(inputs);
    float vote[4]={};
    for(int i=0;i<n*4;++i) {
        auto p=scores.ptr<float>(i);
        vote[i%4]+=*std::max_element(p+1,p+13);
    }
    const int best=int(std::max_element(vote,vote+4)-vote);
    return vote[best]>vote[0]*1.3f+.18f?best:0;
}

namespace {
bool samePixels(const cv::Mat& a,const cv::Mat& b,const Geometry& g,int i) {
    const auto x=float(i%8),y=float(i/8);
    cv::Rect2f box(g.at(x,y),cv::Size2f());
    for(auto p:{g.at(x+1,y),g.at(x+1,y+1),g.at(x,y+1)}) {
        const auto far=cv::Point2f(std::max(box.br().x,p.x),std::max(box.br().y,p.y));
        box={cv::Point2f(std::min(box.x,p.x),std::min(box.y,p.y)),far};
    }
    const cv::Rect area=cv::Rect(cv::Point(int(box.x)-1,int(box.y)-1),cv::Point(int(box.br().x)+3,int(box.br().y)+3))
        &cv::Rect({},a.size());
    for(int row=area.y;row<area.br().y;++row)
        if(memcmp(a.ptr(row)+area.x*a.elemSize(),b.ptr(row)+area.x*b.elemSize(),area.width*a.elemSize())) return false;
    return true;
}
cv::Mat bgr(cv::Mat image) {
    if(image.channels()==4) cv::cvtColor(image,image,cv::COLOR_BGRA2BGR);
    return image;
}
cv::Mat rectifyTile(const Geometry& g,const cv::Mat& frame,int i) {
    const double step=1./side;
    cv::Mat result;
    cv::warpPerspective(frame,result,g.toScreen*Transform(step,0,i%8+step*.5,0,step,i/8+step*.5,0,0,1),{side,side},
                        cv::INTER_LINEAR|cv::WARP_INVERSE_MAP,cv::BORDER_REPLICATE);
    return bgr(result);
}
}

Board ChessPieceRecognizer::read(const cv::Mat& frame, Geometry g, const Board* prior) {
    const auto original=g;
    Board b;
    b.source=frame;
    b.located=original.toScreen;
    std::array<cv::Mat,64> tiles;
    std::vector<int> changed;
    bool partial=prior && prior->source.size()==frame.size() && prior->source.type()==frame.type()
        && cv::norm(prior->located-original.toScreen,cv::NORM_INF)<1e-6;
    auto turn=[&] {g.toScreen=g.toScreen*Transform(0,1,0,-1,0,8,0,0,1);};
    if(partial) {
        for(int j=0;j<prior->turns;++j) turn();
        for(int i=0;i<64;++i) if(!samePixels(frame,prior->source,g,i)) changed.push_back(i);
        partial=changed.size()<=40;
    }
    if(partial) {
        b.turns=prior->turns;
        b.gray=changed.empty()?prior->gray:prior->gray.clone();
        for(int i:changed) {
            tiles[i]=rectifyTile(g,frame,i);
            cv::Mat gray,view=b.gray(tile(i,32));
            cv::cvtColor(tiles[i],gray,cv::COLOR_BGR2GRAY);
            cv::resize(gray,view,view.size(),0,0,cv::INTER_AREA);
        }
    } else {
        g=original;
        changed.clear();
        cv::Mat color=bgr(g.rectify(frame,side)),gray;
        cv::cvtColor(color,gray,cv::COLOR_BGR2GRAY);
        cv::resize(gray,b.gray,{256,256},0,0,cv::INTER_AREA);
        b.turns=prior?prior->turns:rotation(b.gray);
        for(int j=0;j<b.turns;++j) {
            cv::rotate(color,color,cv::ROTATE_90_CLOCKWISE);
            cv::rotate(b.gray,b.gray,cv::ROTATE_90_CLOCKWISE);
            turn();
        }
        if(prior && cv::norm(b.gray,prior->gray,cv::NORM_L1)>b.gray.total()*10.) {
            // Large changes can replace or rotate the artwork without moving the grid.
            return read(frame,original);
        }
        for(int i=0;i<64;++i) {
            tiles[i]=color(tile(i,side));
            changed.push_back(i);
        }
    }
    b.geometry=g;
    if(prior) {
        b.belief=prior->belief.clone();
        b.shapes=prior->shapes.clone();
        b.tone=prior->tone;
        b.ground=prior->ground;
        for(int i=0;i<64;++i) b.squares[i].outline=prior->squares[i].outline;
    } else {
        b.belief.create(64,13,CV_32F);
        b.shapes=cv::Mat::zeros(64,shapeSide*shapeSide,CV_32F);
    }
    cv::Mat batch;
    std::vector<int> indices;
    for(int i:changed) {
        b.ground[i]=groundOf(tiles[i]);
        auto patch=b.gray(tile(i,32));
        if(prior && cv::norm(patch,prior->gray(tile(i,32)),cv::NORM_INF)<6) {
            prior->gray(tile(i,32)).copyTo(patch);
            continue;
        }
        b.squares[i].outline.clear();
        append(batch,patch);
        indices.push_back(i);
    }
    if(prior && indices.empty()) {
        b.squares=prior->squares;
        b.whiteBelow=prior->whiteBelow;
        return b;
    }
    if(!indices.empty()) {
        auto probs=net->run(batch);
        cv::Mat retry;
        std::vector<std::pair<int,int>> groups;
        for(int n=0;n<probs.rows;++n) {
            const int i=indices[n];
            auto p=probs.ptr<float>(n);
            auto belief=b.belief.row(i);
            probs.row(n).copyTo(belief);
            if(p[0]>.97f) continue;
            float lit=0,dark=0;
            for(int k=1;k<7;++k) {
                lit+=p[k];
                dark+=p[k+6];
            }
            cv::Mat detail=tiles[i],tones;
            auto& outline=b.squares[i].outline;
            outline=silhouette(detail,lit>=dark,b.ground[i]);
            if(outline.empty() && std::max(lit,dark)>.9f)
                outline={{14,8},{34,8},{38,40},{10,40}};
            cv::cvtColor(detail,tones,cv::COLOR_BGR2GRAY);
            cv::Mat mask;
            if(!outline.empty()) {
                mask=filled(outline);
                describe(mask,tones,b.shapes.row(i),b.tone[i]);
            }
            if(*std::max_element(p,p+13)<.92f) {
                auto views=variants(tones,mask);
                retry.push_back(views);
                groups.emplace_back(i,views.rows);
            }
        }
        if(!retry.empty()) {
            auto scores=net->run(retry);
            int start=0;
            for(auto [i,count]:groups) {
                cv::reduce(scores.rowRange(start,start+count),b.belief.row(i),0,cv::REDUCE_AVG);
                start+=count;
            }
        }
    }
    decide(b);
    b.whiteBelow=orientation(b);
    return b;
}
}
