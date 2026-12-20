#pragma once
#include "Library.h"
#include <algorithm>
#include <cctype>

namespace manager {
// Fold punctuation and whitespace once when indexing. Keep UTF-8 bytes intact.
inline std::string searchable(std::string text) {
    size_t out=0;
    bool space=false;
    for(unsigned char c:text){
        if(c<128&&!std::isalnum(c)){space=out!=0;continue;}
        if(space)text[out++]=' ';
        text[out++]=char(c>='A'&&c<='Z'?c+32:c);
        space=false;
    }
    text.resize(out);
    return text;
}
struct Query {
    std::string phrase;
    Names words;
    explicit Query(std::string text):phrase(searchable(std::move(text))){
        for(size_t i=0;i<phrase.size();){
            auto end=phrase.find(' ',i);
            words.emplace_back(phrase.substr(i,end-i));
            if(end==phrase.npos)break;
            i=end+1;
        }
    }
    // Prefer names and stable IDs over tag hits and incidental description text.
    int rank(const std::string& title,const std::string& id,const std::string& meta) const {
        if(phrase.empty())return 0;
        if(title==phrase||id==phrase)return 10000;
        if(title.compare(0,phrase.size(),phrase)==0||id.compare(0,phrase.size(),phrase)==0)return 9000;
        int score=title.find(phrase)!=title.npos?5000:0;
        for(auto& term:words) {
            auto p=title.find(term);
            if(p!=title.npos){score+=(!p||title[p-1]==' ')?80:50;continue;}
            if(id.find(term)!=id.npos){score+=40;continue;}
            p=meta.find(term);
            if(p==meta.npos)return -1;
            score+=(!p||meta[p-1]==' ')?20:5;
        }
        return score;
    }
    int rank(const std::string& title)const {
        return rank(searchable(title),{},{});
    }
};

struct Browser {
    struct Record {std::string id,title,slug,kind,meta;};
    Names ids;
    std::vector<Record> index;
    std::set<std::string> categories,stars;
    std::string previous,lastCategory;
    int sort=0,lastSort=-1;
    bool grid=true,dirty=true,lastFavorites=false,lastActive=false;
    void rebuild(const Library& lib) {
        index.clear();index.reserve(lib.items.size());categories.clear();dirty=true;
        for(auto& [id,p]:lib.items) {
            index.push_back({id,searchable(p.title),searchable(id),p.kind,
                searchable(p.kind+" "+p.author+" "+p.tags+" "+p.summary)});
            categories.insert(p.kind);
        }
        std::stable_sort(index.begin(),index.end(),[](auto& a,auto& b){return a.title<b.title;});
    }
    void filter(const Library& lib,const std::string& query,const std::string& category,bool favorites,bool active) {
        if(!dirty&&query==previous&&lastCategory==category&&lastSort==sort&&
           lastFavorites==favorites&&lastActive==active)return;
        previous=query;lastCategory=category;lastFavorites=favorites;lastActive=active;lastSort=sort;
        dirty=false;ids.clear();
        Query q(query);
        struct Hit {const Record* doc;int rank;};
        std::vector<Hit> matches;
        for(auto& doc:index) {
            if((favorites&&!stars.count(doc.id))||(active&&!lib.enabled(doc.id))) continue;
            if(!category.empty()&&doc.kind!=category)continue;
            if(q.phrase.empty()&&sort==0){ids.push_back(doc.id);continue;}
            int rank=q.rank(doc.title,doc.slug,doc.meta);
            if(rank>=0)matches.push_back({&doc,rank});
        }
        std::stable_sort(matches.begin(),matches.end(),[&](auto& a,auto& b){
            if(a.rank!=b.rank)return a.rank>b.rank;
            if(sort==1)return a.doc->kind<b.doc->kind;
            return sort==2&&a.doc->title>b.doc->title;
        });
        for(auto& hit:matches)ids.push_back(hit.doc->id);
    }
};
} // namespace manager
