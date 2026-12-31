#pragma once
#include <string>
namespace median {
inline bool binaryModel(const std::string& name){
    auto ext=name.substr(name.size()>4?name.size()-4:0);
    return ext==".glb"||ext==".fbx";
}
std::string staticObject(const std::string& name,const std::string& bytes);
}
