#include "Paths.h"
#include "ContentSync.h"
#include "StaticMesh.h"
#include <charconv>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <set>
#include <map>

namespace median {
namespace {
namespace fs=std::filesystem;
using Lines=std::vector<std::string>;

void require(bool ok,const std::string& why) {
    if(!ok) throw std::runtime_error(why);
}
std::string trim(const std::string& s) {
    const auto first=s.find_first_not_of(" \t\r");
    return first==s.npos?"":s.substr(first,s.find_last_not_of(" \t\r")-first+1);
}
Lines split(const std::string& text,char sep) {
    Lines result;
    std::istringstream input(text);
    std::string part;
    while(std::getline(input,part,sep)) result.push_back(trim(part));
    if(!text.empty()&&text.back()==sep) result.emplace_back();
    return result;
}
bool token(const std::string& s) {
    const auto base=s.substr(0,s.find('.'));
    if(base=="nul"||base=="con"||base=="prn"||base=="aux"||
       (base.size()==4&&(base.substr(0,3)=="com"||base.substr(0,3)=="lpt")&&std::isdigit(base[3]))) return false;
    return s.size()<=64&&!s.empty()&&std::isalnum(static_cast<unsigned char>(s.front()))&&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==s.npos&&s.back()!='.';
}
void regular(const fs::path& path,bool directory) {
    require(!isLink(path)&&(directory?fs::is_directory(path):fs::is_regular_file(path)),
            "missing or linked file/directory: "+path.filename().u8string());
}
// Read exactly one bounded buffer. Hash and parse the same bytes on both platforms.
std::string readFile(const fs::path& dir,const std::string& name,size_t limit,bool binary=false) {
    require(token(name),"invalid local filename");
    auto file=dir/name;
    regular(file,false);
    const auto length=fs::file_size(file);
    require(length<=limit,name+" exceeds its byte budget");
    std::ifstream in(file,std::ios::binary);
    std::string data(static_cast<size_t>(length),'\0');
    require(in.read(data.data(),data.size())&&in.peek()==std::char_traits<char>::eof()
            &&!in.bad()&&(binary||data.find('\0')==data.npos),"unreadable or invalid "+name);
    return data;
}
float value(const std::string& s,double lo,double hi) {
    std::istringstream stream(s);
    double x;
    require((stream>>x)&&stream.eof()&&std::isfinite(x)&&x>=lo&&x<=hi,"invalid number "+s);
    return static_cast<float>(x);
}
int integer(const std::string& s,int lo,int hi) {
    const float f=value(s,lo,hi);
    require(f==std::floor(f),"expected integer");
    return static_cast<int>(f);
}
unsigned color(const std::string& s) {
    require(s.size()==6&&s.find_first_not_of("0123456789abcdefABCDEF")==s.npos,"expected RRGGBB");
    return static_cast<unsigned>(std::stoul(s,nullptr,16));
}
void label(const std::string& s,size_t n) {
    require(!s.empty()&&s.size()<=n&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c<127;}),"bad label");
}

struct Usage {
    size_t bytes=0, triangles=0;
    // Bound memory across packages, including repeated load attempts in preview mode.
    static constexpr size_t maxBytes=128u<<20, maxTriangles=(64u<<20)/sizeof(Triangle);
};

size_t budget(const std::string& text,size_t limit) {
    size_t number=0;
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,number);
    require(parsed.ec==std::errc{}&&parsed.ptr==end&&number>0&&number<=limit,
            "invalid resource budget (maximum "+std::to_string(limit)+")");
    return number;
}

template<class Tune>
bool setTune(Tune& tune,const std::string& k,const std::string& v) {
    if(k=="power") tune.drive=value(v,.5f,1.6f);
    else if(k=="brakes") tune.brake=value(v,.6f,1.3f);
    else if(k=="grip") tune.grip=value(v,.65f,1.4f);
    else if(k=="steering") tune.steering=value(v,.65f,1.3f);
    else if(k=="drag") tune.drag=value(v,.6f,1.6f);
    else if(k=="wet_loss") tune.wetLoss=value(v,0,.4f);
    else return false;
    return true;
}

void setFinish(CarModel& model,const std::string& key,const std::string& v) {
    const auto field=key.substr(key.rfind('.')+1);
    const auto bounded=[&](double lo,double hi) {
        try {return value(v,lo,hi);}
        catch(const std::runtime_error&) {
            std::ostringstream error;
            error<<key<<" expects a number from "<<lo<<" to "<<hi;
            throw std::runtime_error(error.str());
        }
    };
    if(field=="tandem"){model.tandem=bounded(2*model.tire+.04f,model.halfLength-model.tire-model.rear);return;}
    if(field=="stance") {model.stance=bounded(-.045,.045);return;}
    if(field=="camber"){model.camber=bounded(-12,6);return;}
    if(field=="front_lamp_y"){model.frontLampY=bounded(-.5,.5);return;}
    if(field=="front_lamp_z"){model.frontLampZ=bounded(-.75,.75);return;}
    if(field=="rear_lamp_y"){model.rearLampY=bounded(-.5,.5);return;}
    if(field=="rear_lamp_z"){model.rearLampZ=bounded(-.75,.75);return;}
    if(field=="tire_width") {model.tireWidth=bounded(.85,1.18);return;}
    if(field=="lamp_offset") {model.lampOffset=bounded(-.05,.05);return;}
    if(field=="lamp_width") {model.lampWidth=bounded(.65,1.15);return;}
    if(field=="lamp_height") {model.lampHeight=bounded(.7,1.25);return;}
    if(field=="rims") {
        if(v=="sport") model.rims=CarModel::Rims::Sport;
        else if(v=="touring") model.rims=CarModel::Rims::Touring;
        else if(v=="rally") model.rims=CarModel::Rims::Rally;
        else throw std::runtime_error(key+" expects sport, touring or rally");
    } else if(field=="cabin") {
        if(v=="coupe") model.cabin=CarModel::Cabin::Coupe;
        else if(v=="touring") model.cabin=CarModel::Cabin::Touring;
        else if(v=="rally") model.cabin=CarModel::Cabin::Rally;
        else throw std::runtime_error(key+" expects coupe, touring or rally");
    } else if(field=="steering") {
        if(v=="sport") model.steering=CarModel::Steering::Sport;
        else if(v=="touring") model.steering=CarModel::Steering::Touring;
        else if(v=="rally") model.steering=CarModel::Steering::Rally;
        else if(v=="classic") model.steering=CarModel::Steering::Classic;
        else throw std::runtime_error(key+" expects sport, touring, rally or classic");
    } else if(field=="cluster") {
        if(v=="twin") model.cluster=CarModel::Cluster::Twin;
        else if(v=="sport") model.cluster=CarModel::Cluster::Sport;
        else if(v=="digital") model.cluster=CarModel::Cluster::Digital;
        else throw std::runtime_error(key+" expects twin, sport or digital");
    } else if(field=="accessory") {
        if(v=="gauge") model.accessory=CarModel::Accessory::Gauge;
        else if(v=="miniature") model.accessory=CarModel::Accessory::Miniature;
        else if(v=="none") model.accessory=CarModel::Accessory::None;
        else throw std::runtime_error(key+" expects gauge, miniature or none");
    } else if(field=="lamp_shape") {
        if(v=="round") model.roundLamps=true;
        else if(v=="bar") model.roundLamps=false;
        else throw std::runtime_error(key+" expects bar or round");
    } else if(field=="contact") {
        const auto parts=split(v,',');
        const auto how=key+" expects side,front,rear in metres (0-0.05, 0-0.10, 0-0.10)";
        require(parts.size()==3,how);
        try {
            model.sideInset=value(parts[0],0,.05f);
            model.frontInset=value(parts[1],0,.10f);
            model.rearInset=value(parts[2],0,.10f);
        } catch(const std::runtime_error&) { throw std::runtime_error(how); }
    } else {
        unsigned rgb;
        try {rgb=color(v);}
        catch(const std::runtime_error&) { throw std::runtime_error(key+" expects six hexadecimal RGB digits"); }
        const unsigned r=rgb>>16,g=(rgb>>8)&255,b=rgb&255;
        if(field=="trim") model.trim=rgb;
        else if(field=="underglow") model.underglow=rgb;
        else if(field=="rim_color") model.rimColor=rgb;
        else if(field=="dash") model.dash=rgb;
        else if(field=="upholstery") model.upholstery=rgb;
        else if(field=="wheel") model.wheel=rgb;
        else if(field=="stitch") model.stitch=rgb;
        else if(field=="instruments") model.instruments=rgb;
        else if(field=="ambient") model.ambient=rgb;
        else if(field=="headlamp") {
            require(r>=176&&g>=176&&b>=128,key+" must be a light tint (RGB minimum 176,176,128)");
            model.headlamp=rgb;
        } else if(field=="taillamp") {
            require(r>=192&&g<=80&&b<=80,key+" must be red (R >= 192, G and B <= 80)");
            model.taillamp=rgb;
        } else throw std::runtime_error("Unsupported vehicle key "+key);
    }
}

#include "ModMedia.inl"
struct Loader {
    fs::path folder;
    Usage& usage;
    std::map<std::string,Mesh> meshes;
    std::map<std::string,Digest> hashes;
    size_t faces=0,bytes=0,faceLimit=40000,byteLimit=16u<<20;
    bool modern=false,extended=false;
    Loader(fs::path path,Usage& shared):folder(std::move(path)),usage(shared) {}

    Mesh mesh(const std::string& name) {
        if(meshes.count(name)) return meshes.at(name);
        const bool binary=binaryModel(name);
        require(binary||(name.size()>4&&name.substr(name.size()-4)==".obj"),"Expected OBJ, GLB or FBX");
        const auto remaining=std::min(byteLimit-bytes,Usage::maxBytes-usage.bytes);
        const auto raw=readFile(folder,name,std::min<size_t>(extended?32u<<20:modern?8u<<20:2u<<20,remaining),binary);
        bytes+=raw.size(); usage.bytes+=raw.size();
        hashes.emplace(name,meshDigest(raw));
        std::istringstream in(binary?staticObject(name,raw):raw);
        const int pointLimit=extended?int(std::max<size_t>(120000,faceLimit*3)):modern?120000:40000;
        std::vector<Vertex> points;
        auto data=std::make_shared<std::vector<Triangle>>();
        unsigned material=0x1000000;
        std::string line;
        while(std::getline(in,line)) {
            require(line.size()<4096,"OBJ line too long");
            std::istringstream row(line.substr(0,line.find('#')));
            std::string op;
            if(!(row>>op)) continue;
            if(op=="v") {
                Vertex v;
                require((row>>v.x>>v.y>>v.z)&&std::abs(v.x)<=60&&std::abs(v.y)<=80&&std::abs(v.z)<=60&&
                        points.size()<static_cast<size_t>(pointLimit),"bad OBJ vertex or limit");
                points.push_back(v);
            } else if(op=="usemtl") {
                std::string tag; row>>tag;
                material=modern&&tag=="trim"?0x3000000:tag=="paint"?0x1000000:tag.rfind("glow_",0)==0?
                    (0x2000000|color(tag.substr(5))):color(tag);
            } else if(op=="f") {
                std::vector<Vertex> face;
                std::string part;
                while(row>>part) {
                    auto index=std::string_view(part).substr(0,part.find('/'));
                    if(!index.empty()&&index.front()=='+') index.remove_prefix(1);
                    int i{};
                    auto number=std::from_chars(index.data(),index.data()+index.size(),i);
                    require(number.ec==std::errc{}&&number.ptr==index.data()+index.size()&&
                            i>=-pointLimit&&i<=pointLimit,"invalid OBJ index");
                    i=i<0?static_cast<int>(points.size())+i:i-1;
                    require(i>=0&&i<static_cast<int>(points.size())&&face.size()<32,"bad OBJ face");
                    face.push_back(points[i]);
                }
                require(face.size()>=3,"incomplete OBJ face");
                for(size_t i=2;i<face.size();++i) {
                    require(++faces<=faceLimit&&++usage.triangles<=Usage::maxTriangles&&
                            (modern||data->size()<16000),"triangle budget exceeded");
                    const auto a=face[0], b=face[i-1], c=face[i];
                    const float nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
                    const float ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
                    const float nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
                    const float len=std::sqrt(nx*nx+ny*ny+nz*nz);
                    if(len>1e-7f) data->push_back({{a,b,c},material,.71f+(.19f*nx+.40f*ny+.1f*nz)/len});
                }
            } else require(op=="o"||op=="g"||op=="vt"||op=="vn"||op=="s"||op=="mtllib","unsupported OBJ directive");
        }
        require(!data->empty()&&in.eof(),"empty or unreadable OBJ");
        return meshes[name]=data;
    }

    CarModel model(const std::string& text) {
        auto a=split(text,',');
        require(a.size()==10,"car requires name,file,width,length,radius,front,rear,track,head,tail");
        CarModel m;
        label(a[0],22);
        m.name=a[0]; m.body=mesh(a[1]);
        m.liveryKey=digestHex(hashes.at(a[1]));
        m.halfWidth=value(a[2],extended?1.2:1.5f,extended?2.65:2.3f)*.5f;
        m.halfLength=value(a[3],extended?2.4:3.6f,extended?10.:5.4f)*.5f;
        m.tire=value(a[4],extended?.18:.24f,extended?.62:.45f);
        m.front=value(a[5],extended?.42:.7f,m.halfLength-m.tire);
        m.rear=value(a[6],extended?.42:.7f,m.halfLength-m.tire);
        m.track=value(a[7],extended?.38:.54f,m.halfWidth);
        m.beamHeight=value(a[8],extended?.24:.35f,extended?1.55:1.f); m.tailHeight=value(a[9],extended?.26:.4f,extended?1.85:1.1f);
        float width=0,front=0,rear=0,height=0;
        for(const auto& t:*m.body) for(auto v:t.v) {
            require(v.y>=.05f&&v.y<=(extended?3.9f:2.55f),"car height outside body envelope");
            width=std::max(width,std::abs(v.x)); height=std::max(height,v.y);
            front=std::max(front,-v.z);rear=std::max(rear,v.z);
        }
        require(std::abs(width-m.halfWidth)<.16f&&std::abs(front-m.halfLength)<.13f&&
                std::abs(rear-m.halfLength)<.13f&&height>(extended?.72:1.f),"car bounds disagree with declared size");
        if(extended){
            require(m.front+m.rear>=2*m.tire+.08f,"Axles overlap");
            m.bodyHeight=height;
        }
        m.frontZ=(front+.012f)*2.22f/m.halfLength;
        m.rearZ=(rear+.012f)*2.22f/m.halfLength;
        // Clip triangles at the hood mount. Include a margin for pitch and
        // roll so tall windscreens cannot cross the eye under braking.
        const float plane=-m.hoodMount()+.12f;
        for(const auto& triangle:*m.body)for(int i=0;i<3;++i){
            auto a=triangle.v[i],b=triangle.v[(i+1)%3];
            if(a.z>plane)continue;
            m.hoodTop=std::max(m.hoodTop,a.y);
            if(b.z>plane){
                float t=(plane-a.z)/(b.z-a.z);
                m.hoodTop=std::max(m.hoodTop,a.y+t*(b.y-a.y));
            }
        }
        if(extended){
            // A box van's cargo roof can be much higher than the driving cab.
            const bool cabOver=m.halfLength>2.7f&&m.hoodTop>1.75f;
            const float roof=cabOver?m.hoodTop:m.bodyHeight;
            const float fore=cabOver?m.front+.20f:-.14f+std::max(0.f,m.halfLength-2.22f)*1.16f;
            m.cameras[1]={-.35f*m.halfWidth,std::clamp(.78f*roof,.55f,2.85f),
                          std::min(m.halfLength-.45f,fore),-.035f};
        }
        return m;
    }

    #include "CockpitMounts.inl"
    #include "BodyMounts.inl"

    void load(Content& next,const Manifest& m) {
        modern=m.api>=2;extended=m.api>=3;
        if(extended)faceLimit=(12u<<20)/sizeof(Triangle);
        CarTuning local;
        for(auto& [k,v]:m.entries) {
            if(k=="budget.triangles") faceLimit=budget(v,extended?(40u<<20)/sizeof(Triangle):120000);
            if(k=="budget.mesh_bytes") byteLimit=budget(v,32u<<20);
            if(k.rfind("vehicle.",0)==0)
                require(setTune(local,k.substr(8),v),"unknown vehicle tuning key");
        }
        const auto firstElement=next.elements.size();
        bool resetStages=false,addedCar=false,ownsPlayer=false;
        std::vector<float> engineClip;
        for(const auto& [k,v]:m.entries) {
            if(k=="name"||k=="author"||k=="license") label(v,100);
            else if(k=="player") {ownsPlayer=true;next.player=model(v);next.player.liveryKey=m.id+"-"+next.player.liveryKey;next.player.tuning=local;}
            else if(k=="car") {
                auto car=model(v);car.liveryKey=m.id+"-"+car.liveryKey;
                car.tuning=local;
                next.garage.push_back({m.id,std::move(car)});
                addedCar=true;
            }
            else if(k.rfind("traffic.",0)==0) {
                auto m=model(v);
                require(m.body->size()<=2500,"traffic mesh exceeds 2500 triangles");
                next.traffic[integer(k.substr(8),0,5)]=m;
            }
            else if(k=="render.garage"){
                next.studioMesh=mesh(v);
                // Garage geometry shares the package budget.
            }
            else if(k=="render.idle"){
                auto a=split(v,',');
                require(a.size()==4,"Expected idle delay,fade in,fade out,page transition");
                next.idleDelay=value(a[0],.5,600);next.idleIn=value(a[1],.05,30);
                next.idleOut=value(a[2],.05,30);next.handover=value(a[3],0,30);
            }
            else if(k=="render.track"){
                auto a=split(v,',');
                require(a.size()==3&&token(a[0])&&(a[1]=="ease"||a[1]=="linear"),"Expected track,ease/linear,speed");
                next.tracks[a[0]]={a[1]=="ease",value(a[2],.05,10)};
            }
            else if(k=="render.particles"){
                auto a=split(v,',');
                require(a.size()==8,"Expected density,fall,width,RGB,cycle,peak,wave height,wave speed");
                auto& fx=next.weatherFx;
                fx.density=value(a[0],0,3);fx.fall=value(a[1],.1,4);fx.width=value(a[2],.1,8);
                fx.tint=color(a[3]);fx.period=value(a[4],0,600);fx.peak=value(a[5],0,1);
                require(!fx.period||fx.period>=2,"Weather cycle needs at least 2 seconds");
                fx.waves=value(a[6],0,.6);fx.frequency=value(a[7],.1,5);
            }
            else if(k=="render.paint"){
                auto a=split(v,',');
                require(a.size()==2&&next.palette.size()<(128u<<10)/sizeof(Content::Swatch),"Expected paint name,RGB within 128 KiB palette");
                label(a[0],36);
                next.palette.push_back({a[0],color(a[1])});
            }
            else if(k=="render.floor"){
                auto a=split(v,',');
                require(a.size()==3,"Expected floor radius,reflection gain,blur");
                next.floorRadius=value(a[0],1,60);next.floorMirror=value(a[1],0,1);next.floorBlur=value(a[2],0,1);
            }
            else if(k=="render.surface"){
                auto a=split(v,',');
                require(a.size()==3,"Expected studio roughness,metallic,ambient");
                next.studioRough=value(a[0],.12,1);next.studioMetal=value(a[1],0,1);next.studioAmbient=value(a[2],0,2);
            }
            else if(k=="render.emitter"){
                auto a=split(v,',');
                require(a.size()==10&&next.emitters.size()<4,"Expected kind,x,y,z,aimX,aimY,aimZ,RGB,power,spread (4 lights)");
                require(a[0]=="point"||a[0]=="spot"||a[0]=="directional"||a[0]=="area","Unknown studio light");
                auto vec=[&](int i){return Vertex{value(a[i],-120,120),value(a[i+1],-120,120),value(a[i+2],-120,120)};};
                auto aim=vec(4);
                require(a[0]=="point"||aim.x*aim.x+aim.y*aim.y+aim.z*aim.z>.0001,"Emitter needs a nonzero direction");
                next.emitters.push_back({a[0],vec(1),aim,color(a[7]),value(a[8],0,100),value(a[9],.01,89)});
            }
            else if(k=="render.layer"){
                auto a=split(v,',');
                require(a.size()==10&&next.layers.size()<256,"Expected mesh,image/none,x,y,z,spin,bob,period,alpha,tile (256 layers)");
                require(a[1]=="none"||next.art.count(a[1]),"Declare render.image before layer");
                Content::Layer layer{mesh(a[0]),a[1],value(a[2],-120,120),value(a[3],-80,80),value(a[4],-120,120),
                    value(a[5],-180,180),value(a[6],0,20),value(a[7],.2,600),value(a[8],0,1),value(a[9],.01,100),0};
                next.layerFaces+=layer.mesh->size();
                require(next.layerFaces<=Usage::maxTriangles,"Too many layer triangles per frame");
                for(auto& tri:*layer.mesh)for(auto p:tri.v)
                    layer.radius=std::max(layer.radius,std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z));
                next.layers.push_back(layer);
            }
            else if(k=="render.image"){
                require(v.size()>4&&v.substr(v.size()-4)==".png"&&!next.art.count(v),"Expected unique lowercase PNG filename");
                auto data=readFile(folder,v,8u<<20,true);
                require(data.size()>=33&&data.compare(0,8,"\x89PNG\r\n\x1a\n")==0&&data.compare(12,4,"IHDR")==0,"Invalid menu PNG");
                auto dim=[&](int p){unsigned d=0;for(int j=0;j<4;++j)d=256*d+(unsigned char)data[p+j];return d;};
                auto w=dim(16),h=dim(20);
                require(w&&h&&w<=4096&&h<=4096,"Menu image outside 1..4096");
                next.artBytes+=data.size()+4*w*h;
                require(next.artBytes<=(48u<<20)&&next.art.size()<128,"Menu images exceed 48 MiB or 128 textures");
                next.art.emplace(v,std::move(data));
            }
            else if(k=="render.on"){
                auto a=split(v,',');
                require(a.size()==4&&token(a[0]),"Expected event,operation,argument,amount");
                auto& commands=next.handlers[a[0]];
                require(commands.size()<64&&next.handlers.size()<=128,"Menu handler budget exceeded (128 events, 64 commands each)");
                int amount=integer(a[3],-100,100);
                if(a[1]=="camera"||a[1]=="page")require(token(a[2]),"Expected camera track or page name");
                else if(a[1]!="spin"){
                    require(a[1]=="when"||a[1]=="add"||a[1]=="toggle"||a[1]=="set","Unknown menu operation");
                    a[2]=std::to_string(integer(a[2],0,15));
                    require(a[1]=="add"||amount>=0,"State values must be 0..100");
                }
                commands.push_back({a[1],a[2],amount});
            }
            else if(k=="render.garage_item"||k=="render.home_item"){
                const bool home=k=="render.home_item";
                auto a=split(v,',');
                require((a.size()==16||a.size()==22)&&token(a[0])&&next.homeItems.size()+next.studioItems.size()<((512u<<10)/sizeof(StudioItem)),"Expected 16 or 22 menu fields within 512 KiB layout budget");
                StudioItem it;
                it.page=a[0];it.action=a[1];it.caption=a[2];it.style=a[11];
                label(it.caption,96);
                static const std::set<std::string> actions={"panel","label","car","prev","next","paint","back","random","reset","drive","paint_prev","paint_next"};
                if(home)require(it.page=="home"&&(it.action=="panel"||it.action=="label"||it.action=="button"),"Home items use home and panel, label or button");
                else require(actions.count(it.action)||(it.action.rfind("emit:",0)==0&&token(it.action.substr(5)))||(it.action.rfind("page:",0)==0&&token(it.action.substr(5))),"Unknown garage action");
                if(it.style.rfind("image:",0)==0||it.style.rfind("font:",0)==0){
                    auto file=it.style.substr(it.style.find(':')+1);
                    require(next.art.count(file),"Declare render.image before using "+file);
                }else if(it.style.rfind("bar:",0)==0){
                    auto field=it.style.substr(4);
                    require(it.action=="panel","Bars require panel action");
                    if(field!="power"&&field!="grip"&&field!="brakes")it.style="bar:"+std::to_string(integer(field,0,15));
                }else require(it.style=="flat"||it.style=="chip"||it.style=="outline","Unknown garage style");
                it.x=value(a[3],0,1280);it.y=value(a[4],0,720);
                it.w=value(a[5],1,1280);it.h=value(a[6],1,720);
                require(it.x+it.w<=1280&&it.y+it.h<=720,"Garage item outside 1280x720 canvas");
                it.size=value(a[7],8,96);auto rgba=[](const std::string& s){
                    if(s.size()==8)return unsigned((color(s.substr(0,6))<<8)|(color("0000"+s.substr(6))));
                    return unsigned(color(s)<<8|255);
                };
                it.text=rgba(a[8]);it.fill=rgba(a[9]);it.focus=rgba(a[10]);
                it.hover=it.down=it.selected=it.focus;
                if(a.size()==22){
                    auto anchor=[](const std::string& s){return s=="stretch"?-1.f:value(s,0,1);};
                    it.anchorX=anchor(a[16]);it.anchorY=anchor(a[17]);
                    it.hover=rgba(a[18]);it.down=rgba(a[19]);it.selected=rgba(a[20]);
                    it.slot=integer(a[21],-1,15);
                }
                it.delay=value(a[12],0,5);it.duration=value(a[13],0,5);
                it.dx=value(a[14],-1280,1280);it.dy=value(a[15],-720,720);
                (home?next.homeItems:next.studioItems).push_back(it);
            }
            else if(k=="render.garage_shot"){
                auto a=split(v,',');
                require(a.size()==9&&token(a[0]),"Expected page,seconds,side,ahead,height,yaw,pitch,roll,fov");
                auto& track=next.studioShots[a[0]];
                require(track.size()*sizeof(StudioShot)<(64u<<10),"Track exceeds 64 KiB");
                track.push_back({value(a[1],.05,300),value(a[2],-100,100),value(a[3],-100,100),
                    value(a[4],-80,80),value(a[5],-720,720),value(a[6],-90,90),value(a[7],-360,360),value(a[8],10,135)});
            }
            else if(k=="render.garage_ui"){
                auto a=split(v,',');
                require(a.size()==8&&(a[7]=="flat"||a[7]=="chip"),"Expected x,y,step,idle,focus,text,accent,flat/chip");
                next.garageX=value(a[0],0,1);next.garageY=value(a[1],0,420);next.garageStep=value(a[2],36,80);
                next.garageIdle=color(a[3])<<8|255;next.garageFocus=color(a[4])<<8|255;
                next.garageText=color(a[5])<<8|255;next.garageAccent=color(a[6])<<8|255;
                next.garageFlat=a[7]=="flat";
            }
            else if(k=="render.camera_fx"){
                auto a=split(v,',');
                require(a.size()==3,"Expected orbit degrees,vertical travel,period");
                next.studioOrbit=value(a[0],0,180);
                next.studioBob=value(a[1],0,5);
                next.studioPeriod=value(a[2],1,120);
            }
            else if(k=="render.camera"){
                auto a=split(v,',');
                require(a.size()==7,"Expected side,ahead,height,yaw,pitch,roll,fov");
                next.studioSide=value(a[0],-100,100);
                next.studioAhead=value(a[1],-100,100);
                next.studioHeight=value(a[2],-80,80);
                next.studioYaw=value(a[3],-360,360);
                next.studioPitch=value(a[4],-90,90);
                next.studioRoll=value(a[5],-180,180);
                next.studioFov=value(a[6],10,135);
            }
            else if(k=="render.stars"){
                auto a=split(v,',');
                require(a.size()==4,"Expected count,drift,twinkle,meteors");
                next.starCount=integer(a[0],0,4096);
                next.starDrift=value(a[1],-12,12);
                next.twinkle=value(a[2],0,1);
                next.meteors=integer(a[3],0,1)!=0;
            }
            else if(k=="render.studio"){
                auto a=split(v,',');
                require(a.size()==6&&(a[5]=="left"||a[5]=="right"),"Expected side,ahead,height,target,night,left/right");
                next.studioSide=value(a[0],-20,20);next.studioAhead=value(a[1],-20,20);
                require(std::hypot(next.studioSide,next.studioAhead)>=3,"Garage camera too close");
                next.studioHeight=value(a[2],.2,12);next.studioTarget=value(a[3],0,4);
                next.studioNight=value(a[4],0,1);next.studioRight=a[5]=="right";
            }
            else if(k=="render.skybox"){
                if(binaryModel(v)||(v.size()>4&&v.substr(v.size()-4)==".obj")){
                    next.skyMesh=mesh(v);
                    // Sky geometry shares the package budget.
                    next.skyImage.clear();
                }else{
                    require(v.size()>4&&v.substr(v.size()-4)==".png","Use a PNG panorama, horizontal cube strip or OBJ sky");
                    auto data=readFile(folder,v,12u<<20,true);
                    require(data.size()>=33&&data.compare(0,8,"\x89PNG\r\n\x1a\n")==0&&data.compare(12,4,"IHDR")==0,"Invalid sky PNG");
                    auto dimension=[&](int p){
                        unsigned d=0;for(int j=0;j<4;++j)d=d*256+static_cast<unsigned char>(data[p+j]);return d;
                    };
                    unsigned w=dimension(16),h=dimension(20);
                    require(h>=2&&h<=4096&&w<=8192&&w*h<=16777216&&(w==2*h||w==6*h),"Sky requires 2:1 panorama or 6:1 cube strip, up to 16 megapixels");
                    next.skyImage=std::move(data);next.skyMesh={};
                }
            }
            else if(k=="render.skyday"){
                require(v.size()>4&&v.substr(v.size()-4)==".png","render.skyday expects a 2:1 PNG panorama");
                auto data=readFile(folder,v,12u<<20,true);
                require(data.size()>=33&&data.compare(0,8,"\x89PNG\r\n\x1a\n")==0&&data.compare(12,4,"IHDR")==0,"Invalid day sky PNG");
                auto dimension=[&](int p){
                    unsigned d=0;for(int j=0;j<4;++j)d=d*256+static_cast<unsigned char>(data[p+j]);return d;
                };
                unsigned w=dimension(16),h=dimension(20);
                require(h>=2&&h<=4096&&w==2*h&&w*h<=16777216,"Day sky requires a 2:1 panorama, up to 16 megapixels");
                next.skyDayImage=std::move(data);
            }
            else if(k=="render.skylife"){
                require(v=="on"||v=="off","render.skylife expects on or off");
                next.skyLife=v=="on";
            }
            else if(k=="map.lamps"){
                auto a=split(v,',');
                require((a.size()==1||a.size()==2)&&(a[0]=="auto"||a[0]=="on"||a[0]=="off"),"map.lamps expects auto, on or off and an optional OBJ");
                next.streetLights=a[0]=="on"?1:a[0]=="off"?2:0;
                next.lampMesh={};
                if(a.size()==2){
                    next.lampMesh=mesh(a[1]);require(next.lampMesh->size()<=1024,"Lamp exceeds 1024 triangles");
                    for(auto& t:*next.lampMesh)for(auto p:t.v)
                        require(std::abs(p.x)<3&&std::abs(p.z)<2&&p.y>=-.5f&&p.y<=12&&(p.x>=-.8f||p.y>5),"Lamp must leave the road clear");
                }
            }
            else if(k=="render.sky"){
                auto a=split(v,',');require(a.size()==2,"render.sky expects clouds,mountains");
                next.cloudScale=value(a[0],0,2);next.mountainScale=value(a[1],0,2);
            }
            else if(k=="render.weather"){
                auto a=split(v,',');require(a.size()==3,"render.weather expects rain/leaves/off,wind,storm");
                require(a[0]=="rain"||a[0]=="leaves"||a[0]=="off","Unknown precipitation");
                next.precipitation=a[0]=="leaves"?1:a[0]=="off"?2:0;
                next.wind=value(a[1],-6,6);next.storm=value(a[2],0,1);
            }
            else if(k=="hud.mirror"){
                auto a=split(v,',');require(a.size()==4,"hud.mirror expects mode,range,scale,RRGGBB");
                require(a[0]=="auto"||a[0]=="always"||a[0]=="off","Unknown HUD mirror mode");
                next.mirrorMode=a[0]=="always"?1:a[0]=="off"?2:0;
                next.mirrorRange=value(a[1],5,80);next.mirrorScale=value(a[2],.5,1.4);next.mirrorFrame=color(a[3]);
            }
            else if(k=="render.light"){
                auto a=split(v,',');
                require(a.size()==5,"render.light expects bloom,fog,reflection,sun,lamps");
                auto& fx=next.render;
                fx.bloom=value(a[0],0,2);fx.fog=value(a[1],.25,2);
                fx.reflection=value(a[2],0,1.5);fx.sun=value(a[3],0,2);fx.lamps=value(a[4],0,2);
            }
            else if(k=="render.material"){
                auto a=split(v,',');
                require(a.size()==4,"render.material expects normal,roughness bias,metallic,occlusion");
                next.render.material={value(a[0],0,2),value(a[1],-.25,.25),value(a[2],0,1.5),value(a[3],0,1.5)};
            }
            else if(k=="render.grade"){
                auto& fx=next.render;
                fx.grade.clear();fx.owner=m.id;fx.warning.clear();
                try{
                    auto a=split(v,',');
                    require(a.size()>=2&&a.size()<=9&&(a[0]=="extend"||a[0]=="replace"),"use extend or replace with 1 to 8 operations");
                    fx.replace=a[0]=="replace";
                    std::set<std::string> used;
                    for(size_t i=1;i<a.size();++i){
                        auto op=split(a[i],':');
                        require(op.size()==2&&used.insert(op[0]).second,"expected distinct operation:value pairs");
                        const auto& name=op[0];
                        bool gain=name=="exposure"||name=="contrast"||name=="saturation";
                        require(gain||name=="warmth"||name=="night"||name=="rain","unsupported grade operation "+name);
                        fx.grade.push_back({name,gain?value(op[1],.5,1.5):value(op[1],-.25,.25)});
                    }
                }catch(const std::runtime_error& e){
                    fx.grade.clear();fx.replace=false;
                    fx.warning=m.id+" render.grade: "+e.what()+". Using default color grading.";
                }
            }
            else if(k=="mode.timed"){
                auto a=split(v,',');
                require(a.size()==8,"mode.timed expects title,seconds,target,clean,close,razor,min_kmh,spawn_rate");
                auto& rules=next.timed;
                label(a[0],20);rules.name=a[0];
                rules.seconds=integer(a[1],15,600);
                rules.goal=integer(a[2],0,1000000);
                rules.clean=integer(a[3],1,1000);
                rules.close=integer(a[4],1,1000);
                rules.razor=integer(a[5],1,1000);
                rules.minimumSpeed=value(a[6],36,270)/3.6f;
                rules.spawnRate=value(a[7],.5f,1.5f);
            }
            else if(k=="challenge")next.challenge=value(v,-1,1);
            else if(setTune(next.tune,k,v)) continue;
            else if(k=="traffic_density") next.density=value(v,.3f,1.5f);
            else if(k=="traffic_speed") next.cruise=value(v,.7f,1.2f);
            else if(k=="traffic_flow") {
                const auto a=split(v,',');
                require(a.size()==3,"traffic_flow needs headway, speed spread and lane activity");
                next.headwayScale=value(a[0],1,1.6);
                next.speedSpread=value(a[1],0,1.25f);
                next.laneActivity=value(a[2],0,1.5f);
            }
            else if(k=="map.hide"){
                auto a=split(v,',');
                static const std::set<std::string> kinds={"tree","hill","rock","boat","city","crane","freight","sign","bridge","tunnel","lamp","terrain","all"};
                require(a.size()==4&&kinds.count(a[0])&&next.exclusions.size()<128,"map.hide expects kind,metre,lateral,radius (128 maximum)");
                next.exclusions.push_back({a[0],value(a[1],0,320000),value(a[2],-400,400),value(a[3],.05,400)});
            }
            else if(k=="map.scenery"){
                auto& scene=next.scenery;
                scene={false,false,false,false,false,false};
                if(v!="none")for(const auto& name:split(v,',')){
                    if(name=="trees")scene.trees=true;
                    else if(name=="city")scene.city=true;
                    else if(name=="mountains")scene.relief=true;
                    else if(name=="terrain")scene.terrain=true;
                    else if(name=="structures")scene.structures=true;
                    else if(name=="lights")scene.lights=true;
                    else throw std::runtime_error("Unknown map.scenery group: "+name);
                }
            }
            else if(k=="road.surface"){
                auto a=split(v,',');
                require(a.size()==2&&(a[0]=="asphalt"||a[0]=="snow"||a[0]=="ice"||a[0]=="concrete"),
                    "road.surface expects asphalt, snow, ice or concrete and grip from 0.35 to 1.2");
                next.surfaceType=a[0]=="snow"?1:a[0]=="ice"?2:a[0]=="concrete"?3:0;
                next.roadGrip=value(a[1],.35,1.2);
            }
            else if(k=="road.markings") {
                const auto a=split(v,',');
                require(a.size()==2,"road.markings needs dash length and width in metres");
                next.dashLength=value(a[0],2,6);
                next.dashWidth=value(a[1],.10,.22);
            }
            else if(k=="route") {
                next.knots.clear();
                for(auto& n:split(v,',')) next.knots.push_back(value(n,-1000,1000));
                require(next.knots.size()>=4&&next.knots.size()<=512,"route needs 4-512 control points");
            }
            else if(k=="spacing") next.spacing=value(v,80,1000);
            else if(k=="stage_length") next.stageLength=value(v,400,5000);
            else if(k=="stage") {
                if(!resetStages) { next.stages.clear(); resetStages=true; }
                auto a=split(v,',');
                require(a.size()==5&&next.stages.size()<64,"bad stage");
                label(a[0],30); label(a[1],12);
                require(a[1].find_first_not_of(" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==a[1].npos,"signs use uppercase A-Z, 0-9 and space");
                next.stages.push_back({a[0],a[1],integer(a[2],0,5),value(a[3],0,1),value(a[4],0,1)});
            }
            else if(k=="prop") {
                auto a=split(v,',');
                require(a.size()==6&&next.props.size()<128,"bad prop");
                auto m=mesh(a[0]);
                float x=value(a[2],-145,145),scale=value(a[5],.1f,10);
                for(const auto& t:*m) for(auto p:t.v)
                    require(std::hypot(p.x,p.z)*scale+10<=std::abs(x),"prop too close to road");
                next.props.push_back({m,value(a[1],0,320000),x,value(a[3],-10,100),value(a[4],-360,360),scale});
            }
            else if(k=="rain") next.rain=value(v,0,1);
            else if(k=="night") next.night=value(v,0,1);
            else if(k=="sky") next.sky=color(v);
            else if(k=="asphalt") next.asphalt=color(v);
            else if(k=="foliage") next.foliage=color(v);
            else if(k=="trees") next.treeScale=value(v,.45f,1.55f);
            else if(k=="draw_scale") next.drawScale=value(v,.7f,1.f);
            else if(k=="fps_limit") next.frameLimit=integer(v,30,240);
            else if(k=="accent") next.accent=(color(v)<<8)|255;
            else if(k=="redline") next.redline=(color(v)<<8)|255;
            else if(k=="dial_scale") next.gaugeScale=value(v,.7f,1.35f);
            else if(k=="dial_side") {require(v=="left"||v=="right","invalid dial side");next.gaugeCorner=v=="right";}
            else if(k=="hide_score") next.hideScore=integer(v,0,1);
            else if(k=="hide_dial") next.hideDial=integer(v,0,1);
            else if(k=="hide_status") next.hideStatus=integer(v,0,1);
            else if(k=="hud_mode"){
                require(v=="replace"||v=="overlay","hud_mode must be replace or overlay");
                next.fullHud=v=="replace";
                if(next.fullHud)require(std::any_of(m.entries.begin(),m.entries.end(),[](const auto& p){
                    return p.first=="element"&&(p.second.rfind("hud,",0)==0||p.second.rfind("hud@",0)==0);
                }),"A replacement HUD needs at least one hud element");
            }
            else if(k=="element")addElement(next,v,firstElement,m.api);
            else if(k.rfind("audio.",0)==0){
                const int i=k=="audio.engine"?0:k=="audio.traffic"?1:k=="audio.environment"?2:3;
                require(v.size()>4&&v.substr(v.size()-4)==".wav","use a local .wav file");
                auto raw=readFile(folder,v,std::min<size_t>(2u<<20,Usage::maxBytes-usage.bytes),true);
                usage.bytes+=raw.size();
                if(i==0)engineClip=pcm(raw,v);
                else next.samples[i]=pcm(raw,v);
            }
            else if(k=="widget") {
                auto a=split(v,',');
                const std::set<std::string> fields={"speed","gear","rpm","score","distance","time","district","load","combo","integrity"};
                require(a.size()==5&&fields.count(a[0])&&next.widgets.size()<24,"bad widget");
                next.widgets.push_back({a[0],value(a[1],0,1260),value(a[2],0,700),value(a[3],12,90),(color(a[4])<<8)|255});
            }
            // Other keys have already been checked by the shared schema.
        }
        if(!engineClip.empty()){
            if(addedCar||ownsPlayer){
                auto& owner=addedCar?next.garage.back().car:next.player;
                owner.engineClip=int(next.engines.size());
                next.engines.push_back(std::move(engineClip));
            }else next.samples[0]=std::move(engineClip);
        }
        bindLocalFields(next,firstElement);
        // Manifest validation binds each finish to one model in this package.
        // Apply after model construction so declaration order cannot erase it.
        for(const auto& [key,v]:m.entries) {
            if(key.rfind("finish.",0)==0) {
                auto& target=addedCar?next.garage.back().car:next.player;
                if(key.find("_camera")!=key.npos||key.rfind("finish.part.",0)==0||key.rfind("finish.socket.",0)==0||key=="finish.wheel_mesh")continue;
                if(!mountCockpit(target,key,v))setFinish(target,key,v);
            }
            else if(key.rfind("fleet.",0)==0) setFinish(next.traffic.at(key[6]-'0'),key,v);
        }
        if(m.api==3)mountBody(addedCar?next.garage.back().car:next.player,m);
        if(m.gameplay) {
            next.sharedMods.push_back(sharedIdentity(m,hashes));
            for(const auto& key:m.claims)
                if(synchronizedKey(key)) next.sharedOwners[key]=m.id;
        }
        require(next.layers.empty()||next.studioMesh,"render.layer needs render.garage");
        if(!next.homeItems.empty())require(std::count_if(next.homeItems.begin(),next.homeItems.end(),
            [](auto& it){return it.interactive();})==10,"Home layout requires ten buttons in game order");
        for(const auto& handler:next.handlers)for(const auto& cmd:handler.second)
            if(cmd.op=="camera")require(cmd.arg=="auto"||next.studioShots.count(cmd.arg),"Missing camera track: "+cmd.arg);
        if(!next.studioItems.empty()||!next.handlers.empty()){
            std::set<std::string> pages{"main"},buttons;
            for(auto& it:next.studioItems){
                if(it.action.rfind("emit:",0)==0)require(next.handlers.count(it.action.substr(5)),"Missing event: "+it.action);
                pages.insert(it.page);
                if(it.interactive())buttons.insert(it.page);
                if(it.action.rfind("page:",0)==0)pages.insert(it.action.substr(5));
            }
            for(const auto& handler:next.handlers)for(const auto& cmd:handler.second)
                if(cmd.op=="page")require(buttons.count(cmd.arg),"Missing interactive page: "+cmd.arg);
            if(!next.studioItems.empty())require(pages==buttons,"Each garage page needs a control, including main");
        }
        next.packages.push_back(m.id);
    }
};

// Validate combinations after resolving all owners. A component may rely on
// a map length or spacing provided by its parent.
void validateWorld(const Content& next) {
    for(size_t i=0;i<next.knots.size();++i) {
        const auto n=next.knots.size();
        const float delta=next.knots[(i+1)%n]-next.knots[i];
        const float previous=next.knots[i]-next.knots[(i+n-1)%n];
        require(std::abs(delta)<=.47*next.spacing&&std::abs(delta-previous)<=.0023*next.spacing*next.spacing,
            "route has an excessive slope or curvature, increase spacing");
    }
    size_t budget=0;
    for(auto& e:next.exclusions)
        require(e.at<(next.stages.empty()?9240.:next.stages.size()*next.stageLength),"map.hide anchor outside route");
    for(auto& prop:next.props) {
        require(prop.at<(next.stages.empty()?9240.:next.stages.size()*next.stageLength),"prop outside map");
        budget+=prop.mesh->size();
    }
    require(budget<=50000,"prop budget exceeded");
}

Manifest readManifest(const fs::path& folder,const std::string& id,size_t& bytes) {
    regular(folder,true);
    auto raw=readFile(folder,"mod.ini",maxManifestBytes);
    bytes+=raw.size();
    require(bytes<=8u<<20,"Active manifests exceed 8 MiB.");
    auto result=parseManifest(raw);
    require(id==result.id,"Folder name must match package ID "+result.id);
    return result;
}

void apply(Content& target,const fs::path& folder,const Manifest& manifest,Usage& usage,std::ostream& log) {
    Loader loader(folder,usage);
    loader.load(target,manifest);
    if(target.render.owner==manifest.id&&!target.render.warning.empty())log<<"WARNING "<<target.render.warning<<'\n';
    if(loader.faces>120000)log<<"WARNING Extreme triangle budget. High GPU memory and frame time risk.\n";
    if(loader.faces>40000||loader.bytes>(16u<<20))log<<"WARNING "<<manifest.id<<" is a heavy asset. Check performance on low-memory hardware.\n";
    log<<"OK "<<manifest.id<<" api="<<manifest.api<<" version="<<manifest.version
       <<" triangles="<<loader.faces<<"/"<<loader.faceLimit<<" mesh_bytes="<<loader.bytes<<"/"<<loader.byteLimit
       <<(manifest.gameplay?" shared":" local")<<'\n';
}

bool loadSet(const fs::path& root,const std::string& order,std::ostream& log,Content* result,bool preview,const Lines* selected=nullptr) {
    try {
        Content built;
        if(order=="loadorder.txt"&&!fs::exists(root/order)) {
            if(result) *result=std::move(built);
            return true;
        }
        regular(root,true);
        std::string list;
        if(selected){
            require(selected->size()<=maxActivePackages,"Too many packages.");
            for(auto& id:*selected){
                require(token(id),"Invalid package ID.");
                list+=id+"\n";
            }
        }else list=readFile(root,order,16384);
        std::istringstream file(list);
        std::map<std::string,Manifest> catalog;
        Lines ids;
        size_t bytes=0,count=0;
        bool ok=true;
        for(std::string id;std::getline(file,id);) {
            id=trim(id);
            if(id.empty()||id.front()=='#') continue;
            require(++count<=maxActivePackages,"Too many packages.");
            try {
                require(token(id)&&!catalog.count(id),"Invalid or duplicate package ID.");
                auto manifest=readManifest(root/id,id,bytes);
                catalog.emplace(id,std::move(manifest));
                ids.push_back(id);
            } catch(const std::exception& e) {
                ok=false;
                log<<"SKIP "<<id<<" "<<e.what()<<'\n';
            }
        }
        if(!ok&&!preview) return false;
        // Only the legacy offline preview command may show a partial library.
        // An invalid selection can never be committed by Manager or start a game.
        if(preview) {
            Lines valid;
            for(auto& id:ids) {
                try {
                    resolveManifests(catalog,{id});
                    valid.push_back(id);
                } catch(const std::exception& e) {
                    ok=false;
                    log<<"SKIP "<<id<<" "<<e.what()<<'\n';
                }
            }
            ids=std::move(valid);
        }
        const auto resolved=resolveManifests(catalog,ids);
        Usage usage;
        for(const auto& id:resolved) {
            const auto& m=catalog.at(id);
            try {
                if(preview) {
                    for(auto& r:m.required)
                        require(std::find(built.packages.begin(),built.packages.end(),r.id)!=built.packages.end(),
                                "Unavailable dependency "+r.id);
                    Content candidate=built;
                    apply(candidate,root/id,m,usage,log);
                    built=std::move(candidate);
                } else apply(built,root/id,m,usage,log);
            } catch(const std::exception& e) {
                log<<"SKIP "<<id<<" "<<e.what()<<'\n';
                if(!preview) return false;
                ok=false;
            }
        }
        validateWorld(built);
        finalizeContent(built);
        log<<"SET packages="<<built.packages.size()<<" triangles="<<usage.triangles
           <<" mesh_bytes="<<usage.bytes<<" shared="<<built.sharedMods.size()
           <<" fingerprint="<<digestHex(built.fingerprint)<<'\n';
        if(result) *result=std::move(built);
        return ok;
    } catch(const std::exception& e) {log<<"ERROR "<<e.what()<<'\n';return false;}
}
} // namespace

CarModel liveryModel(const fs::path& folder){
    auto manifest=parseManifest(readFile(folder,"mod.ini",maxManifestBytes));
    Usage usage;
    Loader loader(folder,usage);
    Content scratch;
    loader.load(scratch,manifest);
    if(!scratch.garage.empty())return scratch.garage.back().car;
    require(bool(scratch.player.body),"No playable vehicle found");
    return scratch.player;
}
bool validatePackage(const fs::path& folder,std::ostream& log,bool inspect) {
    try {
        Content scratch;
        Usage usage;
        size_t bytes=0;
        auto manifest=readManifest(folder,folder.filename().u8string(),bytes);
        if(!inspect) resolveManifests({{manifest.id,manifest}},{manifest.id});
        apply(scratch,folder,manifest,usage,log);
        if(!inspect||manifest.required.empty()) validateWorld(scratch);
        return true;
    } catch(const std::exception& e) {log<<"ERROR "<<e.what()<<'\n';return false;}
}

bool validateSelection(const fs::path& root,const std::vector<std::string>& ids,std::ostream& log) {
    return loadSet(root,"",log,nullptr,false,&ids);
}
bool validateSet(const fs::path& root,const std::string& order,std::ostream& log) {
    return loadSet(root,order,log,nullptr,false);
}
bool mountContent(const fs::path& root,const std::string& order,std::ostream& log) {
    return loadSet(root,order,log,&content,false);
}
bool previewContent(const fs::path& root,const std::string& order,std::ostream& log) {
    return loadSet(root,order,log,&content,true);
}
} // namespace median
