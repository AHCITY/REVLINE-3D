#include "Library.h"
#include "Content.h"
#include <SDL3/SDL.h>
#include <miniz.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <sstream>
#include <random>
#include "Paths.h"

namespace manager {
namespace {
constexpr size_t MiB=1024*1024;
std::string trim(const std::string& s) {
    auto a=s.find_first_not_of(" \t\r\n");
    return a==s.npos ? "" : s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
Names split(const std::string& s, char separator) {
    std::istringstream input(s);
    Names words;
    for (std::string line;std::getline(input,line,separator);) words.push_back(trim(line));
    return words;
}
bool reserved(const std::string& name) {
    auto base=lower(trim(name.substr(0,name.find('.'))));
    return base=="nul"||base=="con"||base=="aux"||base=="prn"||base=="conin$"||base=="conout$"||
        (base.size()==4&&(base.substr(0,3)=="com"||base.substr(0,3)=="lpt")&&base[3]>='0'&&base[3]<='9');
}
bool token(const std::string& s) {
    return !s.empty()&&s.size()<=64&&s.back()!='.'&&s.find_first_of(".-_")!=0&&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==s.npos&&!reserved(s);
}
bool image(const std::string& name) {
    auto ext=lower(fs::u8path(name).extension().u8string());
    return ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".bmp";
}
bool website(const std::string& url) {
    if (url.size()>1024||url.compare(0,8,"https://")!=0) return false;
    for (unsigned char ch:url) if (ch<=32||ch>=127||ch=='\\'||ch=='"') return false;
    auto host=url.substr(8,url.find_first_of("/?#",8)-8);
    return !host.empty()&&host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:")==host.npos;
}
Package parse(const fs::path& file) {
    Package p;
    p.folder=p.images=file.parent_path();
    std::map<std::string,std::string> fields;
    const std::set<std::string> shared{"api","id","name","version","author","license","requires","car","widget","prop"};
    const std::set<std::string> details{"fps_limit","draw_scale","power","grip","rain","night","traffic_density"};
    unsigned stages=0, props=0;
    bool dial=false, traffic=false;
    auto manifest=read(file,65536);
    require(manifest.find('\0')==manifest.npos,"Invalid manifest encoding.");
    for (auto& line:split(manifest,'\n')) {
        auto sep=line.find('=');
        if (line.empty()||line[0]=='#'||line[0]==';'||sep==line.npos) continue;
        auto key=trim(line.substr(0,sep)), value=trim(line.substr(sep+1));
        fields[key]=value;
        stages+=key=="stage"; props+=key=="prop";
        dial|=key.rfind("dial_",0)==0; traffic|=key.rfind("traffic",0)==0;
        if (key=="stage"||key=="route") p.claims.insert("map");
        else if (!shared.count(key)&&key.rfind("x.",0)!=0) p.claims.insert(key);
        if (details.count(key)) {
            std::replace(key.begin(),key.end(),'_',' ');
            p.info.push_back(key+"  "+value);
        }
    }
    p.id=fields["id"];
    require(token(p.id),"Invalid package ID.");
    p.title=fields.count("name")?fields["name"]:p.id;
    p.author=fields.count("author")?fields["author"]:"Local package";
    p.version=fields["version"];
    p.needs=split(fields["requires"],',');
    for (auto& id:p.needs) require(token(id),"Invalid dependency name.");
    p.kind=fields["x.type"];
    if (p.kind.empty()) p.kind=p.claims.count("map")?"Highway":fields.count("car")||fields.count("player")?"Car":
        fields.count("widget")||fields.count("accent")||dial?"Instruments":
        fields.count("fps_limit")||fields.count("draw_scale")?"Performance":traffic?"Traffic":"Environment";
    p.summary=fields["x.summary"]; p.description=fields["x.description"]; p.license=fields["license"];
    require(p.kind.size()<=42&&p.summary.size()<=240&&p.description.size()<=4000,"Catalogue text is too long.");
    for (size_t pos=0;(pos=p.description.find("\\n",pos))!=std::string::npos;) p.description.replace(pos++,2,"\n");
    if (!fields["x.min_version"].empty()) p.compatibility="Revline "+fields["x.min_version"]+"+";
    p.website=fields["x.website"];
    require(p.website.empty()||website(p.website),"Use an HTTPS website URL.");
    p.icon=fields["x.icon"];
    require(p.icon.empty()||(token(lower(p.icon))&&image(p.icon)),"Invalid icon filename.");
    auto gallery=split(fields["x.previews"],',');
    if (!fields["x.cover"].empty()) gallery.insert(gallery.begin(),fields["x.cover"]);
    std::set<std::string> seen;
    for (auto& name:gallery) {
        require(token(lower(name))&&image(name),"Invalid preview filename.");
        if (seen.insert(lower(name)).second) p.gallery.push_back(name);
    }
    require(p.gallery.size()<=12,"At most 12 preview images per package.");
    if (props) p.info.insert(p.info.begin(),std::to_string(props)+" landmarks");
    if (stages) p.info.insert(p.info.begin(),std::to_string(stages)+" districts");
    if (fields.count("car")) p.info.insert(p.info.begin(),fields["car"].substr(0,fields["car"].find(','))+" in Garage");
    return p;
}
void inspect(const fs::path& folder) {
    // Use the game's actual validator. Content is never accessed from thumbnail jobs.
    median::content=median::Content{};
    std::ostringstream log;
    bool valid=median::validatePackage(folder,log,true);
    median::content=median::Content{};
    require(valid,trim(log.str()));
}
std::string nonce() {
    std::random_device rd;
    return std::to_string(rd())+"-"+std::to_string(rd());
}
void mkdirSafe(const fs::path& dir) {
    fs::create_directories(dir);
    require(plain(dir,true),"Linked directories are unsupported.");
}
} // namespace

std::string lower(std::string text) {
    for (auto& c:text) if (c>='A'&&c<='Z') c+=32;
    return text;
}
bool plain(const fs::path& path,bool directory) {
    std::error_code ec;
    auto kind=fs::symlink_status(path,ec);
    if (ec||!(directory?fs::is_directory(kind):fs::is_regular_file(kind))) return false;
    return !median::isLink(path);
}
std::string read(const fs::path& file,size_t limit) {
    require(plain(file),"Missing or linked file: "+file.filename().u8string());
    auto size=fs::file_size(file);
    require(size<=limit,"Oversized file: "+file.filename().u8string());
    std::string data(size,0);
    std::ifstream in(file,std::ios::binary);
    require(bool(in.read(data.data(),size)),"Read failed: "+file.filename().u8string());
    return data;
}
void write(const fs::path& file,const std::string& bytes) {
    std::ofstream stream(file,std::ios::binary|std::ios::trunc);
    stream.write(bytes.data(),bytes.size());
    stream.close();
    require(bool(stream),"Write failed: "+file.filename().u8string());
}
Temporary::Temporary(const fs::path& parent):dir(parent/("tmp-"+nonce())) {
    require(fs::create_directory(dir),"Cannot create staging area.");
}
Temporary::~Temporary() {
    std::error_code ec;
    fs::remove_all(dir,ec);
}

namespace {
struct Zip {
    mz_zip_archive archive{};
    ~Zip() { mz_zip_reader_end(&archive); }
};
void extract(const fs::path& archive,const fs::path& target) {
    auto data=read(archive,32*MiB);
    Zip zip;
    auto z=&zip.archive;
    require(mz_zip_reader_init_mem(z,data.data(),data.size(),0),"Invalid ZIP.");
    auto count=mz_zip_reader_get_num_files(z);
    require(count<=512,"Too many files in ZIP.");
    size_t budget=32*MiB;
    std::set<std::string> names;
    for (mz_uint i=0;i<count;++i) {
        mz_zip_archive_file_stat stat{};
        require(mz_zip_reader_file_stat(z,i,&stat)&&!stat.m_is_encrypted&&stat.m_is_supported,"Unsupported ZIP entry.");
        std::string name=stat.m_filename;
        require(!name.empty()&&name.size()<=256&&mz_zip_reader_get_filename(z,i,nullptr,0)==name.size()+1,
                "Invalid archive filename.");
        std::replace(name.begin(),name.end(),'\\','/');
        require(names.insert(lower(name)).second&&name.front()!='/'&&name.find("//")==name.npos,"Unsafe or repeated ZIP path.");
        auto kind=(stat.m_external_attr>>16)&0170000;
        require(!kind||kind==0100000||kind==0040000,"Linked ZIP entries are unsupported.");
        auto components=split(name,'/');
        require(!components.empty()&&components.size()<=8,"Too many ZIP subfolders.");
        fs::path out=target;
        for (const auto& part:components) {
            require(!part.empty()&&part.back()!='.'&&!reserved(part)&&part.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-.()+[]")==part.npos,"Unsafe ZIP path.");
            out/=part;
        }
        if (stat.m_is_directory) { mkdirSafe(out); continue; }
        auto size=stat.m_uncomp_size;
        require(size<=budget&&size<=(image(name)?12:2)*MiB,"ZIP exceeds safe expansion limits.");
        budget-=size;
        mkdirSafe(out.parent_path());
        require(!fs::exists(out),"Duplicate archive filename.");
        std::string buffer(size,0);
        require(mz_zip_reader_extract_to_mem(z,i,buffer.data(),buffer.size(),0),"Corrupt ZIP entry.");
        write(out,buffer);
    }
}
void findPackages(const fs::path& dir,std::vector<fs::path>& files,int depth,int& count) {
    require(depth<=7&&plain(dir,true),"Folder is linked or too deep.");
    if (fs::exists(dir/"mod.ini")) { files.push_back(dir/"mod.ini"); return; }
    for (const auto& child:fs::directory_iterator(dir)) {
        require(++count<=350,"Select a smaller folder.");
        if (child.is_directory()) findPackages(child.path(),files,depth+1,count);
    }
}
fs::path wrapObject(const fs::path& file,const fs::path& dir) {
    auto data=read(file,2*MiB);
    std::istringstream rows(data);
    float half=0,front=0,rear=0;
    for (std::string line;std::getline(rows,line);) {
        if (line.rfind("v ",0)!=0) continue;
        std::istringstream row(line.substr(2));
        float x,y,z;
        require(bool(row>>x>>y>>z),"Invalid OBJ vertex.");
        half=std::max(half,std::abs(x)); front=std::max(front,z); rear=std::max(rear,-z);
    }
    auto title=lower(file.stem().u8string()).substr(0,19);
    for (auto& c:title) if (!(c>='a'&&c<='z')&&!(c>='0'&&c<='9')&&c!='_') c='-';
    std::ostringstream ini;
    ini<<"api=1\nid=local."<<title<<"\nversion=1.0\nname="<<title<<"\ncar="<<title<<",body.obj,"
       <<2*half<<','<<front+rear<<",0.33,"<<.3f*(front+rear)<<','<<.3f*(front+rear)<<','<<half*.88f<<",0.55,0.6\n";
    mkdirSafe(dir);
    write(dir/"body.obj",data); write(dir/"mod.ini",ini.str());
    return dir/"mod.ini";
}
} // namespace

Library::Library(const fs::path& managerHome,const fs::path& executable):
    home(managerHome), game(executable), root(home/"Packages"), stock(game.parent_path()/"mods"), cache(home/"Previews") {}

Names Library::stage(const fs::path& input,const Temporary& temp) const {
    std::vector<fs::path> manifests;
    auto ext=lower(input.extension().u8string());
    bool single=false;
    int count=0;
    if (plain(input,true)) findPackages(input,manifests,0,count);
    else if (ext==".zip") {
        mkdirSafe(temp.dir/"extract");
        extract(input,temp.dir/"extract");
        findPackages(temp.dir/"extract",manifests,0,count);
    } else if (ext==".ini") { manifests.push_back(input); single=true; }
    else if (ext==".obj") manifests.push_back(wrapObject(input,temp.dir/"object"));
    else throw std::runtime_error("Choose a ZIP, package folder, INI or vehicle OBJ.");
    require(!manifests.empty()&&manifests.size()<=32,"Choose a folder or ZIP with 1-32 packages.");
    Names ids;
    size_t total=0;
    mkdirSafe(temp.dir/"new");
    for (auto& file:manifests) {
        auto p=parse(file);
        auto out=temp.dir/"new"/p.id;
        require(fs::create_directory(out),"Repeated ID: "+p.id);
        auto manifest=read(file,65536);
        write(out/"mod.ini",manifest);
        total+=manifest.size();
        std::set<std::string> media;
        for (auto& name:p.gallery) media.insert(lower(name));
        if (!p.icon.empty()) media.insert(lower(p.icon));
        size_t entries=0;
        for (auto& child:fs::directory_iterator(p.folder)) {
            require(++entries<=(single?16384:512),"Too many files in package.");
            auto name=child.path().filename().u8string();
            auto suffix=lower(child.path().extension().u8string());
            if (lower(name)=="mod.ini"||!token(lower(name))) continue;
            bool picture=media.count(lower(name));
            if (!picture&&!(suffix==".obj"&&(!single||manifest.find(name)!=manifest.npos))&&
                !(!single&&(suffix==".txt"||suffix==".md"||suffix==".ini"))) continue;
            auto data=read(child.path(),(picture?12:2)*MiB);
            total+=data.size();
            require(total<=32*MiB,"Package exceeds 32 MiB.");
            write(out/fs::u8path(name),data);
        }
        inspect(out);
        ids.push_back(p.id);
    }
    return ids;
}
void Library::load() {
    items.clear(); active.clear();
    for (auto& entry:fs::directory_iterator(root)) {
        auto dir=entry.path();
        auto id=dir.filename().u8string();
        if (!token(id)||!plain(dir,true)) continue;
        Package p;
        try {
            p=parse(dir/"mod.ini");
            require(p.id==id,"Package ID and folder differ.");
            inspect(dir);
            // Supply missing gallery metadata for identical 1.x bundled packages in memory only.
            auto sample=stock/id/"mod.ini";
            if (p.icon.empty()&&p.gallery.empty()&&p.summary.empty()&&p.website.empty()&&plain(sample)) {
                auto base=[](auto file) {
                    Names lines;
                    for (auto& row:split(read(file,65536),'\n')) if (row.rfind("x.",0)!=0) lines.push_back(row);
                    return lines;
                };
                if (base(dir/"mod.ini")==base(sample)) {
                    auto factory=parse(sample);
                    p.summary=factory.summary;
                    if (p.description.empty()) p.description=factory.description;
                    p.website=factory.website; p.images=factory.images;
                    p.gallery=factory.gallery; p.icon=factory.icon;
                }
            }
        } catch (const std::exception& e) {
            p.folder=dir; p.id=id; p.title=id; p.kind="Unavailable"; p.version="?";
            p.author="Invalid manifest"; p.problem=e.what();
        }
        items.emplace(id,std::move(p));
    }
    if (fs::exists(root/"enabled.txt")) for (auto& id:split(read(root/"enabled.txt",8192),'\n'))
        if (items.count(id)&&!enabled(id)) active.push_back(id);
}
void Library::init() {
    mkdirSafe(home); mkdirSafe(root); mkdirSafe(cache); mkdirSafe(home/"Archive");
    if (!fs::exists(home/"seeded")&&plain(stock,true)) {
        for (auto id:{"sprint.gt","amber.dials","lightweight","northline","prism.bay"}) {
            if (!plain(stock/id,true)||fs::exists(root/id)) continue;
            Temporary temp(home);
            auto seeded=stage(stock/id,temp);
            require(seeded.size()==1&&seeded.front()==id,"Invalid bundled package.");
            fs::rename(temp.dir/"new"/id,root/id);
        }
        write(home/"seeded","1");
    }
    load();
}
bool Library::enabled(const std::string& id) const {
    return std::find(active.begin(),active.end(),id)!=active.end();
}
Names Library::resolve(const Names& ids) const {
    Names order;
    std::set<std::string> stack;
    std::map<std::string,std::string> owners;
    std::function<void(const std::string&)> visit=[&](const std::string& id) {
        if (std::find(order.begin(),order.end(),id)!=order.end()) return;
        require(stack.insert(id).second,"Circular dependency: "+id);
        require(order.size()+stack.size()<=32,"At most 32 active packages.");
        require(items.count(id),"Missing dependency: "+id);
        auto& p=items.at(id);
        require(p.problem.empty(),p.problem);
        for (auto& dep:p.needs) visit(dep);
        for (auto& key:p.claims) {
            auto [it,inserted]=owners.emplace(key,id);
            if (!inserted) throw std::runtime_error(p.title+" conflicts with "+items.at(it->second).title+" ("+key+").");
        }
        stack.erase(id);
        order.push_back(id);
    };
    for (auto& id:ids) visit(id);
    return order;
}
void Library::save(const Names& ids) {
    auto order=resolve(ids);
    auto name="order-"+nonce()+".txt";
    std::string text;
    for (auto& id:order) text+=id+"\n";
    try {
        write(root/name,text);
        std::ostringstream errors;
        bool ok=median::mountContent(root,name,errors);
        median::content=median::Content{};
        require(ok,trim(errors.str()));
        require(median::replaceFile(root/name,root/"enabled.txt"),"Could not save the load order.");
        active.swap(order);
    } catch (...) {
        std::error_code ec;
        fs::remove(root/name,ec);
        throw;
    }
}
void Library::toggle(const std::string& id) {
    auto ids=active;
    if (!enabled(id)) ids.push_back(id);
    else {
        ids.erase(std::find(ids.begin(),ids.end(),id));
        auto remaining=resolve(ids);
        require(std::find(remaining.begin(),remaining.end(),id)==remaining.end(),"Disable dependent packages first.");
    }
    save(ids);
}
void Library::commit(const Names& ids,const Temporary& temp) {
    auto backup=home/"Archive"/nonce();
    mkdirSafe(backup);
    auto before=active;
    Names moved, installed;
    try {
        for (auto& id:ids) {
            require(token(id)&&plain(temp.dir/"new"/id,true),"Invalid staged package.");
            if (fs::exists(root/id)) {
                fs::rename(root/id,backup/id);
                moved.push_back(id);
            }
            fs::rename(temp.dir/"new"/id,root/id);
            installed.push_back(id);
        }
        load();
        for (auto& id:ids) require(items.at(id).problem.empty(),items.at(id).problem);
        save(before);
    } catch (...) {
        for (auto& id:installed) fs::rename(root/id,temp.dir/"new"/id);
        for (auto& id:moved) fs::rename(backup/id,root/id);
        load();
        throw;
    }
    if (moved.empty()) { std::error_code ec; fs::remove(backup,ec); }
}
void Library::remove(const std::string& id) {
    auto& p=items.at(id);
    auto before=active;
    if (enabled(id)) toggle(id);
    try { fs::rename(p.folder,home/"Archive"/(id+"-"+nonce())); }
    catch (...) { save(before); throw; }
    items.erase(id);
}
void Library::launch(bool stockOnly) {
    require(plain(game),"Keep Revline and its Manager together in the same directory.");
    if (!stockOnly) save(active);
    auto exe=game.u8string(), order=(root/"enabled.txt").u8string();
    const char* args[]={exe.c_str(),stockOnly||active.empty()?nullptr:"--managed",order.c_str(),nullptr};
    auto props=SDL_CreateProperties();
    SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ARGS_POINTER,args);
    SDL_SetBooleanProperty(props,SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN,true);
    auto process=SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) throw std::runtime_error(SDL_GetError());
    SDL_DestroyProcess(process);
}
} // namespace manager
