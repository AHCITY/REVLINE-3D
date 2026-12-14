#include "Content.h"
#include <windows.h>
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
    return result;
}
bool token(const std::string& s) {
    return s.size()<=64&&!s.empty()&&std::isalnum(static_cast<unsigned char>(s.front()))&&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==s.npos&&s.back()!='.';
}
void regular(const fs::path& path,bool directory) {
    const auto attr=GetFileAttributesW(path.c_str());
    require(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT)&&
        bool(attr&FILE_ATTRIBUTE_DIRECTORY)==directory,"missing or linked file/directory");
}
std::ifstream openFile(const fs::path& dir,const std::string& name,size_t limit) {
    require(token(name),"invalid local filename");
    auto file=dir/name;
    regular(file,false);
    require(fs::is_regular_file(file)&&fs::file_size(file)<=limit,"invalid or oversized file");
    std::ifstream in(file);
    require(in.good(),"cannot open "+name);
    return in;
}
float value(const std::string& s,float lo,float hi) {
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

struct Loader {
    fs::path folder;
    std::map<std::string,Mesh> meshes;
    size_t faces=0;
    bool inspect=false;
    Mesh mesh(const std::string& name) {
        if(meshes.count(name)) return meshes.at(name);
        require(name.size()>4&&name.substr(name.size()-4)==".obj","expected .obj");
        auto in=openFile(folder,name,2097152);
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
                        points.size()<40000,"bad OBJ vertex or limit");
                points.push_back(v);
            } else if(op=="usemtl") {
                std::string tag; row>>tag;
                material=tag=="paint"?0x1000000:tag.rfind("glow_",0)==0?
                    (0x2000000|color(tag.substr(5))):color(tag);
            } else if(op=="f") {
                std::vector<Vertex> face;
                std::string part;
                while(row>>part) {
                    int i=integer(part.substr(0,part.find('/')),-40000,40000);
                    i=i<0?static_cast<int>(points.size())+i:i-1;
                    require(i>=0&&i<static_cast<int>(points.size())&&face.size()<32,"bad OBJ face");
                    face.push_back(points[i]);
                }
                require(face.size()>=3,"incomplete OBJ face");
                for(size_t i=2;i<face.size();++i) {
                    require(++faces<=40000&&data->size()<16000,"triangle budget exceeded");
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
        m.halfWidth=value(a[2],1.5f,2.3f)*.5f;
        m.halfLength=value(a[3],3.6f,5.4f)*.5f;
        m.tire=value(a[4],.24f,.45f);
        m.front=value(a[5],.7f,m.halfLength-m.tire);
        m.rear=value(a[6],.7f,m.halfLength-m.tire);
        m.track=value(a[7],.54f,m.halfWidth);
        m.beamHeight=value(a[8],.35f,1.f); m.tailHeight=value(a[9],.4f,1.1f);
        float width=0,front=0,rear=0,height=0;
        for(const auto& t:*m.body) for(auto v:t.v) {
            require(v.y>=.05f&&v.y<=2.55f,"car height outside body envelope");
            width=std::max(width,std::abs(v.x)); height=std::max(height,v.y);
            front=std::max(front,-v.z);rear=std::max(rear,v.z);
        }
        require(std::abs(width-m.halfWidth)<.16f&&std::abs(front-m.halfLength)<.13f&&
                std::abs(rear-m.halfLength)<.13f&&height>1,"car bounds disagree with declared size");
        m.frontZ=(front+.012f)*2.22f/m.halfLength;
        m.rearZ=(rear+.012f)*2.22f/m.halfLength;
        return m;
    }

    void load(Content& next,const std::string& expected) {
        regular(folder,true);
        auto file=openFile(folder,"mod.ini",65536);
        std::string line,id,version,api;
        std::set<std::string> keys;
        bool resetStages=false;
        while(std::getline(file,line)) {
            line=trim(line);
            if(line.empty()||line[0]=='#'||line[0]==';') continue;
            const auto sep=line.find('=');
            require(sep!=line.npos&&line.size()<=4096,"malformed key/value");
            const auto k=trim(line.substr(0,sep)),v=trim(line.substr(sep+1));
            require(!v.empty()&&(k=="stage"||k=="prop"||k=="widget"||keys.insert(k).second),"empty/duplicate key "+k);
            auto& tune=next.tune;
            if(k=="id") id=v;
            else if(k=="api") api=v;
            else if(k=="version") version=v;
            else if(k=="x.min_version") {
                const auto parts=split(v,'.');
                require(parts.size()==3&&v.back()!='.',"x.min_version must be major.minor.patch");
                std::array<int,3> minimum{};
                for(size_t i=0;i<3;++i) {
                    require(parts[i].size()<=5&&parts[i].find_first_not_of("0123456789")==std::string::npos,
                        "invalid x.min_version");
                    minimum[i]=integer(parts[i],0,65535);
                }
                require(minimum<=std::array<int,3>{1,8,0},"requires Revline "+v+" or later");
            }
            else if(k=="name"||k=="author"||k=="license") label(v,100);
            else if(k=="requires") {
                for(const auto& dep:split(v,',')) require(token(dep)&&(inspect||std::find(next.packages.begin(),next.packages.end(),dep)!=next.packages.end()),"load dependency first: "+dep);
            }
            else if(k=="player") next.player=model(v);
            else if(k=="car") next.garage.push_back({expected,model(v)});
            else if(k.rfind("traffic.",0)==0) {
                auto m=model(v);
                require(m.body->size()<=2500,"traffic mesh exceeds 2500 triangles");
                next.traffic[integer(k.substr(8),0,5)]=m;
            }
            else if(k=="power") tune.drive=value(v,.5f,1.6f);
            else if(k=="brakes") tune.brake=value(v,.6f,1.3f);
            else if(k=="grip") tune.grip=value(v,.65f,1.4f);
            else if(k=="steering") tune.steering=value(v,.65f,1.3f);
            else if(k=="drag") tune.drag=value(v,.6f,1.6f);
            else if(k=="wet_loss") tune.wetLoss=value(v,0,.4f);
            else if(k=="traffic_density") next.density=value(v,.3f,1.5f);
            else if(k=="traffic_speed") next.cruise=value(v,.7f,1.2f);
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
            else if(k=="widget") {
                auto a=split(v,',');
                const std::set<std::string> fields={"speed","gear","rpm","score","distance","time","district","load","combo","integrity"};
                require(a.size()==5&&fields.count(a[0])&&next.widgets.size()<24,"bad widget");
                next.widgets.push_back({a[0],value(a[1],0,1260),value(a[2],0,700),value(a[3],12,90),(color(a[4])<<8)|255});
            }
            else if(k.rfind("x.",0)!=0) throw std::runtime_error("unknown key "+k);
        }
        require(id!="-"&&file.eof()&&api=="1"&&token(id)&&id==expected&&token(version),"invalid api, id or version");
        require(std::find(next.packages.begin(),next.packages.end(),id)==next.packages.end(),"duplicate package");
        for(size_t i=0;i<next.knots.size();++i) {
            const auto n=next.knots.size();
            const float delta=next.knots[(i+1)%n]-next.knots[i];
            const float previous=next.knots[i]-next.knots[(i+n-1)%n];
            require(std::abs(delta)<=.47*next.spacing&&std::abs(delta-previous)<=.0023*next.spacing*next.spacing,
                "route has an excessive slope or curvature, increase spacing");
        }
        size_t budget=0;
        for(auto& prop:next.props) {
            require(prop.at<(next.stages.empty()?9240.:next.stages.size()*next.stageLength),"prop outside map");
            budget+=prop.mesh->size();
        }
        require(budget<=50000,"prop budget exceeded");
        for(auto& key:keys) if(key=="player"||key=="car"||key.rfind("traffic",0)==0||key=="power"||key=="brakes"||
            key=="grip"||key=="steering"||key=="drag"||key=="wet_loss"||key=="rain"||key=="route"||
            key=="spacing"||key=="stage_length") next.gameplay=true;
        next.gameplay|=resetStages;
        // Hash parsed package order and referenced assets, normalizing CRLF.
        auto hashFile=[&](const std::string& name,size_t limit){
            auto stream=openFile(folder,name,limit);
            std::string row;
            while(std::getline(stream,row)){
                // Catalogue text, cover and gallery are never simulated.
                if(name=="mod.ini") {
                    const auto key=trim(row.substr(0,row.find('=')));
                    if(key=="name"||key=="author"||key=="license"||key.rfind("x.",0)==0)continue;
                }
                for(unsigned char c:row)next.fingerprint=(next.fingerprint^c)*1099511628211ULL;
                next.fingerprint=(next.fingerprint^10)*1099511628211ULL;
            }
        };
        hashFile("mod.ini",65536);
        for(const auto& entry:meshes)hashFile(entry.first,16777216);
        next.packages.push_back(id);
    }
};

void apply(const fs::path& path,const std::string& id,std::ostream& log,bool inspect=false) {
    auto next=content;
    Loader loader{path,{},0,inspect};
    loader.load(next,id);
    content=std::move(next);
    log<<"OK "<<id<<" triangles="<<loader.faces<<'\n';
}
} // namespace

bool checkPackage(const fs::path& folder,std::ostream& log,bool inspect) {
    try { apply(folder,folder.filename().string(),log,inspect); return true; }
    catch(const std::exception& e) { log<<"ERROR "<<e.what()<<'\n'; return false; }
}

bool mountContent(const fs::path& root,const std::string& order,std::ostream& log) {
    content=Content{};
    bool ok=true;
    try {
        if(order=="loadorder.txt"&&!fs::exists(root/order)) return true;
        regular(root,true);
        auto file=openFile(root,order,8192);
        std::string id;
        int count=0;
        while(std::getline(file,id)) {
            id=trim(id);
            if(id.empty()||id.front()=='#') continue;
            require(++count<=32,"too many packages");
            try {
                require(token(id),"invalid package ID");
                apply(root/id,id,log);
            } catch(const std::exception& e) { log<<"SKIP "<<id<<" "<<e.what()<<'\n'; ok=false; }
        }
    } catch(const std::exception& e) { log<<"ERROR "<<e.what()<<'\n'; ok=false; }
    if(!content.garage.empty()) content.garage.insert(content.garage.begin(),{"-",content.player});
    return ok;
}
} // namespace median
