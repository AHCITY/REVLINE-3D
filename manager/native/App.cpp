#include "AppIcon.h"
#include "ModDiagnostic.h"
#include "LabelGlyph.h"
#include <miniz.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#include "Gallery.h"
#include "Appearance.h"
#include "Search.h"
#include "Profiles.h"
#include "Workshop.h"
#include <future>
#include <functional>
#include <iostream>
#include <unordered_map>
#include "Paths.h"
#include "Livery.h"
#include "Vehicles.h"
#include "World.h"
#include "Crew.h"
#include <deque>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl2.h>
#include <imgui_impl_sdl3.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#include <unistd.h>
#include <fcntl.h>
#endif
namespace manager {
namespace icon {
#include "ManagerIcons.h"
}
namespace ui=ImGui;
namespace {
// Protect staged updates from concurrent Manager processes. OS locks expire on exit.
struct Instance {
#ifdef _WIN32
    HANDLE gate=CreateMutexW(nullptr,FALSE,L"Local\\RevlineContentManager");
    bool acquired=gate&&GetLastError()!=ERROR_ALREADY_EXISTS;
    explicit Instance(const fs::path&) {}
    ~Instance() { if(gate) CloseHandle(gate); }
#else
    int fd;
    bool acquired;
    explicit Instance(const fs::path& home):fd(open((home/".manager.lock").c_str(),O_CREAT|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600)),
        acquired(fd>=0&&flock(fd,LOCK_EX|LOCK_NB)==0) {}
    ~Instance() { if(fd>=0) close(fd); }
#endif
};
struct Dialog {
    std::mutex lock;
    Names files;
    bool done=false;
    std::string update,error;
};
void SDLCALL picked(void* ctx,const char* const* files,int) {
    std::unique_ptr<std::shared_ptr<Dialog>> ref(static_cast<std::shared_ptr<Dialog>*>(ctx));
    auto& d=**ref;
    std::lock_guard guard(d.lock);
    if(!files) d.error=SDL_GetError();
    else for(;*files&&d.files.size()<=median::maxActivePackages;++files) d.files.emplace_back(*files);
    d.done=true;
    SDL_Event ev{}; ev.type=SDL_EVENT_USER; SDL_PushEvent(&ev);
}
// Shared by the one native window. Installed by App::style before the first frame.
ImU32 bg,rail,surface,highlight,edge,muted,accentInk,white,amber,selectedText,hoverTint,primaryHover;
constexpr ImU32 shade=IM_COL32(10,16,23,200);
struct Texture {
    GLuint id=0;
    int w=0,h=0;
    Uint64 loaded=0,lastView=0;bool failed=false;
    Texture()=default;
    Texture(const Texture&)=delete;
    ~Texture() {if(id) glDeleteTextures(1,&id);}
    void set(const Image& img) {
        if(!img.width) return;
        w=img.width; h=img.height;loaded=SDL_GetTicks();failed=false;
        if(!id) glGenTextures(1,&id);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,img.rgba.data());
    }
};
#include "LiveryZip.inl"
#include "LiveryView.inl"
#include "LiveryTemplate.inl"
#include "LiveryUpdate.inl"
struct App {
    LiveryView wrapView;
    Texture wallpaper;
    int opacity=35,panelOpacity=78;
    float wallText[3]{.88f,.95f,1.f};
    bool useWallText=false;
    void localAsset(const char* name,const std::string& bytes){
        Temporary temp(lib.home);
        write(temp.dir/name,bytes);
        require(median::replaceFile(temp.dir/name,lib.home/name),"Unable to save personal media.");
    }
    void background(const std::string& data,bool save){
        auto img=decode((const unsigned char*)data.data(),data.size(),4096);
        if(save)localAsset("wallpaper.img",data);
        wallpaper.set(img);styleDirty=true;
    }
    bool editingWrap=false;
    Library& lib;
    SDL_Window* window;
    Gallery gallery;
    std::string warmedView;
    std::set<std::string> warmed;
    static constexpr size_t eagerLimit=1024;
    std::map<std::string,Texture> images,icons;
    std::shared_ptr<Dialog> dialog;
    ImFont *regular,*bold,*baseBold{};
    bool reducedMotion=false,contrast=false,largerText=false,saver=false,doubleToggle=true;
    bool showPreferences=false;
    std::string customFace;
    std::string selected,category,status,hero,problem,reason;
    char search[128]{};
    int page=0;
    bool overPreview=false;
    bool details=false,onlyActive=false,reveal=true;
    Uint64 expires=0,selectionAt=0;
    bool styleDirty=true;
    float custom[3]{};
    float scale=1;
    ImVec2 pt(float x,float y) const {return {roundf(x*scale),roundf(y*scale)};}
    App(Library& l,SDL_Window* w):lib(l),window(w) {
        auto& io=ui::GetIO();
        try{
            if(plain(lib.home/"wallpaper.img"))background(read(lib.home/"wallpaper.img",32<<20),false);
            if(plain(lib.home/"wall-style")){
                std::istringstream prefs(read(lib.home/"wall-style",128));
                int panel=78;bool custom=false;float r=0,g=0,b=0;
                if(prefs>>panel>>custom>>r>>g>>b&&r>=0&&r<=1&&g>=0&&g<=1&&b>=0&&b<=1){
                    panelOpacity=std::clamp(panel,0,100);useWallText=custom;
                    wallText[0]=r;wallText[1]=g;wallText[2]=b;
                }
            }
            if(plain(lib.home/"opacity"))opacity=std::clamp(std::stoi(read(lib.home/"opacity",8)),0,100);
        }catch(const std::exception& e){SDL_Log("Personal background skipped: %s",e.what());}
        io.IniFilename=nullptr;
        io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
        auto font=[&](const char* name) {
            auto bytes=read(lib.game.parent_path()/"assets"/name,1024*1024);
            auto memory=IM_ALLOC(bytes.size());
            SDL_memcpy(memory,bytes.data(),bytes.size());
            return io.Fonts->AddFontFromMemoryTTF(memory,int(bytes.size()),16);
        };
        regular=font("Barlow-Regular.ttf");
        bold=font("Barlow-Bold.ttf");
        require(regular&&bold,"Cannot read Manager fonts.");
        baseBold=bold;
        setup();
        if(!lib.activationProblem.empty())fail(lib.activationProblem,"Selection unavailable");
#define LOAD(k) icons[#k].set(decode(icon::k,sizeof(icon::k),80))
        LOAD(logo);LOAD(chevron_left);LOAD(chevron_right);LOAD(photo);LOAD(download);LOAD(folder_plus);
        LOAD(player_play);LOAD(refresh);LOAD(search);LOAD(trash);LOAD(filter);LOAD(external_link);
        LOAD(layout_grid);LOAD(list);LOAD(star);LOAD(command);LOAD(settings);LOAD(tool);LOAD(stack_2);LOAD(package);LOAD(plus);LOAD(check);LOAD(arrow_up);LOAD(arrow_down);LOAD(car);LOAD(road);LOAD(archive);LOAD(x);LOAD(device_floppy);LOAD(palette);LOAD(menu_2);LOAD(code);LOAD(circle_check);LOAD(alert_triangle);
#undef LOAD
        gallery.reset(lib);
    }
    void notify(std::string msg) {status=std::move(msg); expires=SDL_GetTicks()+5000;}
    void refresh() {
        if(editingWrap)wrapView.registryDirty=true;
        choices.clear();browser.rebuild(lib);reloadProfiles();
        gallery.reset(lib);
        warmedView.clear(); warmed.clear(); images.clear(); hero.clear(); problem.clear();
        page=0; reveal=true;
    }
    void choose(const std::string& id) {
        if(selected==id) return;
        selected=id; page=0; details=false; status.clear();selectionAt=SDL_GetTicks();
    }
    void pick(bool directory,const std::string& expected={}) {
        if(dialog) return;
        dialog=std::make_shared<Dialog>();
        dialog->update=expected;
        auto ctx=new std::shared_ptr<Dialog>(dialog);
        static const SDL_DialogFileFilter filters[]={{"Revline content","zip;ini;obj;glb;fbx"}};
        static const SDL_DialogFileFilter themes[]={{"Appearance","rvtheme"}},profilesIn[]={{"Profiles","rvprofile"}};
        static const SDL_DialogFileFilter ttf[]={{"Installed TrueType","ttf"}};
        static const SDL_DialogFileFilter patchFiles[]={{"Revline patch","rvpatch;patch;zip"}};
        static const SDL_DialogFileFilter artwork[]={{"PNG artwork","png"}},design[]={{"Revline livery or ZIP","rvlivery;zip"}};
        static const SDL_DialogFileFilter music[]={{"Background music","mp3;wav;ogg;flac"}},wall[]={{"Background","png;jpg;jpeg;bmp;webp;gif"}};
        if(expected=="@music"||expected=="@wall")SDL_ShowOpenFileDialog(picked,ctx,window,expected=="@music"?music:wall,1,nullptr,false);
        else if(expected.rfind("@side",0)==0||expected=="@png"||expected=="@wrap"||expected=="@template")SDL_ShowOpenFileDialog(picked,ctx,window,expected=="@wrap"?design:artwork,1,nullptr,false);
        else if(expected=="@patch")SDL_ShowOpenFileDialog(picked,ctx,window,patchFiles,1,nullptr,false);
        else if(expected=="@font")SDL_ShowOpenFileDialog(picked,ctx,window,ttf,1,fontStart.c_str(),false);
        else if(expected=="@theme"||expected=="@profile")SDL_ShowOpenFileDialog(picked,ctx,window,expected=="@theme"?themes:profilesIn,1,nullptr,false);
        else if(expected=="@asset")SDL_ShowOpenFileDialog(picked,ctx,window,nullptr,0,nullptr,true);
        else if(directory) SDL_ShowOpenFolderDialog(picked,ctx,window,nullptr,false);
        else SDL_ShowOpenFileDialog(picked,ctx,window,filters,1,nullptr,expected.empty());
    }
#include "Feedback.inl"
    struct Pending {
        Temporary temp;
        Names ids;
        std::vector<Patch> patches;
        std::vector<LiveryUpdate> designs;
        explicit Pending(const fs::path& home):temp(home){}
    };
    std::future<std::shared_ptr<Pending>> staging;
    std::atomic<bool> cancel{false};
    ~App(){if(abandon)*abandon=true;cancel=true;if(staging.valid())staging.wait();if(job.valid())job.wait();}
    // Worker owns the candidate catalogue until the transaction succeeds.
    // The UI thread alone swaps it in, rebuilds indexes and touches textures.
    std::function<void()> finishLibrary;
    void libraryJob(const std::string& name,std::function<std::string(Library&)> work,
                    std::function<void()> complete={}){
        require(!finishLibrary&&!dialog,"Finish the current library operation first.");
        auto candidate=std::make_shared<Library>(lib);
        runJob(name,[candidate,work=std::move(work)]{return work(*candidate);});
        finishLibrary=[this,candidate,complete=std::move(complete)]{
            lib=std::move(*candidate);
            if(complete)complete();
        };
    }
    void install(const Names& files,const std::string& expected) {
        require(!finishLibrary,"Finish the current library operation first.");
        if(files.empty()) return;
        require(prompts.empty()&&!inspecting,"Close the current dialog before installing files.");
        auto path=fs::u8path(files.front());
        if(expected=="@desk"){loadDesk(path);return;}
        if(expected=="@asset"){deskDrop(files);return;}
        if(expected=="@wall"){background(read(path,32<<20),true);notify("Background updated");return;}
        if(expected=="@music"){
            localAsset("menu.pcm",decodeMusic(read(path,80<<20)));
            notify("Music saved for all modes. Restart the game to hear it.");return;
        }
        if(expected.rfind("@side",0)==0||expected=="@png"||expected=="@wrap"||expected=="@template"){
            require(editingWrap&&section=="Workshop","Open the Livery Editor first.");
            if(expected.rfind("@side",0)==0)atlas::importSide(wrapView,expected.back()-'0',path);
            else if(expected=="@template")atlas::importPaint(wrapView,path);
            else wrapView.importFile(path,expected=="@png");
            notify("Imported. Apply to save changes.");
            return;
        }
        if(expected=="@font"){
            require(installedFont(path,fontRoots)&&standaloneTTF(read(path,8u<<20)),
                    "Choose a trusted installed .ttf from a system or user Fonts folder. Standalone TrueType only, up to 8 MiB.");
            customFace=path.u8string();
            auto next=theme;next.font="Custom";
            setTheme(next);saveState();go("Settings");return;
        }
        auto suffix=lower(path.extension().u8string());
        if(files.size()==1&&expected.empty()){
            if(suffix==".rvlivery"||(suffix==".png"&&editingWrap)){
                go("Workshop");
                if(!editingWrap){lib.load();wrapView.open(lib);editingWrap=true;}
                install(files,suffix==".png"?"@png":"@wrap");return;
            }
            if(suffix==".wav"||suffix==".mp3"||suffix==".ogg"||suffix==".flac"){
                go("Workshop");confirm("Replace menu music?",path.filename().u8string(),"Import",[this,files]{install(files,"@music");});return;
            }
            if(suffix==".png"||suffix==".jpg"||suffix==".jpeg"||suffix==".webp"||suffix==".bmp"||suffix==".gif"){
                go("Settings");confirm("Replace background?",path.filename().u8string(),"Import",[this,files]{install(files,"@wall");});return;
            }
        }
        if(files.size()==1&&(expected.empty()||expected=="@patch")&&(suffix==".patch"||suffix==".rvpatch")){
            require(plain(path),"Select a regular patch file.");
            go("Workshop");
            if(fs::file_size(path)<=1024&&bundledGarageFix(read(path,1024))){
                notify("Garage depth fix is included in this build. No installation needed.");return;
            }
        }
        if(expected=="@project"){setProject(path);return;}
        if(expected=="@profile"||(files.size()==1&&expected.empty()&&lower(path.extension().u8string())==".rvprofile")){
            auto name=profiles.importFile(path);reloadProfiles();go("Profiles");notify("Imported "+name);return;
        }
        if(expected=="@theme"||(files.size()==1&&expected.empty()&&lower(path.extension().u8string())==".rvtheme")){
            setTheme(Theme::parse(read(path,4096)));go("Settings");notify("Appearance imported");return;
        }
        require(files.size()<=median::maxActivePackages,"Too many packages in one operation.");
        require(!staging.valid()&&!job.valid(),"Wait for the current operation.");
        cancel=false;
        staging=std::async(std::launch::async,[this,files,expected,snapshot=lib]{
            size_t stagedBytes=0;
            auto result=std::make_shared<Pending>(snapshot.home);
            auto& t=result->temp;
            fs::create_directory(t.dir/"new");
            auto& ids=result->ids;

            for(auto& file:files) {
                require(!cancel,"Installation cancelled.");
                Temporary batch(t.dir);
                for(auto& id:snapshot.stage(fs::u8path(file),batch,&stagedBytes,&result->patches)) {
                    require(ids.size()<median::maxActivePackages&&!fs::exists(t.dir/"new"/id),"Duplicate ID or too many packages.");
                    fs::rename(batch.dir/"new"/id,t.dir/"new"/id);

                    ids.push_back(id);
                }
            }
            require(result->patches.empty()||ids.empty(),"Install mods and patches separately.");
            if(expected=="@patch")require(!result->patches.empty(),"Choose a patch or patch-only ZIP.");
            else require(expected.empty()||(ids.size()==1&&ids.front()==expected),"Choose an update for "+expected+".");
            SDL_Event event{};event.type=SDL_EVENT_USER;SDL_PushEvent(&event);
            return result;
        });
        notify("Checking packages...");
    }
    void commitInstall(const std::shared_ptr<Pending>& result,size_t index=0) {
        for(;index<result->ids.size();++index){
            auto& name=result->ids[index];
            auto it=lib.items.find(name);
            if(it==lib.items.end()||!it->second.vehiclePreview||!it->second.problem.empty())continue;
            auto old=wrap::key(median::liveryModel(it->second.folder));
            if(!plain(wrap::path(old)))continue;
            auto incoming=result->temp.dir/"new"/name;
            auto next=wrap::key(median::liveryModel(incoming));
            auto chooseDesign=[this,result,index,old,next](bool keep){
                result->designs.push_back({old,next,keep});commitInstall(result,index+1);
            };
            auto manifest=median::parseManifest(read(incoming/"mod.ini",median::maxManifestBytes));
            auto question=it->second.title+"  v"+it->second.version+" to v"+manifest.version+
                "\nKeep your applied design or remove it from this car? Removed designs go to Archive.";
            if(old!=next)question+="\nThe mesh changed. Check placement after updating.";
            confirm("Update car livery?",question,"Keep livery",[chooseDesign]{chooseDesign(true);});
            prompts.back().alternate=[chooseDesign]{chooseDesign(false);};
            return;
        }
        libraryJob("Installing packages",[result](Library& next){
            applyDesignChoices(result->designs,next.home.parent_path()/"Liveries",next.home/"Archive",
                [&]{next.commit(result->ids,result->temp);});
            bool needsEnable=std::any_of(result->ids.begin(),result->ids.end(),[&](const auto& id){
                return next.items.at(id).addsCar&&!next.enabled(id);
            });
            return "Installed "+std::to_string(result->ids.size())+(result->ids.size()==1?" package":" packages")+
                   (needsEnable?". Enable new cars to add them to the garage.":"");
        },[this,result]{
            if(editingWrap&&!wrapView.cars.empty()){
                auto& active=wrapView.cars.at(wrapView.car);
                for(auto& name:result->ids)if(active.folder==lib.root/name)active.stamp.clear();
            }
            go("Library");clearFilters();choose(result->ids.front());refresh();
        });
    }
    void playSelection() {
        libraryJob("Preparing launch",[profile=slot](Library& next){
            next.launch(false,profile);
            return next.active.empty()?std::string("Started stock Revline"):"Started Revline with "+std::to_string(next.active.size())+" packages";
        });
    }
    void publish() {
        auto result=staging.get();
        if(cancel){notify("Installation cancelled");return;}
        auto& ids=result->ids;
        if(!result->patches.empty()){
            go("Workshop");
            std::string review="Unofficial native patches can run code. This importer only accepts validated data commands. Check the author and changes before applying. Updates keep a backup.\n";
            for(const auto& patch:result->patches)review+="\n"+patch.review+"\n";
            confirm("Apply patches?",review,"Apply",[this,result]{
                libraryJob("Applying patches",[result](Library& next){
                    next.applyPatches(result->patches);
                    return std::string("Patches applied. Restart Game for driving changes.");
                },[this,result]{
                    slot.clear();go("Library");clearFilters();choose(result->patches.front().id);refresh();saveState();
                });
            });
            return;
        }
        std::string changed;
        for(auto& id:ids)if(lib.items.count(id))changed+="\n"+lib.items.at(id).title+"   v"+lib.items.at(id).version;
        if(!changed.empty()) {
            confirm("Update packages?","Previous versions will stay in Archive.\n"+changed,"Update",
                    [this,result]{commitInstall(result);});
        }else commitInstall(result);
    }
    void consume() {
        if(prompts.empty()&&!inspecting&&staging.valid()&&staging.wait_for(std::chrono::seconds(0))==std::future_status::ready)publish();
        if(dialog) {
            auto state=dialog;
            std::lock_guard guard(state->lock);
            if(state->done) {
                dialog.reset();
                require(state->error.empty(),state->error);
                install(state->files,state->update);
            }
        }
        for(auto& result:gallery.consume()) {
            if(result.key==hero) problem=result.error;
            if(result.key.rfind("p:"+selected+":",0)==0&&result.image.width)
                images.try_emplace(result.key);
            if(auto item=images.find(result.key);item!=images.end()){
                if(!result.image.width&&result.error.empty()){
                    // A foreground request may overtake an art-only prefetch
                    // that discovers a missing or corrupt image.
                    if(result.key==hero)gallery.request(hero,selected,page);
                    else images.erase(item);
                    continue;
                }
                item->second.failed=!result.error.empty();
                item->second.set(result.image);
            }
        }
    }
    void rect(float x,float y,float w,float h,ImU32 color,float r=0) {
        if(wallpaper.id&&opacity&&w>=24&&h>=20&&(color==rail||color==bg||color==surface||color==highlight||color==hoverTint))
            color=(color&0x00ffffffu)|(unsigned(panelOpacity*255/100)<<24);
        ui::GetWindowDrawList()->AddRectFilled(pt(x,y),pt(x+w,y+h),color,r*scale);
    }
    void image(Texture& tex,float x,float y,float w,float h,ImU32 tint=IM_COL32_WHITE) {
        if(!tex.id) return;
        float zoom=std::min(w/tex.w,h/tex.h),dx=(w-tex.w*zoom)/2,dy=(h-tex.h*zoom)/2;
        ui::GetWindowDrawList()->AddImage(ImTextureID(tex.id),pt(x+dx,y+dy),pt(x+w-dx,y+h-dy),{0,0},{1,1},tint);
    }
    void label(float x,float y,const std::string& s,float size=15,ImU32 color=white,bool heavy=false,float w=9999) {
        auto dl=ui::GetWindowDrawList();
        dl->PushClipRect(pt(x,y-3),pt(x+w,y+size+5),true);
        auto face=heavy?bold:regular;
        float pixels=(size+(largerText&&size<=18?1.f:0.f))*scale;
        if(w<9999&&face->CalcTextSizeA(pixels,99999,0,s.c_str()).x>w*scale){
            float tail=face->CalcTextSizeA(pixels,99999,0,"...").x;
            const char* end=s.c_str();
            face->CalcTextSizeA(pixels,std::max(1.f,w*scale-tail),0,s.c_str(),nullptr,&end);
            dl->AddText(face,pixels,pt(x,y),color,(std::string(s.c_str(),size_t(end-s.c_str()))+"...").c_str());
        }else dl->AddText(face,pixels,pt(x,y),color,s.c_str());
        dl->PopClipRect();
    }
    bool action(const char* id,float x,float y,float w,float h,const std::string& title,
                const std::string& glyph={},ImU32 fill=surface,ImU32 ink=white) {
        ui::SetCursorScreenPos(pt(x,y));
        bool clicked=ui::InvisibleButton(id,pt(w,h),ImGuiButtonFlags_EnableNav);
        bool hover=ui::IsItemHovered();
        if(ui::IsItemHovered()) ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        auto m=feedback(hover,ui::IsItemActive()||clicked);
        ImU32 over=fill==accentInk?primaryHover:fill==highlight?hoverTint:fill==shade?IM_COL32(20,25,30,239):edge;
        auto face=fill==shade?(hover?over:shade):tint(tint(fill,over,m.hover),ink,.10f*m.press);
        float inset=m.press*1.35f;
        rect(x+inset,y+inset,w-2*inset,h-2*inset,face,8);
        if(fill==surface||fill==highlight||fill==accentInk)
            ui::GetWindowDrawList()->AddRect(pt(x+inset+.5f,y+inset+.5f),pt(x+w-inset-.5f,y+h-inset-.5f),
                fill==accentInk?tint(accentInk,white,.15f):tint(edge,accentInk,.35f*m.hover),8*scale,0,scale);
        y+=m.press;
        if(ui::IsItemFocused()&&ui::GetIO().NavVisible)
            ui::GetWindowDrawList()->AddRect(pt(x,y),pt(x+w,y+h),accentInk,8*scale,0,1.5f*scale);
        if(ink==accentInk&&fill!=accentInk)ink=selectedText;
        auto width=std::min(w-6-(glyph.empty()?0:title.empty()?18:26),bold->CalcTextSizeA(15*scale,9999,0,title.c_str()).x/scale);
        float left=x+std::max(4.f,(w-width-(glyph.empty()?0:title.empty()?18:26))/2);
        if(!glyph.empty()) {image(icons.at(glyph),left,y+h/2-9,18,18,ink); left+=26;}
        label(left,y+(h-15)/2,title,15,ink,true,x+w-left-3);
        return clicked;
    }
#include "Workspace.inl"
    void previewPane(const Package& p,float x,float y,float w,float h,bool large=false) {
        if(!large&&inspecting)return;
        const int total=p.problem.empty()?(p.gallery.empty()?2:int(p.gallery.size())):1;
        page=std::clamp(page,0,total-1);
        if((large||((!browser.grid||overPreview)&&!ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)))&&!ui::GetIO().WantTextInput&&total>1) {
            if(ui::IsKeyPressed(ImGuiKey_LeftArrow)) page=(page+total-1)%total;
            if(ui::IsKeyPressed(ImGuiKey_RightArrow)) page=(page+1)%total;
            if(large&&ui::IsKeyPressed(ImGuiKey_Home))page=0;
            if(large&&ui::IsKeyPressed(ImGuiKey_End))page=total-1;
        }
        auto key="p:"+selected+":"+std::to_string(page);
        if(hero!=key) {
            hero=key;problem.clear();
            if(!images[hero].id)gallery.request(hero,selected,page);
            else images[hero].lastView=SDL_GetTicks();
            if(total>1&&!p.gallery.empty()){
                for(int step:{1,-1}){
                    int neighbor=(page+step+total)%total;
                    auto nearby="p:"+selected+":"+std::to_string(neighbor);
                    if(!images.count(nearby))gallery.request(nearby,selected,neighbor,true);
                    if(total==2||saver)break;
                }
            }
        }
        auto& pic=images[hero];
        if(pic.id){
            pic.lastView=SDL_GetTicks();
            auto shadeIn=entrance(pic.loaded);
            image(pic,x,y,w,h,IM_COL32(255,255,255,int(150+105*shadeIn)));
            if(!large&&!inspecting&&prompts.empty()&&ui::IsWindowHovered()){
                float span=std::min(w,h*pic.w/pic.h),high=std::min(h,w*pic.h/pic.w);
                float dx=(w-span)*.5f,dy=(h-high)*.5f;
                if(ui::IsMouseHoveringRect(pt(x+dx,y+dy),pt(x+w-dx,y+h-dy))){
                    ui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if(ui::IsMouseClicked(0)){
                        auto m=ui::GetMousePos();
                        bool arrow=total>1&&std::abs(m.y/scale-y-h/2)<=20&&std::abs(m.x/scale-x-w/2)>std::max(0.f,span/2-48);
                        if(!arrow){inspecting=true;closeAt=0;modalAt=SDL_GetTicks();}
                    }
                }
            }
        }else {
            rect(x,y,w,h,rail);
            if(problem.empty()){skeleton(x,y,w,h);spinner(x+w/2,y+h/2-10,11,accentInk);}
            else image(icons.at("photo"),x+w/2-15,y+h/2-27,30,30,muted);
            if(problem.empty())label(x+w/2-62,y+h/2+14,"Loading preview...",15,muted);
            else {
                if(action("retry-preview",x+w/2-52,y+h/2+9,104,32,"Retry","refresh",surface,white)){
                    problem.clear();pic.failed=false;gallery.request(hero,selected,page);
                }
                tooltip(problem.c_str());
            }
        }
        if(total>1&&(!inspecting||large)) {
            auto span=pic.id?std::min(w,h*pic.w/pic.h):w;
            auto dx=std::min((w-102)/2,(w-span)/2+10);
            if(action("prev",x+dx,y+h/2-19,36,38,"","chevron_left",shade,IM_COL32_WHITE)) page=(page+total-1)%total;
            if(action("next",x+w-dx-36,y+h/2-19,36,38,"","chevron_right",shade,IM_COL32_WHITE)) page=(page+1)%total;
            auto count=std::to_string(page+1)+" / "+std::to_string(total);
            float textWidth=bold->CalcTextSizeA(14*scale,9999,0,count.c_str()).x/scale;
            float bottom=pic.id?y+(h+std::min(h,w*pic.h/pic.w))/2:y+h;
            rect(x+w/2-textWidth/2-10,bottom-32,textWidth+20,23,shade,5);
            label(x+w/2-textWidth/2,bottom-28,count,14,IM_COL32_WHITE,true);
        }
    }
    Uint64 closeAt=0;
    void expandedPreview(float w,float h) {
        if(!inspecting)return;
        if(!lib.items.count(selected)){inspecting=false;return;}
        if(!ui::IsPopupOpen("##expanded"))ui::OpenPopup("##expanded");
        float closing=closeAt?entrance(closeAt):0;
        float rise=(1-entrance(modalAt)+closing)*12;
        float iw=w-64,ih=h-98;
        auto found=images.find(hero);
        if(found!=images.end()&&found->second.id){
            const auto& tex=found->second;
            float z=std::min(iw/tex.w,ih/tex.h);
            iw=std::max(188.f,z*tex.w);ih=std::max(96.f,z*tex.h);
        }
        float left=(w-iw)*.5f,top=(h-ih-48)*.5f+rise;
        ui::SetNextWindowPos(pt(left,top));
        ui::SetNextWindowSize(pt(iw,ih+48));
        ui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.f);
        ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(0,0));
        ui::PushStyleVar(ImGuiStyleVar_Alpha,1.f-.98f*closing);
        if(ui::BeginPopupModal("##expanded",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove)){
            auto& item=lib.items.at(selected);
            label(left+12,top+13,item.title,18,white,true,iw-64);
            bool close=action("close",left+iw-42,top+6,36,36,"","x")||ui::IsKeyPressed(ImGuiKey_Escape,false);
            previewPane(item,left,top+48,iw,ih,true);
            if(close&&!closeAt)closeAt=SDL_GetTicks();
            if(closeAt&&(reducedMotion||closing>=1)){
                inspecting=false;closeAt=0;ui::CloseCurrentPopup();
            }
            ui::EndPopup();
        }
        ui::PopStyleVar(3);
    }
#include "Browse.inl"
#include "ModDesk.inl"
#include "Panels.inl"
#include "Shell.inl"
};


#include "../../tests/ManagerUI.inl"

int gui(Library& lib,const fs::path& capture,bool bench=false,bool reopen=false,bool showcase=false) {
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON,"1");
    revicon::identify(true);
    require(SDL_Init(SDL_INIT_VIDEO),SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,16);
    int initialW=1180,initialH=810;bool maximized=false;
    try {
        if(plain(lib.home/"window.ini")){
            std::istringstream placement(read(lib.home/"window.ini",1024));
            int w,h; bool full;
            if(placement>>w>>h>>full&&w>=800&&h>=520&&w<=16384&&h<=8640){
                SDL_Rect usable{};
                if(SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(),&usable)){
                    initialW=std::clamp(w,800,std::max(800,usable.w));
                    initialH=std::clamp(h,520,std::max(520,usable.h-42));
                }
                maximized=full;
            }
        }
    } catch(const std::exception&) {
        // A damaged placement preference must not prevent access to the library.
        initialW=1180;initialH=810;maximized=false;
    }
    if(showcase){initialW=1540;initialH=970;}
    auto window=SDL_CreateWindow("Revline Content Manager",initialW,initialH,
        SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIDDEN|SDL_WINDOW_HIGH_PIXEL_DENSITY);
    require(window!=nullptr,SDL_GetError());
    revicon::apply(window,true);
    SDL_SetWindowMinimumSize(window,800,520);
    auto gl=SDL_GL_CreateContext(window);
    require(gl!=nullptr,SDL_GetError());
    bool synced=SDL_GL_SetSwapInterval(1);
    IMGUI_CHECKVERSION();
    ui::CreateContext();
    require(ImGui_ImplSDL3_InitForOpenGL(window,gl)&&ImGui_ImplOpenGL2_Init(),"Cannot initialize UI.");
    {
        App app(lib,window);
        bool run=true;
        int renders=0,scene=0;
        Theme captureTheme;
        Uint64 idleStart=0;
        Names drops;
        if(capture.empty()){
            SDL_ShowWindow(window);
            if(maximized)SDL_MaximizeWindow(window);
        }
        if(reopen) {
            require(app.theme.light&&app.theme.flip&&app.theme.compact&&app.theme.wide&&app.theme.font=="System"&&
                    app.theme.accent=="006756"&&app.theme.tabs.front()=="Profiles","Appearance did not survive restart");
            require(!app.browser.grid&&app.browser.stars.count("strata.rs")&&app.browser.sort==2&&
                    app.slot=="Weekend"&&app.selected=="strata.rs","Library choices did not survive restart");
            app.go("Settings");
        }
        Uint64 activeUntil=SDL_GetTicks()+160;
        auto start=SDL_GetTicks();
        Uint64 frameNs=0;
        std::string retainedKey;
        Uint64 retainedAt=0;
        bool hiddenByFilter=false,restored=false;
        while(run) {
            if(idleStart&&SDL_GetTicks()-idleStart>=3500)break;
            SDL_Event e;
            if(SDL_WaitEventTimeout(&e,SDL_GetTicks()<activeUntil||app.animating?0:(app.job.valid()||app.staging.valid()||app.deskBusy()?50:500))) {
                do {
                    ImGui_ImplSDL3_ProcessEvent(&e);
                    if(e.type==SDL_EVENT_WINDOW_FOCUS_GAINED&&app.section=="Workshop"&&app.editingWrap){
                        try{app.lib.load();app.wrapView.registryDirty=true;}
                        catch(const std::exception& e){app.fail(e.what(),"Vehicle registry");}
                    }
                    if(e.type==SDL_EVENT_WINDOW_FOCUS_GAINED&&app.section=="Workshop"&&app.project.empty()){
                        try {app.listProjects();}catch(const std::exception& e){app.fail(e.what(),"Project folders");}
                    }
                    if(e.type==SDL_EVENT_WINDOW_FOCUS_GAINED&&!app.project.empty()) {
                        try {
                            auto stamp=projectStamp(app.project);
                            if(stamp!=app.stamp){app.stamp=stamp;app.log="Project files changed. Validate before exporting.";app.notify("Project files changed");}
                        }catch(const std::exception& error){app.fail(error.what());}
                    }
                    if(e.type==SDL_EVENT_WINDOW_MAXIMIZED)maximized=true;
                    if(e.type==SDL_EVENT_WINDOW_RESTORED)maximized=false;
                    if(e.type==SDL_EVENT_WINDOW_RESIZED&&!maximized&&e.window.data1>=800&&e.window.data2>=520){
                        initialW=e.window.data1;initialH=e.window.data2;
                    }
                    if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) run=false;
                    if(e.type==SDL_EVENT_DROP_FILE&&e.drop.data&&drops.size()<=median::maxActivePackages) drops.emplace_back(e.drop.data);
                    if(e.type==SDL_EVENT_DROP_COMPLETE) {
                        try {if(app.desk!=App::Desk::Closed&&!drops.empty())app.deskDrop(drops);else app.install(drops,{});}
                        catch(const std::exception& error) {app.fail(error.what());}
                        drops.clear();
                    }
                } while(SDL_PollEvent(&e));
                activeUntil=SDL_GetTicks()+170;
            } else if(!app.animating&&SDL_GetTicks()>=activeUntil&&(capture.empty()||idleStart)) {
                if(!app.deskBusy()&&!app.staging.valid()&&!app.job.valid()&&(app.status.empty()||SDL_GetTicks()<app.expires)) continue;
            }
            if(!run) break;
            auto frameStart=SDL_GetTicks();
            int w,h;
            SDL_GetWindowSizeInPixels(window,&w,&h);
            if(w<1||h<1||(SDL_GetWindowFlags(window)&SDL_WINDOW_MINIMIZED)){activeUntil=0;app.animating=false;continue;}
            app.activateFont();
            ImGui_ImplOpenGL2_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            if(scene==1){ui::GetIO().AddKeyEvent(ImGuiMod_Ctrl,true);ui::GetIO().AddKeyEvent(ImGuiKey_K,true);}
            if(scene==2){ui::GetIO().AddKeyEvent(ImGuiKey_K,false);ui::GetIO().AddKeyEvent(ImGuiMod_Ctrl,false);}
            if(scene==3)ui::GetIO().AddKeyEvent(ImGuiKey_Escape,true);
            if(scene==4)ui::GetIO().AddKeyEvent(ImGuiKey_Escape,false);
            ui::NewFrame();
            // A fading thumbnail can request another frame after the timed pass.
            // Never inject more search events during idle CPU measurement.
            if(bench&&!idleStart&&renders%10==0) SDL_snprintf(app.search,sizeof app.search,"%s",renders%20?"road":"");
            auto tick=SDL_GetTicksNS();
            app.frame();
            frameNs+=SDL_GetTicksNS()-tick;
            ui::Render();
            glViewport(0,0,w,h);glClearColor(.07f,.09f,.11f,1);glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL2_RenderDrawData(ui::GetDrawData());
            if(bench) {
                // Track one "Night" cover across a real filter-out / filter-in cycle.
                if(retainedKey.empty()&&!*app.search){
                    for(const auto& [key,t]:app.images){
                        auto sep=key.find(':');
                        if(!t.id||!t.lastView||sep==std::string::npos||key.rfind("p:",0)==0)continue;
                        auto id=key.substr(sep+1);
                        if(lib.items.at(id).title.rfind("Night ",0)!=0)continue;
                        retainedKey=key;
                        retainedAt=t.loaded;
                        std::ofstream(capture/"manager.txt",std::ios::app)<<"first_visible_ms "<<SDL_GetTicks()-start<<"\n";
                        break;
                    }
                }
                if(!retainedKey.empty()&&!restored){
                    auto t=app.images.find(retainedKey);
                    require(t!=app.images.end()&&t->second.loaded==retainedAt,"Thumbnail evicted during filtering");
                    if(*app.search)hiddenByFilter=true;
                    else if(hiddenByFilter)restored=true;
                }
                if(renders==99) {
                    require(restored,"No thumbnail survived a full filter cycle");
                    std::ofstream(capture/"manager.txt",std::ios::app)<<"frame_us "<<frameNs/100000.0<<" idle\n";
                    idleStart=SDL_GetTicks();activeUntil=0;
                }
            } else if(!capture.empty()) {
                if(SDL_GetTicks()-start>45000) throw std::runtime_error("Capture timed out.");
                bool ready=app.images.size()>=4;
                for(auto& kv:app.images) if(!kv.second.id) ready=false;
                // Let decoded thumbnails and section fades settle before reading pixels.
                const bool keys=scene==1||scene==3;
                if((keys||!app.animating)&&((reopen&&renders>=2)||(ready&&renders>=2)||(scene&&scene!=4))) {
                    if(scene==4) require(!ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Escape did not close palette.");
                    if(scene==2) require(ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup),"Ctrl+K failed.");
                    if(scene==1||scene==3){++scene;SDL_GL_SwapWindow(window);continue;}
                    std::vector<unsigned char> pixels(w*h*4);
                    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    auto surface=SDL_CreateSurfaceFrom(w,h,SDL_PIXELFORMAT_RGBA32,pixels.data(),w*4);
                    const char* file=reopen?"Reopened.bmp":scene==0?"Manager.bmp":scene==2?"Commands.bmp":scene==4?"List.bmp":scene==5?"Profiles.bmp":scene==6?"Settings.bmp":scene==7?"Workshop.bmp":scene==9?"Livery.bmp":scene==10?"Orbit.bmp":scene==11?"Stock.bmp":scene==12?"Desk.bmp":scene==13?"Editor.bmp":scene==14?"WorkshopCar.bmp":"Health.bmp";
                    bool ok=surface&&SDL_FlipSurface(surface,SDL_FLIP_VERTICAL)&&
                            SDL_SaveBMP(surface,(capture/file).u8string().c_str());
                    SDL_DestroySurface(surface);
                    const auto glError=glGetError();
                    require(ok&&glError==GL_NO_ERROR,"Manager screenshot failed at scene "+std::to_string(scene)+" GL "+std::to_string(glError));
                    if(reopen){verifyUI(app,capture);break;}
                    if(scene==2) {
                        app.browser.grid=false;app.theme.compact=true;
                        app.favorite("strata.rs");app.choose("strata.rs");
                        if(!showcase)SDL_SetWindowSize(window,832,540);
                    }
                    if(scene==4){app.profiles.save("Weekend");app.reloadProfiles();app.activate("Weekend");app.go("Profiles");}
                    if(scene==5&&showcase)app.go("Settings");
                    if(scene==5&&!showcase){
                        app.setTheme(Theme::parse("format=1\nlight=1\naccent=006756\nbackground=F1F4F8\nfont=System\nright_rail=1\nwide_details=1\ncompact=1\ntabs=Profiles,Library,Favorites,Workshop,Health,Settings\n"));
                        app.go("Settings");
                    }
                    if(scene==6){
                        if(!showcase){SDL_SetWindowSize(window,1420,900);app.theme.font="Mono";}
                        app.go("Workshop");
                    }
                    if(scene==7)app.go("Health");
                    if(scene==8&&!showcase){
                        app.go("Workshop");
                        auto& editor=app.wrapView;
                        editor.testing=true;editor.open(lib);
                        require(editor.cars.size()>5,"Installed car missing from editor");
                        for(int i=int(editor.cars.size())-1;i>=0;i--){editor.select(i);atlas::verifyLayout(editor);}
                        editor.select(5);
                        auto original=lib.active;
                        lib.active.clear();editor.open(lib,true);
                        require(editor.cars.size()==5&&editor.car==0,"Disabled vehicle retained");
                        lib.active=original;editor.open(lib,true);editor.select(5);
                        auto png=capture/"decal.png";
                        write(png,std::string(reinterpret_cast<const char*>(icon::logo),sizeof(icon::logo)));
                        editor.importFile(png,true);
                        editor.layers[0].angle=15;
                        auto file=capture/"design.rvlivery";
                        editor.save(file);
                        editor.importFile(file,false);
                        require(editor.layers.size()==1&&editor.layers[0].angle==15&&
                            editor.layers[0].art->png==read(png,wrap::maxFile),"Livery round trip failed");
                        bool rejected=false;
                        try{wrap::unpack("stock-1",read(file,wrap::maxFile));}catch(...){rejected=true;}
                        require(rejected,"Wrong car accepted artwork");
                        editor.clone(true);
                        require(editor.layers.size()==2&&editor.layers[1].mirror&&editor.layers[1].side==1&&
                            editor.layers[1].angle==-15,"Opposite projection failed");
                        editor.layers[1].opacity=.45f;
                        editor.layers[0].hidden=true;
                        auto extended=wrap::pack(editor.id,editor.layers);
                        editor.history(false);
                        require(editor.layers.size()==1&&!editor.layers[0].hidden,"Undo failed");
                        editor.history(true);
                        require(wrap::pack(editor.id,editor.layers)==extended,"Redo failed");
                        auto restored=wrap::unpack(editor.id,extended);
                        require(restored[0].hidden&&restored[1].opacity==.45f&&restored[1].mirror,"Extended design lost transforms");
                        bool truncated=false;
                        try{wrap::unpack(editor.id,extended.substr(0,extended.size()-1));}catch(...){truncated=true;}
                        require(truncated,"Truncated artwork accepted");
                        editor.history(false);
                        Temporary files(lib.home);
                        auto old=files.dir/(editor.id+".rvlivery"),changed=files.dir/"changed.rvlivery";
                        editor.save(old);
                        auto apply=[&](bool keep,bool bad){
                            applyDesignChoices({{editor.id,"changed",keep}},files.dir,lib.home/"Archive",[&]{require(!bad,"Simulated failure");});
                        };
                        try{apply(true,true);}catch(const std::runtime_error&){}
                        require(plain(old)&&!plain(changed),"Livery rollback failed");
                        apply(true,false);
                        require(!plain(old)&&wrap::unpack("changed",read(changed,wrap::maxFile)).size()==1,"Keep livery failed");
                        editor.save(old);apply(false,false);
                        require(!plain(old)&&!plain(changed),"Remove livery failed");
                        atlas::verify(editor,files.dir);
                        editor.pickAt(1);require(!editor.selected,"Empty click retained layer");
                        editor.selected=true;
                        app.editingWrap=true;
                    }
                    if(scene==9)app.wrapView.focus(-1);
                    if(scene==10){
                        app.wrapView.select(0);
                        captureTheme=app.theme;app.theme=Theme{};app.styleDirty=true;
                        SDL_SetWindowSize(window,914,568);
                    }
                    if(scene==11){
                        app.theme=captureTheme;app.styleDirty=true;
                        app.go("Workshop");app.desk=App::Desk::Start;
                    }
                    if(scene==12){
                        app.createDesk("Handling");
                        app.editSource(std::string(app.source.data())+"\n# edited\n");
                        app.saveDraft();
                        auto folder=app.draft;
                        app.closeDesk();app.openDraft(folder,"Handling");
                        require(app.baseline.find("# edited")!=std::string::npos,"Workshop did not save changes.");
                        app.drawer=true;
                    }
                    if(scene==13){
                        app.closeDesk();
                        app.createDesk("Car");
                        app.modified=0;app.deskPreview();
                        require(app.live.valid(),"Missing vehicle preview job");
                        app.live.wait();app.deskPreview();
                        require(app.orbitable&&app.hasPreview,"No interactive car: "+app.feedbackText);
                    }
                    if(scene==14)app.closeDesk();
                    if(++scene>(showcase?8:14)){app.browser.sort=2;app.saveState();run=false;}
                }
            }
            SDL_GL_SwapWindow(window);
            auto elapsed=SDL_GetTicks()-frameStart;
            if(!synced&&elapsed<12) SDL_Delay(Uint32(12-elapsed));
            ++renders;
            if(renders==1&&!capture.empty()) std::ofstream(capture/"manager.txt",std::ios::app)
                <<"First frame after UI setup "<<SDL_GetTicks()-start<<" ms\n";
        }
        if(capture.empty()){
            app.saveDraft();
            app.saveState();
            savePreference(lib,"window.ini",std::to_string(initialW)+" "+std::to_string(initialH)+" "+(maximized?"1\n":"0\n"));
        }
    }
    ImGui_ImplOpenGL2_Shutdown();ImGui_ImplSDL3_Shutdown();ui::DestroyContext();
    SDL_GL_DestroyContext(gl);SDL_DestroyWindow(window);
    return 0;
}
} // namespace
} // namespace manager

int main(int argc,char** argv) {
    using namespace manager;
    struct Quit { ~Quit(){ SDL_Quit(); } } quit;
    fs::path output;
    try {
        auto base=SDL_GetBasePath();
        require(base,"Cannot locate the game.");
        auto game=fs::u8path(base)/"Revline";
#ifdef _WIN32
        game+=".exe";
        if(fs::u8path(argv[0]).filename()=="RevlineManagerQA.exe"&&plain(fs::u8path(base)/"RevlineQA.exe"))
            game=fs::u8path(base)/"RevlineQA.exe";
#endif
        if(argc==2&&std::string(argv[1])=="--prepare-data") {
            std::cout<<median::dataRoot().u8string()<<'\n';
            return 0;
        }
        if(auto result=workshopCLI(argc,argv,game);result>=0)return result;
        if(argc==3||(argc==4&&std::string(argv[1])=="--snapshot")) {
            if(std::string(argv[1])=="--bench") {
                output=fs::absolute(fs::u8path(argv[2]));
                fs::create_directories(output);
                Temporary work(output);
                Library test(work.dir,game);
                write(test.home/"seeded-v2","1");
                write(test.home/"seeded-examples-23","1");write(test.home/"seeded-kaido-1","1");
                test.init();
                int n=fs::exists(output/"large")?1000:4;
                for(int i=0;i<n;++i) {
                    auto id="sample"+std::to_string(i);
                    auto dir=test.root/id;
                    fs::create_directory(dir);
                    write(dir/"mod.ini","api=1\nid="+id+"\nname="+(i%2?"Road ":"Night ")+id+"\nversion=1.0\nx.cover=pic.png\naccent=ffee11\n");
                    write(dir/"pic.png",std::string(reinterpret_cast<const char*>(icon::logo),sizeof(icon::logo)));
                }
                auto tick=SDL_GetTicksNS();
                test.load();
                require(test.items.size()==size_t(n),"Index count");
                std::ofstream(output/"manager.txt")<<"items "<<n<<" index_ms "<<(SDL_GetTicksNS()-tick)/1e6<<"\n";
                return gui(test,output,true);
            }
            const bool showcase=std::string(argv[1])=="--showcase";
            bool snapshot=showcase||std::string(argv[1])=="--snapshot";
            if(snapshot||std::string(argv[1])=="--verify") {
                output=fs::absolute(fs::u8path(argv[2]));
                fs::create_directories(output);
                Temporary work(output);
                Library test(work.dir,game);
                test.init();
                if(!snapshot) {
                    require(plain(test.root/"kaido.raijin"/"mod.ini")&&std::find(test.active.begin(),test.active.end(),"kaido.raijin")==test.active.end(),"Kaido must start disabled");
                    bool invalid=false;
                    try{decodeMusic("invalid");}catch(...){invalid=true;}
                    require(invalid,"Accepted invalid music");
                    std::string wav("RIFF\x28\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x80\xbb\0\0\0\x77\x01\0\x02\0\x10\0" "data\x04\0\0\0\x01\0\x02\0",48);
                    require(decodeMusic(wav).size()==8,"Stereo music conversion");
                    auto t=Theme::parse(Theme{}.encode());
                    require(t.tabs.size()==6&&t.accent=="FFA34D"&&t.background=="111113","Theme defaults");
                    for(const auto& a:accents) {
                        t.accent=a.dark;
                        for(bool day:{true,false}) {
                            t.mode(day);
                            require(t.accent==a.forMode(day)&&Theme::parse(t.encode()).encode()==t.encode(),
                                    "Palette did not survive a mode change and restart.");
                        }
                    }
                    t.selectAccent("F2D264");t.background="15181E";
                    for(int i=0;i<4;++i){t.mode(!t.light);t=Theme::parse(t.encode());}
                    require(t.accent=="F2D264"&&t.background=="15181E","Custom palette changed during mode switches.");
                    for(auto bad:{"format=2","format=1\nalternate_accent=FFFFFF","format=1\nfont=../../foreign","format=1\naccent=000000","format=1\ntabs=Library,Library","format=1\ncommand=test"}) {
                        bool rejected=false;
                        try {Theme::parse(bad);} catch(const std::exception&){rejected=true;}
                        require(rejected,"Invalid theme accepted.");
                    }
                    Browser index;index.rebuild(test);index.filter(test,"fastback","Car",false,false);
                    require(index.ids==Names{"strata.rs"},"Car tag filter");
                    index.filter(test,"  GT.sprint  ","",false,false);
                    require(index.ids==Names{"sprint.gt"},"Name normalization and order");
                    index.filter(test,"GT sprint","Highway",false,false);
                    require(index.ids.empty(),"Category filter stale");
                    index.filter(test,"GT sprint","",false,false);
                    require(index.ids==Names{"sprint.gt"},"Clearing category");
                    index.filter(test,"sundial","",false,false);
                    require(index.ids.size()==2&&index.ids.front()=="sundial","Exact ID must rank first");
                    verifyProfiles(test);
                    workshopChecks(test);
                }
                verify(output,test,snapshot);
                if(!snapshot)return 0;
                if(showcase)return gui(test,output,false,false,true);
                auto halo=previewProject(test,game.parent_path()/"examples"/"halo.studio",[]{return false;});
                require(halo.width>0&&halo.height>0,"Game renderer returned no garage image");
                if(auto rc=gui(test,output))return rc;
                Library restarted(work.dir,game);restarted.init();
                if(argc==4){
                    Temporary stage(restarted.home);
                    auto ids=restarted.stage(fs::absolute(fs::u8path(argv[3])),stage);
                    restarted.commit(ids,stage);
                    require(ids.size()==1&&restarted.items.at(ids[0]).gallery.size()>=2,"Choose a multi-image test package.");
                }
                return gui(restarted,output,false,true);
            }
        }
        Library lib(median::dataRoot()/"Manager",game);
        fs::create_directories(lib.home);
        Instance guard(lib.home);
        require(guard.acquired,"Close the other Manager window before opening a new one.");
        lib.init();
        return gui(lib,{});
    } catch(const std::exception& e) {
        if(!output.empty()) {
            std::ofstream(output/"manager.txt",std::ios::app)<<"FAIL "<<e.what()<<'\n';
            std::fprintf(stderr,"%s\n",e.what());
        } else if(argc==2&&std::string(argv[1])=="--prepare-data") {
            std::fprintf(stderr,"%s\n",e.what());
        } else SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Revline Content Manager",e.what(),nullptr);
        return 1;
    }
}
