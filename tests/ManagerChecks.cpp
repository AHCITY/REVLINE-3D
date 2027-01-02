#include "Gallery.h"
#include "Appearance.h"
#include "Content.h"
#include <chrono>
#include <sstream>
namespace icon {
#include "ManagerIcons.h"
}
#include <miniz.h>
#include <algorithm>
#include <fstream>
namespace manager {
namespace {
template<class F> void rejects(F f) {
    try { f(); } catch(const std::exception&) { return; }
    throw std::runtime_error("Unexpected success");
}
void zip(const fs::path& file,const char* name,const std::string& text) {
    mz_zip_archive z{};
    require(mz_zip_writer_init_heap(&z,0,0),"ZIP init failed");
    void* bytes=nullptr;
    size_t size=0;
    bool ok=mz_zip_writer_add_mem(&z,name,text.data(),text.size(),MZ_DEFAULT_COMPRESSION)&&
            mz_zip_writer_finalize_heap_archive(&z,&bytes,&size);
    mz_zip_writer_end(&z);
    require(ok,"ZIP generation failed");
    std::string data(static_cast<char*>(bytes),size);
    mz_free(bytes);
    write(file,data);
}
} // namespace
void verify(const fs::path& out,Library& lib,bool display) {
    std::ofstream log(out/"manager.txt");
    log<<"Seeded "<<lib.items.size()<<std::endl;
    for(auto id:{"calm.highway","courier.truck","drive.monitor","ember.gt","harbor.light",
                 "needle.run","paddock.panel","pit.panel","relay.hud","trail.balance"})
        require(lib.items.count(id)&&lib.items.at(id).problem.empty()&&!lib.enabled(id),
                std::string("Expected disabled bundled example ")+id);
    if(!display){
        Temporary upgrade(lib.home);
        Library old(upgrade.dir,lib.game);
        write(old.home/"seeded-v2","1");
        fs::create_directories(old.root/"ember.gt");
        const std::string own="api=1\nid=ember.gt\nversion=1.0\naccent=abcdef\n";
        write(old.root/"ember.gt"/"mod.ini",own);
        old.init();
        require(read(old.root/"ember.gt"/"mod.ini",4096)==own,"Upgrade replaced custom example");
        old.remove("courier.truck");old.init();
        require(!old.items.count("courier.truck"),"Removed example returned after restart");
    }
    for(auto& f:faces)require(Theme::parse(std::string("format=1\nfont=")+f.name).font==f.name,"Manager family round-trip");
    rejects([]{Theme::parse("format=1\nfont=../sample.ttf");});
    require(!standaloneTTF("truncated")&&!standaloneTTF(std::string(8192,'\0')),"Invalid TTF accepted");
    auto bundled=lib.game.parent_path()/"assets"/"Barlow-Regular.ttf";
    require(standaloneTTF(read(bundled,8u<<20)),"Valid bundled typeface rejected");
    require(!installedFont(bundled,{lib.home}),"Font outside designated folder accepted");
    log<<"PASS typeface allowlist, bounds and location checks"<<std::endl;
    for(auto id:{"amber.dials","lightweight","sprint.gt"}) {
        lib.resolve({id});
        if(!lib.enabled(id)) lib.toggle(id);
    }
    require(lib.active.size()==3,"Active package count");
    lib.load();
    require(lib.enabled("amber.dials")&&lib.enabled("sprint.gt"),"Restored order");
    auto install=[&](auto file) {
        Temporary t(lib.home);
        auto ids=lib.stage(file,t);
        lib.commit(ids,t);
    };
    {
        // Give the game a delayed start while Manager changes a five-car set.
        const auto initial=lib.active;
        const auto baseline=lib.installedCars;
        const auto model=read(lib.stock/"sprint.gt"/"sprint.obj",8*1024*1024);
        Names ids;
        for(auto name:{"oak","elm","ash","cedar","pine"}){
            auto mesh=lib.home/(std::string(name)+".obj");
            write(mesh,model);install(mesh);
            ids.push_back("local."+std::string(name));
        }
        lib.save(ids);
        require(lib.installedCars==baseline+5&&lib.enabledCars()==5,"Garage car counts include disabled packages");
        auto five=lib.prepareLaunch();
        require(five==lib.prepareLaunch(),"An identical selection should reuse its launch file");
        lib.save({ids[0],ids[1]});
        auto two=lib.prepareLaunch();
        require(five!=two&&lib.enabledCars()==2,"Profile switch did not isolate the launch request");
        std::ostringstream pending;
        require(median::validateSet(lib.root,five.filename().u8string(),pending)&&
                pending.str().find("SET packages=5 ")!=std::string::npos,
                "Pending five-car launch was replaced by the later selection");
        Library reopened(lib.home,lib.game);
        reopened.init();
        require(reopened.enabledCars()==2&&reopened.prepareLaunch()==two,"Restart lost the active selection");
        auto manifest=lib.root/ids[0]/"mod.ini";
        auto original=read(manifest,median::maxManifestBytes);
        write(manifest,"api=1\nid="+ids[0]+"\nversion=1.0\n");
        rejects([&]{lib.prepareLaunch();});
        write(manifest,original);
        write(two,"wrong.package\n");
        auto damaged=lib.health();
        require(std::any_of(damaged.begin(),damaged.end(),[](const auto& issue){
            return issue.find("Invalid launch cache")!=issue.npos&&issue.find("Next step:")!=issue.npos;
        }),"Health missed damaged launch cache");
        rejects([&]{lib.prepareLaunch();});
        const auto old=fs::file_time_type::clock::now()-std::chrono::hours(8*24);
        fs::last_write_time(five,old);fs::last_write_time(two,old);
        lib.save(initial);
        lib.prepareLaunch();
        require(!fs::exists(five)&&read(two,128)=="wrong.package\n","Unsafe or missing launch cache cleanup");
        for(auto& id:ids)lib.remove(id);
        lib.load();
        require(lib.active==initial&&lib.installedCars==baseline,"Removal changed original selection");
        log<<"PASS five-car pending launch, profile change, restart, stale manifest and cache recovery"<<std::endl;
    }
    auto basic=std::string("api=1\nid=check.mods\nname=Test\nversion=1.0\nrequires=amber.dials\n");
    auto archive=lib.home/"valid.zip";
    zip(archive,"example/mod.ini",basic);
    install(archive);
    lib.toggle("check.mods");
    rejects([&]{lib.toggle("amber.dials");});
    auto manifest=lib.home/"update.ini";
    write(manifest,basic+"accent=ff5500\n");
    rejects([&]{install(manifest);});
    require(lib.enabled("check.mods")&&lib.items.at("check.mods").claims.empty(),"Conflict rollback");
    write(lib.home/"icon.png",std::string(reinterpret_cast<const char*>(icon::logo),sizeof(icon::logo)));
    write(lib.home/"one.png",std::string(reinterpret_cast<const char*>(icon::search),sizeof(icon::search)));
    write(manifest,basic+"x.summary=Updated\nx.cover=one.png\nx.icon=icon.png\nx.previews=icon.png,one.png\n");
    install(manifest);
    require(lib.items.at("check.mods").summary=="Updated","Metadata update");
    auto thumb=preview(lib,"check.mods",-1,[]{return false;});
    auto page=preview(lib,"check.mods",0,[]{return false;});
    auto second=preview(lib,"check.mods",1,[]{return false;});
    require(thumb.width>0&&thumb.rgba==second.rgba&&page.rgba!=second.rgba,"Icon and gallery order");
    require(lib.items.at("check.mods").gallery.size()==2,"Cover de-duplication");
    lib.remove("check.mods");
    require(!lib.items.count("check.mods")&&!lib.enabled("check.mods"),"Removal");
    zip(archive,"../unsafe.ini",basic);
    rejects([&]{install(archive);});
    for(auto path:{"folder/../../bad.ini","C:/outside.ini","\\root/mod.ini","a/.","nodir/CON.txt"}) {
        zip(archive,path,basic);
        rejects([&]{install(archive);});
    }
    zip(archive,"mod.ini",std::string(2100000,'x'));
    rejects([&]{install(archive);});
    zip(archive,"aliases /mod.ini",basic);
    rejects([&]{install(archive);});
    write(manifest,"api=1\nversion=1.0\nid=enabled.txt\n"); // reserved library path
    rejects([&]{install(manifest);});
    write(manifest,basic+"x.icon=broken.png\n");
    write(lib.home/"broken.png","not a png");
    rejects([&]{install(manifest);});
    write(manifest,basic+"x.icon=ICON.png\n");
    rejects([&]{install(manifest);}); // identical handling for case-sensitive and insensitive hosts
    write(manifest,basic+"x.icon=absent.png\n");
    install(manifest);
    require(!lib.health().empty(),"Missing optional media reported without blocking fallback.");
    lib.remove("check.mods");
    write(manifest,"api=9\nversion=1.0.0\nid=future\n");
    rejects([&]{install(manifest);});
    write(manifest,"api=3\nversion=1.0.0\nid=check.v3\ncapabilities=hud\n"
        "element=hud@tr,text,steer,8,12,80,16,abcdef,255,1\n");
    install(manifest);
    lib.toggle("check.v3");
    require(lib.enabled("check.v3")&&lib.items.at("check.v3").manifest.api==3,"API 3 recognition");
    lib.toggle("check.v3");
    lib.remove("check.v3");
    {
        const auto before=lib.active;
        const auto patches=lib.game.parent_path()/"examples"/"patches";
        if(plain(patches,true)){
            for(auto file:{"speed-watch.rvpatch","template.rvpatch"}){
                auto sample=compilePatch(read(patches/file,8192));
                lib.applyPatch(sample);
                require(lib.enabled(sample.id),"Bundled patch did not activate");
                lib.rollbackPatch(sample.id);
            }
        }
        const std::string header="REVLINE-PATCH 1\nid monitor\nversion 1.0.0\ngame >=2.3.0 <3.0.0\n";
        require(!bundledGarageFix("diff --git a/Game.cpp b/Game.cpp"),"Unrelated diff marked as installed");
        rejects([&]{compilePatch("diff --git a/Game.cpp b/Game.cpp");});
        require(compilePatch("\xef\xbb\xbf"+header+"readout enabled\r\n").id=="patch.monitor","BOM patch import");
        const auto one=compilePatch(header+"readout enabled\nwhen speed,100,500 hud@tr,label,FAST,20,80,100,20,ffbb12,255,1\n");
        require(compilePatch(header+"set manager.decal_size=wide\n").manifest.find("manager.decal_size=wide")!=std::string::npos,"Patch sets decal width");
        rejects([&]{compilePatch(header+"set manager.decal_size=invalid\n");});
        require(compilePatch(header+"author Demo\nreadout enabled\n").review.find("Demo")!=std::string::npos,"Missing author");
        {
            Temporary bundle(lib.home);
            std::vector<Patch> batch;
            auto file=bundle.dir/"test.zip";
            zip(file,"patches/demo.rvpatch",one.source);
            require(lib.stage(file,bundle,nullptr,&batch).empty()&&batch.size()==1&&batch[0].id==one.id,"Patch ZIP routing");
        }
        rejects([&]{lib.applyPatches({one,one});});
        require(!lib.items.count(one.id),"Duplicate bundle installed partially");
        lib.applyPatch(one);
        require(lib.enabled(one.id)&&lib.items.at(one.id).manifest.api==3,"Patch enabled");
        rejects([&]{lib.applyPatch(one);});
        rejects([&]{compilePatch(header+"exec run\n");});
        rejects([&]{compilePatch(header+"readout unknown\n");});
        rejects([&]{compilePatch(header+std::string(8200,'a'));});
        rejects([&]{compilePatch("REVLINE-PATCH 1\nid ../bad\nversion 1.0.0\ngame >=2.0.0\nreadout enabled\n");});
        rejects([&]{compilePatch("REVLINE-PATCH 1\nid later\nversion 1.0.0\ngame >=9.0.0\nreadout enabled\n");});
        auto clash=compilePatch("REVLINE-PATCH 1\nid clash\nversion 1.0.0\ngame >=2.0.0\nreadout packages\n");
        rejects([&]{lib.applyPatch(clash);});
        require(!lib.items.count(clash.id)&&lib.enabled(one.id),"Conflict reverted");
        auto two=compilePatch("REVLINE-PATCH 1\nid monitor\nversion 1.1.0\ngame >=2.0.0\nreadout cars\n");
        lib.applyPatch(two);
        require(lib.enabled(one.id)&&lib.items.at(one.id).version=="1.1.0","Enabled patch updated");
        lib.rollbackPatch(one.id);
        require(lib.enabled(one.id)&&lib.items.at(one.id).version=="1.0.0","Enabled patch restored");
        lib.toggle(one.id);
        lib.applyPatch(two);
        require(lib.active==before&&lib.items.at(one.id).version=="1.1.0","Update preserved disabled state");
        lib.rollbackPatch(one.id);
        require(!lib.enabled(one.id)&&lib.items.at(one.id).version=="1.0.0","Rollback preserved disabled state");
        lib.rollbackPatch(one.id);
        require(!lib.items.count(one.id)&&lib.active==before,"Clean patch rollback");
    }
    const auto original=lib.active;
    std::string plugin="api=2\nversion=1.1.0\nid=check.v2\ncapabilities=hud\n"
        "requires=amber.dials@>=1.0.0 <2.0.0\noverrides=amber.dials\naccent=ff5500\n";
    write(manifest,plugin);
    install(manifest);
    lib.toggle("check.v2");
    require(lib.enabled("check.v2")&&lib.items.at("check.v2").manifest.api==2,"API 2 recognition");
    require(lib.resolve({"check.v2","sprint.gt"})==lib.resolve({"sprint.gt","check.v2"}),"Canonical order");
    require(lib.health().empty(),"Healthy resolved library");
    fs::create_directory(lib.root/"Invalid name");
    write(lib.root/"Invalid name"/"mod.ini","id=hidden\n");
    auto invalidFolders=lib.health();
    require(std::any_of(invalidFolders.begin(),invalidFolders.end(),[](auto& e){
        return e.find("Invalid name")!=e.npos&&e.find("Next step:")!=e.npos;
    }),"Health missed unindexed package");
    fs::remove(lib.root/"Invalid name"/"mod.ini");fs::remove(lib.root/"Invalid name");
    auto enabled=lib.root/"enabled.txt";
    auto previousOrder=read(enabled,16384);
    auto basePath=lib.root/"check.v2";
    auto installPath=lib.root/"added";
    auto txn=lib.home/"Transaction";
    fs::create_directories(txn/"previous");
    fs::create_directory(txn/"rejected");
    write(txn/"plan.txt","REV2 1\n=check.v2\n+added\n");
    write(txn/"order.txt",previousOrder);
    fs::rename(basePath,txn/"previous"/"check.v2");
    fs::create_directory(basePath);
    write(basePath/"mod.ini","invalid interrupted replacement");
    fs::create_directory(installPath);
    write(installPath/"mod.ini","api=1\nversion=1\nid=added\n");
    write(enabled,"added\n");
    lib.init();
    require(!fs::exists(txn)&&!fs::exists(installPath)&&read(enabled,16384)==previousOrder&&
            read(basePath/"mod.ini",16384)==plugin,"Interrupted batch recovered files and active order");
    lib.remove("check.v2");
    require(lib.active==original,"Removing API 2 restores prior load order");
    auto sprint=lib.root/"sprint.gt"/"sprint.obj",absent=lib.home/"absent";
    fs::rename(sprint,absent);
    require(!lib.health().empty(),"Health reports missing asset");
    rejects([&]{lib.save(lib.active);});
    fs::rename(absent,sprint);
    require(lib.health().empty(),"Restored asset clears diagnostic");
    write(enabled,"missing.mod\n");
    lib.load();
    require(lib.enabled("missing.mod")&&!lib.health().empty(),"Missing enabled packages stay visible");
    rejects([&]{lib.save(lib.active);});
    write(manifest,"api=2\nid=missing.mod\nversion=1.2.0\n");
    install(manifest);
    require(lib.enabled("missing.mod")&&lib.health().empty(),"Installing missing active package repairs library");
    lib.remove("missing.mod");
    write(enabled,"invalid/entry\n");
    rejects([&]{lib.save(original);});
    lib.load();
    require(!lib.activationProblem.empty()&&!lib.health().empty(),"Corrupt active set is reported.");
    rejects([&]{lib.save(original);});
    require(read(enabled,16384)=="invalid/entry\n","Invalid order is preserved.");
    auto saved=lib.archiveSelection();
    require(read(saved,16384)=="invalid/entry\n"&&lib.active.empty()&&lib.activationProblem.empty(),"Archive invalid selection");
    auto oversized=std::string(17000,'#');
    write(enabled,oversized);lib.load();
    require(!lib.activationProblem.empty(),"Oversized order incorrectly loaded");
    require(read(lib.archiveSelection(),oversized.size())==oversized&&lib.activationProblem.empty(),"Oversized selection recovery");
    write(enabled,"gone.car\ngone.route\n");lib.load();
    write(enabled,"changed\n");rejects([&]{lib.archiveSelection();});
    require(read(enabled,16384)=="changed\n","External selection edit protected");
    write(enabled,"gone.car\ngone.route\n");lib.load();
    saved=lib.archiveSelection();
    require(read(saved,16384)=="gone.car\ngone.route\n"&&lib.active.empty()&&lib.items.count("sprint.gt"),"Recover missing set without deleting installed mods");
    // A disabled child can be valid alone but invalid on its required short route.
    fs::create_directory(lib.root/"short.route");
    write(lib.root/"short.route"/"mod.ini","api=1\nid=short.route\nversion=1\nstage=Short,TEST,1,0,0\nstage_length=500\n");
    fs::create_directory(lib.root/"late.prop");
    write(lib.root/"late.prop"/"mod.ini","api=1\nid=late.prop\nversion=1\nrequires=short.route\nprop=late.obj,600,50,0,0,1\n");
    write(lib.root/"late.prop"/"late.obj","v 0 0 0\nv 0 1 0\nv 1 0 0\nf 1 2 3\n");
    lib.load();
    auto issues=lib.health();
    require(std::any_of(issues.begin(),issues.end(),[](auto& msg){return msg.find("prop outside map")!=msg.npos;}),"Health checks combined disabled dependencies");
    lib.remove("late.prop");lib.remove("short.route");
    lib.save(original);
    lib.load();
#ifndef _WIN32
    auto linked=lib.home/"linked";
    fs::create_directory(linked);
    write(linked/"mod.ini",basic);
    fs::create_symlink(enabled,linked/"unsafe.txt");
    rejects([&]{install(linked);});
#endif
    log<<"PASS API 2 override, canonical order, activation validation, health, crash recovery, media and paths"<<std::endl;
    install(lib.stock/"lightweight");
    install(lib.stock/"sprint.gt"/"sprint.obj");
    lib.remove("local.sprint");
    log<<"PASS ZIP, INI, folder, OBJ, load order, dependency, rollback, archive paths, removal"<<std::endl;
    lib.toggle("lightweight");
    if(display) {
        for(auto id:{"amber.dials","lightweight","sprint.gt"}) {
            auto image=preview(lib,id,0,[]{return false;});
            auto thumb=preview(lib,id,-1,[]{return false;});
            require(image.width>=640&&thumb.width==192,"Preview/thumbnail dimensions");
            auto alternate=preview(lib,id,1,[]{return false;});
            require(alternate.width==image.width&&alternate.rgba!=image.rgba,"Second generated gallery view");
            auto grid=preview(lib,id,-2,[]{return false;});
            auto dense=preview(lib,id,-3,[]{return false;});
            require(grid.width==384&&dense.width==640&&grid.width*image.height==image.width*grid.height&&
                    preview(lib,id,-2,[]{return false;}).rgba==grid.rgba,"Wrong grid cache variant or aspect ratio");
            log<<"PASS preview "<<id<<" "<<image.width<<"x"<<image.height<<std::endl;
        }
    }
}
} // namespace manager
