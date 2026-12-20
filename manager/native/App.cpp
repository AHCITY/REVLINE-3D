#include "Gallery.h"
#include "Paths.h"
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
    else for(;*files&&d.files.size()<33;++files) d.files.emplace_back(*files);
    d.done=true;
    SDL_Event ev{}; ev.type=SDL_EVENT_USER; SDL_PushEvent(&ev);
}
constexpr ImU32 bg=IM_COL32(16,21,28,255),rail=IM_COL32(23,30,39,255),
    surface=IM_COL32(33,44,56,255),highlight=IM_COL32(38,58,66,255),edge=IM_COL32(48,64,76,255),
    muted=IM_COL32(163,187,205,255),mint=IM_COL32(112,235,209,255),white=IM_COL32(238,245,252,255),
    amber=IM_COL32(255,184,108,255),shade=IM_COL32(10,16,23,200);
struct Texture {
    GLuint id=0;
    int w=0,h=0;
    Texture()=default;
    Texture(const Texture&)=delete;
    ~Texture() {if(id) glDeleteTextures(1,&id);}
    void set(const Image& img) {
        if(!img.width) return;
        w=img.width; h=img.height;
        if(!id) glGenTextures(1,&id);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,img.rgba.data());
    }
};
struct App {
    Library& lib;
    SDL_Window* window;
    Gallery gallery;
    std::map<std::string,Texture> images,icons;
    std::shared_ptr<Dialog> dialog;
    ImFont *regular,*bold;
    std::string selected,category,status,hero,problem,reason;
    char search[128]{};
    int page=0;
    bool details=false,onlyActive=false,reveal=true;
    Uint64 expires=0;
    float scale=1;
    ImVec2 pt(float x,float y) const {return {roundf(x*scale),roundf(y*scale)};}
    App(Library& l,SDL_Window* w):lib(l),window(w) {
        auto& io=ui::GetIO();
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
        auto& s=ui::GetStyle();
        s.WindowPadding={0,0};s.WindowBorderSize=0;s.ScrollbarSize=10;s.ScrollbarRounding=4;
        s.FramePadding={8,7};s.ItemSpacing={0,0};s.PopupBorderSize=1;
        auto paint=[&](ImGuiCol col,ImU32 tone) {s.Colors[col]=ui::ColorConvertU32ToFloat4(tone);};
        paint(ImGuiCol_Text,white);paint(ImGuiCol_TextDisabled,muted);
        paint(ImGuiCol_WindowBg,bg);paint(ImGuiCol_Header,highlight);paint(ImGuiCol_HeaderHovered,edge);
        paint(ImGuiCol_HeaderActive,highlight);paint(ImGuiCol_FrameBg,surface);paint(ImGuiCol_FrameBgHovered,edge);
        paint(ImGuiCol_PopupBg,rail);paint(ImGuiCol_Border,edge);paint(ImGuiCol_NavCursor,mint);
        paint(ImGuiCol_ScrollbarBg,rail);paint(ImGuiCol_ScrollbarGrab,edge);
        paint(ImGuiCol_ScrollbarGrabHovered,muted);paint(ImGuiCol_ScrollbarGrabActive,mint);
#define LOAD(k) icons[#k].set(decode(icon::k,sizeof(icon::k),80))
        LOAD(logo);LOAD(chevron_left);LOAD(chevron_right);LOAD(photo);LOAD(download);LOAD(folder_plus);
        LOAD(player_play);LOAD(refresh);LOAD(search);LOAD(trash);LOAD(filter);LOAD(external_link);
#undef LOAD
        gallery.reset(lib);
    }
    void notify(std::string msg) {status=std::move(msg); expires=SDL_GetTicks()+5000;}
    void refresh() {
        gallery.reset(lib);
        images.clear(); hero.clear(); problem.clear();
        page=0; reveal=true;
    }
    void choose(const std::string& id) {
        if(selected==id) return;
        selected=id; page=0; details=false; status.clear();
    }
    void pick(bool directory,const std::string& expected={}) {
        if(dialog) return;
        dialog=std::make_shared<Dialog>();
        dialog->update=expected;
        auto ctx=new std::shared_ptr<Dialog>(dialog);
        static const SDL_DialogFileFilter filters[]={{"Revline content","zip;ini;obj"}};
        if(directory) SDL_ShowOpenFolderDialog(picked,ctx,window,nullptr,false);
        else SDL_ShowOpenFileDialog(picked,ctx,window,filters,1,nullptr,expected.empty());
    }
    bool confirm(const std::string& msg) {
        SDL_MessageBoxButtonData buttons[]={{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,"Cancel"},
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,"Continue"}};
        SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING,window,"Revline Content Manager",msg.c_str(),2,buttons,nullptr};
        int answer=0;
        return SDL_ShowMessageBox(&box,&answer)&&answer==1;
    }
    void install(const Names& files,const std::string& expected) {
        if(files.empty()) return;
        require(files.size()<=median::maxActivePackages,"Too many packages in one operation.");
        size_t stagedBytes=0;
        Temporary t(lib.home);
        fs::create_directory(t.dir/"new");
        Names ids;
        std::string changed;
        for(auto& file:files) {
            Temporary batch(t.dir);
            for(auto& id:lib.stage(fs::u8path(file),batch,&stagedBytes)) {
                require(ids.size()<median::maxActivePackages&&!fs::exists(t.dir/"new"/id),"Duplicate ID or too many packages.");
                fs::rename(batch.dir/"new"/id,t.dir/"new"/id);
                if(lib.items.count(id)) changed+="\n"+lib.items.at(id).title+"   v"+lib.items.at(id).version;
                ids.push_back(id);
            }
        }
        require(expected.empty()||(ids.size()==1&&ids.front()==expected),"Choose an update for "+expected+".");
        if(!changed.empty()&&!confirm("Replace these packages? Previous versions stay in Archive.\n"+changed)) return;
        lib.commit(ids,t);
        category.clear();onlyActive=false;search[0]=0;
        choose(ids.front());refresh();
        notify("Installed "+std::to_string(ids.size())+(ids.size()==1?" package":" packages"));
    }
    void consume() {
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
            if(images.count(result.key)) images.at(result.key).set(result.image);
        }
    }
    void rect(float x,float y,float w,float h,ImU32 color,float r=0) {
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
        dl->AddText(heavy?bold:regular,size*scale,pt(x,y),color,s.c_str());
        dl->PopClipRect();
    }
    bool action(const char* id,float x,float y,float w,float h,const std::string& title,
                const std::string& glyph={},ImU32 fill=surface,ImU32 ink=white) {
        ui::SetCursorScreenPos(pt(x,y));
        bool clicked=ui::InvisibleButton(id,pt(w,h),ImGuiButtonFlags_EnableNav);
        bool hover=ui::IsItemHovered()||ui::IsItemFocused();
        if(ui::IsItemHovered()) ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        rect(x,y,w,h,hover?(fill==mint?white:edge):fill,2);
        auto width=bold->CalcTextSizeA(15*scale,9999,0,title.c_str()).x/scale;
        float left=x+std::max(4.f,(w-width-(glyph.empty()?0:title.empty()?18:26))/2);
        if(!glyph.empty()) {image(icons.at(glyph),left,y+h/2-9,18,18,ink); left+=26;}
        label(left,y+(h-15)/2,title,15,ink,true,x+w-left-3);
        return clicked;
    }
    void library(float w,float h) {
        rect(0,64,w,h-128,rail);
        rect(w,64,1,h-128,edge);
        label(21,85,"Library   "+std::to_string(lib.items.size()),16,white,true);
        label(w-93,86,std::to_string(lib.active.size())+" enabled",14,muted);
        rect(18,119,w-36,36,surface);
        image(icons.at("search"),28,129,16,16,muted);
        ui::SetCursorScreenPos(pt(46,119));
        ui::SetNextItemWidth((w-64)*scale);
        if(ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_F,ImGuiInputFlags_RouteGlobal)) ui::SetKeyboardFocusHere();
        ui::PushStyleVar(ImGuiStyleVar_FramePadding,pt(5,10));
        if(ui::InputTextWithHint("##search","Search library",search,sizeof(search))) reveal=true;
        ui::PopStyleVar();
        if(action("category",18,165,w-142,34,category.empty()?"All categories":category,"filter")) ui::OpenPopup("categories");
        ui::SetNextWindowPos(pt(18,199));
        ui::SetNextWindowSizeConstraints(pt(w-142,0),pt(w,320));
        ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(12,8));
        if(ui::BeginPopup("categories")) {
            std::set<std::string> kinds{""};
            for(auto& entry:lib.items) kinds.insert(entry.second.kind);
            for(auto& kind:kinds) {
                ui::PushID(kind.c_str());
                auto pos=ui::GetCursorScreenPos();
                if(ui::Selectable("##item",kind==category,0,{0,28*scale})) {category=kind;reveal=true;}
                ui::GetWindowDrawList()->AddText({pos.x+4,pos.y+5*scale},white,kind.empty()?"All categories":kind.c_str());
                ui::PopID();
            }
            ui::EndPopup();
        }
        ui::PopStyleVar();
        if(action("enabled",w-114,165,96,34,"Enabled","",onlyActive?highlight:surface,onlyActive?mint:muted)) {
            onlyActive=!onlyActive;reveal=true;
        }
        Names ids;
        auto query=lower(search);
        for(auto& [id,p]:lib.items) if((!onlyActive||lib.enabled(id))&&(category.empty()||p.kind==category)&&
           (query.empty()||lower(p.title+" "+id+" "+p.author+" "+p.kind).find(query)!=std::string::npos)) ids.push_back(id);
        std::sort(ids.begin(),ids.end(),[&](auto& a,auto& b){return lib.items.at(a).title<lib.items.at(b).title;});
        auto found=std::find(ids.begin(),ids.end(),selected);
        int index=found==ids.end()?0:int(found-ids.begin());
        if(!ids.empty()&&!ui::GetIO().WantTextInput&&!ui::IsPopupOpen("categories")) {
            if(ui::IsKeyPressed(ImGuiKey_UpArrow)) {index=std::max(index-1,0);reveal=true;}
            if(ui::IsKeyPressed(ImGuiKey_DownArrow)) {index=std::min(index+1,int(ids.size()-1));reveal=true;}
        }
        choose(ids.empty()?"":ids[index]);
        ui::SetCursorScreenPos(pt(0,213));
        ui::BeginChild("library",pt(w,h-278),0,ImGuiWindowFlags_NoNavInputs);
        if(reveal) {ui::SetScrollFromPosY((index+.5f)*75*scale,.5f);reveal=false;}
        std::set<std::string> visible;
        // Determine the new selection before drawing any rows, including the old one.
        if(ui::IsWindowHovered()&&ui::IsMouseClicked(ImGuiMouseButton_Left)) {
            auto m=ui::GetMousePos();
            auto origin=ui::GetCursorScreenPos();
            int row=int(std::floor((m.y-origin.y)/(75*scale)));
            if(m.x<(w-11)*scale&&row>=0&&row<int(ids.size())) choose(ids[row]);
        }
        ImGuiListClipper clip;
        clip.Begin(int(ids.size()),75*scale);
        while(clip.Step()) for(int i=clip.DisplayStart;i<clip.DisplayEnd;i++) {
            float y=ui::GetCursorScreenPos().y/scale;
            auto& id=ids[i];auto& p=lib.items.at(id);
            auto key="t:"+id;
            visible.insert(key);
            if(images.try_emplace(key).second) gallery.request(key,id,-1);
            ui::PushID(id.c_str());
            ui::InvisibleButton("row",pt(w-11,75));
            auto hover=ui::IsItemHovered();
            if(hover) ui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if(selected==id||hover) rect(0,y,w-11,75,selected==id?highlight:surface);
            if(selected==id) rect(0,y,3,75,mint);
            auto& thumb=images.at(key);
            if(thumb.id) image(thumb,18,y+13,82,49);
            else image(icons.at("photo"),47,y+25,24,24,muted);
            label(116,y+16,p.title,16,white,true,w-162);
            label(116,y+40,p.kind+"   ·   v"+p.version,14,muted,false,w-162);
            auto pos=pt(w-37,y+37);
            if(lib.enabled(id)||!p.problem.empty()) ui::GetWindowDrawList()->AddCircleFilled(pos,4*scale,p.problem.empty()?mint:amber);
            else ui::GetWindowDrawList()->AddCircle(pos,4*scale,muted);
            ui::PopID();
        }
        ui::EndChild();
        gallery.retain(visible);
        for(auto i=images.begin();i!=images.end();) {
            if(i->first.compare(0,2,"t:")==0&&!visible.count(i->first)) i=images.erase(i);
            else ++i;
        }
    }
    void previewPane(const Package& p,float x,float y,float w,float h) {
        auto total=int(p.gallery.size());
        if(!ui::GetIO().WantTextInput&&total>1) {
            if(ui::IsKeyPressed(ImGuiKey_LeftArrow)) page=(page+total-1)%total;
            if(ui::IsKeyPressed(ImGuiKey_RightArrow)) page=(page+1)%total;
        }
        auto key="p:"+selected+":"+std::to_string(page);
        if(hero!=key) {
            images.erase(hero);
            hero=key;problem.clear();
            gallery.request(hero,selected,page);
        }
        auto& pic=images[hero];
        if(pic.id) image(pic,x,y,w,h);
        else {
            rect(x,y,w,h,rail);
            image(icons.at("photo"),x+w/2-15,y+h/2-27,30,30,muted);
            label(x+w/2-62,y+h/2+14,problem.empty()?"Loading preview...":"Preview unavailable",15,muted);
        }
        if(total>1) {
            auto span=pic.id?std::min(w,h*pic.w/pic.h):w;
            auto dx=std::min((w-102)/2,(w-span)/2+10);
            if(action("prev",x+dx,y+h/2-19,36,38,"","chevron_left",shade)) page=(page+total-1)%total;
            if(action("next",x+w-dx-36,y+h/2-19,36,38,"","chevron_right",shade)) page=(page+1)%total;
            rect(x+w/2-28,y+h-32,56,23,shade,3);
            label(x+w/2-18,y+h-28,std::to_string(page+1)+" / "+std::to_string(total),14,white,true);
        }
    }
    void inspector(float x,float w,float h) {
        reason.clear();
        if(selected.empty()) {
            label(x,111,lib.items.empty()?"Install your first mod":"No results",29,white,true);
            return;
        }
        auto& p=lib.items.at(selected);
        auto active=lib.enabled(selected);
        try {auto ids=lib.active;if(!active)ids.push_back(selected);lib.resolve(ids);}
        catch(const std::exception& e) {reason=e.what();}
        auto kind=p.kind;
        for(char& c:kind) if(c>='a'&&c<='z') c-=32;
        label(x,80,kind+(active?"    /    ENABLED":"    /    DISABLED"),14,active?mint:amber,true,w-136);
        label(x,101,p.title,32,white,true,w-136);
        label(x,139,p.author+"    ·    Version "+p.version,15,muted,false,w-136);
        bool toggle=action("toggle",x+w-120,101,120,39,active?"Disable":"Enable","",active?surface:mint,active?mint:bg);
        if(toggle||(!ui::GetIO().WantTextInput&&ui::IsKeyPressed(ImGuiKey_Space,false)&&!ui::IsAnyItemFocused()))
            lib.toggle(selected);
        float ph=std::min(w*9/16,h-398),line=168+ph;
        previewPane(p,x,168,w,ph);
        rect(x,line+45,w,1,edge);
        if(action("overview",x,line+1,80,42,"Overview","",bg,details?muted:mint)) details=false;
        if(action("details",x+84,line+1,72,42,"Details","",bg,details?mint:muted)) details=true;
        rect(x+(details?84:0),line+44,details?72:80,2,mint);
        if(action("update",x+w-205,line+1,99,42,"Update","refresh",bg)) pick(false,selected);
        if(action("remove",x+w-104,line+1,104,42,"Remove","trash",bg,muted)&&
           confirm("Move "+p.title+" to Archive?")) {
            auto id=selected;
            lib.remove(id);choose("");refresh();notify("Moved package to Archive"); return;
        }
        ui::SetCursorScreenPos(pt(x,line+59));
        ui::PushID(selected.c_str());
        ui::BeginChild(details?"info":"summary",pt(w,h-line-131));
        ui::PushTextWrapPos(w*scale-14);
        auto lineOf=[](const std::string& text,ImU32 color=muted) {
            if(text.empty()) return;
            ui::PushStyleColor(ImGuiCol_Text,color);
            ui::TextUnformatted(text.c_str());ui::PopStyleColor();ui::Dummy({0,6});
        };
        if(details) {
            lineOf(p.id+"    /    "+p.compatibility+"    /    "+(p.license.empty()?"License unspecified":p.license),white);
            std::string needs;
            for(auto& id:p.needs) needs+=(needs.empty()?"":", ")+id;
            lineOf(needs.empty()?"No dependencies":"Requires "+needs);
            for(auto& text:p.info) lineOf(text);
            lineOf(reason,amber);lineOf(problem,amber);
        } else {
            lineOf(p.summary,white);
            if(p.description!=p.summary) lineOf(p.description);
            if(p.summary.empty()&&p.description.empty()) {
                if(p.info.empty()) lineOf(p.problem.empty()?p.id:p.problem);
                for(auto& text:p.info) lineOf(text);
            }
        }
        if(!p.website.empty()) {
            ui::PushStyleColor(ImGuiCol_TextLink,mint);
            if(ui::TextLink("Website")) SDL_OpenURL(p.website.c_str());
            ui::PopStyleColor();
            if(ui::IsItemHovered()) ui::SetTooltip("%s",p.website.c_str());
        }
        ui::PopTextWrapPos();ui::EndChild();ui::PopID();
    }
    void frame() {
        auto size=ui::GetIO().DisplaySize;
        scale=std::clamp(SDL_GetWindowDisplayScale(window)/std::max(1.f,SDL_GetWindowPixelDensity(window)),1.f,3.f);
        scale=std::max(.5f,std::min({scale,size.x/870.f,size.y/550.f}));
        float width=size.x/scale,height=size.y/scale,w=std::clamp(width*.29f,294.f,392.f);
        ui::SetNextWindowPos({0,0});ui::SetNextWindowSize(size);
        ui::PushFont(regular,16*scale);
        ui::Begin("Revline",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse);
        try {
            consume();
            image(icons.at("logo"),19,13,37,37);
            label(70,19,"REVLINE",23,white,true);
            rect(174,20,1,24,edge);
            label(191,24,"Content Manager",16,muted);
            if(action("install",width-284,14,131,36,"Install files","download")||
               ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_O,ImGuiInputFlags_RouteGlobal)) pick(false);
            if(action("folder",width-144,14,124,36,"Add folder","folder_plus")) pick(true);
            rect(0,63,width,1,edge);
            library(w,height);
            inspector(w+27,width-w-54,height);
            rect(0,height-65,width,1,edge);
            if(action("stock",width-324,height-50,111,38,"Play stock","",bg)) lib.launch(true);
            if(action("launch",width-195,height-50,175,38,"Launch Revline","player_play",mint,bg)) lib.launch(false);
        } catch(const std::exception& e) { notify(e.what()); }
        if(SDL_GetTicks()>=expires) status.clear();
        std::string hint=!status.empty()?status:!lib.activationProblem.empty()?lib.activationProblem:!reason.empty()?reason:"Drop a ZIP, folder, INI or vehicle OBJ to install";
        label(25,height-39,hint,15,!status.empty()||!reason.empty()?amber:muted,false,width-363);
        if(ui::IsMouseHoveringRect(pt(22,height-52),pt(width-344,height-12))) ui::SetTooltip("%s",hint.c_str());
        ui::End();ui::PopFont();
    }
};


int gui(Library& lib,const fs::path& capture) {
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON,"1");
    require(SDL_Init(SDL_INIT_VIDEO),SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    auto window=SDL_CreateWindow("Revline Content Manager",1180,810,
        SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIDDEN|SDL_WINDOW_HIGH_PIXEL_DENSITY);
    require(window!=nullptr,SDL_GetError());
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
        int renders=0;
        Names drops;
        if(capture.empty()) SDL_ShowWindow(window);
        Uint64 activeUntil=SDL_GetTicks()+160;
        auto start=SDL_GetTicks();
        while(run) {
            SDL_Event e;
            if(SDL_WaitEventTimeout(&e,SDL_GetTicks()<activeUntil?0:500)) {
                do {
                    ImGui_ImplSDL3_ProcessEvent(&e);
                    if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) run=false;
                    if(e.type==SDL_EVENT_DROP_FILE&&e.drop.data&&drops.size()<=median::maxActivePackages) drops.emplace_back(e.drop.data);
                    if(e.type==SDL_EVENT_DROP_COMPLETE) {
                        try {app.install(drops,{});}
                        catch(const std::exception& error) {app.notify(error.what());}
                        drops.clear();
                    }
                } while(SDL_PollEvent(&e));
                activeUntil=SDL_GetTicks()+100;
            } else if(SDL_GetTicks()>=activeUntil&&capture.empty()) {
                if(app.status.empty()||SDL_GetTicks()<app.expires) continue;
            }
            if(!run) break;
            auto frameStart=SDL_GetTicks();
            int w,h;
            SDL_GetWindowSizeInPixels(window,&w,&h);
            if(w<1||h<1) continue;
            ImGui_ImplOpenGL2_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ui::NewFrame();
            app.frame();
            ui::Render();
            glViewport(0,0,w,h);glClearColor(.07f,.09f,.11f,1);glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL2_RenderDrawData(ui::GetDrawData());
            if(!capture.empty()) {
                if(SDL_GetTicks()-start>10000) throw std::runtime_error("Capture timed out.");
                bool ready=app.images.size()>=4;
                for(auto& kv:app.images) if(!kv.second.id) ready=false;
                if(ready&&renders>=2) {
                    std::vector<unsigned char> pixels(w*h*4);
                    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                    auto surface=SDL_CreateSurfaceFrom(w,h,SDL_PIXELFORMAT_RGBA32,pixels.data(),w*4);
                    bool ok=surface&&SDL_FlipSurface(surface,SDL_FLIP_VERTICAL)&&
                            SDL_SaveBMP(surface,(capture/"Manager.bmp").u8string().c_str());
                    SDL_DestroySurface(surface);
                    require(ok&&glGetError()==GL_NO_ERROR,"Manager screenshot failed.");
                    run=false;
                }
            }
            SDL_GL_SwapWindow(window);
            auto elapsed=SDL_GetTicks()-frameStart;
            if(!synced&&elapsed<12) SDL_Delay(Uint32(12-elapsed));
            ++renders;
            if(renders==1&&!capture.empty()) std::ofstream(capture/"manager.txt",std::ios::app)
                <<"First frame after UI setup "<<SDL_GetTicks()-start<<" ms\n";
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
#endif
        if(argc==3) {
            bool snapshot=std::string(argv[1])=="--snapshot";
            if(snapshot||std::string(argv[1])=="--verify") {
                output=fs::absolute(fs::u8path(argv[2]));
                fs::create_directories(output);
                Temporary work(output);
                Library test(work.dir,game);
                test.init();
                verify(output,test,snapshot);
                return snapshot?gui(test,output):0;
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
        } else SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Revline Content Manager",e.what(),nullptr);
        return 1;
    }
}
