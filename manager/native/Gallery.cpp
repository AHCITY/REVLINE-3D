#include "Gallery.h"
#include "Paths.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstddef>

// Limit decoder allocations including intermediate PNG inflation. Image
// dimensions alone cannot bound compressed input's temporary memory.
namespace {
struct alignas(std::max_align_t) DecodeBlock { size_t bytes; };
thread_local size_t decoding=0;
void releasePixels(void* data) {
    if(!data) return;
    auto* header=static_cast<DecodeBlock*>(data)-1;
    decoding-=header->bytes;
    std::free(header);
}
void* allocatePixels(void* data,size_t bytes) {
    constexpr size_t limit=224u*1024*1024;
    auto* header=data?static_cast<DecodeBlock*>(data)-1:nullptr;
    auto old=header?header->bytes:0;
    if(bytes>limit-(decoding-old)) return nullptr;
    auto* next=static_cast<DecodeBlock*>(std::realloc(header,sizeof(DecodeBlock)+bytes));
    if(!next) return nullptr;
    decoding=decoding-old+bytes;
    next->bytes=bytes;
    return next+1;
}
}
#define STBI_MALLOC(n) allocatePixels(nullptr,n)
#define STBI_FREE(p) releasePixels(p)
#define STBI_REALLOC(p,n) allocatePixels(p,n)
#include <src/webp/decode.h>
#define STBI_ONLY_GIF
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace manager {
namespace {
// JPEG orientation is stored in IFD0 of the EXIF APP1 segment.
int rotation(const unsigned char* b,size_t n) {
    if (n<4||b[0]!=0xff||b[1]!=0xd8) return 1;
    for (size_t p=2;p+4<n&&b[p]==0xff&&b[p+1]!=0xda;) {
        size_t len=(b[p+2]<<8)+b[p+3];
        if (len<2||len>n-p-2) break;
        if (b[p+1]==0xe1&&len>=18&&!std::memcmp(b+p+4,"Exif\0\0",6)) {
            auto t=b+p+10;
            bool le=*t=='I';
            auto word=[&](size_t i) { return (t[i+!le]|(t[i+le]<<8)); };
            auto off=unsigned(word(4+2*!le))+(unsigned(word(4+2*le))<<16);
            if (off>len-10) break;
            size_t entries=word(off);
            for (size_t i=off+2;entries--&&i+12<=len-8;i+=12)
                if (word(i)==274&&word(i+2)==3) return word(i+8);
            break;
        }
        p+=len+2;
    }
    return 1;
}
void trimCache(const fs::path& dir) {
    std::vector<std::pair<fs::file_time_type,fs::path>> files;
    uintmax_t bytes=0;
    for (auto& e:fs::directory_iterator(dir)) {
        if (!plain(e.path())||e.path().extension()!=".rgba") continue;
        files.emplace_back(e.last_write_time(),e.path());
        bytes+=e.file_size();
    }
    std::sort(files.begin(),files.end());
    for (auto& entry:files) {
        if (bytes<=128*1024*1024) break;
        auto size=fs::file_size(entry.second);
        if (fs::remove(entry.second)) bytes-=size;
    }
}
Image cached(const fs::path& file,int limit) {
    auto bytes=read(file,8u+4u*limit*limit);
    require(bytes.size()>=8,"Missing header.");
    Image out;
    std::memcpy(&out.width,bytes.data(),4);
    std::memcpy(&out.height,bytes.data()+4,4);
    require(out.width>0&&out.width<=limit&&out.height>0&&out.height<=limit&&
            bytes.size()==8u+4u*out.width*out.height,"Invalid cache entry.");
    out.rgba.assign(bytes.begin()+8,bytes.end());
    return out;
}
void cache(const fs::path& file,const Image& img) {
    try {
        Temporary temp(file.parent_path());
        std::string data(8,'\0');
        std::memcpy(data.data(),&img.width,4);
        std::memcpy(data.data()+4,&img.height,4);
        data.append(reinterpret_cast<const char*>(img.rgba.data()),img.rgba.size());
        write(temp.dir/"image",data);
        median::replaceFile(temp.dir/"image",file);
        trimCache(file.parent_path());
    } catch (...) { /* A full cache must not prevent previewing a mod. */ }
}
std::string stamp(const fs::path& p) {
    return p.filename().u8string()+":"+std::to_string(fs::last_write_time(p).time_since_epoch().count())+
        ":"+std::to_string(fs::file_size(p));
}
fs::path key(const Library& library,const std::string& value) {
    uint64_t hash=14695981039346656037ULL;
    for (unsigned char c:value) hash=(hash^c)*1099511628211ULL;
    return library.cache/(std::to_string(hash)+".rgba");
}
Image render(const Library& library,const Package& p,const std::string& order,bool alternate,const fs::path& companion,const std::function<bool()>& cancelled,const std::string& view={}) {
    require(plain(library.game),"Install the game beside the Manager to generate previews.");
    require(plain(library.home,true)&&plain(library.root,true),"Invalid library location.");
    Temporary temp(library.home);
    auto filename=temp.dir.filename().u8string()+".txt";
    struct Order {
        fs::path file;
        ~Order() { std::error_code ec; fs::remove(file,ec); }
    } list{library.root/filename};
    write(list.file,order);
    auto game=library.game.u8string(), items=list.file.u8string(), out=temp.dir.u8string();
    const char* args[]={game.c_str(),"--preview-set",items.c_str(),out.c_str(),p.id.c_str(),nullptr};
    auto proc=SDL_CreateProcess(args,false);
    if (!proc) throw std::runtime_error(SDL_GetError());
    auto start=SDL_GetTicks();
    int status=-1;
    while (!SDL_WaitProcess(proc,false,&status)) {
        if (cancelled()||SDL_GetTicks()-start>45000) {
            SDL_KillProcess(proc,true);
            SDL_WaitProcess(proc,true,&status);
            SDL_DestroyProcess(proc);
            throw std::runtime_error("Preview cancelled or timed out.");
        }
        SDL_Delay(25);
    }
    SDL_DestroyProcess(proc);
    require(status==0,"Game preview unavailable.");
    if(!view.empty()){
        auto data=read(temp.dir/view,32*1024*1024);
        return decode(reinterpret_cast<const unsigned char*>(data.data()),data.size(),1600);
    }
    auto load=[&](bool other) {
        bool garage=false,prop=false,home=false;
        for(const auto& entry:p.manifest.entries){
            garage|=entry.first=="render.garage"||entry.first=="render.garage_item";
            prop|=entry.first=="prop";
            home|=entry.first=="render.home_item";
        }
        const bool hud=p.manifest.capabilities.count("hud")!=0;
        const char* name=other?"cockpit.bmp":"route.bmp";
        if(garage)name=other?(home?"home.bmp":hud?"route.bmp":"studio.bmp"):"garage.bmp";
        else if(home)name=other?"route.bmp":"home.bmp";
        else if(prop)name=other?(hud?"route.bmp":p.vehiclePreview?"garage.bmp":"prop-alt.bmp"):"prop.bmp";
        else if(p.vehiclePreview)name=other?"route.bmp":"garage.bmp";
        auto data=read(temp.dir/name,32*1024*1024);
        return decode(reinterpret_cast<const unsigned char*>(data.data()),data.size(),1600);
    };
    // One hidden game run supplies both views, including after a cold cache.
    auto result=load(alternate);
    if(p.gallery.empty()&&!cancelled())cache(companion,load(!alternate));
    return result;
}
} // namespace

Image renderDraft(const Library& lib,const fs::path& root,const std::string& id,const std::string& view,const std::function<bool()>& cancelled){
    require(view=="garage.bmp"||view=="route.bmp"||view=="cockpit.bmp","Invalid preview view.");
    Library isolated=lib;
    isolated.root=root;
    Package draft;
    draft.id=id;
    return render(isolated,draft,read(root/"enabled.txt",65536),false,{},cancelled,view);
}

static Image resizeRGBA(const unsigned char* pixels,int w,int h,int maxEdge,int orient) {
    bool flip=orient==6||orient==8;
    double ratio=std::min(1.,double(maxEdge)/std::max(w,h));
    int dw=std::max(1,int(std::round(w*ratio))),dh=std::max(1,int(std::round(h*ratio)));
    Image out;
    out.width=flip?dh:dw; out.height=flip?dw:dh;
    out.rgba.resize(dw*dh*4);
    if (dw==w&&dh==h&&!flip&&orient!=3) {
        std::memcpy(out.rgba.data(),pixels,out.rgba.size());
        return out;
    }
    // Box filter for thumbnails. Weight by alpha so transparent edges don't darken.
    for (int y=0;y<dh;++y) for (int x=0;x<dw;++x) {
        uint64_t r=0,g=0,b=0,a=0,samples=0;
        // Exact pixel-area weights avoid uneven rows at non-integer ratios.
        int x0=x*w,x1=x0+w,y0=y*h,y1=y0+h;
        for (int j=y0/dh;j<(y1+dh-1)/dh;++j) for(int i=x0/dw;i<(x1+dw-1)/dw;++i) {
            auto pixel=pixels+4*(j*w+i);
            uint64_t weight=(std::min(x1,(i+1)*dw)-std::max(x0,i*dw))*
                            (std::min(y1,(j+1)*dh)-std::max(y0,j*dh));
            auto alpha=weight*pixel[3];
            r+=pixel[0]*alpha;g+=pixel[1]*alpha;b+=pixel[2]*alpha;
            a+=alpha;samples+=weight;
        }
        int dx=orient==6?dh-1-y:orient==8?y:orient==3?dw-1-x:x;
        int dy=orient==6?x:orient==8?dw-1-x:orient==3?dh-1-y:y;
        auto dest=out.rgba.data()+4*(dx+out.width*dy);
        if (a) { dest[0]=(r+a/2)/a; dest[1]=(g+a/2)/a; dest[2]=(b+a/2)/a; dest[3]=(a+samples/2)/samples; }
    }
    return out;
}

Image decode(const unsigned char* bytes,size_t count,int maxEdge) {
    int w,h,n;
    require(bytes&&count&&count<=32*1024*1024&&maxEdge>0&&maxEdge<=8192,"Invalid image size.");
    if(count>=12&&!std::memcmp(bytes,"RIFF",4)&&!std::memcmp(bytes+8,"WEBP",4)){
        require(WebPGetInfo(bytes,count,&w,&h)&&w>0&&h>0&&size_t(w)*h<=33554432,
                "WebP is unreadable or exceeds 32 megapixels.");
        std::vector<unsigned char> data(size_t(w)*h*4);
        require(WebPDecodeRGBAInto(bytes,count,data.data(),data.size(),w*4)!=nullptr,
                "Cannot decode WebP. Export a still image.");
        return resizeRGBA(data.data(),w,h,maxEdge,1);
    }
    require(stbi_info_from_memory(bytes,int(count),&w,&h,&n)&&w>0&&h>0&&w<=8192&&h<=8192&&w*h<=16777216,
            "Image too large or unreadable.");
    auto pixels=std::unique_ptr<unsigned char,decltype(&stbi_image_free)>(
        stbi_load_from_memory(bytes,int(count),&w,&h,&n,4),stbi_image_free);
    require(pixels&&w>0&&h>0&&w<=8192&&h<=8192&&w*h<=16777216,"Unsupported or corrupt image.");
    auto orient=rotation(bytes,count);
    return resizeRGBA(pixels.get(),w,h,maxEdge,orient);
}
Image preview(const Library& lib,const std::string& id,int page,const std::function<bool()>& cancelled,bool artOnly) {
    require(plain(lib.home,true)&&plain(lib.cache,true)&&plain(lib.root,true),"Invalid library path.");
    auto& p=lib.items.at(id);
    require(p.problem.empty(),p.problem);
    require(plain(p.images,true),"Missing or linked preview directory.");
    bool small=page<0;
    const int limit=page==-1?192:page==-2?384:page==-3?640:page==-4?256:1600;
    const auto suffix="|area2:"+std::to_string(limit);
    Names candidates;
    if (page==-1&&!p.icon.empty()) candidates.push_back(p.icon);
    if (std::max(0,page)<int(p.gallery.size())) candidates.push_back(p.gallery[std::max(0,page)]);
    for (auto& name:candidates) {
        auto source=p.images/fs::u8path(name);
        if (!plain(source)) continue;
        try {
            auto file=key(lib,id+"|"+stamp(source)+suffix);
            if (plain(file)) try { return cached(file,limit); } catch (...) {}
            auto data=read(source,12*1024*1024);
            auto img=decode(reinterpret_cast<const unsigned char*>(data.data()),data.size(),limit);
            cache(file,img);
            return img;
        } catch (const std::exception&) { /* Try the cover image or a game-rendered preview. */ }
    }
    if(artOnly)return {};
    std::string order, signature="v6|"+id+"|"+stamp(lib.game);
    for (auto& dep:lib.resolve({id})) {
        order+=dep+"\n"; signature+="|"+dep;
        Names files;
        require(plain(lib.items.at(dep).folder,true),"Invalid preview package.");
        for (auto& f:fs::directory_iterator(lib.items.at(dep).folder))
            if (plain(f.path())) files.push_back(stamp(f.path()));
        std::sort(files.begin(),files.end());
        for (auto& value:files) signature+="|"+value;
    }
    bool alternate=page==1&&p.gallery.size()<2;
    auto file=key(lib,signature+(alternate?"|second":"|first")), thumb=key(lib,signature+suffix);
    if (small&&plain(thumb)) try { return cached(thumb,limit); } catch (...) {}
    Image full;
    if (plain(file)) try { full=cached(file,1600); } catch (...) {}
    if (!full.width) {
        full=render(lib,p,order,alternate,key(lib,signature+(alternate?"|first":"|second")),cancelled);
        if (!cancelled()) cache(file,full);
    }
    if (!small) return full;
    auto out=resizeRGBA(full.rgba.data(),full.width,full.height,limit,1);
    cache(thumb,out);
    return out;
}
Gallery::Gallery():worker([this]{run();}) {}
Gallery::~Gallery() {
    { std::lock_guard lock(mutex); stop=true; ++generation; }
    cv.notify_one(); worker.join();
}
void Gallery::reset(const Library& library) {
    std::lock_guard lock(mutex);
    ++generation;discard=true;
    jobs.clear(); results.clear();
    snapshot=std::make_shared<const Library>(library);
    cv.notify_one();
}
void Gallery::request(const std::string& key,const std::string& id,int page,bool background) {
    std::lock_guard lock(mutex);
    // Keep quick scrolls and arrow-key repeats from launching hidden games.
    auto ready=std::chrono::steady_clock::now()+std::chrono::milliseconds(page<0?0:30);
    Job job{generation,snapshot,key,id,page,ready,background};
    if(page>=0&&std::any_of(results.begin(),results.end(),[&](const auto& r){
        return r.key==key&&r.image.width>0;
    }))return;
    if(page>=0&&background){
        if((activeKey==key&&!discard)||std::any_of(jobs.begin(),jobs.end(),[&](auto& j){return j.key==key;}))return;
        jobs.push_back(std::move(job));
    }else if (page>=0) {
        if(activeKey==key&&!discard)return;
        if(activePage>=0&&activeKey!=key)discard=true;
        jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[](auto& j){return j.page>=0;}),jobs.end());
        jobs.push_front(std::move(job));
    } else if(background) jobs.push_back(std::move(job));
    else jobs.insert(std::find_if(jobs.begin(),jobs.end(),[](auto& j){return j.page<0;}),std::move(job));
    cv.notify_one();
}
void Gallery::retain(const std::set<std::string>& visible,const std::set<std::string>& warm) {
    std::lock_guard lock(mutex);
    if(activePage<0&&!activeKey.empty()&&!visible.count(activeKey)&&!warm.count(activeKey))discard=true;
    jobs.erase(std::remove_if(jobs.begin(),jobs.end(),[&](auto& job){
        return job.page<0&&!visible.count(job.key)&&!warm.count(job.key);
    }),jobs.end());
    if(!warm.empty()&&!jobs.empty()&&jobs.front().background){
        auto next=std::find_if(jobs.begin(),jobs.end(),[&](auto& j){return visible.count(j.key);});
        if(next!=jobs.end()){
            next->background=false;
            std::iter_swap(next,jobs.begin());
        }
    }
}
std::deque<Result> Gallery::consume() {
    std::deque<Result> out;
    std::lock_guard lock(mutex);
    results.swap(out);
    cv.notify_one();
    return out;
}
void Gallery::run() {
    for (;;) {
        std::unique_lock lock(mutex);
        cv.wait(lock,[this]{return stop||(!jobs.empty()&&results.size()<12);});
        if (stop) return;
        const auto ready=jobs.front().ready;
        if(std::chrono::steady_clock::now()<ready){cv.wait_until(lock,ready);continue;}
        auto job=std::move(jobs.front()); jobs.pop_front();
        activeKey=job.key;activePage=job.page;discard=false;
        lock.unlock();
        Result result;
        result.key=job.key;
        auto stale=[&]{return discard||generation!=job.generation;};
        try { result.image=preview(*job.library,job.id,job.page,stale,job.background); }
        catch (const std::exception& error) { result.error=error.what(); }
        lock.lock();
        activeKey.clear();activePage=-1;
        if (stale()) continue;
        results.push_back(std::move(result));
        lock.unlock();
        SDL_Event event{};
        event.type=SDL_EVENT_USER;
        SDL_PushEvent(&event);
    }
}
} // namespace manager
