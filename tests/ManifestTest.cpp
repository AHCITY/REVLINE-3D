#include "Manifest.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {
using namespace median;
using Catalog=std::map<std::string,Manifest>;
using Names=std::vector<std::string>;

template<class Task>
void fails(Task test,const std::string& reason={}) {
    try { test(); }
    catch(const std::runtime_error& e) {
        if(reason.empty()||std::string(e.what()).find(reason)!=std::string::npos) return;
        throw;
    }
    throw std::runtime_error("Expected failure: "+reason);
}
Manifest make(const std::string& id,const std::string& rows="",const std::string& version="1.0.0") {
    return parseManifest("api=2\nid="+id+"\nversion="+version+"\n"+rows);
}
void schema() {
    auto legacy=parseManifest("\xef\xbb\xbf# v1\r\napi=1\r\nid=legacy\r\nversion=1.0\r\nx.min_version=1.8.0\r\naccent=112233\r\n");
    assert(!legacy.gameplay&&legacy.entries.size()==5&&legacy.claims.count("accent"));
    auto weather=make("wet","game=>=2.0.0 <3.0.0\nrain=1\ncapabilities=weather");
    assert(weather.gameplay&&weather.capabilities.count("weather"));
    assert(synchronizedKey("traffic_density")&&synchronizedKey("traffic_speed")&&synchronizedKey("night"));
    assert(synchronizedKey("vehicle.brakes")&&synchronizedKey("traffic.5")&&synchronizedKey("prop"));
    assert(!synchronizedKey("accent")&&!synchronizedKey("sky")&&!synchronizedKey("x.description"));
    fails([]{parseManifest("api=9\nid=x\nversion=1");},"Unsupported API");
    fails([]{parseManifest("api=1\nid=x\nversion=1\noptional=base");},"API 2");
    fails([]{parseManifest("api=1\nid=x\nversion=1\nx.min_version=1.8");});
    fails([]{parseManifest(std::string(maxManifestBytes+1,'#'));});
    for(auto id:{"../test","reserved:file","nul.txt","file/alias","aux","enabled.txt","com2.foo","UPPER"})
        fails([&]{make(id);});
    for(auto row:{"version=3.1.1","other=bad","capabilities=scripts","vehicle.power=1.1\ncapabilities=physics",
                  "x.min_version=4.0.0","game=>3.0.0","game=~2.0.0","game=>2..1","requires=x","requires=a,",
                  "requires=b@","requires=a\noptional=a","overrides=not.required","capabilities=hud\npower=1",
                  "power=1","traffic.00=x","traffic.0.0=x","traffic.6=x","traffic.0=x\ntraffic.0=y"})
        fails([&]{make("x",row);});
}
void versions() {
    for(auto version:{"01.0.0","v1.2.3","1.0","1.0.0-","1.0.0-a.10.","1.0.0-01","1.0.0+a..b","1.0.0++b"})
        fails([&]{make("versioned","",version);});
    Names ordered={"1.0.0-alpha","1.0.0-alpha.1","1.0.0-alpha.9","1.0.0-alpha.10",
                   "1.0.0-alpha.beta","1.0.0-beta","1.0.0-beta.2","1.0.0-beta.11","1.0.0-rc.1","1.0.0",
                   "1.999999999999999999999999999999.0","2.0.0"};
    for(std::size_t i=1;i<ordered.size();++i) {
        auto gate=make("gate","requires=base@>"+ordered[i-1]+" <="+ordered[i]);
        Catalog all{{"gate",gate},{"base",make("base","",ordered[i])}};
        assert((resolveManifests(all,{"gate"})==Names{"base","gate"}));
        all["base"]=make("base","",ordered[i-1]);
        fails([&]{resolveManifests(all,{"gate"});},"needs base");
    }
    Catalog all{{"gate",make("gate","requires=base@=1.0.0+other")},{"base",make("base","","1.0.0+build.001")}};
    assert(resolveManifests(all,{"gate"}).size()==2);
    all["base"]=parseManifest("api=1\nid=base\nversion=1.0");
    assert(resolveManifests(all,{"gate"}).size()==2);
}
void graph() {
    Catalog all;
    all["addon"]=make("addon","requires=core@>=1.0.0 <2.0.0\noptional=sound@>=1.1.0");
    all["core"]=make("core");
    all["sound"]=make("sound");
    assert((resolveManifests(all,{"addon"})==Names{"core","addon"}));
    fails([&]{resolveManifests(all,{"sound","addon"});},"needs sound");
    all["sound"]=make("sound","","1.1.0");
    all["extra"]=make("extra","component_of=core");
    Names ids={"addon","core","extra","sound"};
    const Names expected={"core","sound","addon","extra"};
    do { assert(resolveManifests(all,ids)==expected); } while(std::next_permutation(ids.begin(),ids.end()));
    assert((resolveManifests(all,{"extra"})==Names{"core","extra"}));
    all["core"]=make("core","optional=addon");
    fails([&]{resolveManifests(all,{"addon"});},"addon -> core -> addon");
    all.erase("core");
    fails([&]{resolveManifests(all,{"addon"});},"requires core");
    all.clear();
    ids.clear();
    for(std::size_t i=0;i<=maxActivePackages;++i) {
        auto id="m"+std::to_string(i);
        all[id]=make(id,i?"requires=m"+std::to_string(i-1):"");
        ids.push_back(id);
    }
    assert(resolveManifests(all,{ids[maxActivePackages-1]}).size()==maxActivePackages);
    fails([&]{resolveManifests(all,{ids.back()});},"budget");
}
void claims() {
    const std::string change="power=1\ncapabilities=physics\n";
    Catalog all{{"a",make("a",change)},{"b",make("b",change)}};
    fails([&]{resolveManifests(all,{"b","a"});},"both change power");
    all["b"]=make("b",change+"requires=a\noverrides=a");
    assert((resolveManifests(all,{"b"})==Names{"a","b"}));
    all["c"]=make("c",change+"requires=a\noverrides=a");
    fails([&]{resolveManifests(all,{"b","c"});},"both change power");
    all["c"]=make("c",change+"requires=b\noverrides=b");
    assert((resolveManifests(all,{"c"})==Names{"a","b","c"}));
    all["a"]=make("a","variant_group=roads");
    all["b"]=make("b","variant_group=roads");
    fails([&]{resolveManifests(all,{"a","b"});},"one variant");
    all["a"]=make("a","conflicts=b@<2.0.0");
    fails([&]{resolveManifests(all,{"a","b"});},"conflicts");
    all["b"]=make("b","","2.0.0");
    assert(resolveManifests(all,{"a","b"}).size()==2);
    // Raw model, prop and widget values are checked later by Content.cpp.
    for(auto id:{"a","b"}) all[id]=make(id,"car=model\nvehicle.grip=1.1\nwidget=a\nwidget=b\nprop=a\ncapabilities=vehicle,physics,hud,environment");
    assert(resolveManifests(all,{"a","b"}).size()==2);
    all["a"]=make("a","stage=a\nstage=b\ncapabilities=map");
    all["b"]=make("b","route=road\ncapabilities=map");
    assert(resolveManifests(all,{"a","b"}).size()==2);
    all["b"]=make("b","stage=b\ncapabilities=map");
    fails([&]{resolveManifests(all,{"a","b"});},"both change stage");
}
}
int main() {
    schema();
    versions();
    graph();
    claims();
    std::cout<<"PASS shared manifest, SemVer, dependency graph and claim resolution\n";
}
