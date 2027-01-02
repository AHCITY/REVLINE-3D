#include "Workshop.h"
#include "StaticMesh.h"
#include "Content.h"
#include "Paths.h"
#include <miniz.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>

namespace manager {
namespace {
constexpr size_t MiB=1024*1024;

fs::path workspace(const Library& lib,const std::string& name) {
    require(plain(lib.home,true),"Missing or linked Manager folder.");
    auto dir=lib.home/name;
    fs::create_directory(dir);
    require(plain(dir,true),"Cannot use a linked "+name+" folder.");
    return dir;
}

std::string starter(const std::string& id,const std::string& kind) {
    require(!id.empty()&&id.size()<=64&&id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==id.npos,
        "Use a lowercase project ID with letters, digits, dots, underscores or hyphens.");
    std::string text="api=2\nid="+id+"\nversion=1.0.0\ngame=>=2.0.0 <3.0.0\nname="+id+"\n";
    if(kind=="hud") text+=
        "capabilities=hud\nx.type=Instruments\nx.summary=Ice blue instruments with a compact district label.\n"
        "accent=82e4ff\nredline=ff6540\ndial_scale=0.95\nwidget=district,45,115,18,82e4ff\n"
        "element=popup,panel,-,462,239,356,242,101820,244,1\n"
        "element=popup,label,DRIVE SETTINGS   /   F10,485,260,310,18,82e4ff,255,1\n"
        "element=popup,action,weather,485,304,310,22,ffffff,255,1\n"
        "element=popup,action,fps,485,344,310,22,ffffff,255,1\n"
        "element=popup,action,camera_fx,485,384,310,22,ffffff,255,1\n"
        "element=popup,action,layout,485,424,310,22,ffffff,255,1\n";
    else if(kind=="route") text+=
        "capabilities=map\nx.type=Highway\nx.summary=Two linked districts with a late rain shower.\n"
        "spacing=300\nroute=0,35,90,105,72,18,-27,-38\nstage_length=1600\n"
        "stage=Vista,RIDGE,0,0.18,0\nstage=Harbor,PORT,2,0.62,0.42\n";
    else if(kind=="physics") text+=
        "capabilities=physics\nx.type=Handling\nx.summary=Gentler steering and a small increase in brake force for Sport.\n"
        "steering=0.93\nbrakes=1.04\n";
    else if(kind=="vehicle") text+=
        "capabilities=vehicle,physics\nx.type=Car\nx.summary=Touring coupe and matching traffic variant.\n"
        "x.description=Based on Sprint GT by Median Shift (CC0-1.0). Replaces traffic coupes.\n"
        "car=Sprint Touring,sprint.obj,1.92,4.54,0.34,1.38,1.44,0.862,0.55,0.62\n"
        "finish.cabin=touring\nfinish.rims=touring\nfinish.trim=D4AA75\n"
        "finish.steering=classic\nfinish.cluster=twin\nfinish.accessory=gauge\n"
        "finish.dash=242731\nfinish.upholstery=513124\nfinish.wheel=281D18\n"
        "finish.stitch=D4AA75\nfinish.instruments=FFDEA8\nfinish.ambient=D98040\n"
        "finish.rim_color=B2A997\nfinish.tire_width=1.04\nfinish.lamp_shape=round\n"
        "finish.headlamp=FFEBC0\nfinish.taillamp=FF2821\nfinish.contact=0.01,0.03,0.02\n"
        "traffic.0=Sprint Sport,sprint.obj,1.92,4.54,0.34,1.38,1.44,0.862,0.55,0.62\n"
        "fleet.0.rims=sport\nfleet.0.trim=B6C3D6\nfleet.0.headlamp=DDEEFF\nfleet.0.taillamp=F52018\n";
    else if(kind=="environment") text+=
        "capabilities=environment\nx.type=Environment\nx.summary=Blue hour sky and cool asphalt.\n"
        "sky=9BAACB\nasphalt=3B4250\n";
    else if(kind=="performance") text+=
        "capabilities=performance\nx.type=Performance\nx.summary=A balanced draw range with a 60 FPS limit.\n"
        "draw_scale=0.90\nfps_limit=60\n";
    else throw std::runtime_error("Choose hud, vehicle, route, physics, environment or performance.");
    require(median::parseManifest(text).id==id,"Invalid project ID.");
    return text;
}

// Construct the publication allowlist from the manifest. Never ship a creator's
// unrelated notes, screenshots, source files or credentials in a project folder.
std::set<std::string> assets(const median::Manifest& m,bool media) {
    std::set<std::string> files;
    for(auto& [key,value]:m.entries) {
        if(auto file=median::cockpitAsset(key,value);!file.empty())files.insert(file);
        if(key=="render.layer"){
            auto name=value.substr(0,value.find(','));
            require(name.size()<=64&&name.find_first_of(".-_")!=0&&name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==name.npos&&
                (median::binaryModel(name)||fs::path(name).extension()==".obj"),"Invalid layer mesh");
            files.insert(name);continue;
        }
        if(key=="render.image"||key=="render.skyday"||key=="render.skybox"||key=="render.garage"||key=="map.lamps"){
            auto comma=value.find(',');
            if(key=="map.lamps"&&comma==value.npos)continue;
            auto file=key=="map.lamps"?value.substr(comma+1):value;
            file.erase(0,file.find_first_not_of(" \t"));
            require(!file.empty()&&file[0]!='.'&&file.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==file.npos&&
                (median::binaryModel(file)||fs::path(file).extension()==".obj"||((key=="render.image"||key=="render.skyday"||key=="render.skybox")&&fs::path(file).extension()==".png")),"Expected a local sky or lamp asset");
            files.insert(file);continue;
        }
        bool car=key=="car"||key=="player"||key.rfind("traffic.",0)==0;
        bool gallery=key=="x.previews"||key=="x.cover"||key=="x.icon";
        bool audio=key.rfind("audio.",0)==0;
        if(!audio&&!car&&key!="prop"&&!(gallery&&media)) continue;
        std::istringstream parts(value);
        std::string part;
        if(car) std::getline(parts,part,',');
        while(std::getline(parts,part,',')) {
            auto first=part.find_first_not_of(" \t");
            if(first==part.npos) continue;
            auto name=part.substr(first,part.find_last_not_of(" \t")-first+1);
            require(name.size()<=64&&name.find_first_of(".-_")!=0&&
                    name.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz._-")==name.npos,
                    "Invalid asset filename.");
            if(!gallery) require((!audio&&median::binaryModel(name))||fs::path(name).extension()==(audio?".wav":".obj"),"Unexpected media extension.");
            files.insert(name);
            if(!gallery) break;
        }
    }
    return files;
}

struct Snapshot {
    Temporary temp;
    fs::path folder;
    median::Manifest manifest;
    std::set<std::string> files;
    std::string report;

    Snapshot(const Library& lib,const fs::path& source):temp(lib.home) {
        require(plain(source,true)&&plain(source/"mod.ini"),"Choose the project folder containing mod.ini.");
        auto id=lib.stage(source,temp).at(0);
        auto root=temp.dir/"new";
        folder=root/id;
        manifest=median::parseManifest(read(folder/"mod.ini",median::maxManifestBytes));
        files=assets(manifest,true);
        for(auto& name:files) require(plain(folder/name),"Missing asset: "+name);
        files.insert("mod.ini");
        static const std::set<std::string> docs={"license.txt","license.md","readme.txt","readme.md","credits.txt","credits.md"};
        for(auto& entry:fs::directory_iterator(folder)) {
            auto name=entry.path().filename().u8string();
            if(docs.count(lower(name))) files.insert(name);
        }

        // Check just the declared required closure, independently of what the
        // creator happens to be playing. Dependencies are never bundled.
        std::map<std::string,const median::Manifest*> catalog;
        for(auto& [other,p]:lib.items) if(p.problem.empty()) catalog.emplace(other,&p.manifest);
        catalog[id]=&manifest;
        auto order=median::resolveManifestRefs(catalog,{id});
        size_t bytes=0;
        std::string list;
        for(auto& dep:order) {
            list+=dep+"\n";
            if(dep==id) continue;
            auto path=lib.items.at(dep).folder;
            require(plain(lib.root,true)&&plain(path,true),"Missing or linked dependency "+dep);
            auto sourceIni=read(path/"mod.ini",median::maxManifestBytes);
            auto current=median::parseManifest(sourceIni);
            require(current.id==dep,"Dependency has changed. Refresh the library.");
            fs::create_directory(root/dep);
            write(root/dep/"mod.ini",sourceIni);
            for(auto& name:assets(current,false)) {
                auto data=read(path/name,32*MiB);
                bytes+=data.size();
                require(bytes<=128*MiB,"Required meshes exceed the active budget.");
                write(root/dep/name,data);
            }
        }
        write(root/"enabled.txt",list);
        std::ostringstream log;
        bool valid=median::validateSet(root,"enabled.txt",log);
        report=log.str();
        require(valid,report);
    }
};

// Direct miniz's sequential writes to a private file instead of buffering a
// second full copy of the archive. Limit the ZIP to the installer's input cap.
struct ZipWriter {
    std::ofstream stream;
    mz_zip_archive writer{};
    explicit ZipWriter(const fs::path& target):stream(target,std::ios::binary) {
        require(bool(stream),"Cannot write ZIP.");
        writer.m_pIO_opaque=this;
        writer.m_pWrite=[](void* ctx,mz_uint64 offset,const void* data,size_t count)->size_t {
            if(offset>64*MiB||count>64*MiB-offset) return 0;
            auto& out=static_cast<ZipWriter*>(ctx)->stream;
            return out.write(static_cast<const char*>(data),count)?count:0;
        };
        require(mz_zip_writer_init(&writer,0),"Cannot start ZIP.");
    }
    ~ZipWriter() { mz_zip_writer_end(&writer); }
    void save(const Snapshot& snapshot,bool bundle) {
        if(bundle){
            auto root=snapshot.folder.parent_path();
            std::istringstream order(read(root/"enabled.txt",65536));
            std::string id;
            while(std::getline(order,id)){
                if(id.empty()||id==snapshot.manifest.id)continue;
                for(auto& f:fs::directory_iterator(root/id)){
                    require(plain(f.path()),"Unexpected dependency file.");
                    auto data=read(f.path(),32*MiB);
                    auto entry=id+"/"+f.path().filename().u8string();
                    require(mz_zip_writer_add_mem(&writer,entry.c_str(),data.data(),data.size(),MZ_DEFAULT_COMPRESSION),"Cannot package dependency.");
                }
            }
        }
        for(auto& name:snapshot.files) {
            auto data=read(snapshot.folder/name,32*MiB);
            auto entry=snapshot.manifest.id+"/"+name;
            require(mz_zip_writer_add_mem(&writer,entry.c_str(),data.data(),data.size(),MZ_DEFAULT_COMPRESSION),
                "Cannot package "+name+". Check free space and the 64 MiB ZIP limit.");
        }
        require(mz_zip_writer_finalize_archive(&writer),"Could not finalize ZIP.");
        stream.close();
        require(bool(stream),"Could not save ZIP.");
    }
};
} // namespace

std::set<std::string> projectAssets(const median::Manifest& manifest){
    return assets(manifest,true);
}
fs::path projectRoot(const Library& lib) {return workspace(lib,"Projects");}

fs::path createProject(const Library& lib,const std::string& id,const std::string& kind) {
    auto text=starter(id,kind);
    require(id!="last-run.log","Reserved project ID.");
    auto root=projectRoot(lib);
    auto folder=root/id;
    require(!fs::exists(fs::symlink_status(folder)),"Project already exists. Choose another ID.");
    Temporary temp(root);
    auto created=temp.dir/id;
    fs::create_directory(created);
    write(created/"mod.ini",text);
    if(kind=="vehicle") {
        auto base=lib.stock/"sprint.gt";
        require(plain(lib.stock,true)&&plain(base,true),"Restore the bundled Sprint GT folder to create a vehicle.");
        write(created/"sprint.obj",read(base/"sprint.obj",8*MiB));
    }
    std::ostringstream log;
    bool valid=median::validatePackage(created,log);
    require(valid,log.str());
    fs::rename(created,folder);
    return folder;
}

Image previewProject(const Library& lib,const fs::path& folder,const std::function<bool()>& cancelled,bool interior,const std::string& angle){
    Snapshot draft(lib,folder);
    if(cancelled())return {};
    auto& m=draft.manifest;
    std::string view;
    for(const auto& entry:m.entries){
        const auto& k=entry.first;
        if(k=="prop"){view="prop.bmp";break;}
        if(k=="render.home_item"){view="home.bmp";break;}
        if(k=="car"||k=="player"||k=="render.garage"||k=="render.garage_item"){view="garage.bmp";break;}
        if(k.rfind("traffic.",0)==0&&view.empty())view="route.bmp";
        if(k.rfind("finish.",0)==0)view="cockpit.bmp";
    }
    if(view.empty()){
        for(auto key:{"hud","weather","graphics","environment","map","traffic"})
            if(m.capabilities.count(key))view="route.bmp";
    }
    if(interior)view="cockpit.bmp";
    if(!angle.empty()){
        static const std::map<std::string,std::string> files={
            {"Garage","garage.bmp"},{"Drive","route.bmp"},{"Cabin","cockpit.bmp"},
            {"Studio","studio.bmp"},{"Home","home.bmp"},{"Prop","prop.bmp"},{"Reverse","prop-alt.bmp"}};
        require(files.count(angle),"Unknown preview angle");
        view=files.at(angle);
    }
    if(view.empty())return {};
    return renderDraft(lib,draft.folder.parent_path(),m.id,view,cancelled);
}

std::string validateProject(const Library& lib,const fs::path& folder) {
    Snapshot snapshot(lib,folder);
    size_t bytes=0;
    for(auto& name:snapshot.files)bytes+=fs::file_size(snapshot.folder/name);
    std::ostringstream info;
    info<<"Validated "<<snapshot.manifest.id<<"   /   v"<<snapshot.manifest.version
        <<"\n\nAPI "<<snapshot.manifest.api<<"   /   "<<snapshot.files.size()<<" files   /   "<<bytes<<" bytes\n";
    for(const auto& dep:snapshot.manifest.required)info<<"Requires "<<dep.id<<" "<<dep.range<<'\n';
    for(const auto& dep:snapshot.manifest.optional)info<<"Optional "<<dep.id<<" "<<dep.range<<'\n';
    info<<'\n'<<snapshot.report<<"\nIncluded files\n";
    for(auto& name:snapshot.files)info<<name<<'\n';
    return info.str();
}

fs::path exportProject(const Library& lib,const fs::path& folder,bool bundle) {
    Snapshot snapshot(lib,folder);
    auto root=workspace(lib,"Exports");
    auto filename=snapshot.manifest.id+"-"+snapshot.manifest.version+(bundle?"-bundle.zip":".zip");
    auto target=root/filename;
    require(!fs::exists(fs::symlink_status(target)),"Export already exists. Bump the version or move "+filename+".");
    Temporary temp(root);
    auto path=temp.dir/"release.zip";
    ZipWriter(path).save(snapshot,bundle);
    // Publishing a hard link is atomic and cannot replace someone else's file.
    // Filesystems without hard links still support an exclusive copy.
    std::error_code ec;
    fs::create_hard_link(path,target,ec);
    if(ec) require(fs::copy_file(path,target,fs::copy_options::none),"Could not publish ZIP.");
    return target;
}

std::string projectStamp(const fs::path& folder) {
    require(plain(folder,true),"Missing or linked project folder.");
    Names entries;
    for(auto& file:fs::directory_iterator(folder)) {
        require(entries.size()<4096,"Too many project files.");
        require(!median::isLink(file.path()),"Linked project file.");
        auto name=file.path().filename().u8string();
        entries.push_back(std::to_string(name.size())+":"+name+":"+
            std::to_string(file.last_write_time().time_since_epoch().count())+":"+
            std::to_string(file.is_regular_file()?file.file_size():0)+"\n");
    }
    std::sort(entries.begin(),entries.end());
    std::string stamp;
    for(auto& entry:entries) stamp+=entry;
    return stamp;
}

int workshopCLI(int argc,char** argv,const fs::path& game) {
    if(argc<2) return -1;
    std::string command=argv[1];
    if(command!="--create-project"&&command!="--validate-project"&&command!="--export-project") return -1;
    try {
        Library lib(median::dataRoot()/"Manager",game);
        fs::create_directories(lib.home);
        require(plain(lib.home,true),"Invalid Manager folder.");
        std::string report;
        int result=0;
        try {
            if(command=="--create-project") {
                require(argc==4,"Usage: --create-project ID hud|vehicle|route|physics|environment|performance");
                report=createProject(lib,argv[2],argv[3]).u8string();
            } else {
                require(argc==3,"Usage: "+command+" FOLDER");
                if(plain(lib.root,true)) lib.load();
                auto source=fs::absolute(fs::u8path(argv[2]));
                report=command=="--validate-project"?validateProject(lib,source):exportProject(lib,source).u8string();
            }
        } catch(const std::exception& e) {
            result=1;
            report=std::string("ERROR ")+e.what();
        }
        (result?std::cerr:std::cout)<<report<<'\n';
        auto projects=projectRoot(lib);
        Temporary log(projects);
        write(log.dir/"log",report+"\n");
        require(median::replaceFile(log.dir/"log",projects/"last-run.log"),"Cannot save workshop log.");
        return result;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
} // namespace manager
