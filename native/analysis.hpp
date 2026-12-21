#pragma once
#include "../backend/algorithms/season.hpp"
#include <opencv2/imgcodecs.hpp>
#include <array>
#include <fstream>
#include <filesystem>
namespace desktop {
using Json=nlohmann::json;
inline std::string bytes(const std::filesystem::path& p){
    std::ifstream f(p,std::ios::binary);
    if(!f)throw std::runtime_error("无法打开 "+p.u8string());
    return {std::istreambuf_iterator<char>(f),{}};
}
class SeasonTable {
    Json boundaries,observations=Json::array();
    std::string survey;
public:
    SeasonTable(const std::filesystem::path& shape,const std::filesystem::path& labels)
        :boundaries(remote::Season::boundaries(Json::parse(bytes(shape)))),survey(bytes(labels)){}
    void add(const std::filesystem::path& p,int red,int nir){
        remote::GeoRaster raster(bytes(p));
        observations.push_back({{"name",p.filename().u8string()},{"values",remote::Season::extract(raster,boundaries,red,nir)}});
    }
    Json assemble()const{return remote::Season::assemble({{"observations",observations},{"labels",survey}});}
};
struct Vegetation {
    using Histogram=std::array<int,1021>;
    std::array<Histogram,9> zones{};
    Histogram hist{},above{};
    cv::Mat index;
    int valid=0;
    explicit Vegetation(const cv::Mat& src){
        if(src.empty()||(src.type()!=CV_8UC3&&src.type()!=CV_8UC4))throw std::invalid_argument("需要 RGB 或 RGBA 影像");
        index.create(src.size(),CV_16S);
        auto group=[](int i,int n){return int(i>=(n+2)/3)+int(i>=(2*n+2)/3);};
        for(int y=0;y<src.rows;++y){
            auto p=src.ptr<uchar>(y);
            auto out=index.ptr<short>(y);
            for(int x=0;x<src.cols;x++,p+=src.channels()){
                if(src.channels()==4&&!p[3]){out[x]=-511;continue;}
                int k=2*p[1]-p[0]-p[2];
                out[x]=short(k);
                ++hist[k+510];++valid;
                ++zones[3*group(y,src.rows)+group(x,src.cols)][k+510];
            }
        }
        if(!valid)throw std::invalid_argument("无有效像素");
        for(int i=1019;i>=0;--i)above[i]=above[i+1]+hist[i+1];
    }
    cv::Mat mask(int t)const{
        cv::Mat out(index.size(),CV_8UC3,cv::Scalar(180,174,166));
        out.setTo(cv::Scalar(84,163,35),index>t);
        return out;
    }
    double coverage(int t)const{return 100.*above.at(t+510)/valid;}
    Json regions(int t)const{
        Json a=Json::array();
        for(auto& z:zones){
            int n=0,k=0;double sum=0;
            for(int i=0;i<=1020;++i){n+=z[i];sum+=double(i-510)*z[i];if(i>510+t)k+=z[i];}
            a.push_back({{"valid",n},{"pixels",k},{"mean",n?sum/n:0},{"percent",n?100.*k/n:0}});
        }
        return a;
    }
};
}