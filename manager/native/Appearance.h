#pragma once
#include "Library.h"
#include "Paths.h"
#include <sstream>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>

namespace manager {
// Public theme format is data-only. Never load external fonts, URLs or paths
// from an imported file. Optional typefaces are resolved from a fixed OS list.
struct Accent {
    const char *name,*dark,*light;
    const char* forMode(bool day)const{return day?light:dark;}
};
inline constexpr Accent accents[]={
    {"Revline","FFA34D","9C4100"},{"Copper","FF9673","A63616"},
    {"Rose","FF9CA8","9B2446"},{"Iris","BEB0FF","6236AB"},
    {"Sky","7DBFFF","1754AB"},{"Mint","65E7C3","006756"},
    {"Lime","C2E77C","416209"}
};
struct Theme {
    bool light=false,compact=false,flip=false,wide=false;
    std::string accent=accents[0].dark,background="111113",font="Barlow";
    std::string alternateAccent,alternateBackground;
    Names tabs={"Library","Favorites","Profiles","Workshop","Health","Settings"};
    static float luminance(const std::string& hex) {
        float value=0; int pos=0;
        for(float weight:{.2126f,.7152f,.0722f}) {
            float c=float(std::stoul(hex.substr(pos,2),nullptr,16))/255;
            value+=weight*(c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f));pos+=2;
        }
        return value;
    }
    static std::string hex(unsigned r,unsigned g,unsigned b) {
        char out[7];std::snprintf(out,sizeof out,"%02X%02X%02X",r&255,g&255,b&255);
        return out;
    }
    // Preserve hue when switching a custom accent between dark and light surfaces.
    static std::string tone(const std::string& base,bool day) {
        for(auto& a:accents)if(base==a.dark||base==a.light)return a.forMode(day);
        unsigned rgb=std::stoul(base,nullptr,16);
        for(int i=0;i<=100;++i){
            auto channel=[&](int shift){return ((((rgb>>shift)&255)*(100-i)+(day?0:255)*i)+50)/100;};
            auto value=hex(channel(16),channel(8),channel(0));
            if(day?luminance(value)<.12f:luminance(value)>.42f)return value;
        }
        return accents[0].forMode(day);
    }
    void selectAccent(const std::string& value) {
        accent=value;
        alternateAccent.clear();
    }
    std::string accentFor(bool day) const {
        if(day==light)return accent;
        return alternateAccent.empty()?tone(accent,day):alternateAccent;
    }
    void mode(bool day) {
        if(light==day)return;
        // Repeated dark/light conversions would progressively wash out custom colours.
        auto next=accentFor(day);
        alternateAccent=tone(next,light)==accent?"":accent;
        accent=next;
        auto base=alternateBackground.empty()?std::string(day?"F5F5F6":"111113"):alternateBackground;
        alternateBackground=background==(light?"F5F5F6":"111113")?"":background;
        background=base;
        light=day;
    }
    static Theme parse(std::string text) {
        Theme result;
        std::istringstream file(text);
        std::set<std::string> seen;
        auto color=[](std::string v){
            require(v.size()==6&&v.find_first_not_of("0123456789abcdefABCDEF")==v.npos,"Expected six RGB digits.");
            for(char& c:v)c=char(std::toupper(static_cast<unsigned char>(c)));
            return v;
        };
        for(std::string row;std::getline(file,row);) {
            if(!row.empty()&&row.back()=='\r') row.pop_back();
            if(row.empty()||row.front()=='#') continue;
            auto eq=row.find('=');
            auto key=row.substr(0,eq),value=row.substr(eq+1);
            require(eq!=row.npos&&seen.insert(key).second,"Invalid theme declaration.");
            auto flag=[&](){require(value=="0"||value=="1","Expected 0 or 1.");return value=="1";};
            if(key=="format") require(value=="1","Unsupported theme format.");
            else if(key=="light") result.light=flag();
            else if(key=="compact") result.compact=flag();
            else if(key=="right_rail") result.flip=flag();
            else if(key=="wide_details") result.wide=flag();
            else if(key=="accent") result.accent=color(value);
            else if(key=="background") result.background=color(value);
            else if(key=="alternate_accent") result.alternateAccent=color(value);
            else if(key=="alternate_background") result.alternateBackground=color(value);
            else if(key=="font") {
                require(value=="Barlow"||value=="System"||value=="Mono","Unknown font family.");
                result.font=value;
            } else if(key=="tabs") {
                Names order;
                std::istringstream list(value);
                for(std::string tab;std::getline(list,tab,',');) order.push_back(tab);
                require(std::is_permutation(order.begin(),order.end(),result.tabs.begin(),result.tabs.end()),"Each tab must appear once.");
                result.tabs=order;
            } else throw std::runtime_error("Unknown theme property.");
        }
        require(seen.count("format"),"Missing theme version.");
        if(result.light&&!seen.count("accent")) result.accent=accents[0].light;
        if(result.light&&!seen.count("background")) result.background="F5F5F6";
        if(!result.alternateAccent.empty()) {
            auto value=luminance(result.alternateAccent);
            require(result.light?value>.4f:value<.125f,"Invalid opposite-mode accent.");
        }
        if(!result.alternateBackground.empty()) {
            auto value=luminance(result.alternateBackground);
            require(result.light?value<.04f:value>.8f,"Invalid opposite-mode background.");
        }
        auto a=luminance(result.accent),b=luminance(result.background);
        require(result.light?(b>.8f&&a<.125f):(b<.04f&&a>.4f),"Use a contrasting background and accent.");
        return result;
    }
    std::string encode() const {
        std::ostringstream out;
        out<<"format=1\nlight="<<light<<"\ncompact="<<compact<<"\nright_rail="<<flip<<"\nwide_details="<<wide
           <<"\nfont="<<font<<"\naccent="<<accent<<"\nbackground="<<background;
        if(!alternateAccent.empty())out<<"\nalternate_accent="<<alternateAccent;
        if(!alternateBackground.empty())out<<"\nalternate_background="<<alternateBackground;
        out<<"\ntabs=";
        for(size_t i=0;i<tabs.size();++i)out<<(i?",":"")<<tabs[i];
        return out.str()+"\n";
    }
};

inline void savePreference(const Library& lib,const std::string& name,const std::string& value) {
    auto dest=lib.home/name;
    require(!fs::exists(dest)||plain(dest),"Invalid preference path.");
    Temporary temp(lib.home);
    write(temp.dir/"save",value);
    require(median::replaceFile(temp.dir/"save",dest),"Could not save preferences.");
}

struct Browser {
    Names ids;
    std::map<std::string,std::string> index;
    std::set<std::string> categories,stars;
    std::string previous;
    int sort=0;
    bool grid=true,dirty=true;
    void rebuild(const Library& lib) {
        index.clear();categories.clear();dirty=true;
        for(auto& [id,p]:lib.items) {
            index.emplace(id,lower(p.title+" "+id+" "+p.kind+" "+p.author+" "+p.tags+" "+p.summary));
            categories.insert(p.kind);
        }
    }
    void filter(const Library& lib,std::string query,const std::string& category,bool favorites,bool active) {
        query=lower(query);
        if(query==previous&&!dirty)return;
        previous=query;dirty=false;ids.clear();
        for(auto& [id,keywords]:index) {
            if((favorites&&!stars.count(id))||(active&&!lib.enabled(id))) continue;
            if(!category.empty()&&lib.items.at(id).kind!=category)continue;
            if(keywords.find(query)!=std::string::npos)ids.push_back(id);
        }
        std::stable_sort(ids.begin(),ids.end(),[&](auto& a,auto& b){
            auto& x=lib.items.at(a);auto& y=lib.items.at(b);
            if(sort==1&&x.kind!=y.kind)return x.kind<y.kind;
            if(sort==2)return x.title>y.title;
            return x.title<y.title;
        });
    }
};
} // namespace manager
