#pragma once
#include <string>
#include <vector>
#include <json.hpp>
namespace desktop{
struct Part{std::string name,data,file;};
struct Bridge{Bridge();~Bridge();};
nlohmann::json call(std::string route,nlohmann::json arg=nlohmann::json::object(),std::vector<Part> files={});
}