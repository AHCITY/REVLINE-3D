#include "Gallery.h"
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
    auto basic=std::string("api=1\nid=check.mods\nname=Test\nversion=1.0\nrequires=amber.dials\n");
    auto archive=out/"valid.zip";
    zip(archive,"example/mod.ini",basic);
    install(archive);
    lib.toggle("check.mods");
    rejects([&]{lib.toggle("amber.dials");});
    auto manifest=out/"update.ini";
    write(manifest,basic+"accent=ff5500\n");
    rejects([&]{install(manifest);});
    require(lib.enabled("check.mods")&&lib.items.at("check.mods").claims.empty(),"Conflict rollback");
    write(manifest,basic+"x.summary=Updated\nx.cover=icon.png\nx.icon=icon.png\n");
    install(manifest);
    require(lib.items.at("check.mods").summary=="Updated","Metadata update");
    lib.remove("check.mods");
    require(!lib.items.count("check.mods")&&!lib.enabled("check.mods"),"Removal");
    zip(archive,"../unsafe.ini",basic);
    rejects([&]{install(archive);});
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
            log<<"PASS preview "<<id<<" "<<image.width<<"x"<<image.height<<std::endl;
        }
    }
}
} // namespace manager
