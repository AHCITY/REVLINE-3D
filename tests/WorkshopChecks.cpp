#include "Workshop.h"

namespace manager {
void workshopChecks(Library& original) {
    Temporary temp(original.home);
    Library lib(temp.dir,original.game);
    write(lib.home/"seeded-v2","1");
    lib.init();
    auto fail=[](auto f) {
        try {f();} catch(const std::exception&) {return;}
        throw std::runtime_error("Workshop accepted unsafe or invalid data.");
    };
    for(auto id:{"../bad","con","test/../evil","last-run.log","a\napi=1"})
        fail([&]{createProject(lib,id,"hud");});
    fail([&]{createProject(lib,"example","unknown");});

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
    auto folder=createProject(lib,"test.component","hud");
    auto source=read(folder/"mod.ini",4096);
    write(folder/"mod.ini",source+"requires=test.physics@>=1.0.0\n");
    auto zip=exportProject(lib,folder);
    Temporary staged(lib.home);
    require(lib.stage(zip,staged)==Names{"test.component"},"Dependency accidentally shipped.");
    write(folder/"mod.ini",source+"requires=test.physics@>=2.0.0\n");
    fail([&]{validateProject(lib,folder);});
    require(lib.active.empty(),"Workshop changed selection.");
}
} // namespace manager
