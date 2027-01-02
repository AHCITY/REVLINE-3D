#include "Library.h"
#include "StaticMesh.h"
#include "ModDiagnostic.h"
#include "Profiles.h"
#include "ContentSync.h"
#include "Gallery.h"
#include "Content.h"
#include <SDL3/SDL.h>
#include <miniz.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <fstream>
#include <functional>
#include <sstream>
#include <random>
#include "Paths.h"

namespace manager {
namespace {
constexpr size_t MiB=1024*1024;
constexpr size_t packageBytes=64*MiB, batchBytes=256*MiB, orderBytes=16384, recoveryBytes=MiB;
bool existsEntry(const fs::path& path) {
    std::error_code ec;
    auto kind=fs::symlink_status(path,ec);
    if(ec&&ec!=std::errc::no_such_file_or_directory) throw std::runtime_error("Cannot inspect "+path.u8string());
    return fs::exists(kind);
}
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
    const std::set<std::string> details{"fps_limit","draw_scale","power","grip","rain","night","traffic_density"};
    unsigned stages=0, props=0;
    bool dial=false, traffic=false;
    auto bytes=read(file,median::maxManifestBytes);
    p.sourceDigest=median::digestHex(median::meshDigest(bytes));
    p.manifest=median::parseManifest(bytes);
    p.claims=p.manifest.claims;
    for (const auto& row:p.manifest.entries) {
        auto key=row.first;
        const auto& value=row.second;
        fields[key]=value;
        stages+=key=="stage"; props+=key=="prop";
        dial|=key.rfind("dial_",0)==0; traffic|=key.rfind("traffic",0)==0;
        if (key.rfind("finish.",0)==0||key.rfind("fleet.",0)==0) {
            bool fleet=key.rfind("fleet.",0)==0;
            auto owner=fleet?std::string("Traffic ")+key[6]:"Car";
            auto field=key.substr(key.rfind('.')+1);
            if(field=="contact") field="insets (side, front, rear) in m";
            p.info.push_back(owner+" "+field+"  "+value);
        } else if (details.count(key)) {
            std::replace(key.begin(),key.end(),'_',' ');
            p.info.push_back(key+"  "+value);
        }
    }
    p.addsCar=fields.count("car")!=0;
    p.vehiclePreview=p.addsCar||fields.count("player");
    p.id=p.manifest.id;
    require(token(p.id),"Invalid package ID.");
    p.title=fields.count("name")?fields["name"]:p.id;
    p.author=fields.count("author")?fields["author"]:"Local package";
    p.version=fields["version"];
    for(const auto& dep:p.manifest.required) p.needs.push_back(dep.id);
    p.kind=fields["x.type"];
    if (p.kind.empty()) p.kind=(p.claims.count("stage")||p.claims.count("route"))?"Highway":fields.count("car")||fields.count("player")?"Car":
        p.manifest.capabilities.count("audio")?"Audio":fields.count("element")||fields.count("widget")||fields.count("accent")||dial?"Instruments":
        fields.count("fps_limit")||fields.count("draw_scale")?"Performance":traffic?"Traffic":"Environment";
    p.summary=fields["x.summary"]; p.description=fields["x.description"]; p.license=fields["license"];
    require(p.kind.size()<=42&&p.summary.size()<=240&&p.description.size()<=4000,"Catalogue text is too long.");
    for (size_t pos=0;(pos=p.description.find("\\n",pos))!=std::string::npos;) p.description.replace(pos++,2,"\n");
    p.compatibility="API "+std::to_string(p.manifest.api);
    if(!p.manifest.game.empty()) p.compatibility+=" / Revline "+p.manifest.game;
    else if (!fields["x.min_version"].empty()) p.compatibility+=" / Revline "+fields["x.min_version"]+"+";
    p.website=fields["x.website"];
    require(p.website.empty()||website(p.website),"Use an HTTPS website URL.");
    p.tags=fields["x.tags"];
    require(p.tags.size()<=256,"Tags too long.");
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
    if (fields.count("player")) p.info.insert(p.info.begin(),"Replaces the base car");
    if (fields.count("car")) p.info.insert(p.info.begin(),fields["car"].substr(0,fields["car"].find(','))+" in Garage");
    return p;
}
void inspect(const fs::path& folder) {
    std::ostringstream log;
    bool valid=median::validatePackage(folder,log,true);
    if(!valid)throw std::runtime_error(median::modProblem(trim(log.str())));
}
std::string nonce() {
    std::random_device rd;
    return std::to_string(rd())+"-"+std::to_string(rd());
}
void mkdirSafe(const fs::path& dir) {
    if(!existsEntry(dir)) fs::create_directories(dir);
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
    if(existsEntry(file)) require(plain(file)&&fs::hard_link_count(file)==1,"Cannot write a linked file.");
    std::ofstream stream(file,std::ios::binary|std::ios::trunc);
    stream.write(bytes.data(),bytes.size());
    stream.close();
    require(bool(stream),"Write failed: "+file.filename().u8string());
}
Temporary::Temporary(const fs::path& parent):dir(parent/("tmp-"+nonce())) {
    require(plain(parent,true)&&fs::create_directory(dir),"Cannot create staging area.");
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
    auto data=read(archive,packageBytes);
    Zip zip;
    auto z=&zip.archive;
    require(mz_zip_reader_init_mem(z,data.data(),data.size(),0),"Invalid ZIP.");
    auto count=mz_zip_reader_get_num_files(z);
    require(count<=4096,"Too many files in ZIP.");
    size_t budget=batchBytes;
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
        require((!kind||kind==(stat.m_is_directory?0040000u:0100000u))&&!(stat.m_external_attr&0x400),
                "Linked ZIP entries are unsupported.");
        require(mz_zip_validate_file(z,i,MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY),"Mismatched ZIP headers.");
        for(size_t start=0;start<name.size();) {
            auto end=name.find('/',start);
            auto part=name.substr(start,end-start);
            require(part==trim(part),"Ambiguous whitespace in ZIP path.");
            if(end==name.npos)break;
            start=end+1;
        }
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
        auto ext=lower(out.extension().u8string());
        size_t limit=image(name)?12*MiB:(ext==".obj"||median::binaryModel(ext))?32*MiB:2*MiB;
        require(size<=budget&&size<=limit,"ZIP exceeds safe expansion limits.");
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
    if (existsEntry(dir/"mod.ini")) {
        require(plain(dir/"mod.ini"),"Expected regular mod.ini.");
        files.push_back(dir/"mod.ini"); return;
    }
    for (const auto& child:fs::directory_iterator(dir)) {
        require(++count<=4096,"Select a smaller folder.");
        require(!median::isLink(child.path()),"Linked package paths are unsupported.");
        if (child.is_directory()) findPackages(child.path(),files,depth+1,count);
    }
}
fs::path wrapObject(const fs::path& file,const fs::path& dir) {
    auto data=read(file,8*MiB);
    auto ext=lower(file.extension().u8string());
    if(median::binaryModel(ext))data=median::staticObject(ext,data);
    std::istringstream rows(data);
    double half=0,front=0,rear=0,roof=0;
    for(std::string line;std::getline(rows,line);){
        std::istringstream row(line);
        std::string op;
        if(!(row>>op)||op!="v")continue;
        double x,y,z;
        require(bool(row>>x>>y>>z)&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z),"Invalid OBJ vertex.");
        half=std::max(half,std::abs(x));front=std::max(front,-z);rear=std::max(rear,z);
        roof=std::max(roof,y);
    }
    // Mirrors may protrude slightly past the declared road footprint.
    const double width=std::min(2*half,2.65),length=front+rear;
    require(width>=1.2&&half-width*.5<.16&&length>=2.4&&length<=10&&roof>.72&&roof<=3.9,
            "Export a vehicle in metres, 1.2-2.65 wide and 2.4-10 long, with Y up and roof above 0.72 up to 3.9.");
    require(std::abs(front-rear)<.26,"Center the body around Z zero with the nose facing negative Z.");
    const double radius=std::clamp(width*.174,.18,.62);
    auto title=lower(file.stem().u8string()).substr(0,19);
    for (auto& c:title) if (!(c>='a'&&c<='z')&&!(c>='0'&&c<='9')&&c!='_') c='-';
    std::ostringstream ini;
    ini<<"api=3\nid=local."<<title<<"\nversion=1.0.0\ncapabilities=vehicle\nname="<<title<<"\ncar="<<title<<",body.obj,"
       <<width<<','<<length<<','<<radius<<','<<.3*length<<','<<.3*length<<','<<width*.44
       <<','<<radius*1.65<<','<<radius*1.8<<"\n";
    mkdirSafe(dir);
    write(dir/"body.obj",data); write(dir/"mod.ini",ini.str());
    return dir/"mod.ini";
}
} // namespace

Library::Library(const fs::path& managerHome,const fs::path& executable):
    home(managerHome), game(executable), root(home/"Packages"), stock(game.parent_path()/"mods"), cache(home/"Previews") {}

Names Library::stage(const fs::path& input,const Temporary& temp,size_t* stagedBytes,std::vector<Patch>* patches) const {
    std::vector<fs::path> manifests;
    auto ext=lower(input.extension().u8string());
    bool single=false;
    int count=0;
    if (plain(input,true)) findPackages(input,manifests,0,count);
    else if (ext==".zip") {
        mkdirSafe(temp.dir/"extract");
        extract(input,temp.dir/"extract");
        findPackages(temp.dir/"extract",manifests,0,count);
        if(manifests.empty()&&patches){
            bool found=false;
            for(const auto& entry:fs::recursive_directory_iterator(temp.dir/"extract")){
                if(entry.is_directory())continue;
                const auto suffix=lower(entry.path().extension().u8string());
                if(suffix==".txt"||suffix==".md")continue;
                require(suffix==".patch"||suffix==".rvpatch","Choose a package ZIP or a patch-only ZIP.");
                require(patches->size()<median::maxActivePackages,"Too many patches.");
                patches->push_back(compilePatch(read(entry.path(),8192)));
                found=true;
            }
            if(found)return {};
        }
    } else if(patches&&(ext==".rvpatch"||ext==".patch")){
        require(plain(input),"Choose a local patch file.");
        patches->push_back(compilePatch(read(input,8192)));
        return {};
    } else if (ext==".ini") { manifests.push_back(input); single=true; }
    else if (ext==".obj"||median::binaryModel(ext)) manifests.push_back(wrapObject(input,temp.dir/"object"));
    else throw std::runtime_error("Choose a ZIP, package folder, INI or vehicle OBJ.");
    require(!manifests.empty()&&manifests.size()<=median::maxActivePackages,"No packages or too many packages in one import.");
    Names ids;
    size_t total=stagedBytes?*stagedBytes:0;
    mkdirSafe(temp.dir/"new");
    for (auto& file:manifests) {
        auto p=parse(file);
        auto out=temp.dir/"new"/p.id;
        require(fs::create_directory(out),"Repeated ID: "+p.id);
        auto manifest=read(file,median::maxManifestBytes);
        size_t size=0;
        auto account=[&](size_t bytes){
            require(total<=batchBytes&&bytes<=batchBytes-total,"Import exceeds 256 MiB.");
            require(bytes<=packageBytes-size,"Package "+p.id+" exceeds 64 MiB.");
            total+=bytes;
            size+=bytes;
        };
        account(manifest.size());
        write(out/"mod.ini",manifest);
        std::map<std::string,std::string> needed;
        auto expect=[&](const std::string& name) {
            require(token(lower(name)),"Invalid asset name.");
            auto [it,added]=needed.emplace(lower(name),name);
            require(added||it->second==name,"Asset names differ only by case.");
        };
        for(auto& name:p.gallery) expect(name);
        if(!p.icon.empty()) expect(p.icon);
        for(auto& [key,value]:p.manifest.entries) {
            if(key.rfind("audio.",0)==0)expect(value);
            if(key=="render.layer")expect(split(value,',').at(0));
            if(key=="render.image"||key=="render.skyday"||key=="render.skybox"||key=="render.garage")expect(value);
            if(key=="map.lamps"){auto parts=split(value,',');if(parts.size()==2)expect(parts.back());}
            if(key=="prop") expect(split(value,',').at(0));
            if(auto file=median::cockpitAsset(key,value);!file.empty())expect(file);
            if(key=="car"||key=="player"||key.rfind("traffic.",0)==0) {
                auto parts=split(value,',');
                require(parts.size()>=2,"Expected a vehicle filename.");
                expect(parts[1]);
            }
        }
        std::set<std::string> seen;
        size_t entries=0;
        auto source=p.folder.empty()?fs::path("."):p.folder;
        require(plain(source,true),"Select a regular package directory.");
        for(auto& child:fs::directory_iterator(source)) {
            require(++entries<=(single?16384:4096),"Too many files in package.");
            auto name=child.path().filename().u8string(), folded=lower(name);
            if(!single) {
                require(!median::isLink(child.path()),"Linked package entry: "+name);
                require(folded!="mod.ini"||name=="mod.ini","Use lowercase mod.ini.");
            }
            if(folded=="mod.ini"||!token(folded)) continue;
            auto suffix=lower(child.path().extension().u8string());
            auto ref=needed.find(folded);
            if(ref!=needed.end()) require(ref->second==name,"Filename case mismatch: "+name);
            bool picture=ref!=needed.end()&&image(name);
            bool model=(suffix==".obj"||median::binaryModel(suffix))&&(!single||ref!=needed.end());
            bool sound=suffix==".wav"&&ref!=needed.end();
            if(!picture&&!model&&!sound&&!(!single&&(suffix==".txt"||suffix==".md"||suffix==".ini"))) continue;
            require(seen.insert(folded).second,"Duplicate filename: "+name);
            auto data=read(child.path(),(picture?12:model?32:2)*MiB);
            account(data.size());
            if(picture) decode(reinterpret_cast<const unsigned char*>(data.data()),data.size(),1);
            write(out/fs::u8path(name),data);
        }
        // Creator-provided previews are optional. Missing media falls back to
        // a game render and is reported by health(). Models are mandatory.
        for(auto& [key,name]:needed)
            require(image(name)||seen.count(key),"Missing asset in "+p.id+": "+name);
        inspect(out);
        ids.push_back(p.id);
    }
    if(stagedBytes)*stagedBytes=total;
    return ids;
}
void Library::load() {
    require(plain(home,true)&&plain(root,true),"Invalid library location.");
    items.clear(); active.clear(); installedCars=0;
    for (auto& entry:fs::directory_iterator(root)) {
        auto dir=entry.path();
        auto id=dir.filename().u8string();
        if (!token(id)||!plain(dir,true)) continue;
        Package p;
        try {
            p=parse(dir/"mod.ini");
            require(p.id==id,"Package ID and folder differ.");
            // Resolution only needs graph metadata. Do not retain large route
            // rows or decode assets during library indexing.
            decltype(p.manifest.entries) retained;
            for(auto& field:p.manifest.entries)
                if(field.first=="manager.readout"||field.first=="manager.decal_size")
                    retained.push_back(std::move(field));
            p.manifest.entries.swap(retained);
            // Supply missing gallery metadata for identical 1.x bundled packages in memory only.
            auto sample=stock/id/"mod.ini";
            if (p.icon.empty()&&p.gallery.empty()&&p.summary.empty()&&p.website.empty()&&plain(stock,true)&&plain(stock/id,true)&&plain(sample)) {
                auto base=[](auto file) {
                    Names lines;
                    for (auto& row:split(read(file,median::maxManifestBytes),'\n')) if (row.rfind("x.",0)!=0) lines.push_back(row);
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
        if(p.addsCar&&p.problem.empty())++installedCars;
        items.emplace(id,std::move(p));
    }
    activationProblem.clear();
    orderFile.clear();
    hadOrderFile=false;
    try {
        hadOrderFile=existsEntry(root/"enabled.txt");
        if(hadOrderFile)orderFile=read(root/"enabled.txt",recoveryBytes);
        require(orderFile.size()<=orderBytes,"Selection exceeds the active size limit.");
        size_t line=0;
        for(auto& id:split(orderFile,'\n')) {
            ++line;
            if(id.empty()||id.front()=='#') continue;
            require(token(id)&&id!="enabled.txt","Invalid package ID at line "+std::to_string(line)+".");
            require(!enabled(id),"Duplicate "+id+" at line "+std::to_string(line)+".");
            require(active.size()<median::maxActivePackages,"Too many active packages.");
            active.push_back(id);
        }
    } catch(const std::exception& e) {
        active.clear();
        activationProblem="Packages/enabled.txt: "+std::string(e.what())+
            (hadOrderFile&&orderFile.empty()?" Check this file and refresh.":" Use Health to archive the selection.");
    }
    for(auto& id:active)if(!items.count(id)) {
        auto& missing=items[id];
        missing.id=missing.title=id; missing.kind="Unavailable"; missing.version="?";
        missing.problem="Missing package: "+id+". Reinstall it or disable it.";
    }
}
void Library::checkOrderFile() const {
    require(activationProblem.empty(),activationProblem);
    auto path=root/"enabled.txt";
    require(plain(home,true)&&plain(root,true)&&existsEntry(path)==hadOrderFile&&
            (!hadOrderFile||read(path,orderBytes)==orderFile),
            "Packages/enabled.txt changed. Reopen Manager before saving.");
}
void Library::init() {
    mkdirSafe(home); mkdirSafe(root); mkdirSafe(cache); mkdirSafe(home/"Archive");
    recover();
    if (!existsEntry(home/"seeded-v2")&&plain(stock,true)) {
        bool existing=existsEntry(home/"seeded");
        for (auto id:{"sprint.gt","amber.dials","lightweight","northline","prism.bay","strata.rs","sundial","sundial.squall","copper.dials"}) {
            static const std::set<std::string> previous{"sprint.gt","amber.dials","lightweight","northline","prism.bay"};
            if(existing&&previous.count(id)) continue;
            if (!plain(stock/id,true)||fs::exists(root/id)) continue;
            Temporary temp(home);
            auto seeded=stage(stock/id,temp);
            require(seeded.size()==1&&seeded.front()==id,"Invalid bundled package.");
            fs::rename(temp.dir/"new"/id,root/id);
        }
        if(!existing)write(home/"seeded","1");
        write(home/"seeded-v2","1");
    }
    // Seed the first time this set ships, including on upgraded libraries.
    // Entries the user already owns win, even when they are disabled or edited.
    auto examples=game.parent_path()/"examples";
    auto marker=home/"seeded-examples-23";
    if(!existsEntry(marker)&&plain(examples,true)){
        bool complete=true;
        for(auto id:{"calm.highway","courier.truck","drive.monitor","ember.gt","harbor.light",
                     "needle.run","paddock.panel","pit.panel","relay.hud","trail.balance"}){
            if(existsEntry(root/id))continue;
            if(!plain(examples/id,true)){complete=false;continue;}
            try{
                Temporary temp(home);
                auto ids=stage(examples/id,temp);
                require(ids.size()==1&&ids.front()==id,"Unexpected example ID");
                fs::rename(temp.dir/"new"/id,root/id);
            }catch(const std::exception& e){
                complete=false;
                SDL_Log("Skipping bundled example %s: %s",id,e.what());
            }
        }
        if(complete)write(marker,"1");
    }
    auto kaido=home/"seeded-kaido-1";
    if(!existsEntry(kaido)&&plain(examples/"kaido.raijin",true)){
        try{
            if(!existsEntry(root/"kaido.raijin")){
                Temporary temp(home);
                auto ids=stage(examples/"kaido.raijin",temp);
                require(ids.size()==1&&ids.front()=="kaido.raijin","Invalid Kaido example");
                fs::rename(temp.dir/"new"/ids.front(),root/ids.front());
            }
            write(kaido,"1");
        }catch(const std::exception& e){SDL_Log("Kaido example skipped: %s",e.what());}
    }
    load();
}
size_t Library::enabledCars() const {
    return std::count_if(active.begin(),active.end(),[&](const auto& id){
        auto it=items.find(id);
        return it!=items.end()&&it->second.addsCar&&it->second.problem.empty();
    });
}
bool Library::enabled(const std::string& id) const {
    return std::find(active.begin(),active.end(),id)!=active.end();
}
Names Library::resolve(const Names& ids) const {
    // Reference just the selected closure. Checking one card in a 1,000-package
    // catalogue doesn't copy or iterate the entire library.
    std::map<std::string,const median::Manifest*> available;
    std::function<void(const std::string&)> include=[&](const std::string& id) {
        if(available.count(id)) return;
        auto it=items.find(id);
        if(it==items.end()) return; // Resolver identifies the requesting edge.
        auto& p=it->second;
        require(p.problem.empty(),id+": "+p.problem);
        require(available.size()<median::maxActivePackages,"Active package budget exceeded.");
        available.emplace(id,&p.manifest);
        for(auto& dep:p.manifest.required) include(dep.id);
    };
    for(auto& id:ids) include(id);
    return median::resolveManifestRefs(available,ids);
}
namespace {
constexpr char launchHeader[]="# Revline managed selection 1\n";
std::string launchFile(const std::string& bytes);
}
Names Library::health() const {
    // Explicit, read-only audit. Startup only indexes manifests.
    Library fresh(home,game);
    Names issues;
    try { fresh.load(); }
    catch(const std::exception& e) {return {e.what()};}
    for(auto& entry:fs::directory_iterator(root)){
        auto name=entry.path().filename().u8string();
        if(median::isLink(entry.path()))issues.push_back(name+" / Linked paths cannot be used.");
        else if(entry.is_directory()&&!token(name)&&plain(entry.path()/"mod.ini"))
            issues.push_back(name+" / Invalid package folder name.");
    }
    for(auto& [id,p]:fresh.items) {
        try {
            const auto selection=fresh.resolve({id});
            if(selection.size()==1)inspect(p.folder);
            else {
                std::ostringstream report;
                bool valid=median::validateSelection(root,selection,report);
                require(valid,trim(report.str()));
            }
            auto names=p.gallery;
            if(!p.icon.empty())names.push_back(p.icon);
            for(auto& name:names) {
                auto bytes=read(p.images/fs::u8path(name),12*MiB);
                decode(reinterpret_cast<const unsigned char*>(bytes.data()),bytes.size(),1);
            }
        } catch(const std::exception& e) {issues.push_back(id+" / "+e.what());}
    }
    try {
        require(fresh.activationProblem.empty(),fresh.activationProblem);
        auto selection=fresh.resolve(fresh.active);
        std::ostringstream log;
        if(!median::validateSelection(root,selection,log))
            issues.insert(issues.begin(),"Enabled set / "+median::modProblem(trim(log.str())));
        if(!selection.empty()){
            std::string bytes=launchHeader;
            for(const auto& id:selection)bytes+=id+"\n";
            auto cache=root/launchFile(bytes);
            if(existsEntry(cache)){
                require(plain(cache)&&fs::hard_link_count(cache)==1&&read(cache,orderBytes)==bytes,
                    "Invalid launch cache: "+cache.filename().u8string());
                std::ostringstream actual;
                if(!median::validateSet(root,cache.filename().u8string(),actual))
                    issues.push_back("Launch file / "+median::modProblem(actual.str()));
            }
        }
    } catch(const std::exception& e) {issues.push_back("Enabled set / "+std::string(e.what()));}
    for(auto& issue:issues)issue=median::modProblem(issue);
    return issues;
}
fs::path Library::archiveSelection() {
    const auto enabled=root/"enabled.txt";
    require(plain(home,true)&&plain(root,true)&&plain(home/"Archive",true)&&hadOrderFile&&
        !existsEntry(home/"Transaction")&&plain(enabled)&&read(enabled,recoveryBytes)==orderFile,
        "The selection changed or cannot be read safely. Refresh the library.");
    Temporary tmp(home);
    const auto backup=home/"Archive"/("selection-"+nonce()+".txt");
    write(tmp.dir/"backup",orderFile);
    fs::rename(tmp.dir/"backup",backup);
    write(tmp.dir/"empty","");
    require(read(enabled,recoveryBytes)==orderFile&&median::replaceFile(tmp.dir/"empty",enabled),
        "Could not reset selection. Refresh the library.");
    load();
    return backup;
}
void Library::save(const Names& ids) {
    checkOrderFile();
    auto order=resolve(ids);
    auto name="order-"+nonce()+".txt";
    std::string text;
    for (auto& id:order) text+=id+"\n";
    try {
        write(root/name,text);
        std::ostringstream errors;
        bool ok=median::validateSet(root,name,errors);
        require(ok,trim(errors.str()));
        require(median::replaceFile(root/name,root/"enabled.txt"),"Could not save the load order.");
        active.swap(order);
        hadOrderFile=true;
        orderFile.swap(text);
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
// A transaction directory is published by rename before touching live data.
// Its presence means roll back. The final rename to Archive is the commit
// point. On restart even a partially completed rollback can be retried.
void Library::recover() {
    auto tx=home/"Transaction", previous=tx/"previous", rejected=tx/"rejected";
    if(!existsEntry(tx)) return;
    require(plain(tx,true)&&plain(previous,true)&&plain(rejected,true)&&
            plain(root,true)&&plain(home/"Archive",true),"Cannot safely recover the interrupted install.");
    auto rows=split(read(tx/"plan.txt",orderBytes),'\n');
    require(rows.size()>=2&&rows.size()<=median::maxActivePackages+1&&
            (rows.front()=="REV2 1"||rows.front()=="REV2 0"),"Invalid install recovery plan.");
    bool hadOrder=rows.front()=="REV2 1";
    auto order=hadOrder?read(tx/"order.txt",orderBytes):std::string();
    std::set<std::string> seen;
    for(size_t i=1;i<rows.size();++i) {
        auto& row=rows[i];
        require(row.size()>1&&(row[0]=='+'||row[0]=='='),"Malformed recovery entry.");
        auto id=row.substr(1);
        require(token(id)&&id!="enabled.txt"&&seen.insert(id).second,"Unsafe recovery entry.");
        for(auto& dir:{root,previous,rejected})
            require(!existsEntry(dir/id)||plain(dir/id,true),"Unexpected recovery path: "+id);
        require(row[0]!='='||existsEntry(previous/id)||existsEntry(root/id),"Missing backup: "+id);
    }
    for(size_t i=1;i<rows.size();++i) {
        auto id=rows[i].substr(1);
        if(rows[i][0]=='='&&!existsEntry(previous/id)) continue; // untouched or restored
        if(existsEntry(root/id)) {
            require(!existsEntry(rejected/id),"Recovery conflict: "+id);
            fs::rename(root/id,rejected/id);
        }
        if(rows[i][0]=='=')fs::rename(previous/id,root/id);
    }
    auto enabled=root/"enabled.txt";
    if(existsEntry(enabled)) {
        require(plain(enabled),"Cannot restore load order safely.");
        if(!hadOrder||read(enabled,orderBytes)!=order)
            fs::rename(enabled,tx/("rejected-order-"+nonce()+".txt"));
    }
    if(hadOrder&&!existsEntry(enabled)) {
        Temporary temp(home);
        write(temp.dir/"order.txt",order);
        fs::rename(temp.dir/"order.txt",enabled);
    }
    fs::rename(tx,home/"Archive"/("recovered-"+nonce()));
}
void Library::transact(const Names& ids,const Temporary* incoming,const Names& selection) {
    checkOrderFile();
    auto tx=home/"Transaction",enabled=root/"enabled.txt";
    require(plain(home,true)&&plain(root,true)&&plain(home/"Archive",true)&&!existsEntry(tx),
            "Restart Manager to recover the previous operation.");
    require(!ids.empty()&&ids.size()<=median::maxActivePackages,"Invalid number of packages.");
    Temporary work(home);
    auto prepared=work.dir/"plan";
    mkdirSafe(prepared/"previous"); mkdirSafe(prepared/"rejected");
    bool hadOrder=existsEntry(enabled);
    if(hadOrder) write(prepared/"order.txt",read(enabled,orderBytes));
    std::string plan=hadOrder?"REV2 1\n":"REV2 0\n";
    std::set<std::string> seen;
    for(auto& id:ids) {
        require(token(id)&&id!="enabled.txt"&&seen.insert(id).second,"Invalid transaction ID.");
        bool exists=existsEntry(root/id);
        require(!exists||plain(root/id,true),"Cannot replace a linked package.");
        if(incoming) {
            auto dir=incoming->dir/"new"/id;
            require(plain(dir,true),"Missing staged package: "+id);
            inspect(dir);
        } else require(exists,"Package missing. Disable it instead.");
        plan+=(exists?"=":"+")+id+"\n";
    }
    write(prepared/"plan.txt",plan);
    fs::rename(prepared,tx);
    try {
        for(auto& id:ids) {
            if(existsEntry(root/id))fs::rename(root/id,tx/"previous"/id);
            if(incoming)fs::rename(incoming->dir/"new"/id,root/id);
        }
        load();
        if(incoming)for(auto& id:ids) require(items.at(id).problem.empty(),items.at(id).problem);
        save(selection);
        if(!incoming)for(auto& id:ids)items.erase(id);
        fs::rename(tx,home/"Archive"/nonce());
    } catch(...) {
        recover();
        load();
        throw;
    }
}
#include "Patches.inl"
void Library::commit(const Names& ids,const Temporary& temp) {
    for(const auto& id:ids)
        require(!items.count(id)||items.at(id).kind!="Patch"||!plain(root/id/"patch.txt"),
                "Use Workshop > Patch Update to update an installed patch.");
    auto before=active;
    transact(ids,&temp,before);
}
void Library::remove(const std::string& id) {
    auto before=active;
    if(enabled(id)) {
        before.erase(std::find(before.begin(),before.end(),id));
        auto remaining=resolve(before);
        require(std::find(remaining.begin(),remaining.end(),id)==remaining.end(),"Disable dependent packages first.");
    }
    transact({id},nullptr,before);
}
namespace {
std::string launchFile(const std::string& bytes) {
    // Safe within the shared 64-character filename budget. Full bytes are
    // checked too, so a collision or corrupted cache never launches another set.
    return "rv-launch-"+median::digestHex(median::meshDigest(bytes)).substr(0,48)+".txt";
}
void expireLaunchFiles(const fs::path& root,const fs::path& keep) {
    const auto cutoff=fs::file_time_type::clock::now()-std::chrono::hours(7*24);
    std::error_code ec;
    for(fs::directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec)) {
        const auto& path=it->path();
        const auto name=path.filename().u8string();
        if(path==keep||name.size()!=62||name.compare(0,10,"rv-launch-")||name.substr(58)!=".txt")continue;
        try {
            if(!plain(path)||fs::hard_link_count(path)!=1||fs::last_write_time(path)>=cutoff)continue;
            auto bytes=read(path,orderBytes);
            if(bytes.rfind(launchHeader,0)==0&&launchFile(bytes)==name)fs::remove(path);
        }catch(const std::exception& e){SDL_Log("Cannot retire launch cache: %s",e.what());}
    }
}
}
fs::path Library::prepareLaunch(const std::string& profile) {
    checkOrderFile();
    if(!profile.empty())Profiles(*this).verifyActive(profile);
    if(active.empty())return {};
    auto selection=resolve(active);
    std::string bytes=launchHeader;
    for(auto& id:selection){
        const auto& item=items.at(id);
        if(profile.empty()){
            require(plain(item.folder,true),"Missing or linked package "+id+". Refresh in Health.");
            auto hash=median::digestHex(median::meshDigest(read(item.folder/"mod.ini",median::maxManifestBytes)));
            require(hash==item.sourceDigest,id+" changed on disk. Refresh in Health before playing.");
        }
        bytes+=id+"\n";
    }
    require(bytes.size()<=orderBytes,"The resolved launch selection is too large.");
    std::ostringstream errors;
    bool valid=median::validateSelection(root,selection,errors);
    if(!valid)throw std::runtime_error(median::modProblem(trim(errors.str())));
    // The game opens its list asynchronously. Passing mutable enabled.txt
    // would let a profile switch change the selection after Play was pressed.
    const auto file=root/launchFile(bytes);
    if(existsEntry(file)) {
        require(plain(file)&&fs::hard_link_count(file)==1&&read(file,orderBytes)==bytes,
                "Invalid launch cache. Move "+file.filename().u8string()+" out of Packages and retry.");
        fs::last_write_time(file,fs::file_time_type::clock::now());
    } else {
        Temporary temp(home);
        write(temp.dir/"snapshot",bytes);
        fs::rename(temp.dir/"snapshot",file);
    }
    expireLaunchFiles(root,file);
    return file;
}
void Library::launch(bool stockOnly,const std::string& profile) {
    require(plain(game),"Keep Revline and its Manager together in the same directory.");
    auto exe=game.u8string(), order=stockOnly?std::string{}:prepareLaunch(profile).u8string();
    const auto slot=profile.empty()?"":median::digestHex(median::meshDigest(lower(profile))).substr(0,24);
    const char* args[]={exe.c_str(),order.empty()?nullptr:"--managed",order.c_str(),
                        slot.empty()?nullptr:"--slot",slot.c_str(),nullptr};
    auto props=SDL_CreateProperties();
    if(!props||!SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ARGS_POINTER,args)||
       !SDL_SetBooleanProperty(props,SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN,true)){
        std::string why=SDL_GetError();
        if(props)SDL_DestroyProperties(props);
        throw std::runtime_error("Could not prepare Revline: "+why);
    }
    auto process=SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) throw std::runtime_error(SDL_GetError());
    SDL_DestroyProcess(process);
}
} // namespace manager
