#include "ContentSync.h"
#include "StaticMesh.h"
#include "Simulation.h"
#include <chrono>
#include <stdexcept>
#include <fstream>
#include <iostream>
#include <sstream>
namespace fs=std::filesystem;
using namespace median;

#define CHECK(expr) do { if(!(expr)) throw std::runtime_error("Failed: " #expr); } while(false)

int main() {
    auto root=fs::temp_directory_path()/("revline-content-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(root)) return 1;
    try {
        // Minimal, self-contained static triangles with no external files.
        std::string json=R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"nodes":[{"mesh":0,"translation":[1,2,3]}]})";
        while(json.size()%4)json+=' ';
        auto word=[](uint32_t n){return std::string(reinterpret_cast<char*>(&n),4);};
        float triangle[]={0,0,0,1,0,0,0,1,0};
        auto glb="glTF"+word(2)+word(64+json.size())+word(json.size())+"JSON"+json+word(36)+word(0x004e4942)+std::string(reinterpret_cast<char*>(triangle),36);
        CHECK(staticObject("test.glb",glb).find("v 1 2 3")!=std::string::npos);
        std::string fbx=R"(; FBX 7.4.0 project file
FBXHeaderExtension: {
 FBXVersion: 7400
}
Objects: {
 Geometry: 1, "Geometry::Test", "Mesh" {
  Vertices: *9 { a: 0,0,0,1,0,0,0,1,0 }
  PolygonVertexIndex: *3 { a: 0,1,-3 }
 }
 Model: 2, "Model::Test", "Mesh" {
  Version: 232
 }
}
Connections: {
 C: "OO",1,2
 C: "OO",2,0
}
)";
        CHECK(staticObject("test.fbx",fbx).find("f -3 -2 -1")!=std::string::npos);
        for(auto name:{"x.fbx","x.glb"}){
            bool rejected=false;
            try{staticObject(name,"broken");}catch(const std::exception&){rejected=true;}
            CHECK(rejected);
        }
        const auto make=[&](std::string id,std::string config) {
            fs::create_directories(root/id);
            std::ofstream(root/id/"mod.ini")<<"api=2\nid="<<id<<"\nversion=1.2.0\ngame=>=2.0.0 <3.0.0\n"<<config<<"\n";
        };
        const auto mount=[&](std::string lines,bool expected=true) {
            std::ofstream(root/"set.txt")<<lines;
            std::ostringstream log;
            if(mountContent(root,"set.txt",log)!=expected) {
                throw std::runtime_error("Unexpected mount result for "+lines+"\n"+log.str());
            }
            return content.fingerprint;
        };
        fs::create_directory(root/"legacy");
        std::ofstream(root/"legacy"/"mod.ini")<<"api=1\nid=legacy\nversion=1.0\naccent=123456\n";
        make("prior","capabilities=hud\nelement=hud,text,rpm,30,10,80,20,123456,255,9000");
        fs::create_directory(root/"third");
        std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\ncapabilities=hud\n"
            "element=hud@br,text,long_g,30,10,80,20,123456,255,1\n";
        CHECK(mount("legacy\nprior\nthird\n")==Digest{}&&content.elements.size()==2);
        const auto box=content.elements.back().bounds(1600,720);
        CHECK(box.x==1490&&box.y==690);
        {
            auto road=[&](std::string options,bool ok=true){
                std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\n"<<options<<"\n";
                return mount("third\n",ok);
            };
            CHECK(road("capabilities=map\nmap.lamps=on")!=Digest{}&&content.streetLights==1);
            road("capabilities=map\nmap.lamps=invalid",false);
            road("capabilities=map\nmap.hide=tree,300,-20,4\nmap.hide=lamp,80,9.62,1");
            CHECK(content.exclusions.size()==2);
            road("capabilities=map\nmap.hide=road,20,0,100",false);
            road("capabilities=graphics\nrender.skybox=../missing.png",false);
            std::ofstream(root/"third"/"sky.obj")<<"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
            road("capabilities=graphics,map\nrender.garage=sky.obj\nrender.studio=-3,-5,2,1,.4,right\nrender.skybox=sky.obj\nmap.lamps=auto,sky.obj");
            CHECK(content.skyMesh&&content.lampMesh&&content.studioMesh&&content.studioRight);
            std::string sequence="capabilities=graphics\nrender.idle=6,2,1,.5\nrender.track=idle,linear,2";
            for(int i=0;i<45;++i)sequence+="\nrender.garage_shot=idle,1,4,2,1,180,0,0,60";
            road(sequence);
            CHECK(content.studioShots.at("idle").size()==45&&content.idleDelay==6&&content.tracks.at("idle").speed==2);
            road("capabilities=graphics\nrender.idle=1,0,1,1",false);
            road("capabilities=graphics\nrender.track=idle,invalid,1",false);
            road("capabilities=graphics\nrender.on=open,set,0,60\nrender.on=click,add,0,55\nrender.on=click,spin,-,15\nrender.on=click,page,main,0\nrender.garage_item=main,emit:click,Test,1,1,100,44,18,FFFFFF,FFFFFF80,AAAAAA,flat,0,0,0,0");
            Content::MenuState state;
            state.dispatch(content,"open");state.dispatch(content,"click");
            CHECK(state.destination=="main");
            state.dispatch(content,"wake");
            CHECK(state.destination.empty());
            CHECK(state.slots[0]==100&&state.spin==15&&(content.studioItems[0].fill&255)==128);
            road("capabilities=graphics\nrender.on=open,set,16,1",false);
            road("capabilities=graphics\nrender.on=open,camera,missing,0",false);
            road("capabilities=graphics\nrender.on=open,exec,cmd,0",false);
            road("capabilities=graphics\nrender.garage=sky.obj\nrender.emitter=area,0,3,0,0,-1,0,FFFFFF,8,2\nrender.surface=.4,.25,.5\nrender.layer=sky.obj,none,0,0,0,15,.2,8,1,1");
            CHECK(content.emitters.size()==1&&content.layers.size()==1&&content.layers.front().mesh==content.studioMesh);
            road("capabilities=graphics\nrender.emitter=directional,0,0,0,0,0,0,FF0000,2,1",false);
            road("capabilities=graphics\nrender.particles=1,1,1,FFFFFF,.1,0,0,1",false);
            road("capabilities=graphics\nrender.garage_item=main,car,Car,60,80,100,30,18,FFFFFF,112233,334455,flat,0,0,0,0,1,stretch,123456,235678,345678,-1");
            auto item=content.studioItems.at(0);
            CHECK(item.left(1720,1)==500&&item.high(800)==110&&item.down==0x235678ffu);
            road("capabilities=graphics\nrender.paint=Ice,99DDFF\nrender.paint=Wine,700023");
            CHECK(content.palette.size()==2&&content.palette[1].rgb==0x700023);
            road("capabilities=graphics\nrender.paint=Invalid,GGGGGG",false);
            auto winter=road("capabilities=map\nmap.scenery=terrain,lights\nroad.surface=snow,0.6");
            CHECK(winter!=Digest{}&&content.surfaceType==1&&content.roadGrip==.6f&&!content.scenery.trees&&!content.scenery.city&&content.scenery.lights);
            CHECK(road("capabilities=map\nmap.scenery=none\nroad.surface=ice,0.4")!=winter);
            CHECK(!content.scenery.terrain&&!content.scenery.structures&&!content.scenery.relief);
            road("capabilities=map\nroad.surface=ice,0",false);
            road("capabilities=map\nmap.scenery=roads",false);
            CHECK(road("capabilities=hud\nhud.mirror=always,42,1.2,112233")==Digest{});
            CHECK(content.mirrorMode==1&&content.mirrorRange==42&&content.mirrorFrame==0x112233);
            road("capabilities=graphics\nrender.sky=1,900",false);
            road("capabilities=graphics\nrender.weather=unknown,1,1",false);
            CHECK(road("capabilities=environment\nroad.markings=5,0.18")==Digest{});
            CHECK(content.dashLength==5&&content.dashWidth==.18f);
            auto flow=road("capabilities=traffic\ntraffic_flow=1.3,0.5,0");
            CHECK(flow!=Digest{}&&content.headwayScale==1.3f&&content.speedSpread==.5f&&content.laneActivity==0);
            CHECK(content.dashLength==3.9f&&content.dashWidth==.144f);
            Sim calm;calm.start(Mode::Practice,42);
            CHECK(!calm.cars.empty());
            CHECK(road("capabilities=traffic,environment\ntraffic_flow=1.3,0.5,0\nroad.markings=2,0.1")==flow);
            Sim visual;visual.start(Mode::Practice,42);
            for(int tick=0;tick<1200;++tick){calm.step({});visual.step({});}
            CHECK(calm.cars.size()==visual.cars.size()&&!calm.cars.empty());
            for(size_t n=0;n<calm.cars.size();++n){
                CHECK(calm.cars[n].s==visual.cars[n].s&&calm.cars[n].x==visual.cars[n].x);
                CHECK(calm.cars[n].speed>=0&&calm.cars[n].speed<60);
            }
            CHECK(road("capabilities=traffic\ntraffic_flow=1.3,0.5,1")!=flow);
            CHECK(road("capabilities=environment\nroad.markings=6,0.22")==Digest{});
            CHECK(road("capabilities=traffic\ntraffic_flow=1.6,1.25,1.5")!=Digest{});
            road("capabilities=environment\nroad.markings=2,0.099",false);
            road("capabilities=environment\nroad.markings=6,0.221",false);
            road("capabilities=traffic\ntraffic_flow=0.2,1,1",false);
            road("capabilities=traffic\ntraffic_flow=1,nan,1",false);
            road("capabilities=environment\nroad.markings=7,0.12",false);
            make("legacyflow","capabilities=traffic\ntraffic_flow=1,1,1");
            mount("legacyflow\n",false);
        }
        make("invalid","capabilities=hud\nelement=hud@br,text,long_g,30,10,80,20,123456,255,1");
        mount("invalid\n",false);
        std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\ncapabilities=physics\nchallenge=0.7\n";
        CHECK(mount("third\n")!=Digest{}&&content.challenge==.7f);
        std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\ncapabilities=physics\nchallenge=4\n";
        mount("third\n",false);
        std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\ncapabilities=mode\nmode.timed=Sprint,15,200,20,30,40,90,1.2\n";
        CHECK(mount("third\n")!=Digest{});
        {
            Sim solo;solo.start(Mode::Rush,1);
            CHECK(solo.remaining()==15);
            solo.score=200;solo.step({});
            CHECK(solo.finished);
            Team seats;seats.start(2,Mode::Rush,1,false,{});
            seats.racers[1].score=200;seats.step({});
            CHECK(seats.finished);
            solo.start(Mode::Rush,1);
            solo.player.speed=0;
            for(int tick=0;tick<1799;++tick)solo.step({});
            CHECK(!solo.finished);
            solo.step({});CHECK(solo.finished&&solo.remaining()==0);
        }
        {
            const auto loadGrade=[&](const std::string& grade){
                std::ofstream(root/"third"/"mod.ini")<<"api=3\nid=third\nversion=1.0.0\ncapabilities=graphics\n"
                  "render.material=1.1,-0.12,1,1\nrender.light=1.2,1.4,1,1,1\nrender.sky=0.5,1.2\nrender.weather=leaves,-2,0.4\nrender.grade="<<grade<<"\n";
                CHECK(mount("third\n")==Digest{});
            };
            loadGrade("replace,contrast:1.12,night:0.02");
            CHECK(content.cloudScale==.5f&&content.precipitation==1&&content.wind==-2);
            CHECK(content.render.replace&&content.render.grade.size()==2&&content.render.material[1]==-.12f);
            for(auto bad:{"extend,unknown:0","replace,exposure:99","replace,night:nan","replace,night:0,night:0"}){
                loadGrade(bad);
                CHECK(content.render.grade.empty()&&!content.render.replace&&!content.render.warning.empty());
            }
        }
        {
            fs::copy(fs::path("examples")/"courier.truck",root/"courier.truck",fs::copy_options::recursive);
            mount("courier.truck\n");
            const auto& rig=content.garage.back().car;
            CHECK(rig.sizeAware()&&rig.halfLength==3.88f&&rig.tandem==1.1f&&rig.wheelMesh);
            CHECK(rig.cameras[1].forward==3.13f&&rig.cameras[0].height==0);
            const auto config=root/"courier.truck"/"mod.ini";
            std::ostringstream automatic;
            {
                std::ifstream input(config);
                for(std::string line;std::getline(input,line);)
                    if(line.find("finish.cabin_camera=")!=0)automatic<<line<<"\n";
            }
            std::ofstream(config)<<automatic.str()<<"finish.cabin_camera=auto\n";
            mount("courier.truck\n");
            const auto cab=content.garage.back().car.cameras[1];
            CHECK(cab.height>2&&cab.height<2.4f&&cab.forward>2.6f);
            {
                std::ofstream fleet(config);
                fleet<<"api=3\nid=courier.truck\nversion=1.0.0\ncapabilities=vehicle\n";
                for(int i=0;i<6;++i)
                    fleet<<"traffic."<<i<<"=Courier Six,courier.obj,2.62,7.76,0.46,2.64,1.80,1.10,0.74,0.61\n"
                         <<"fleet."<<i<<".tandem=1.10\n";
            }
            mount("courier.truck\n");
            Sim traffic;
            traffic.start(Mode::Flow,42);
            CHECK(!traffic.cars.empty());
            for(const auto& car:traffic.cars){
                CHECK(car.halfLength==3.88f&&car.halfWidth==1.31f);
                CHECK(content.traffic[static_cast<unsigned>(car.body)].tandem==1.1f);
            }
            fs::create_directory(root/"mini");
            std::ofstream(root/"mini"/"micro.obj")<<"v -0.6 0.1 -1.2\nv 0.6 0.1 -1.2\nv 0.6 0.1 1.2\n"
                "v -0.6 0.1 1.2\nv 0 1 0\nf 1 2 3 4\nf 1 5 2\nf 2 5 3\nf 3 5 4\nf 4 5 1\n";
            const auto mini=[&](int api,std::string extra,bool valid){
                std::ofstream(root/"mini"/"mod.ini")<<"api="<<api<<"\nid=mini\nversion=1.0.0\ncapabilities=vehicle\n"
                    "car=Micro,micro.obj,1.2,2.4,0.18,0.6,0.6,0.45,0.45,0.5\n"<<extra;
                mount("mini\n",valid);
            };
            mini(3,"finish.chase_camera=0,2,-5,-10\nfinish.bumper_camera=0,0.4,1.4,0\nfinish.hood_camera=0,1.2,0.8,-5\n",true);
            CHECK(content.garage.back().car.cameras[0].forward==-5);
            mini(2,"",false);
            for(auto field:{"tandem=0.1","bumper_camera=0,1,0,0","cabin_camera=0,nan,0,0","chase_camera=0,2,-5,99",
                            "part.test=micro.obj,1","wheel_mesh=micro.obj","socket.test=0,1,0,0\nfinish.part.test=micro.obj,5"})
                mini(3,std::string("finish.")+field+"\n",false);
        }
        auto model=std::string("capabilities=vehicle,physics\ncar=GT,sprint.obj,1.92,4.54,0.34,1.38,1.44,0.862,0.55,0.62\n");
        for(auto id:{"quick","tour"}) {
            make(id,model+(id==std::string("quick")?
                "vehicle.power=1.35\nfinish.steering=classic\nfinish.cluster=digital\nfinish.accessory=gauge\n"
                "finish.wheel=000000\nfinish.ambient=623AF6\nfinish.rim_color=ECECEC\nfinish.underglow=13579A\n"
                "finish.stance=-0.045\nfinish.camber=-4\nfinish.rear_lamp_z=-0.12\nfinish.lamp_width=1.15\nfinish.tire_width=0.85\nfinish.lamp_shape=round":
                "vehicle.power=0.75"));
            fs::copy_file(fs::path("mods")/"sprint.gt"/"sprint.obj",root/id/"sprint.obj");
        }
        make("base","capabilities=physics,traffic\ntraffic_density=1.1\npower=1.15\nbrakes=0.9");
        make("panel","capabilities=hud,audio\nhud_mode=replace\n"
            "element=hud,dial,rpm,40,40,120,120,ffaa55,255,8000\n"
            "element=popup,action,weather,30,30,300,22,ffffff,255,1\n"
            "audio.ui=click.wav\naudio.traffic=click.wav\naudio.environment=click.wav\naudio.engine=click.wav");
        std::string wav="RIFF";
        auto le=[&](int v,int n){for(int i=0;i<n;++i)wav+=char(v>>(i*8));};
        le(4836,4);wav+="WAVEfmt ";le(16,4);le(1,2);le(1,2);le(48000,4);
        le(96000,4);le(2,2);le(16,2);wav+="data";le(4800,4);
        for(int i=0;i<2400;++i)le(8192,2);
        std::ofstream(root/"panel"/"click.wav",std::ios::binary)<<wav;
        CHECK(mount("panel\n")==Digest{}&&content.fullHud&&content.elements.size()==2);
        for(auto& clip:content.samples)CHECK(clip.size()==2400&&clip[480]==.25f);
        make("enginecar","capabilities=vehicle,audio\naudio.engine=motor.wav\n"+model.substr(model.find("car=")));
        fs::copy_file(root/"quick"/"sprint.obj",root/"enginecar"/"sprint.obj");
        std::ofstream(root/"enginecar"/"motor.wav",std::ios::binary)<<wav;
        mount("enginecar\ntour\n");
        CHECK(content.engines.size()==1&&content.samples[0].empty()&&content.player.engineClip==-1);
        CHECK(content.garage.at(1).car.engineClip==0&&content.garage.at(2).car.engineClip==-1);
        fs::create_directories(root/"hudcontrols");
        std::ofstream(root/"hudcontrols"/"mod.ini")<<"api=3\nid=hudcontrols\nversion=1.2.0\ncapabilities=hud\n"
            "element=popup@tr,glass,-,20,30,240,198,102137,230,1\n"
            "element=hud,text_center,mph,64,120,100,36,ffaa55,255,1,local.imperial,1,1,speed,50,200\n"
            "element=popup@tr,toggle,local.imperial,30,50,200,36,ffffff,255,1\n"
            "element=popup@tr,slider,master,30,100,200,40,ffffff,255,1\n"
            "element=popup@tr,button,close,30,150,200,36,ffffff,255,1";
        make("second","capabilities=hud\n"
            "element=popup@bl,slider,local.imperial,12,30,200,56,ffffff,255,1\n"
            "element=hud,bar,local.imperial,60,80,150,15,ffaa55,255,100");
        CHECK(mount("hudcontrols\nsecond\n")==Digest{}&&content.elements.size()==7);
        const auto& controls=content.elements;
        CHECK(controls[1].centered&&controls[1].second=="speed");
        CHECK(controls[1].conditionSlot==2&&controls[2].fieldSlot==2&&controls[6].fieldSlot==5);
        auto corner=controls[0].bounds(1920,720);
        CHECK(corner.x==1660&&corner.y==30&&corner.w==240&&corner.h==198);
        corner=controls[5].bounds(640,720);
        CHECK(corner.x==6&&corner.y==677&&corner.w==100&&corner.h==28);
        std::cout<<"PASS popup anchoring in wide and split views, private controls, local-only fingerprint\n";
        make("hud","capabilities=hud\naccent=cc0088");
        CHECK(mount("hud\n")==Digest{});
        auto a=mount("tour\nbase\nquick\n");
        CHECK(a!=Digest{}&&content.sharedMods.size()==3);
        CHECK(a==mount("quick\nhud\nbase\ntour\n"));
        CHECK(content.garage.size()==3&&content.garage[1].id=="quick");
        auto quick=content.garage[1].car,slow=content.garage[2].car;
        CHECK(quick.hoodTop>0&&quick.hoodEye()>quick.hoodTop+.5f);
        for(auto& t:*quick.body)for(auto point:t.v)
            if(point.z<-quick.hoodMount())CHECK(point.y<quick.hoodEye()-.5f);
        CHECK(quick.cluster==CarModel::Cluster::Digital&&quick.steering==CarModel::Steering::Classic);
        CHECK(quick.accessory==CarModel::Accessory::Gauge&&quick.wheel==0&&quick.ambient==0x623AF6);
        CHECK(quick.rimColor==0xECECEC&&quick.underglow==0x13579A&&quick.roundLamps);
        CHECK(quick.camber==-4&&quick.rearLampZ==-.12f);
        CHECK(quick.stance==-.045f&&quick.tireWidth==.85f&&quick.lampWidth==1.15f);
        CHECK(slow.cluster==CarModel::Cluster::Default&&slow.ambient>0xffffff&&!slow.roundLamps);
        CHECK(quick.tuning.resolve(content.tune).brake==.9f);
        CHECK(content.player.tuning.resolve(content.tune).drive==1.15f);
        std::array<CarModel,4> cars{quick,slow};
        Team t;
        t.start(2,Mode::Practice,42,false,cars);
        std::array<DriveInput,4> in{};
        in[0].throttle=in[1].throttle=1;
        for(int i=0;i<120;++i)t.step(in);
        CHECK(t.racers[0].player.speed>t.racers[1].player.speed+1);
        CHECK(content.tune.drive==1.15f);
        std::cout<<"PASS stable garage, inherited per-car Sport tuning, independent team seats\n";
        auto bad=[&](const std::string& extra) {
            make("bad",extra);
            auto prior=content.fingerprint;
            mount("bad\n",false);
            CHECK(prior==content.fingerprint);
        };
        bad(model+"budget.triangles=1");
        bad(model+"budget.mesh_bytes=4");
        fs::copy_file(root/"quick"/"sprint.obj",root/"bad"/"sprint.obj");
        const auto cockpit=model+"vehicle.power=1\n";
        const std::string wheel=
            "v -.14 -.02 0\nv .14 -.02 0\nv .14 .02 0\nv -.14 .02 0\nf 1 2 3 4\n"
            "v -.17 -.09 0\nv -.135 -.09 0\nv -.135 .09 0\nv -.17 .09 0\nf 5 6 7 8\n"
            "v .135 -.09 0\nv .17 -.09 0\nv .17 .09 0\nv .135 .09 0\nf 9 10 11 12\n";
        const std::string wheelKey="finish.steering_obj=wheel.obj\n";
        const std::string dash="finish.dash_item=gauge,RPM,.03,0,-.82,1,-10,F1F2F3\n";
        make("cabin",wheelKey+cockpit+dash+
            "finish.dash_item=sticker,GT 2,.23,0,-.8,1,0,FFFFFF\n"
            "finish.dash_item=prop,figure.obj,.45,0,-.9,1.2,45,FF7700\n"
            "finish.shifter=.10,.05,.11\nfinish.pedals=0,0,0,.7\n"
            "finish.glass_tint=000000,.22\nfinish.mirrors=.08,.075,-.09,.85,-12");
        fs::copy_file(root/"quick"/"sprint.obj",root/"cabin"/"sprint.obj");
        std::ofstream(root/"cabin"/"wheel.obj")<<wheel;
        std::ofstream(root/"cabin"/"figure.obj")<<"v 0 0 0\nv .05 0 0\nv .02 .10 .01\nf 1 2 3\n";
        auto cockpitId=mount("cabin\n");
        auto driver=content.garage.at(1).car;
        CHECK(driver.steeringMesh&&driver.steeringMesh->size()==6&&driver.dashItems.size()==3);
        CHECK(driver.dashItems[0].label=="RPM"&&driver.dashItems[1].label=="GT 2"&&driver.dashItems[2].mesh);
        CHECK(driver.mirrors&&driver.mirrorYaw==-12&&driver.glassTint==0&&driver.tintAlpha==.22f);
        CHECK(driver.shifter&&driver.shifterX==.10f&&driver.pedals&&driver.pedalScale==.7f);
        std::ofstream(root/"cabin"/"wheel.obj",std::ios::app)<<"# new revision\n";
        CHECK(mount("cabin\n")!=cockpitId);
        std::ofstream(root/"cabin"/"mod.ini")<<"api=3\nid=cabin\nversion=1.2.1\n"<<cockpit
            <<"finish.interior=no_hood,no_wings,mirror,no_wheel\nfinish.object=figure.obj,0,1,-1,1,0,45,0,FFFFFF\n"
            <<"finish.console=off\nfinish.handbrake=figure.obj,0,.4,0,1,0,0,0,FFFFFF\nfinish.lever=off\nfinish.wipers=beam\n"
            <<"finish.wheel_offset=.02,0,0,.01,0,0,0,0,0,0,0,.1\nfinish.glass_plane=.82,-1,.52,.83,.7,0\n"
            <<"finish.blades=-.62,-.03,.55,.04,1.35,1.2\nfinish.glass_fx=1.2,2,.1,.05,.9,775533,C0CCDD,CCFFFF\n"
            <<"finish.clutch=off\nfinish.brake=stock,0,0,0,1.1\nfinish.accelerator=figure.obj\nfinish.passenger=figure.obj\n"
            <<"finish.panel=SPEED,0,0.9,-0.8,1,20,11CCFF\n";
        mount("cabin\n");
        auto custom=content.garage.at(1).car;
        CHECK(custom.glass.wash==.9f&&custom.glass.dirtColor==0x775533&&custom.glass.bladeColor==0xccffff);
        CHECK(custom.wheelOffset[3].z==.1f&&custom.glass.length==.55f&&custom.glass.dust==.1f&&custom.glass.front==-1);
        bad(cockpit+"finish.blades=0,0,0,0,0,0");
        CHECK(!custom.hoodVisible&&!custom.wingVisible&&custom.physicalMirror&&!custom.wheelVisible);
        CHECK(custom.footwell[0].hidden&&custom.footwell[1].scale==1.1f&&custom.footwell[2].mesh&&custom.passengerMesh);
        CHECK(!custom.consoleVisible&&custom.hideLever&&custom.beamWiper&&custom.cabinObjects.back().motion==1);
        CHECK(custom.cabinObjects.size()==2&&custom.panels.size()==1&&custom.panels[0].source=="SPEED");
        bad(cockpit+"finish.steering_obj=../wheel.obj");
        for(auto obj:{"v 0 0 0\nv .001 0 0\nv 0 .001 0\nf 1 2 3\n",
                      "v 0 0 0\nv .16 .16 0\nv 0 .1 0\nf 1 2 3\n",
                      "v -.14 -.14 0\nv .14 -.14 0\nv .14 .14 0\nv -.14 .14 0\nf 1 2 3 4\n"}){
            std::ofstream(root/"bad"/"wheel.obj")<<obj;
            bad(cockpit+wheelKey);
        }
        std::ofstream(root/"bad"/"wheel.obj")<<wheel;
        bad(cockpit+wheelKey+"finish.steering=sport");
        bad(cockpit+dash+dash);
        bad(cockpit+"finish.dash_item=gauge,RPM,-.34,0,-.8,1,0,FFFFFF");
        bad(cockpit+"finish.dash_item=sticker,TOO LONG TO FIT,.1,0,-.8,1,0,FFFFFF");
        bad(cockpit+"finish.dash_item=prop,wheel.obj,.1,0,-.8,1,0,FFFFFF");
        bad(cockpit+"finish.mirrors=0,0,0,1,13");
        bad(cockpit+"finish.shifter=-.081,0,0");
        bad(cockpit+"finish.pedals=0,nan,0,1");
        bad(cockpit+"finish.glass_tint=111111,.221");
        std::cout<<"PASS cockpit mesh coverage, mounts, mirrored controls, bounded tint, shared identity and rollback\n";
        bad(model+"budget.triangles=1");
        bad(model+"budget.mesh_bytes=4");
        bad(model+"budget.mesh_bytes=33554433");
        bad(model+"vehicle.power=1e99");
        bad(model+"finish.contact=0,1,0");
        bad("capabilities=hud\nhud_mode=replace");
        bad("capabilities=hud\nelement=hud,text,rpm,0,0,120,20,ffffff,255,1,speed,99,10");
        bad("capabilities=hud\nelement=hud,dial,rpm,0,0,80,70,ffaa44,255,8000");
        bad("capabilities=hud\nelement=popup,action,shell,0,0,100,22,ffffff,255,1");
        bad("capabilities=hud\nelement=popup@xx,slider,master,0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=hud,slider,master,0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=popup,slider,brakes,0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=popup,button,quit,0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=popup,toggle,local.unknown(),0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=popup,toggle,fps,0,0,180,42,ffffff,255,1,rpm,0,9000");
        bad("capabilities=hud\nelement=hud,bar,local.missing,0,0,180,42,ffffff,255,1");
        bad("capabilities=hud\nelement=popup,action,fps,0,0,180,42,ffffff,255,1\n"
            "element=popup@br,toggle,fps,10,120,160,32,ffffff,255,1");
        bad("capabilities=audio\naudio.ui=../menu.wav");
        std::ofstream(root/"bad"/"click.wav",std::ios::binary)<<"RIFF";
        bad("capabilities=audio\naudio.ui=click.wav");
        bad(model+"finish.headlamp=FF0000");
        bad(model+"finish.interior=unsupported");
        bad(model+"finish.steering=0");
        bad(model+"finish.cluster=unknown");
        bad(model+"finish.accessory=../object");
        bad(model+"finish.dash=0xFF0000");
        bad(model+"finish.ambient=ZZZZZZ");
        bad(model+"finish.lamp_offset=nan");
        bad(model+"finish.tire_width=1.181");
        bad(model+"finish.stance=-0.046");
        bad(model+"finish.lamp_shape=file");
        bad(model+"fleet.1.rims=touring");
        bad("capabilities=vehicle\nfinish.rims=sport");
        bad("capabilities=hud\ntraffic_speed=1.2");
        bad("capabilities=physics\nrequires=missing\npower=1.2");
        bad("capabilities=map\nroute=0,1000,1,2");
        bad("capabilities=environment\nprop=sprint.obj,12,0,2,0,1");
        bad("capabilities=physics\nnative_library=evil.dll");
        bad(model+"vehicle.grip=nan");
        make("patch","component_of=base\noverrides=base\ncapabilities=physics\npower=1.05");
        CHECK(mount("patch\nbase\n")!=a&&content.tune.drive==1.05f);
        auto before=content.fingerprint;
        std::ostringstream report;
        CHECK(validatePackage(root/"quick",report));
        CHECK(content.fingerprint==before);
        auto first=mount("quick\n");
        std::ofstream(root/"quick"/"sprint.obj",std::ios::app)<<"\n# new revision\n";
        CHECK(first!=mount("quick\n"));
        std::ofstream(root/"quick"/"sprint.obj",std::ios::app)<<"f 1e0 2 3\n";
        mount("quick\n",false);
        make("mixed","capabilities=traffic,hud\ntraffic_speed=1.1\naccent=cc0088");
        auto mixed=mount("mixed\n");
        make("mixed","capabilities=traffic,hud\naccent=ffee77\ntraffic_speed=1.1");
        CHECK(mixed==mount("mixed\n"));
        make("density","capabilities=traffic\ntraffic_speed=1.1");
        CHECK(mount("density\n")!=Digest{}&&content.gameplay);
        std::cout<<"PASS staged rollback, overrides, asset hashes, limits, traffic identity\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        std::error_code ec;
        fs::remove_all(root,ec);
        return 1;
    }
    fs::remove_all(root);
}
