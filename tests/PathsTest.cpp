#include "Paths.h"
#include "Profile.h"
#include "Content.h"
#include <sstream>
#include <cassert>
#include <fstream>
#include <cstdlib>
#include <chrono>
#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif
namespace fs=std::filesystem;
int main() {
    auto temp=fs::temp_directory_path()/("revline-import-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(temp)) return 1;
    {
        auto save=temp/"recovery.txt";
        median::Profile driver(save);
        driver.settings.engine=63;
        driver.records[0][0].score=713;
        assert(driver.save());
        driver.settings.engine=15;
        assert(driver.save());
        std::ofstream(save)<<"interrupted";
        median::Profile restored(save);
        assert(!restored.loadOrRecover().empty());
        median::Profile after(save);
        assert(after.load()&&after.settings.engine==63&&after.records[0][0].score==713);
        std::string damaged;
        assert(std::ifstream(temp/"recovery.txt.damaged")>>damaged&&damaged=="interrupted");
        std::ofstream(save)<<"second";
        median::Profile blocked(save);
        assert(!blocked.loadOrRecover().empty()&&!blocked.save());
        assert(std::ifstream(save)>>damaged&&damaged=="second");
    }
    auto car=temp/"sprint.gt";
    fs::create_directories(car);
    std::ofstream(temp/"order.txt")<<"sprint.gt\n";
    const auto fingerprint=[&](const char* eol){
        for(auto file:{"mod.ini","sprint.obj"}) {
            std::ifstream in(fs::path("mods")/"sprint.gt"/file);
            assert(in);
            std::ofstream out(car/file,std::ios::binary);
            std::string line;
            while(std::getline(in,line)){
                if(!line.empty()&&line.back()=='\r')line.pop_back();
                out<<line<<eol;
            }
        }
        std::ostringstream status;
        assert(median::mountContent(temp,"order.txt",status));
        return median::content.fingerprint;
    };
    const auto lf=fingerprint("\n");
    assert(fingerprint("\r\n")==lf);
    std::ofstream(temp/"pending")<<"new";
    std::ofstream(temp/"save")<<"old";
    assert(median::replaceFile(temp/"pending",temp/"save"));
    std::string value;
    assert(std::ifstream(temp/"save")>>value&&value=="new");
    {
        const auto old=temp/"Local"/"Revline",docs=temp/"Documents"/"Revline";
        fs::create_directories(old/"Manager"/"Packages"/"project");
        fs::create_directories(old/"Manager"/"Previews");
        std::ofstream(old/"Manager"/"Previews"/"cache")<<"discard";
        std::ofstream(old/"Manager"/"Packages"/"project"/"mod.ini")<<"example";
        std::ofstream(old/"Manager"/"appearance.rvtheme")<<"format=1";
        std::ofstream(old/"crew.txt")<<"controls";
        std::ofstream(old/"managed-123.txt")<<"slot";
        median::Profile source(old/"profile.txt");
        source.settings.camera=3;source.settings.engine=62;
        source.settings.model="strata.rs";source.settings.autoBlinkers=false;
        source.add(median::Mode::Flow,{17001});
        assert(source.save());
        fs::create_directories(docs);
        std::ofstream(docs/"crew.txt")<<"existing";
        median::importPlayerData(docs,old);
        median::Profile result(docs/"profile.txt");
        assert(result.load()&&result.best(median::Mode::Flow)==17001);
        assert(result.settings.camera==3&&result.settings.engine==62&&!result.settings.autoBlinkers&&result.settings.model=="strata.rs");
        assert(std::ifstream(docs/"crew.txt")>>value&&value=="existing");
        assert(std::ifstream(docs/"managed-123.txt")>>value&&value=="slot");
        assert(fs::exists(docs/"Manager"/"Packages"/"project"/"mod.ini"));
        assert(fs::exists(docs/"Manager"/"appearance.rvtheme")&&!fs::exists(docs/"Manager"/"Previews"));
        fs::remove(docs/"managed-123.txt");
        result.settings.engine=70;assert(result.save());
        median::importPlayerData(docs,old);
        median::Profile reloaded(docs/"profile.txt");
        assert(reloaded.load()&&reloaded.settings.engine==70&&!fs::exists(docs/"managed-123.txt"));
        assert(source.load()&&source.settings.engine==62);
    }
#ifndef _WIN32
    setenv("XDG_DATA_HOME",temp.c_str(),1);
    unsetenv("REVLINE_PREFIX");
    auto root=temp/"revline";
    auto from=root/"wine"/"drive_c"/"users"/getpwuid(getuid())->pw_name/"AppData"/"Local"/"Revline";
    auto pack=from/"Manager"/"Packages"/"car";
    fs::create_directories(pack);
    std::ofstream(from/"Manager"/"seeded")<<"1";
    std::ofstream(pack/"mod.ini")<<"car";
    fs::create_symlink(temp/"save",pack/"link");
    std::ofstream(root/"crew.txt")<<"native";
    std::ofstream(from/"crew.txt")<<"old";
    std::ofstream(from/"profile.txt")<<"score";
    assert(median::dataRoot()==root);
    assert(fs::exists(root/"Manager"/"Packages"/"car"/"mod.ini"));
    assert(fs::exists(root/"Manager"/"seeded"));
    assert(!fs::exists(root/"Manager"/"Packages"/"car"/"link"));
    assert(std::ifstream(root/"crew.txt")>>value&&value=="native");
    assert(std::ifstream(median::localProfile())>>value&&value=="score");
    fs::remove(root/"profile.txt");
    assert(!fs::exists(median::localProfile())&&fs::exists(from/"profile.txt"));
#endif
    fs::remove_all(temp);
}