#include "Profiles.h"
#include "ContentSync.h"
#include <algorithm>
#include <ctime>
#include <sstream>

namespace manager {
namespace {
constexpr char extension[]=".rvprofile";
constexpr char header[]="REVLINE PROFILE 1";
constexpr char letters[]="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
constexpr size_t maxName=48;

bool restoreName(const std::string& name) { return lower(name).rfind("restore ",0)==0; }
void validName(const std::string& name) {
    require(!name.empty()&&name.size()<=maxName&&name.find_first_of(letters)==0&&name.back()!=' '&&
            name.find_first_not_of(std::string(letters)+" -_")==name.npos,
            "Use 1–48 letters, digits, spaces, hyphens or underscores. Start with a letter or digit.");
}
fs::path directory(const Library& lib,const char* child="Profiles") {
    require(plain(lib.home,true),"Invalid Manager folder.");
    auto dir=lib.home/child;
    fs::create_directory(dir);
    require(plain(dir,true),"Invalid "+std::string(child)+" folder.");
    return dir;
}
fs::path file(const fs::path& dir,const std::string& name) {
    validName(name);
    // A fixed prefix avoids Windows device paths even for names such as CON.
    return dir/("set-"+lower(name)+extension);
}
bool existsEntry(const fs::path& entry) { return fs::exists(fs::symlink_status(entry)); }
std::string uniqueName(const fs::path& dir,const std::string& name) {
    if(!existsEntry(file(dir,name))) return name;
    for(unsigned i=2;i<=10000;++i) {
        std::string suffix=" "+std::to_string(i);
        auto next=name.substr(0,maxName-suffix.size())+suffix;
        if(!existsEntry(file(dir,next)))return next;
    }
    throw std::runtime_error("Choose a different profile name.");
}
std::string timestamp() {
    auto now=std::time(nullptr);
    auto tm=std::gmtime(&now);
    char buf[32]{};
    require(tm&&std::strftime(buf,sizeof buf,"%Y-%m-%d %H-%M-%S UTC",tm),"Cannot timestamp profile.");
    return buf;
}
Profile decode(const fs::path& path) {
    std::istringstream data(read(path,20*1024));
    auto line=[&] {
        std::string s;
        require(bool(std::getline(data,s)),"Truncated profile.");
        if(!s.empty()&&s.back()=='\r')s.pop_back();
        require(!s.empty()&&s.size()<=129&&s.find_first_of("\r\0",0,2)==s.npos,"Invalid profile line.");
        return s;
    };
    require(line()==header,"Expected a Revline profile, format 1.");
    Profile p;
    p.name=line();
    validName(p.name);
    std::set<std::string> seen;
    for(;;) {
        auto row=line();
        if(row=="END") break;
        require(p.ids.size()<median::maxActivePackages,"Too many packages in profile.");
        auto space=row.find(' ');
        require(space!=row.npos&&space&&space+1<row.size(),"Expected an ID and version.");
        auto id=row.substr(0,space),version=row.substr(space+1);
        require(id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==id.npos,
                "Invalid package identifier in profile.");
        require(version.find_first_not_of(std::string(letters)+".+-_")==version.npos,
                "Invalid version for "+id+".");
        // Reuse the schema for portable identifiers, legacy tokens and SemVer.
        auto fields="\nid="+id+"\nversion="+version;
        try { median::parseManifest("api=1"+fields); }
        catch(const std::runtime_error&) { median::parseManifest("api=2"+fields); }
        require(seen.insert(id).second,"Duplicate package "+id+".");
        p.ids.push_back(id);
        p.versions.push_back(version);
    }
    require(data.peek()==std::char_traits<char>::eof(),"Unexpected data after profile.");
    p.restore=restoreName(p.name);
    return p;
}
fs::path store(const fs::path& dir,const Profile& p) {
    auto target=file(dir,p.name);
    require(!existsEntry(target),"That name is already in use. Choose a new name.");
    Temporary temp(dir);
    auto stage=temp.dir/"pending";
    std::string data=std::string(header)+"\n"+p.name+"\n";
    for(size_t i=0;i<p.ids.size();++i)data+=p.ids[i]+" "+p.versions[i]+"\n";
    write(stage,data+"END\n");
    fs::rename(stage,target);
    return target;
}
void check(const Library& library,const Profile& p,bool checkDisk) {
    for(size_t i=0;i<p.ids.size();++i) {
        const auto& id=p.ids[i];
        auto it=library.items.find(id);
        require(it!=library.items.end(),"Install "+id+" "+p.versions[i]+" first.");
        const auto& current=it->second;
        require(current.problem.empty(),current.problem);
        require(current.version==p.versions[i],id+" needs "+p.versions[i]+", installed "+current.version+".");
        if(checkDisk) {
            require(plain(library.root,true)&&plain(current.folder,true),"Missing or linked package "+id+".");
            auto disk=median::digestHex(median::meshDigest(read(current.folder/"mod.ini",median::maxManifestBytes)));
            require(disk==current.sourceDigest,id+" changed on disk. Refresh the library.");
        }
    }
    auto order=library.resolve(p.ids);
    require(order.size()==p.ids.size(),"Profile is missing a required dependency. Recreate it.");
}
} // namespace

Profile Profiles::capture(const std::string& name) const {
    require(library.activationProblem.empty(),library.activationProblem);
    Profile p;
    p.name=name;
    p.ids=library.resolve(library.active);
    for(auto& id:p.ids)p.versions.push_back(library.items.at(id).version);
    check(library,p,true);
    return p;
}
Profile Profiles::get(const std::string& name) const {
    if(lower(name)=="vanilla") {
        Profile p;
        p.name="Vanilla";
        p.builtin=true;
        return p;
    }
    auto p=decode(file(directory(library),name));
    require(lower(name)==lower(p.name),"Profile name does not match its filename.");
    return p;
}
std::vector<Profile> Profiles::list() const {
    auto dir=directory(library);
    std::vector<Profile> entries{get("Vanilla")};
    for(auto& entry:fs::directory_iterator(dir)) {
        auto name=entry.path().stem().u8string();
        if(entry.path().extension()!=extension||name.rfind("set-",0)!=0)continue;
        name.erase(0,4);
        if(name=="vanilla"||name!=lower(name))continue;
        Profile p;
        p.name=name;
        p.restore=restoreName(name);
        try {
            validName(name);
            p=get(name);
            check(library,p,false);
        } catch(const std::exception& e) {p.problem=e.what();}
        entries.push_back(std::move(p));
    }
    std::sort(entries.begin()+1,entries.end(),[](const Profile& a,const Profile& b) {
        if(a.restore!=b.restore)return !a.restore;
        return a.restore?a.name>b.name:lower(a.name)<lower(b.name);
    });
    return entries;
}
std::string Profiles::save(const std::string& name) const {
    validName(name);
    require(lower(name)!="vanilla"&&!restoreName(name),"Choose a different name. This one is reserved.");
    store(directory(library),capture(name));
    return name;
}
std::string Profiles::snapshot() const {
    auto dir=directory(library);
    auto name=uniqueName(dir,"Restore "+timestamp());
    store(dir,capture(name));
    return name;
}
void Profiles::verifyActive(const std::string& name) const {
    auto p=get(name);
    check(library,p,true);
    require(library.resolve(p.ids)==library.active,"Active selection changed. Reapply the profile.");
}
void Profiles::apply(const std::string& name) const {
    auto p=get(name);
    check(library,p,true);
    // Always finish writing a restore point before replacing enabled.txt.
    // Library::save revalidates all assets and atomically publishes the set.
    if(library.active!=library.resolve(p.ids))snapshot();
    library.save(p.ids);
}
std::string Profiles::importFile(const fs::path& path) const {
    require(lower(path.extension().u8string())==extension,"Select a .rvprofile file.");
    auto p=decode(path);
    auto dir=directory(library);
    if(p.restore||lower(p.name)=="vanilla")p.name="Imported "+timestamp();
    p.name=uniqueName(dir,p.name);
    store(dir,p); // Missing packages remain visible until installed explicitly.
    return p.name;
}
fs::path Profiles::exportFile(const std::string& name) const {
    auto dir=directory(library,"Exports");
    auto p=get(name);
    p.name=uniqueName(dir,p.name);
    return store(dir,p);
}
void Profiles::remove(const std::string& name) const {
    require(lower(name)!="vanilla","Vanilla is built in.");
    auto from=file(directory(library),name);
    require(plain(from),"Invalid profile file.");
    auto archive=directory(library,"Archive");
    fs::rename(from,file(archive,uniqueName(archive,name)));
}
} // namespace manager
