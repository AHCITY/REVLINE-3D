#pragma once

#include <array>
#include <algorithm>
#include <map>
#include <cstdint>
#include <vector>
#include <string>
#include <filesystem>
#include <iosfwd>
#include <memory>

namespace median {

// Mounted once at startup. The simulation and renderer share the same dimensions
// and analytic centerline. The audio thread never accesses package storage.
struct Tuning {
    float drive=1, brake=1, grip=1, steering=1, drag=1, wetLoss=.105f;
};
struct Vertex { float x,y,z; };
struct Triangle { Vertex v[3]; unsigned rgb; float shade; };
using Mesh = std::shared_ptr<const std::vector<Triangle>>;
// Unspecified per-model values inherit the final global Sport settings.
struct CarTuning {
    float drive=-1, brake=-1, grip=-1, steering=-1, drag=-1, wetLoss=-1;
    Tuning resolve(Tuning t) const {
        if(drive>=0) t.drive=drive;
        if(brake>=0) t.brake=brake;
        if(grip>=0) t.grip=grip;
        if(steering>=0) t.steering=steering;
        if(drag>=0) t.drag=drag;
        if(wetLoss>=0) t.wetLoss=wetLoss;
        return t;
    }
};
struct CarModel {
    Mesh body,wheelMesh;
    struct CameraMount {float right{},height{},forward{},pitch{};};
    std::array<CameraMount,4> cameras{};
    float bodyHeight{},tandem{};
    bool sizeAware()const{return bodyHeight>0;}
    float halfWidth=.92f, halfLength=2.22f, tire=.335f, front=1.31f, rear=1.45f;
    float frontZ=2.229f, rearZ=2.194f;
    float beamHeight=.53f, tailHeight=.56f, track=.823f;
    // Visual only. The loader measures the actual forward mesh at this mount.
    float hoodTop=0;
    float hoodMount()const{return halfLength*.49f;}
    float hoodEye()const{
        float surface=hoodTop>0?hoodTop:beamHeight+.25f;
        return surface+.43f+.07f*halfLength;
    }
    std::string name="Coupe",liveryKey;
    // Built-in visual styles reuse existing simulation and network body classes.
    enum class Style { Standard, Sable, Rally, Kestrel, Arden };
    Style style=Style::Standard;
    CarTuning tuning;
    // Finish belongs to a model, never the shared OBJ. Keep automatic colours
    // distinct from black trim and from the permitted illuminated colours.
    enum class Rims { Default, Sport, Touring, Rally };
    enum class Cabin { Default, Coupe, Touring, Rally };
    Rims rims=Rims::Default;
    Cabin cabin=Cabin::Default;
    unsigned trim=0x1000000, headlamp=0, taillamp=0;
    float sideInset=0, frontInset=0, rearInset=0;
    unsigned underglow=0, rimColor=0;
    int engineClip=-1;
    struct Glass {
        float base=.823f,front=-1.088f,rise=.523f,run=.853f,width=.703f;
        float left=-.63f,right=-.035f,length=.60f,rest=.04f,sweep=1.37f,speed=1;
        float drops=1,streak=1,dust=0,fog=0,wash=0;
        unsigned dirtColor=0x594226,hazeColor=0xb5c7cc,bladeColor=0xcedfff;
        bool disabled=false,exterior=false;
    } glass;
    std::array<Vertex,4> wheelOffset{};
    float camber=0,frontLampY=0,frontLampZ=0,rearLampY=0,rearLampZ=0;
    float stance=0, tireWidth=1, lampOffset=0, lampWidth=1, lampHeight=1;
    bool roundLamps=false;
    enum class Steering { Default, Sport, Touring, Rally, Classic };
    enum class Cluster { Default, Twin, Sport, Digital };
    enum class Accessory { None, Gauge, Miniature };
    Steering steering=Steering::Default;
    Cluster cluster=Cluster::Default;
    Accessory accessory=Accessory::None;
    unsigned dash=0x1000000, upholstery=0x1000000, wheel=0x1000000;
    unsigned stitch=0x1000000, instruments=0x1000000, ambient=0x1000000;
    // API 2 cockpit additions are visual only. Immutable geometry can be
    // shared by different seats and is validated at mount time.
    Mesh steeringMesh;
    struct DashItem {
        enum class Kind {Prop, Sticker, Gauge};
        Kind kind=Kind::Prop;
        Mesh mesh;
        float x{},y{},z{},scale=1,angle{};
        unsigned color=0xffffff;
        std::string label;
    };
    std::vector<DashItem> dashItems;
    struct CabinObject { Mesh mesh; float x,y,z,scale,pitch,yaw,roll;unsigned tint;int motion=0; };
    std::vector<CabinObject> cabinObjects;
    struct Panel {std::string source;float x,y,z,scale,yaw;unsigned ink;};
    std::vector<Panel> panels;
    bool shell=true,clusterVisible=true,wheelVisible=true,wingVisible=true,consoleVisible=true;
    bool pillarsVisible=true,hoodVisible=true,physicalMirror=false;
    struct Pedal { Mesh mesh;bool hidden=false;float x=0,y=0,z=0,scale=1; };
    std::array<Pedal,3> footwell{};
    Mesh passengerMesh,wiperMesh;
    bool beamWiper=false,hideLever=false;
    bool shifter{},pedals{},mirrors{};
    float shifterX{},shifterY{},shifterZ{};
    float pedalX{},pedalY{},pedalZ{},pedalScale=1;
    unsigned glassTint{};
    float tintAlpha{};
    float mirrorX{},mirrorY{},mirrorZ{},mirrorScale=1,mirrorYaw{};
};
struct Prop {
    Mesh mesh;
    float at=0, lateral=12, y=0, angle=0, scale=1;
};
struct Stage {
    std::string name, sign;
    int biome=0;
    float night=0,rain=0;
};
struct Widget {
    std::string field;
    float x,y,size;
    unsigned color;
};
using Digest = std::array<std::uint8_t,32>;
struct ModIdentity {
    std::string id,version;
    Digest digest{};
};
struct HudElement {
    static constexpr size_t maxItems=256;
    bool popup{};
    std::string kind,field;
    float x,y,w,h,limit;
    unsigned rgba;
    std::string condition;
    float low=0,high=0;
    // -1 is the near edge, 0 the original centered canvas, +1 the far edge.
    int anchorX{},anchorY{};
    int fieldSlot=-1,conditionSlot=-1,secondSlot=-1;
    std::string second;
    float secondLow=0,secondHigh=0;
    bool centered=false;
    bool interactive()const{return kind=="action"||kind=="toggle"||kind=="slider"||kind=="button";}
    struct Box {float x,y,w,h;};
    Box bounds(float width,float height)const{
        const float sx=width/1280.f,sy=height/720.f,s=sx<sy?sx:sy;
        const float left=anchorX>0?width-(x+w)*s:anchorX<0?x*s:(width-1280*s)*.5f+x*s;
        const float top=anchorY>0?height-(y+h)*s:anchorY<0?y*s:(height-720*s)*.5f+y*s;
        return {left,top,w*s,h*s};
    }
};
struct TimedRules {
    std::string name;
    int seconds=90,goal=0,clean=70,close=155,razor=290;
    float minimumSpeed=31.f,spawnRate=1.f;
    bool custom()const{return !name.empty();}
    std::string description()const{
        return std::to_string(seconds)+" seconds. "+(goal?"First to "+std::to_string(goal)+" points.":"Highest score wins.");
    }
};
struct RenderMod {
    float bloom=1,fog=1,reflection=1,sun=1,lamps=1;
    std::array<float,4> material{1,0,1,1};
    struct Operation {std::string name;float value;};
    std::vector<Operation> grade;
    bool replace=false;
    std::string owner,warning;
};
struct StudioItem {
    std::string page,action,caption,style;
    float x{},y{},w{},h{},size{},delay{},duration{},dx{},dy{};
    unsigned text{},fill{},focus{},hover{},down{},selected{};
    int slot=-1;
    float anchorX=.5f,anchorY=.5f;
    float left(float width,float a)const{return x+dx*(1-a)+std::max(0.f,anchorX)*(width-1280);}
    float top(float height,float a)const{return y+dy*(1-a)+std::max(0.f,anchorY)*(height-720);}
    float span(float width)const{return w+(anchorX<0?width-1280:0);}
    float high(float height)const{return h+(anchorY<0?height-720:0);}
    bool interactive()const{return action!="label"&&action!="panel";}
    float amount(float t)const{
        if(t<delay)return 0;
        if(duration<=0||t>=delay+duration)return 1;
        const float f=1-(t-delay)/duration;
        return 1-f*f*f;
    }
};
struct StudioShot {
    float duration,side,ahead,height,yaw,pitch,roll,fov;
};
struct Content {
    std::vector<StudioItem> studioItems,homeItems;
    struct Command {std::string op,arg;int amount;};
    std::map<std::string,std::vector<Command>> handlers;
    std::map<std::string,std::string> art;
    size_t artBytes=0;
    struct Layer {
        Mesh mesh;
        std::string image;
        float x,y,z,spin,bob,period,opacity,tile,radius;
    };
    std::vector<Layer> layers;
    struct Emitter {std::string kind;Vertex pos,aim;unsigned rgb;float strength,spread;};
    std::vector<Emitter> emitters;
    struct Swatch {std::string name;unsigned rgb;};
    std::vector<Swatch> palette;
    float studioRough=.55f,studioMetal=0,studioAmbient=.3f;
    float floorRadius=0,floorMirror=0,floorBlur=0;
    size_t layerFaces=0;
    struct WeatherFx {
        float density=1,fall=1,width=1,period=0,peak=0,waves=0,frequency=1;
        unsigned tint=0xc7e0ff;
    } weatherFx;
    struct MenuState {
        std::array<int,16> slots{};
        std::string camera;
        float spin=0;
        std::string destination;
        void dispatch(const Content& data,const std::string& event){
            destination.clear();
            auto found=data.handlers.find(event);
            if(found==data.handlers.end())return;
            for(const auto& cmd:found->second){
                if(cmd.op=="page"){destination=cmd.arg;continue;}
                if(cmd.op=="camera"){camera=cmd.arg=="auto"?"":cmd.arg;continue;}
                if(cmd.op=="spin"){spin=float(cmd.amount);continue;}
                auto& n=slots[std::stoi(cmd.arg)];
                if(cmd.op=="set")n=cmd.amount;
                if(cmd.op=="add")n=std::clamp(n+cmd.amount,0,100);
                if(cmd.op=="toggle")n=n?0:100;
                if(cmd.op=="when"&&n!=cmd.amount)break;
            }
        }
    };
    float idleDelay=5,idleIn=2.2f,idleOut=.8f,handover=1.1f;
    struct Track {bool ease;float speed;};
    std::map<std::string,Track> tracks;
    std::map<std::string,std::vector<StudioShot>> studioShots;
    RenderMod render;
    TimedRules timed;
    float challenge=.5f;
    std::vector<HudElement> elements;
    bool fullHud=false;
    // PCM is decoded and bounded before the audio device opens.
    std::array<std::vector<float>,4> samples;
    std::vector<std::vector<float>> engines;
    Digest fingerprint{};
    std::vector<ModIdentity> sharedMods;
    std::map<std::string,std::string> sharedOwners;
    Tuning tune;
    CarModel player;
    struct Entry { std::string id; CarModel car; };
    std::vector<Entry> garage;
    std::array<CarModel,6> traffic{};
    std::vector<float> knots;
    std::vector<Stage> stages;
    std::vector<Prop> props;
    std::vector<Widget> widgets;
    double spacing=180, stageLength=1540;
    float night=-1,rain=-1,density=1,cruise=1,drawScale=1,treeScale=1;
    float headwayScale=1,speedSpread=1,laneActivity=1;
    float dashLength=3.9f,dashWidth=.144f;
    unsigned sky=0xdf997f, asphalt=0x4f515b, foliage=0x314e4b;
    unsigned accent=0x76f4d5ff, redline=0xff694aff;
    struct Scenery {
        bool trees=true,city=true,relief=true,terrain=true,structures=true,lights=true;
    } scenery;
    struct Exclusion {std::string kind;float at,lateral,radius;};
    std::vector<Exclusion> exclusions;
    std::string skyImage,skyDayImage;
    bool skyLife=false,meteors=true;
    unsigned starCount=620;
    float starDrift=1,twinkle=.28f;
    float studioYaw=0,studioPitch=0,studioRoll=0,studioFov=0;
    Mesh skyMesh,lampMesh,studioMesh;
    float studioSide=-3.58f,studioAhead=-5.35f,studioHeight=2.03f,studioTarget=.75f,studioNight=.1f;
    bool studioRight=false;
    float studioOrbit=0,studioBob=0,studioPeriod=10;
    float garageX=-1,garageY=194,garageStep=54;
    unsigned garageIdle=0x0a1924d8,garageFocus=0x15413ff5,garageText=0xffffffff,garageAccent=0xffffffff;
    bool garageFlat=false;
    int streetLights=0;
    float roadGrip=1;
    int surfaceType=0;
    float cloudScale=1,mountainScale=1,wind=1,storm=0,mirrorScale=1,mirrorRange=69;
    int precipitation=0,mirrorMode=0;
    unsigned mirrorFrame=0x0a1115;
    float gaugeScale=1;
    int gaugeCorner=1, frameLimit=0;
    bool hideScore=false,hideDial=false,hideStatus=false;
    std::vector<std::string> packages;
    bool gameplay=false;
    double route(double s,bool derivative) const;
    int stage(double s) const;
    float condition(double s,bool wet) const;
};
inline Content content;
// Validation is side-effect free. Only the game's successful mount publishes content.
bool validateSelection(const std::filesystem::path& root,const std::vector<std::string>& ids,std::ostream& log);
bool validateSet(const std::filesystem::path& root,const std::string& order,std::ostream& log);
CarModel liveryModel(const std::filesystem::path& folder);
bool validatePackage(const std::filesystem::path& folder,std::ostream& log,bool inspect=false);
bool mountContent(const std::filesystem::path& root,const std::string& order,std::ostream& log);
bool previewContent(const std::filesystem::path& root,const std::string& order,std::ostream& log);
} // namespace median
