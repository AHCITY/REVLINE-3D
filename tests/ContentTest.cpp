#include "ContentSync.h"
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
        auto model=std::string("capabilities=vehicle,physics\ncar=GT,sprint.obj,1.92,4.54,0.34,1.38,1.44,0.862,0.55,0.62\n");
        for(auto id:{"quick","tour"}) {
            make(id,model+std::string("vehicle.power=")+(id==std::string("quick")?"1.35":"0.75"));
            fs::copy_file(fs::path("mods")/"sprint.gt"/"sprint.obj",root/id/"sprint.obj");
        }
        make("base","capabilities=physics,traffic\ntraffic_density=1.1\npower=1.15\nbrakes=0.9");
        make("hud","capabilities=hud\naccent=cc0088");
        CHECK(mount("hud\n")==Digest{});
        auto a=mount("tour\nbase\nquick\n");
        CHECK(a!=Digest{}&&content.sharedMods.size()==3);
        CHECK(a==mount("quick\nhud\nbase\ntour\n"));
        CHECK(content.garage.size()==3&&content.garage[1].id=="quick");
        auto quick=content.garage[1].car,slow=content.garage[2].car;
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
        bad(model+"budget.triangles=1");
        bad(model+"budget.mesh_bytes=4");
        bad(model+"budget.mesh_bytes=33554433");
        bad(model+"vehicle.power=1e99");
        bad(model+"finish.contact=0,1,0");
        bad(model+"finish.headlamp=FF0000");
        bad(model+"finish.cabin=unsupported");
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