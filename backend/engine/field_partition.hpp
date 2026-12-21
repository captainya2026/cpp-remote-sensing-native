#pragma once
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <vector>
#include <algorithm>

namespace remote {
class FieldPartition {
    cv::Mat horizontal, vertical;
    std::vector<cv::Rect> cells;
    int margin;
    double support;

    struct Cut { int position=0; double score=0; };
    Cut best(const cv::Mat& lines, bool rows) const {
        int span=rows?lines.cols:lines.rows;
        int length=rows?lines.rows:lines.cols;
        Cut result;
        if(length<2*margin)return result;
        cv::Mat sums;
        cv::reduce(lines,sums,rows?1:0,cv::REDUCE_SUM,CV_32S);
        const int* hits=sums.ptr<int>();
        for(int i=margin;i<=length-margin;++i){
            if(hits[i]<span*support)continue;
            double score=hits[i]+.02*std::min(i,length-i);
            if(score>result.score)result={i,score};
        }
        return result;
    }
    void partition(cv::Rect r,int depth){
        if(depth<24){
            Cut a=best(horizontal(r),true),b=best(vertical(r),false);
            if(a.score>0 && a.score>=b.score){
                partition({r.x,r.y,r.width,a.position},depth+1);
                partition({r.x,r.y+a.position,r.width,r.height-a.position},depth+1);
                return;
            }
            if(b.score>0){
                partition({r.x,r.y,b.position,r.height},depth+1);
                partition({r.x+b.position,r.y,r.width-b.position,r.height},depth+1);
                return;
            }
        }
        cells.push_back(r);
    }
public:
    cv::Mat run(const cv::Mat& image,const cv::Mat& mask,int level){
        if(image.empty()||image.type()!=CV_8UC3||mask.type()!=CV_8U||
           mask.size()!=image.size()||image.total()>16000000||level<0||level>2)
            throw std::invalid_argument("Invalid field inputs");
        cv::Mat labels=cv::Mat::zeros(image.size(),CV_16U);
        if(std::min(image.rows,image.cols)<48||cv::countNonZero(mask)==0)return labels;
        cells.clear();
        margin=level==0?36:level==1?21:13;
        support=level==0?.62:level==1?.46:.40;
        cv::Mat gray;
        cv::cvtColor(image,gray,cv::COLOR_BGR2GRAY);
        auto detector=cv::createLineSegmentDetector(cv::LSD_REFINE_STD,.8,.6,1.,30.);
        std::vector<cv::Vec4f> segments;
        double sx=0,sy=0,total=0;
        for(double scale:{1.,.55}){
            cv::Mat small;
            cv::resize(gray,small,{},scale,scale,cv::INTER_AREA);
            cv::createCLAHE(2.,{8,8})->apply(small,small);
            std::vector<cv::Vec4f> lines;
            detector->detect(small,lines);
            for(auto l:lines){
                l*=float(1./scale);
                double dx=l[2]-l[0],dy=l[3]-l[1],length=std::hypot(dx,dy);
                if(length<margin)continue;
                double angle=4*std::atan2(dy,dx);
                sx+=length*std::cos(angle);
                sy+=length*std::sin(angle);
                total+=length;
                segments.push_back(l);
            }
        }
        if(segments.size()<3||std::hypot(sx,sy)<.28*total)return labels;
        double theta=std::atan2(sy,sx)/4;
        if(std::abs(theta)<.016)theta=0;
        auto center=cv::Point2f(image.cols*.5f,image.rows*.5f);
        auto rotate=cv::getRotationMatrix2D(center,theta*180/CV_PI,1.);
        const double c=std::abs(std::cos(theta)),s=std::abs(std::sin(theta));
        cv::Size extent(int(std::ceil(c*image.cols+s*image.rows)),int(std::ceil(s*image.cols+c*image.rows)));
        if(double(extent.width)*extent.height>32000000)return labels;
        rotate.at<double>(0,2)+=(extent.width-image.cols)*.5;
        rotate.at<double>(1,2)+=(extent.height-image.rows)*.5;
        labels=cv::Mat::zeros(extent,CV_16U);
        auto point=[&](float x,float y){
            return cv::Point(cvRound(x*rotate.at<double>(0,0)+y*rotate.at<double>(0,1)+rotate.at<double>(0,2)),
                             cvRound(x*rotate.at<double>(1,0)+y*rotate.at<double>(1,1)+rotate.at<double>(1,2)));
        };
        horizontal=cv::Mat::zeros(extent,CV_8U);
        vertical=horizontal.clone();
        for(auto l:segments){
            auto p=point(l[0],l[1]),q=point(l[2],l[3]);
            double dx=std::abs(p.x-q.x),dy=std::abs(p.y-q.y);
            if(std::min(dx,dy)>.105*std::max(dx,dy))continue;
            cv::line(dx>dy?horizontal:vertical,p,q,1);
        }
        cv::dilate(horizontal,horizontal,cv::Mat::ones(9,1,CV_8U));
        cv::dilate(vertical,vertical,cv::Mat::ones(1,9,CV_8U));
        cv::Mat crop;
        cv::warpAffine(mask,crop,rotate,extent,cv::INTER_NEAREST);
        const bool farmland=cv::countNonZero(mask)>.25*image.total();
        if(farmland){
            partition({0,0,extent.width,extent.height},0);
        }else{
            cv::Mat groups,stats,centers;
            const int count=cv::connectedComponentsWithStats(crop,groups,stats,centers);
            for(int i=1;i<count;++i){
                const int* bounds=stats.ptr<int>(i);
                if(bounds[cv::CC_STAT_AREA]<margin*margin)continue;
                cv::Rect box(bounds[0],bounds[1],bounds[2],bounds[3]);
                partition(box,0);
            }
        }
        if(cells.size()<2)return cv::Mat::zeros(image.size(),CV_16U);

        horizontal.release();
        vertical.release();
        cv::Mat green(image.size(),CV_8U),vegetated,inside;
        for(int y=0;y<image.rows;++y){
            auto src=image.ptr<cv::Vec3b>(y);
            auto dst=green.ptr<uchar>(y);
            for(int x=0;x<image.cols;++x)dst[x]=2*src[x][1]-src[x][0]-src[x][2]>24?255:0;
        }
        cv::warpAffine(green,vegetated,rotate,extent,cv::INTER_NEAREST);
        cv::warpAffine(cv::Mat::ones(image.size(),CV_8U),inside,rotate,extent,cv::INTER_NEAREST);

        int confirmed=0,review=0;
        for(auto r:cells){
            int valid=cv::countNonZero(inside(r));
            if(valid<.50*r.area()||std::max(r.width,r.height)>10*std::min(r.width,r.height))continue;
            double share=double(cv::countNonZero(crop(r)))/valid;
            double greenShare=double(cv::countNonZero(vegetated(r)))/valid;
            if(share>=.5 && confirmed<32767){
                labels(r).setTo(++confirmed,crop(r));
            }else if(share<.5 && farmland && greenShare>.68 && review<32767){
                labels(r).setTo(32768+(++review),vegetated(r));
            }
        }
        cv::Mat output;
        cv::warpAffine(labels,output,rotate,image.size(),cv::INTER_NEAREST|cv::WARP_INVERSE_MAP);
        return output;
    }
};
}
