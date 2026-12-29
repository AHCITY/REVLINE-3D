#pragma once
#include "Library.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace manager {
// Only these names are portable. Theme files cannot name a file or a URL.
struct Typeface { const char *name,*windows,*linuxFile; };
inline constexpr Typeface faces[]={
    {"System","segoeui.ttf","dejavu/DejaVuSans.ttf"},
    {"Mono","consola.ttf","dejavu/DejaVuSansMono.ttf"},
    {"Arial","arial.ttf","msttcorefonts/Arial.ttf"},
    {"Bahnschrift","bahnschrift.ttf",""},
    {"Calibri","calibri.ttf",""},
    {"Candara","Candara.ttf",""},
    {"Carlito","","crosextra/Carlito-Regular.ttf"},
    {"Cascadia Code","CascadiaCode.ttf",""},
    {"Constantia","constan.ttf",""},
    {"Corbel","corbel.ttf",""},
    {"DejaVu Serif","","dejavu/DejaVuSerif.ttf"},
    {"Ebrima","ebrima.ttf",""},
    {"Georgia","georgia.ttf","msttcorefonts/Georgia.ttf"},
    {"Inter","Inter-Regular.ttf","inter/Inter-Regular.ttf"},
    {"JetBrains Mono","JetBrainsMono-Regular.ttf","jetbrains-mono/JetBrainsMono-Regular.ttf"},
    {"Lato","Lato-Regular.ttf","lato/Lato-Regular.ttf"},
    {"Liberation Sans","","liberation2/LiberationSans-Regular.ttf"},
    {"Liberation Serif","","liberation2/LiberationSerif-Regular.ttf"},
    {"Lucida Console","lucon.ttf",""},
    {"Noto Sans","NotoSans-Regular.ttf","noto/NotoSans-Regular.ttf"},
    {"Roboto","Roboto-Regular.ttf","roboto/unhinted/RobotoTTF/Roboto-Regular.ttf"},
    {"Tahoma","tahoma.ttf",""},
    {"Trebuchet MS","trebuc.ttf","msttcorefonts/Trebuchet_MS.ttf"},
    {"Ubuntu","","ubuntu/Ubuntu-R.ttf"},
    {"Verdana","verdana.ttf","msttcorefonts/Verdana.ttf"}
};
inline bool knownFamily(const std::string& name){
    if(name=="Barlow"||name=="Custom")return true;
    for(auto& face:faces)if(face.name==name)return true;
    return false;
}
// Accept only a desktop-installed, standalone TrueType face. Do not pass
// attachments or fonts supplied by packages to the bundled font rasterizer.
inline bool installedFont(const fs::path& path,const std::vector<fs::path>& roots){
    auto raw=path.u8string();
    if(raw.size()>2048||raw.find_first_of("\r\n#")!=raw.npos||raw.find('\0')!=raw.npos||
       !path.is_absolute()||path.lexically_normal()!=path||lower(path.extension().u8string())!=".ttf")
        return false;
    for(auto& root:roots){
        if(!root.is_absolute())continue;
        auto rel=path.lexically_relative(root);
        if(rel.empty()||*rel.begin()==".."||std::distance(rel.begin(),rel.end())>8)continue;
        if(!plain(root,true))continue;
        auto dir=root;
        for(auto& part:rel.parent_path()){
            dir/=part;if(!plain(dir,true))return false;
        }
        return plain(path);
    }
    return false;
}
// Reject truncation, collections and outlines the current backend does not
// support. This is an integrity check on trusted installed files, not a sandbox.
inline bool standaloneTTF(const std::string& b){
    auto word=[&](size_t p)->uint32_t{return uint32_t((unsigned char)b[p])<<8|(unsigned char)b[p+1];};
    auto dword=[&](size_t p)->uint32_t{return word(p)<<16|word(p+2);};
    if(b.size()<1024||b.size()>(8u<<20)||dword(0)!=0x10000)return false;
    unsigned n=word(4);
    if(!n||n>256||12+16*n>b.size())return false;
    std::map<std::string,size_t> mandatory={{"cmap",4},{"head",54},{"hhea",36},{"maxp",6},{"hmtx",4},{"glyf",10},{"loca",4}};
    for(unsigned i=0;i<n;++i){
        size_t p=12+i*16,off=dword(p+8),len=dword(p+12);
        if(off>b.size()||len>b.size()-off)return false;
        auto table=mandatory.find(b.substr(p,4));
        if(table!=mandatory.end()){
            if(len<table->second)return false;
            mandatory.erase(table);
        }
    }
    return mandatory.empty();
}
} // namespace manager
