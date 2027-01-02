#include "Manifest.h"
#include "StaticMesh.h"
#include <algorithm>
#include <array>
#include <functional>
#include <sstream>
#include <stdexcept>

namespace median {
namespace {
using Names=std::vector<std::string>;
using Refs=std::map<std::string,const Manifest*>;

void check(bool ok,const std::string& message) {
    if(!ok) throw std::runtime_error(message);
}
std::string clean(const std::string& s) {
    auto first=s.find_first_not_of(" \t\r");
    return first==s.npos?"":s.substr(first,s.find_last_not_of(" \t\r")-first+1);
}
Names parts(const std::string& s,char sep,bool trim=false) {
    Names result;
    std::size_t start=0;
    for(;;) {
        auto end=s.find(sep,start);
        auto part=s.substr(start,end-start);
        result.push_back(trim?clean(part):part);
        if(end==s.npos) return result;
        start=end+1;
    }
}
bool begins(const std::string& s,const char* prefix) { return s.rfind(prefix,0)==0; }
bool token(const std::string& s) {
    return !s.empty()&&s.size()<=64&&s.back()!='.'&&s.find_first_of(".-_")!=0&&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==s.npos;
}
void checkId(const std::string& id) {
    auto base=id.substr(0,id.find('.'));
    check(token(id)&&id!="enabled.txt"&&base!="nul"&&base!="con"&&base!="aux"&&base!="prn"&&
          !(base.size()==4&&(begins(base,"com")||begins(base,"lpt"))&&base[3]>='0'&&base[3]<='9'),
          "Invalid or reserved package ID '"+id+"'.");
}

bool numeric(const std::string& s) {
    return !s.empty()&&s.find_first_not_of("0123456789")==s.npos;
}
int compareNumber(const std::string& a,const std::string& b) {
    if(a.size()!=b.size()) return a.size()<b.size()?-1:1;
    return a.compare(b);
}

// Compare validated decimal strings directly so SemVer components cannot overflow.
// Metadata after '+' identifies a build but never changes precedence.
struct Version {
    Names core,pre;
    explicit Version(std::string s,bool legacy=false) {
        const auto error="Invalid semantic version '"+s+"'. Expected major.minor.patch.";
        check(!s.empty()&&s.size()<=64,error);
        const auto suffix=[&](char separator) {
            auto index=s.find(separator);
            if(index==s.npos) return Names{};
            auto ids=parts(s.substr(index+1),'.');
            s.resize(index);
            for(auto& id:ids)
                check(!id.empty()&&id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")==id.npos,error);
            return ids;
        };
        suffix('+');
        pre=suffix('-');
        for(auto& id:pre) check(!numeric(id)||id.size()==1||id[0]!='0',error);
        core=parts(s,'.');
        if(legacy&&core.size()<3) core.resize(3,"0");
        check(core.size()==3,error);
        for(auto& n:core) {
            check(numeric(n),error);
            if(legacy) {
                auto pos=n.find_first_not_of('0');
                n=pos==n.npos?"0":n.substr(pos);
            }
            check(n.size()==1||n[0]!='0',error);
        }
    }
    int compare(const Version& b) const {
        for(std::size_t i=0;i<3;i++)
            if(auto cmp=compareNumber(core[i],b.core[i])) return cmp;
        if(pre.empty()!=b.pre.empty()) return pre.empty()?1:-1;
        for(std::size_t i=0;i<std::min(pre.size(),b.pre.size());++i) {
            const auto& aText=pre[i];
            const auto& bText=b.pre[i];
            const bool an=numeric(aText),bn=numeric(bText);
            if(an!=bn) return an?-1:1;
            if(auto cmp=an?compareNumber(aText,bText):aText.compare(bText)) return cmp;
        }
        return (pre.size()>b.pre.size())-(pre.size()<b.pre.size());
    }
};

// A range is the intersection of whitespace-separated comparators. A null
// version checks the syntax even if an optional dependency is not installed.
bool matches(const std::string& range,const Version* actual) {
    std::istringstream stream(range);
    std::string word;
    bool satisfied=true,any=false;
    while(stream>>word) {
        any=true;
        const auto i=word.find_first_not_of("=<>");
        auto op=word.substr(0,i);
        check(i!=word.npos&&(op.empty()||op=="="||op==">="||op==">"||op=="<="||op=="<"),
              "Invalid version comparator '"+word+"'.");
        Version boundary(word.substr(i));
        if(actual) {
            int cmp=actual->compare(boundary);
            satisfied&=op==">="?cmp>=0:op==">"?cmp>0:op=="<="?cmp<=0:op=="<"?cmp<0:cmp==0;
        }
    }
    check(any,"Missing version range.");
    return satisfied;
}
bool accepts(const Requirement& requirement,const Manifest& installed) {
    if(requirement.range.empty()) return true;
    Version version(installed.version,installed.api==1);
    return matches(requirement.range,&version);
}
const std::set<std::string> tuning={"power","brakes","grip","steering","drag","wet_loss"};
const std::set<std::string> cockpit={"finish.steering_obj","finish.dash_item","finish.shifter",
    "finish.glass_plane","finish.blades","finish.glass_fx","finish.wheel_offset","finish.clutch","finish.brake","finish.accelerator","finish.passenger","finish.panel","finish.interior","finish.object","finish.console","finish.lever","finish.handbrake","finish.wipers","finish.pedals","finish.glass_tint","finish.mirrors"};
const std::map<std::string,std::string> domains={
    {"player","vehicle"},{"car","vehicle"},
    {"traffic_density","traffic"},{"traffic_speed","traffic"},
    {"map.hide","map"},{"map.lamps","map"},{"render.garage","graphics"},{"render.studio","graphics"},{"render.camera","graphics"},{"render.camera_fx","graphics"},{"render.garage_ui","graphics"},{"render.emitter","graphics"},{"render.paint","graphics"},{"render.floor","graphics"},{"render.surface","graphics"},{"render.layer","graphics"},{"render.particles","graphics"},{"render.image","graphics"},{"render.home_item","graphics"},{"render.on","graphics"},{"render.track","graphics"},{"render.idle","graphics"},{"render.garage_item","graphics"},{"render.garage_shot","graphics"},{"render.stars","graphics"},{"render.skybox","graphics"},{"render.skyday","graphics"},{"render.skylife","graphics"},{"map.scenery","map"},{"road.surface","map"},{"traffic_flow","traffic"},{"road.markings","environment"},
    {"route","map"},{"spacing","map"},{"stage","map"},{"stage_length","map"},
    {"rain","weather"},{"night","weather"},
    {"prop","environment"},{"sky","environment"},{"asphalt","environment"},
    {"foliage","environment"},{"trees","environment"},
    {"fps_limit","performance"},{"draw_scale","performance"},
    {"render.sky","graphics"},{"render.weather","graphics"},{"hud.mirror","hud"},{"render.material","graphics"},{"render.light","graphics"},{"render.grade","graphics"},
    {"mode.timed","mode"},{"challenge","physics"},{"manager.readout","manager"},{"manager.decal_size","manager"},{"element","hud"},{"hud_mode","hud"},{"audio.engine","audio"},{"audio.traffic","audio"},
    {"audio.environment","audio"},{"audio.ui","audio"},{"widget","hud"},{"accent","hud"},{"redline","hud"},{"dial_scale","hud"},
    {"dial_side","hud"},{"hide_dial","hud"},{"hide_score","hud"},{"hide_status","hud"}
};
std::string domain(const std::string& key) {
    if(key=="finish.tandem"||key=="finish.chase_camera"||key=="finish.cabin_camera"||key=="finish.hood_camera"||key=="finish.bumper_camera")return "vehicle";
    if(begins(key,"finish.part.")||begins(key,"finish.socket.")||key=="finish.wheel_mesh")return "vehicle";
    if(cockpit.count(key))return "vehicle";
    if(tuning.count(key)||(begins(key,"vehicle.")&&tuning.count(key.substr(8)))) return "physics";
    if(begins(key,"finish.")||begins(key,"fleet.")) {
        const bool fleet=begins(key,"fleet.");
        if(fleet) check(key.size()>8&&key[6]>='0'&&key[6]<='5'&&key[7]=='.',
                        "Use fleet.0 through fleet.5 followed by a vehicle property.");
        const auto name=key.substr(fleet?8:7);
        if(fleet&&name=="tandem")return "vehicle";
        if(name=="contact") return "physics";
        if(name=="trim"||name=="rims"||name=="headlamp"||name=="taillamp"||
           name=="underglow"||name=="rim_color"||name=="stance"||name=="tire_width"||
           name=="camber"||name=="front_lamp_y"||name=="front_lamp_z"||name=="rear_lamp_y"||name=="rear_lamp_z"||name=="lamp_offset"||name=="lamp_width"||name=="lamp_height"||name=="lamp_shape")
            return "vehicle";
        if(!fleet&&(name=="cabin"||name=="steering"||name=="cluster"||name=="accessory"||
           name=="dash"||name=="upholstery"||name=="wheel"||name=="stitch"||
           name=="instruments"||name=="ambient")) return "vehicle";
        return "";
    }
    if(begins(key,"traffic.")) {
        check(key.size()==9&&key[8]>='0'&&key[8]<='5',"Traffic targets must be traffic.0 through traffic.5.");
        return "vehicle";
    }
    auto i=domains.find(key);
    return i==domains.end()?"":i->second;
}
const std::set<std::string> meta={
    "api","id","version","name","author","license","requires"
};
const std::set<std::string> extensions={
    "game","optional","conflicts","overrides","capabilities","variant_group","component_of",
    "budget.triangles","budget.mesh_bytes"
};
std::vector<Requirement> dependencies(const std::string& s,const Manifest& m) {
    std::vector<Requirement> result;
    std::set<std::string> seen;
    for(auto& text:parts(s,',',true)) {
        auto at=text.find('@');
        Requirement r{clean(text.substr(0,at)),{}};
        checkId(r.id);
        check(r.id!=m.id,"Self-dependency or incompatibility in "+m.id+".");
        if(at!=text.npos) {
            check(m.api>=2,"Dependency ranges require API 2.");
            r.range=clean(text.substr(at+1));
            matches(r.range,nullptr);
        }
        if(seen.insert(r.id).second) result.push_back(std::move(r));
        else check(m.api==1,"Duplicate dependency declaration for "+r.id+".");
    }
    return result;
}
bool contains(const std::vector<Requirement>& reqs,const std::string& id) {
    return std::any_of(reqs.begin(),reqs.end(),[&](const Requirement& r){return r.id==id;});
}
} // namespace

std::string cockpitAsset(const std::string& key,const std::string& value) {
    if(key=="finish.wheel_mesh")return value;
    if(begins(key,"finish.part.")){
        auto a=parts(value,',',true);
        check(a.size()==2,"Body parts need filename,scale.");
        return a[0];
    }
    if(key=="finish.passenger")return value;
    if(key=="finish.clutch"||key=="finish.brake"||key=="finish.accelerator"){
        auto a=parts(value,',',true);
        check(a.size()==1||a.size()==5,"Expected pedal source[,dx,dy,dz,scale]");
        return a[0]=="off"||a[0]=="stock"?"":a[0];
    }
    if(key=="finish.wipers")return value=="off"||value=="beam"||value=="frame"?"":value;
    if(key=="finish.object"||key=="finish.console"||key=="finish.lever"||key=="finish.handbrake"){
        if(key!="finish.object"&&value=="off")return "";
        auto a=parts(value,',',true);
        check(a.size()==9,"finish.object needs file,x,y,z,scale,pitch,yaw,roll,color");
        return a.front();
    }
    if(key=="finish.steering_obj")return value;
    if(key=="finish.dash_item"){
        const auto a=parts(value,',',true);
        check(a.size()==8,"finish.dash_item expects type,source,x,y,z,scale,yaw,RRGGBB.");
        if(a[0]=="prop")return a[1];
    }
    return {};
}

bool synchronizedKey(const std::string& key) {
    auto category=domain(key);
    return key=="mode.timed"||key=="prop"||category=="vehicle"||category=="traffic"||category=="map"||
        category=="physics"||category=="weather";
}

Manifest parseManifest(const std::string& text) {
    check(text.size()<=maxManifestBytes&&text.find('\0')==text.npos,"Oversized or invalid mod.ini.");
    Manifest m;
    std::map<std::string,std::string> fields;
    std::istringstream input(begins(text,"\xef\xbb\xbf")?text.substr(3):text);
    std::string line;
    while(std::getline(input,line)) {
        line=clean(line);
        if(line.empty()||line[0]=='#'||line[0]==';') continue;
        auto eq=line.find('=');
        check(eq!=line.npos&&line.size()<=4096,"Malformed or oversized manifest line.");
        auto key=clean(line.substr(0,eq)),value=clean(line.substr(eq+1));
        check(!key.empty()&&!value.empty(),"Missing manifest key or value.");
        if(key!="map.hide"&&key!="prop"&&key!="widget"&&key!="element"&&key!="stage"&&key!="render.emitter"&&key!="render.paint"&&key!="render.layer"&&key!="render.image"&&key!="render.home_item"&&key!="render.on"&&key!="render.track"&&key!="render.garage_item"&&key!="render.garage_shot"&&key!="finish.dash_item"&&key!="finish.object"&&key!="finish.panel")
            check(fields.emplace(key,value).second,"Repeated declaration '"+key+"'.");
        m.entries.emplace_back(std::move(key),std::move(value));
    }
    const auto api=fields["api"];
    check(api=="1"||api=="2"||api=="3","Unsupported API '"+api+"'. Use API 1, 2 or 3, or update Revline.");
    m.api=api[0]-'0';
    m.id=fields["id"];
    checkId(m.id);
    m.version=fields["version"];
    if(m.api==1) check(token(m.version),"Invalid API 1 version.");
    else (void)Version(m.version);

    const Version engine(std::to_string(REV_MAJOR)+"."+std::to_string(REV_MINOR)+"."+std::to_string(REV_PATCH));
    std::set<std::string> declared;
    const bool car=fields.count("car"),player=fields.count("player");
    check(!fields.count("finish.steering_obj")||!fields.count("finish.steering"),
          "Choose either finish.steering or finish.steering_obj.");
    unsigned int dashItems=0,bodyMounts=0;
    for(auto& [key,value]:m.entries) {
        if(key=="x.min_version") {
            auto nums=parts(value,'.');
            check(nums.size()==3,"x.min_version must be major.minor.patch.");
            for(auto& n:nums)
                check(numeric(n)&&n.size()<=5&&std::stoul(n)<=65535,"Invalid x.min_version.");
            check(engine.compare(Version(value,true))>=0,"Requires Revline "+value+" or later.");
        }
        if(begins(key,"x.")) continue;
        if(key=="requires") m.required=dependencies(value,m);
        if(meta.count(key)) continue;
        if(extensions.count(key)) {
            check(m.api>=2,key+" requires API 2.");
            if(key=="game") {
                m.game=value;
                check(matches(value,&engine),m.id+" requires Revline "+value+".");
            } else if(key=="optional") m.optional=dependencies(value,m);
            else if(key=="conflicts") m.conflicts=dependencies(value,m);
            else if(key=="overrides") {
                for(auto& id:parts(value,',',true)) {
                    checkId(id);
                    check(m.overrides.insert(id).second,"Repeated override '"+id+"'.");
                }
            } else if(key=="capabilities") {
                for(auto& name:parts(value,',',true))
                    check(declared.insert(name).second,"Repeated capability '"+name+"'.");
            } else if(key=="variant_group") {
                check(token(value),"Invalid variant_group.");
                m.variantGroup=value;
            } else if(key=="component_of") {
                checkId(value);
                check(value!=m.id,"A component cannot be its own parent.");
                m.componentOf=value;
            }
            continue;
        }
        if(key=="finish.glass_plane"||key=="finish.blades"||key=="finish.glass_fx"||key=="finish.wheel_offset"||key=="finish.clutch"||key=="finish.brake"||key=="finish.accelerator"||key=="finish.passenger"||key=="finish.panel"||key=="finish.interior"||key=="finish.object"||key=="finish.console"||key=="finish.lever"||key=="finish.handbrake"||key=="finish.wipers"||key=="hud.mirror")check(m.api==3,key+" requires API 3.");
        if(begins(key,"render."))check(m.api==3,"Graphics hooks require API 3.");
        if(key=="mode.timed")check(m.api==3,"mode.timed requires API 3.");
        if(key=="challenge")check(m.api==3,"challenge requires API 3.");
        if(key=="map.hide"||key=="map.lamps"||key=="map.scenery"||key=="road.surface"||key=="traffic_flow"||key=="road.markings")check(m.api==3,key+" requires API 3.");
        if(key=="manager.decal_size")
            check(m.api==3&&(value=="small"||value=="normal"||value=="wide"),
                  "Use API 3 decal size small, normal or wide.");
        if(key=="manager.readout"){
            check(m.api==3&&(value=="enabled"||value=="cars"||value=="packages"),
                  "manager.readout requires API 3 and enabled, cars or packages.");
        }
        auto type=domain(key);
        if(key=="element"||key=="hud_mode"||type=="audio") check(m.api>=2,key+" requires API 2.");
        check(!type.empty(),"Unsupported key '"+key+"'.");
        m.capabilities.insert(type);
        m.gameplay|=synchronizedKey(key);
        // The host model already owns the slot. Do not turn two independent
        // Garage entries into a conflict just because both specify a finish.
        if(begins(key,"finish.")) {
            check(m.api>=2&&car!=player,key+" requires API 2 with either car or player.");
            if(key=="finish.tandem"||key.find("_camera")!=key.npos)check(m.api==3,key+" requires API 3.");
            if(begins(key,"finish.socket.")||begins(key,"finish.part.")||key=="finish.wheel_mesh"){
                check(m.api==3,key+" requires API 3.");
                if(key!="finish.wheel_mesh"){
                    const bool socket=begins(key,"finish.socket.");
                    auto slot=key.substr(socket?14:12);
                    check(token(slot)&&slot.size()<=24&&fields.count((socket?"finish.part.":"finish.socket.")+slot),
                          key+" requires a matching part and socket.");
                    if(socket)check(++bodyMounts<=16,"Up to 16 body sockets per car.");
                }
                if(!begins(key,"finish.socket.")){
                    auto file=cockpitAsset(key,value);
                    check(token(file)&&file.size()>4&&(binaryModel(file)||file.substr(file.size()-4)==".obj"),"Expected local OBJ, GLB or FBX part.");
                }
            }
            if(cockpit.count(key)){
                check(engine.compare(Version("2.3.0"))>=0,key+" requires Revline 2.3.0 or later.");
                if(key=="finish.dash_item"){
                    check(++dashItems<=6,"At most six finish.dash_item mounts are allowed.");
                    check(!fields.count("finish.accessory")||fields.at("finish.accessory")=="none",
                          "Use finish.dash_item or finish.accessory, not both.");
                }
                auto file=cockpitAsset(key,value);
                if(!file.empty())check(token(file)&&file.size()>4&&(binaryModel(file)||file.substr(file.size()-4)==".obj"),
                                       key+" requires a local OBJ, GLB or FBX filename.");
            }
            continue;
        }
        if(begins(key,"fleet.")) {
            if(key.substr(8)=="tandem")check(m.api==3,key+" requires API 3.");
            auto owner=std::string("traffic.")+key[6];
            check(m.api>=2&&fields.count(owner),key+" requires API 2 with "+owner+" in this package.");
            continue;
        }
        if(begins(key,"vehicle.")) {
            check(m.api>=2&&car!=player,"Per-car physics requires API 2 with either car or player.");
            // A car owns its own settings. A player replacement owns all of
            // its settings through its single player claim.
            continue;
        }
        if(key=="audio.engine"&&(car||player))continue;
        if(key!="map.hide"&&key!="car"&&key!="prop"&&key!="widget"&&key!="element") m.claims.insert(key);
    }
    if(m.api>=2) {
        for(auto& name:m.capabilities)
            check(declared.count(name),"Add '"+name+"' to capabilities in "+m.id+".");
        for(auto& name:declared)
            check(m.capabilities.count(name),"Unsupported or unused capability '"+name+"' in "+m.id+".");
        if(!m.componentOf.empty()&&!contains(m.required,m.componentOf))
            m.required.push_back({m.componentOf,{}});
        for(auto& req:m.optional)
            check(!contains(m.required,req.id),"Dependency '"+req.id+"' cannot be both required and optional.");
        for(auto& id:m.overrides)
            check(contains(m.required,id),"Declare "+id+" in requires before overriding it.");
    }
    return m;
}

std::vector<std::string> resolveManifestRefs(const Refs& catalog,const Names& ids) {
    Refs selected;
    std::set<std::string> queue(ids.begin(),ids.end());
    check(ids.size()<=maxActivePackages,"Too many selected packages.");
    check(ids.size()==queue.size(),"Duplicate selection. Remove repeated package IDs.");
    auto lookup=[&](const std::string& id,const std::string& parent)->const Manifest& {
        auto it=catalog.find(id);
        if(it==catalog.end()||!it->second)
            throw std::runtime_error((parent.empty()?"Missing package ":parent+" requires ")+id+
                                     ". Install it or disable "+(parent.empty()?id:parent)+".");
        check(it->second->id==id,"Manifest does not match package ID '"+id+"'.");
        return *it->second;
    };

    // Close required edges first. Optional packages must be active, not just
    // present in this particular machine's library.
    while(!queue.empty()) {
        auto id=*queue.begin();
        queue.erase(queue.begin());
        const auto& m=lookup(id,"");
        selected.emplace(id,&m);
        for(auto& req:m.required) {
            lookup(req.id,m.id);
            if(!selected.count(req.id)) queue.insert(req.id);
            check(selected.size()+queue.size()<=maxActivePackages,"Dependency graph exceeds the active package budget.");
        }
    }
    std::map<std::string,std::set<std::string>> edges;
    std::map<std::string,std::string> variants;
    for(auto& [id,m]:selected) {
        if(!m->variantGroup.empty()) {
            auto [it,ok]=variants.emplace(m->variantGroup,id);
            check(ok,"Choose one variant of "+m->variantGroup+": "+it->second+" or "+id+".");
        }
        for(auto& req:m->conflicts) {
            auto it=selected.find(req.id);
            if(it!=selected.end()&&accepts(req,*it->second))
                throw std::runtime_error(id+" conflicts with "+req.id+" "+it->second->version+
                                         ". Disable one or install a compatible version.");
        }
        for(auto list:{&m->required,&m->optional}) for(auto& req:*list) {
            auto it=selected.find(req.id);
            if(it==selected.end()) continue;
            if(!accepts(req,*it->second))
                throw std::runtime_error(id+" needs "+req.id+" "+req.range+" but found "+
                    it->second->version+". Install a matching version or disable "+id+".");
            edges[id].insert(req.id);
        }
    }

    // Both maps and edge sets are ordered by stable ASCII IDs. Display order,
    // installation order and dependency declaration order cannot break ties.
    Names order,stack;
    std::set<std::string> done,visiting;
    std::map<std::string,std::string> owners;
    std::function<void(const std::string&)> visit=[&](const std::string& id) {
        if(done.count(id)) return;
        if(!visiting.insert(id).second) {
            std::string path;
            for(auto it=std::find(stack.begin(),stack.end(),id);it!=stack.end();++it) path+=*it+" -> ";
            throw std::runtime_error("Circular dependency: "+path+id+". Remove one dependency.");
        }
        stack.push_back(id);
        for(auto& dep:edges[id]) visit(dep);
        const auto& m=*selected.at(id);
        for(auto& key:m.claims) {
            auto [it,ok]=owners.emplace(key,id);
            if(!ok&&!m.overrides.count(it->second))
                throw std::runtime_error(id+" and "+it->second+" both change "+key+
                    ". Disable one or use an explicit API 2 override.");
            it->second=id;
        }
        stack.pop_back();
        visiting.erase(id);
        done.insert(id);
        order.push_back(id);
    };
    for(auto& [id,m]:selected) visit(id);
    return order;
}

std::vector<std::string> resolveManifests(const std::map<std::string,Manifest>& catalog,const Names& ids) {
    Refs refs;
    for(auto& [id,m]:catalog) refs.emplace(id,&m);
    return resolveManifestRefs(refs,ids);
}

} // namespace median
