#pragma once
#include "Library.h"
#include "Paths.h"
#include <sstream>
#include <array>
#include <algorithm>
#include <cmath>

namespace manager {
// Public theme format is data-only. Never load external fonts, URLs or paths
// from an imported file. Optional typefaces are resolved from a fixed OS list.
struct Theme {
    bool light=false,compact=false,flip=false,wide=false;
    std::string accent="65E7C3",background="101419",font="Barlow";
    Names tabs={"Library","Favorites","Profiles","Workshop","Health","Settings"};
    static float luminance(const std::string& hex) {
        float value=0; int pos=0;
        for(float weight:{.2126f,.7152f,.0722f}) {
            float c=float(std::stoul(hex.substr(pos,2),nullptr,16))/255;
            value+=weight*(c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f));pos+=2;
        }
        return value;
    }
    static Theme parse(std::string text) {
        Theme result;
        std::istringstream file(text);
        std::set<std::string> seen;
        auto color=[](std::string v){
            require(v.size()==6&&v.find_first_not_of("0123456789abcdefABCDEF")==v.npos,"Expected six RGB digits.");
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
        auto a=luminance(result.accent),b=luminance(result.background);
        require(result.light?(b>.8f&&a<.125f):(b<.04f&&a>.4f),"Use a contrasting background and accent.");
        return result;
    }
    std::string encode() const {
        std::ostringstream out;
        out<<"format=1\nlight="<<light<<"\ncompact="<<compact<<"\nright_rail="<<flip<<"\nwide_details="<<wide
           <<"\nfont="<<font<<"\naccent="<<accent<<"\nbackground="<<background<<"\ntabs=";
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
