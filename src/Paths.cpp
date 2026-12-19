#include "Paths.h"
#include <cstdlib>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <pwd.h>
#endif

namespace median {
namespace fs=std::filesystem;
bool replaceFile(const fs::path& src,const fs::path& dest) {
#ifdef _WIN32
    return MoveFileExW(src.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    std::error_code ec;
    fs::rename(src,dest,ec);
    return !ec;
#endif
}

bool isLink(const fs::path& file) {
#ifdef _WIN32
    return (GetFileAttributesW(file.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)!=0;
#else
    return fs::is_symlink(fs::symlink_status(file));
#endif
}

#ifndef _WIN32
// Only consider the dedicated Revline Wine prefix and its selected Windows user.
// Never follow linked package trees or merge partial packages into a native library.
static void importWine(const fs::path& root) {
    auto done=root/".imported-v1";
    if(fs::exists(done)) return;
    auto prefix=root/"wine";
    if(auto p=std::getenv("REVLINE_PREFIX");p&&fs::path(p).is_absolute()) prefix=p;
    auto user=getpwuid(getuid());
    if(!user) return;
    auto source=prefix/"drive_c"/"users"/user->pw_name/"AppData"/"Local"/"Revline";
    if(isLink(prefix)) return;
    auto dir=prefix;
    for(auto& part:source.lexically_relative(prefix)) {
        dir/=part;
        if(!fs::is_directory(dir)||isLink(dir)) return;
    }
    fs::create_directories(root);
    for(auto name:{"profile.txt","modded-profile.txt","crew.txt","modded-crew.txt"}) {
        auto file=source/name;
        if(fs::is_regular_file(file)&&!isLink(file)&&fs::file_size(file)<=1024*1024)
            fs::copy_file(file,root/name,fs::copy_options::skip_existing);
    }
    auto from=source/"Manager"/"Packages",to=root/"Manager"/"Packages";
    if(!fs::exists(to)&&!isLink(from.parent_path())&&!isLink(from)&&fs::is_directory(from)) {
        if(isLink(to.parent_path())) return;
        auto stage=to.parent_path()/(".wine-import-"+std::to_string(getpid()));
        fs::create_directories(to.parent_path());
        if(!fs::create_directory(stage)) return;
        std::uintmax_t bytes=0;
        unsigned files=0;
        try {
            for(auto& e:fs::recursive_directory_iterator(from)) {
                if(++files>8192) throw std::runtime_error("oversized package library");
                auto dest=stage/e.path().lexically_relative(from);
                if(e.is_symlink()) continue;
                if(e.is_directory()) fs::create_directory(dest);
                if(!e.is_regular_file()) continue;
                auto n=e.file_size();
                if(n>512*1024*1024||(bytes+=n)>2ull*1024*1024*1024)
                    throw std::runtime_error("oversized package");
                fs::copy_file(e.path(),dest);
            }
            fs::rename(stage,to);
            auto marker=from.parent_path()/"seeded";
            if(fs::is_regular_file(marker)&&!isLink(marker)&&!fs::exists(to.parent_path()/"seeded"))
                std::ofstream(to.parent_path()/"seeded")<<"1";
        } catch(...) { fs::remove_all(stage); throw; }
    }
    std::ofstream(done)<<"1\n";
}
#endif

fs::path dataRoot() {
#ifdef _WIN32
    if(auto local=_wgetenv(L"LOCALAPPDATA");local&&*local) return fs::path(local)/"Revline";
    if(auto home=_wgetenv(L"USERPROFILE");home&&*home) return fs::path(home)/"AppData"/"Local"/"Revline";
    return fs::current_path();
#else
    fs::path data;
    if(auto x=std::getenv("XDG_DATA_HOME");x&&fs::path(x).is_absolute()) data=x;
    else {
        auto home=std::getenv("HOME");
        if(!home||!fs::path(home).is_absolute()) {
            auto user=getpwuid(getuid());
            if(!user) throw std::runtime_error("Cannot locate home directory");
            home=user->pw_dir;
        }
        data=fs::path(home)/".local"/"share";
    }
    auto root=data/"revline";
    try { importWine(root); } catch(const std::exception&) { /* keep old data intact for retry */ }
    return root;
#endif
}
fs::path localProfile() {return dataRoot()/"profile.txt";}
} // namespace median
