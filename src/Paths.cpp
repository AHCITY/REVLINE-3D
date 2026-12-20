#include "Paths.h"
#include <cstdlib>
#include <chrono>
#include <vector>
#include <stdexcept>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#include <SDL3/SDL_filesystem.h>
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
    auto attrs=GetFileAttributesW(file.c_str());
    return attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_REPARSE_POINT)!=0;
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

namespace {
bool present(const fs::path& p) {
    return fs::exists(fs::symlink_status(p));
}
void copyLibrary(const fs::path& src,const fs::path& dest) {
    fs::create_directory(dest);
    for(fs::recursive_directory_iterator it(src),end;it!=end;++it) {
        const auto& e=*it;
        const auto path=e.path();
        auto local=path.lexically_relative(src);
        if(*local.begin()=="Previews"){it.disable_recursion_pending();continue;}
        if(isLink(path)||e.is_symlink())
            throw std::runtime_error("Remove linked files from the old Manager library before migration.");
        if(e.is_directory())fs::create_directory(dest/local);
        else if(e.is_regular_file())fs::copy_file(path,dest/local);
    }
}
}
void importPlayerData(const fs::path& root,const fs::path& oldRoot) {
    if(!root.is_absolute()||isLink(root))throw std::runtime_error("Invalid player data directory.");
    fs::create_directories(root);
    auto marker=root/".imported-local-v2";
    if(present(marker))return;
    auto stage=root/(".import-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(stage))throw std::runtime_error("Cannot stage save migration.");
    struct Cleanup {
        fs::path path;
        ~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}
    } cleanup{stage};
    if(!oldRoot.empty()&&fs::is_directory(oldRoot)&&!isLink(oldRoot)&&!fs::equivalent(root,oldRoot)){
        for(auto& entry:fs::directory_iterator(oldRoot)){
            auto src=entry.path(),file=src.filename();
            if(present(root/file)||isLink(src))continue;
            if(file=="Manager"&&entry.is_directory()){
                copyLibrary(src,stage/file);
            }else if(entry.is_regular_file()&&
                  (file=="profile.txt"||file=="modded-profile.txt"||file=="crew.txt"||file=="modded-crew.txt"||
                   (file.extension()==".txt"&&file.native().find(fs::path("managed-").native())==0))){
                fs::copy_file(src,stage/file);
            }
        }
    }
    // Stage before publication. A retry after interruption only fills missing paths.
    std::vector<fs::path> entries;
    for(auto& e:fs::directory_iterator(stage)) entries.push_back(e.path());
    for(auto& path:entries){
        auto dest=root/path.filename();
        if(!present(dest)) {
            std::error_code ec;
            fs::rename(path,dest,ec);
            if(ec&&!present(dest))throw fs::filesystem_error("Import",dest,ec);
        }
    }
    std::ofstream done(stage/"done");
    done<<"2\n";done.close();
    if(!done) throw std::runtime_error("Could not save migration status.");
    if(!present(marker)&&!replaceFile(stage/"done",marker))
        throw std::runtime_error("Could not finalize migration.");
}

fs::path dataRoot() {
#ifdef _WIN32
    fs::path docs;
    if(const auto* path=SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS))docs=fs::u8path(path);
    auto home=_wgetenv(L"USERPROFILE");
    if(docs.empty()&&home&&*home)docs=fs::path(home)/"Documents";
    if(!docs.is_absolute())throw std::runtime_error("Cannot locate Documents.");
    fs::path old;
    if(auto local=_wgetenv(L"LOCALAPPDATA");local&&*local)old=local;
    else if(home&&*home)old=fs::path(home)/"AppData"/"Local";
    auto root=docs/"Revline";
    importPlayerData(root,old.is_absolute()?old/"Revline":fs::path{});
    if(old.is_absolute()) {
        auto legacy=old/"MedianShift";
        for(auto name:{"profile.txt","modded-profile.txt"}){
            auto src=legacy/name;
            if(!present(root/name)&&!isLink(legacy)&&!isLink(src)&&fs::is_regular_file(src))
                fs::copy_file(src,root/name,fs::copy_options::skip_existing);
        }
    }
    return root;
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
