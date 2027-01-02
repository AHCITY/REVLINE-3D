#include "Workshop.h"

namespace manager {
void workshopChecks(Library& original) {
    Temporary temp(original.home);
    Library lib(temp.dir,original.game);
    write(lib.home/"seeded-v2","1");
    lib.init();
    auto art=median::parseManifest("api=3\nid=studio.art\nversion=1.0.0\ncapabilities=graphics\nrender.image=logo.png\nrender.garage=room.obj\nrender.layer=ring.obj,logo.png,0,1,0,0,0,1,1,1\n");
    auto required=projectAssets(art);
    require(required.size()==3&&required.count("logo.png")&&required.count("room.obj")&&required.count("ring.obj"),
            "Workshop omitted studio art or layer assets.");
    auto fail=[](auto f) {
        try {f();} catch(const std::exception&) {return;}
        throw std::runtime_error("Workshop accepted unsafe or invalid data.");
    };
    for(auto id:{"../bad","con","test/../evil","last-run.log","a\napi=1"})
        fail([&]{createProject(lib,id,"hud");});
    fail([&]{createProject(lib,"example","unknown");});

    {
        const auto courier=lib.game.parent_path()/"examples"/"courier.truck";
        Temporary full(lib.home),loose(lib.home),compact(lib.home);
        require(lib.stage(courier/"mod.ini",full)==Names{"courier.truck"},"Truck import failed.");
        const auto folder=full.dir/"new"/"courier.truck";
        require(plain(folder/"visor.obj")&&plain(folder/"alloy.obj"),"Lost attached truck models.");
        require(lib.stage(courier/"courier.obj",loose)==Names{"local.courier"},"Loose truck import failed.");
        const auto micro=temp.dir/"tiny.obj";
        write(micro,"v -0.6 0.1 -1.2\nv 0.6 0.1 -1.2\nv 0 1 1.2\nf 1 2 3\n");
        require(lib.stage(micro,compact)==Names{"local.tiny"},"Small car import failed.");
        require(read(compact.dir/"new"/"local.tiny"/"mod.ini",4096).find("api=3\n")==0,"Wrong generated API.");
    }
    for(std::string kind:{"hud","physics","route","performance","environment","vehicle"}) {
        auto id="test."+kind;
        auto folder=createProject(lib,id,kind);
        auto source=read(folder/"mod.ini",4096);
        fail([&]{createProject(lib,id,"physics");});
        require(read(folder/"mod.ini",4096)==source,"Project overwritten.");
        auto before=projectStamp(folder);
        write(folder/"credentials.ini","private");
        write(folder/"notes.txt","private");
        write(folder/"README.md","publish");
        require(projectStamp(folder)!=before,"Missed developer edit.");
        auto log=validateProject(lib,folder);
        require(log.find("OK "+id)!=std::string::npos&&log.find("mod.ini")!=std::string::npos&&log.find("credentials.ini")==std::string::npos,"Missing validator diagnostics.");
        auto zip=exportProject(lib,folder);
        fail([&]{exportProject(lib,folder);});
        Temporary staged(lib.home);
        require(lib.stage(zip,staged)==Names{id},"Workshop ZIP cannot be installed.");
        auto package=staged.dir/"new"/id;
        require(read(package/"mod.ini",4096)==source&&read(package/"README.md",4096)=="publish","Lost project files.");
        require(!fs::exists(package/"credentials.ini")&&!fs::exists(package/"notes.txt"),"Private files in ZIP.");
        if(kind=="physics") {
            lib.commit({id},staged);
            require(!lib.enabled(id),"Workshop auto-enabled package.");
        }
        write(folder/"mod.ini",source+"x.cover=missing.jpg\n");
        fail([&]{validateProject(lib,folder);});
        write(folder/"mod.ini",source+"requires=missing\n");
        fail([&]{validateProject(lib,folder);});
    }
    {
        auto halo=lib.game.parent_path()/"examples"/"halo.studio";
        auto log=validateProject(lib,halo);
        require(log.find("halo.obj")!=std::string::npos,"Garage mesh missing from export");
        Temporary demo(lib.home);
        auto zip=exportProject(lib,halo);
        require(lib.stage(zip,demo)==Names{"halo.studio"},"Garage round trip");
        // The snapshot test exercises the renderer on graphics-capable runners.
    }
    auto folder=createProject(lib,"test.component","hud");
    auto source=read(folder/"mod.ini",4096);
    write(folder/"mod.ini",source+"requires=test.physics@>=1.0.0\n");
    auto zip=exportProject(lib,folder);
    Temporary staged(lib.home);
    require(lib.stage(zip,staged)==Names{"test.component"},"Dependency accidentally shipped.");
    {
        auto bundled=exportProject(lib,folder,true);
        Temporary copy(lib.home);
        auto found=lib.stage(bundled,copy);
        require(found.size()==2&&plain(copy.dir/"new"/"test.physics"/"mod.ini")&&plain(copy.dir/"new"/"test.component"/"mod.ini"),"Bundle missing dependency");
        require(!fs::exists(copy.dir/"new"/"test.physics"/"credentials.ini"),"Unrelated dependency file exported");
    }
    write(folder/"mod.ini",source+"requires=test.physics@>=2.0.0\n");
    fail([&]{validateProject(lib,folder);});
    require(lib.active.empty(),"Workshop changed selection.");
}
} // namespace manager
