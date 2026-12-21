#include "bridge.hpp"
#include <httplib.h>
#include <bcrypt.h>
#include "../backend/api/routes.hpp"
#include "../backend/core/runtime.hpp"
void register_desktop(httplib::Server&);
void register_analysis(httplib::Server&);
void register_experiments(httplib::Server&);
namespace desktop{
using namespace std;
static unique_ptr<httplib::Server> server;
static thread worker;
static int port;
static string secret;
Bridge::Bridge(){
 app::root=std::filesystem::u8path(REMOTE_WEB_DIR).parent_path();
 unsigned char data[24];
 if(BCryptGenRandom(nullptr,data,sizeof data,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)throw runtime_error("random");
 for(auto x:data)secret+=to_string(x)+"-";
 server=make_unique<httplib::Server>();
 server->set_pre_routing_handler([](auto& req,auto& res){
   if(req.get_header_value("X-Desktop")!=secret){res.status=403;return httplib::Server::HandlerResponse::Handled;}
   return httplib::Server::HandlerResponse::Unhandled;
 });
 register_routes(*server);register_analysis(*server);register_desktop(*server);register_experiments(*server);
 port=server->bind_to_any_port("127.0.0.1");
 if(port<=0)throw runtime_error("本机服务初始化失败");
 worker=thread([]{server->listen_after_bind();});
 server->wait_until_ready();
}
Bridge::~Bridge(){server->stop();worker.join();server.reset();}
nlohmann::json call(string path,nlohmann::json arg,vector<Part> files){
 httplib::Client client("127.0.0.1",port);client.set_read_timeout(90);
 client.set_default_headers({{"X-Desktop",secret}});
 httplib::UploadFormDataItems items;
 for(auto& f:files)items.push_back({f.name,f.data,f.file,f.file.empty()?"text/plain":"application/octet-stream"});
 auto r=!items.empty()?client.Post(path,items):path.front()=='-'?client.Delete(path.substr(1)):
 client.Post(path,path=="/desk/sample"?arg.get<string>():arg.dump(),"application/json");
 if(!r)throw runtime_error("内部请求未完成");
 if(r->status>=300)throw runtime_error(r->body.empty()?"操作未成功":r->body);
 if(r->body.empty())return nullptr;
 return nlohmann::json::parse(r->body);
}
}