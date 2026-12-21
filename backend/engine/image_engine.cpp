#include "../core/runtime.hpp"
#include <fstream>
#include <opencv2/imgproc.hpp>
#include "image_engine.hpp"
#include <opencv2/dnn.hpp>
#include <opencv2/imgcodecs.hpp>
#include <mutex>
#include <filesystem>
#include <array>
#define NOMINMAX
#include <windows.h>
#include <onnxruntime_c_api.h>

namespace remote {
namespace {
class InferenceSession {
public:
    virtual ~InferenceSession()=default;
    virtual cv::Mat run(const cv::Mat& tensor)=0;
};
class RoadSession final : public InferenceSession {
    const OrtApi* api=nullptr;
    OrtEnv* env=nullptr;
    OrtSession* session=nullptr;
    OrtMemoryInfo* memory=nullptr;
    void check(OrtStatus* status){
        if(!status)return;
        std::string msg=api->GetErrorMessage(status);
        api->ReleaseStatus(status);
        throw std::runtime_error(msg);
    }
    void release(){
        if(session)api->ReleaseSession(session);
        if(memory)api->ReleaseMemoryInfo(memory);
        if(env)api->ReleaseEnv(env);
    }
public:
    RoadSession(){
        auto dll=app::runtime()/"onnxruntime/capi/onnxruntime.dll";
        static HMODULE lib=LoadLibraryExW(dll.c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        auto get=lib?reinterpret_cast<decltype(&OrtGetApiBase)>(GetProcAddress(lib,"OrtGetApiBase")):nullptr;
        if(!get||!(api=get()->GetApi(ORT_API_VERSION)))throw std::runtime_error("缺少 ONNX Runtime 1.19+");
        OrtSessionOptions* opts=nullptr;
        try{
            check(api->CreateEnv(ORT_LOGGING_LEVEL_WARNING,"roads",&env));
            check(api->CreateSessionOptions(&opts));
            check(api->SetIntraOpNumThreads(opts,4));
            check(api->CreateCpuMemoryInfo(OrtArenaAllocator,OrtMemTypeDefault,&memory));
            auto model=app::model("deepness-roads.onnx");
            check(api->CreateSession(env,model.c_str(),opts,&session));
            api->ReleaseSessionOptions(opts);
        }catch(...){if(opts)api->ReleaseSessionOptions(opts);release();throw;}
    }
    ~RoadSession(){release();}
    cv::Mat run(const cv::Mat& input) override{
        if(input.type()!=CV_32F||!input.isContinuous()||input.total()!=3*512*512)
            throw std::invalid_argument("道路模型输入格式无效");
        const int64_t shape[]={1,3,512,512};
        int dims[]={1,2,512,512};
        cv::Mat scores(4,dims,CV_32F);
        OrtValue *in=nullptr,*out=nullptr;
        const char *x="input",*y="output";
        const int64_t target[]={1,2,512,512};
        try{
            check(api->CreateTensorWithDataAsOrtValue(memory,input.data,input.total()*4,shape,4,ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,&in));
            check(api->CreateTensorWithDataAsOrtValue(memory,scores.data,scores.total()*4,target,4,ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,&out));
            const OrtValue* inputs[]={in};
            check(api->Run(session,nullptr,&x,inputs,1,&y,1,&out));
        }catch(...){if(in)api->ReleaseValue(in);if(out)api->ReleaseValue(out);throw;}
        api->ReleaseValue(in);api->ReleaseValue(out);
        return scores;
    }
};
class OpenCvSession final : public InferenceSession {
    std::mutex lock;
    cv::dnn::Net net;
    const char* filename;
public:
    explicit OpenCvSession(const char* path):filename(path){}
    cv::Mat run(const cv::Mat& tensor) override{
        std::lock_guard<std::mutex> guard(lock);
        if(net.empty()){
            std::ifstream in(app::model(filename),std::ios::binary|std::ios::ate);
            if(!in)throw std::runtime_error("模型文件缺失");
            std::vector<uchar> bytes(static_cast<size_t>(in.tellg()));
            in.seekg(0);
            if(!in.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))throw std::runtime_error("模型读取失败");
            net=cv::dnn::readNetFromONNX(bytes);
        }
        net.setInput(tensor);
        return net.forward().clone();
    }
};
InferenceSession& session(Model model){
    switch(model){
        case Model::Road:{static RoadSession roads;return roads;}
        case Model::Building:{static OpenCvSession buildings("panoptes-buildings-v1.onnx");return buildings;}
        case Model::LandCover:{static OpenCvSession land("flair_12cl_resnet34_unet.onnx");return land;}
        case Model::Scene:{static OpenCvSession scene("eurosat-resnet50-opencv.onnx");return scene;}
    }
    throw std::invalid_argument("未知推理类型");
}
}
cv::Mat ImageEngine::forward(Model model,const cv::Mat& tensor){
    return session(model).run(tensor);
}
cv::Mat ImageEngine::clean(cv::Mat mask,int radius,int minimum,int* count){
    if(radius>0){
        auto kernel=cv::getStructuringElement(cv::MORPH_CROSS,{3,3});
        cv::morphologyEx(mask,mask,cv::MORPH_CLOSE,kernel,{-1,-1},radius,cv::BORDER_CONSTANT,cv::Scalar(0));
    }
    cv::Mat labels,stats,centers;
    const int components=cv::connectedComponentsWithStats(mask,labels,stats,centers,8);
    if(count){
        *count=0;
        for(int i=1;i<components;i++)if(stats.at<int>(i,cv::CC_STAT_AREA)>=minimum)++*count;
    }
    for(int i=0;i<mask.rows;i++){
        auto p=mask.ptr<uchar>(i);
        auto row=labels.ptr<int>(i);
        for(int j=0;j<mask.cols;j++)if(p[j]&&stats.at<int>(row[j],cv::CC_STAT_AREA)<minimum)p[j]=0;
    }
    return mask;
}
cv::Mat ImageEngine::decode(const std::string& bytes){
    auto img=cv::imdecode(std::vector<uchar>(bytes.begin(),bytes.end()),cv::IMREAD_COLOR);
    if(img.empty()||img.total()>16000000)throw std::invalid_argument("无法读取影像或影像过大");
    return img;
}
std::string ImageEngine::png(const cv::Mat& img){
    std::vector<uchar> bytes;
    if(!cv::imencode(".png",img,bytes))throw std::runtime_error("编码失败");
    return {bytes.begin(),bytes.end()};
}
namespace {
cv::Mat tileScores(Model model,const cv::Mat& tile){
    bool land=model==Model::LandCover;
    auto input=cv::dnn::blobFromImage(tile,land?1.:1./255,tile.size(),
        land?cv::Scalar(105.08,110.87,101.82):cv::Scalar(),true);
    if(land){
        const float stddev[]={52.17f,45.38f,44.f};
        for(int c=0;c<3;c++){
            cv::Mat plane(tile.size(),CV_32F,input.ptr<float>(0,c));
            plane/=stddev[c];
        }
    }
    auto scores=ImageEngine::forward(model,input);
    if(scores.dims!=4||scores.size[1]<(land?12:2)||scores.size[2]!=512||
       scores.size[3]!=512||scores.type()!=CV_32F)
        throw std::runtime_error("模型输出尺寸异常");
    return scores;
}

cv::Mat probability(Model model,const cv::Mat& tile){
    auto scores=tileScores(model,tile);
    auto plane=[&](int c){return cv::Mat(tile.size(),CV_32F,scores.ptr<float>(0,c));};
    if(model==Model::Road)return plane(1).clone();
    int channels=model==Model::LandCover?12:2;
    auto peak=plane(0).clone();
    for(int c=1;c<channels;c++)cv::max(peak,plane(c),peak);
    cv::Mat sum=cv::Mat::zeros(tile.size(),CV_32F),positive=sum.clone(),p;
    for(int c=0;c<channels;c++){
        cv::exp(plane(c)-peak,p);
        sum+=p;
        if(model==Model::LandCover?c>=10:c==1)positive+=p;
    }
    return positive/sum;
}

std::vector<int> origins(int length){
    if(length<=512)return {0};
    int steps=(length-512+415)/416;
    std::vector<int> result;
    for(int j=0;j<=steps;j++)result.push_back(int(int64_t(j)*(length-512)/steps));
    return result;
}

cv::Mat blendTiles(Model model,const cv::Mat& image){
    int top=std::max(0,512-image.rows)/2,left=std::max(0,512-image.cols)/2;
    cv::Mat src;
    cv::copyMakeBorder(image,src,top,std::max(0,512-image.rows)-top,
        left,std::max(0,512-image.cols)-left,cv::BORDER_REFLECT_101);
    cv::Mat total=cv::Mat::zeros(src.size(),CV_32F),weight=total.clone();
    cv::Mat edge(1,512,CV_32F);
    for(int i=0;i<512;i++)edge.at<float>(0,i)=std::min({i+1,512-i,80})/80.f;
    cv::Mat window=edge.t()*edge;
    for(int y:origins(src.rows))for(int x:origins(src.cols)){
        cv::Rect area(x,y,512,512);
        auto p=probability(model,src(area));
        total(area)+=p.mul(window);
        weight(area)+=window;
    }
    cv::divide(total,weight,total);
    return total(cv::Rect(left,top,image.cols,image.rows));
}

cv::Mat fused(Model model,const cv::Mat& image){
    auto first=blendTiles(model,image);
    if(model==Model::Building||image.total()>4000000)return first;
    cv::Mat second;
    if(model==Model::LandCover){
        cv::Mat zoom;
        double scale=4./3.;
        cv::resize(image,zoom,{},scale,scale,cv::INTER_CUBIC);
        auto fine=blendTiles(model,zoom);
        cv::resize(fine,second,image.size(),0,0,cv::INTER_AREA);
    }else{
        cv::Mat flipped;
        cv::flip(image,flipped,1);
        auto mirrored=blendTiles(model,flipped);
        cv::flip(mirrored,second,1);
    }
    if(model==Model::LandCover){
        cv::Mat strong,weak;
        cv::max(first,second,strong);
        cv::min(first,second,weak);
        cv::addWeighted(strong,.65,weak,.35,0,first);
    }else cv::addWeighted(first,.5,second,.5,0,first);
    return first;
}
}

cv::Mat ImageEngine::cropProbability(const cv::Mat& image){
    return fused(Model::LandCover,image);
}

cv::Mat ImageEngine::segment(Model model,const cv::Mat& bgr){
    if(model==Model::Building)return fused(model,bgr)>.5f;
    if(model==Model::Road){
        auto p=fused(model,bgr);
        cv::Mat seeds=p>.5f,weak=p>.35f;
        for(int i=0;i<2;++i){
            cv::dilate(seeds,seeds,cv::Mat());
            seeds&=weak;
        }
        return clean(seeds,0,11);
    }
    if(model!=Model::LandCover)throw std::invalid_argument("不支持该分割模型");
    cv::Mat padded,mask(bgr.size(),CV_8U);
    bool single=bgr.size()==cv::Size(512,512);
    if(single)padded=bgr;
    else cv::copyMakeBorder(bgr,padded,32,512,32,512,cv::BORDER_REFLECT_101);
    int step=single?512:448,offset=single?0:32;
    for(int y=0;y<bgr.rows;y+=step)for(int x=0;x<bgr.cols;x+=step){
        auto tile=padded(cv::Rect(x,y,512,512));
        auto scores=tileScores(model,tile);
        cv::Mat classes=cv::Mat::zeros(tile.size(),CV_8U);
        cv::Mat best(tile.size(),CV_32F,scores.ptr<float>(0,0));
        for(int c=1;c<12;c++){
            cv::Mat plane(tile.size(),CV_32F,scores.ptr<float>(0,c));
            cv::Mat higher=plane>best;
            classes.setTo(c,higher);
            plane.copyTo(best,higher);
        }
        cv::Rect dest(x,y,std::min(step,bgr.cols-x),std::min(step,bgr.rows-y));
        classes(cv::Rect(offset,offset,dest.width,dest.height)).copyTo(mask(dest));
    }
    return mask;
}
}
