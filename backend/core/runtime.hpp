#pragma once
#include <filesystem>
#include <cstdlib>
#include <string>
namespace app {
namespace fs=std::filesystem;
inline fs::path root;
inline bool portable=false;
inline void initialize(const fs::path& exe){
    auto dir=fs::absolute(exe).parent_path();
    portable=fs::exists(dir/"portable.ini");
    root=portable?dir:fs::u8path(REMOTE_WEB_DIR).parent_path();
}
inline fs::path data(){
    if(!portable)if(auto s=std::getenv("REMOTE_SENSING_DATA_DIR"))return fs::u8path(s);
    return root/"data";
}
inline fs::path runtime(){return root/"runtime";}
inline fs::path model(const char* name){return root/"models"/name;}
}
