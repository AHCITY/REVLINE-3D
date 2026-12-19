#include "Paths.h"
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