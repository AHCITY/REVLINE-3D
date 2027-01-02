Browser browser;
Profiles profiles{lib};
std::vector<Profile> sets;
Theme theme;
std::string section="Library",slot,log="Ready",kind="hud",stamp;
fs::path project;
Names projects;
void listProjects(){
    Names found;
    size_t scanned=0;
    for(auto& entry:fs::directory_iterator(projectRoot(lib))){
        require(++scanned<=4096,"Too many workspace entries. Open a project directly.");
        if(plain(entry.path(),true)&&plain(entry.path()/"mod.ini"))
            found.push_back(entry.path().filename().u8string());
    }
    std::sort(found.begin(),found.end());
    projects.swap(found);
}
char title[64]{},projectId[65]{},find[128]{};
int command=0;
bool focusFind=false,requestFind=false;
struct Choice {
    std::string title,caption,icon,id;
    int score;
    std::function<void()> run;
};
std::vector<Choice> choices;
std::future<std::string> job;
std::map<std::string,ImFont*> fonts;

static ImU32 color(const std::string& hex) {
    auto v=std::stoul(hex,nullptr,16);
    return IM_COL32((v>>16)&255,(v>>8)&255,v&255,255);
}
static ImU32 tint(ImU32 from,ImU32 to,float fraction) {
    auto channel=[&](int shift){
        int a=(from>>shift)&255,b=(to>>shift)&255;
        return int(a+(b-a)*fraction+.5f);
    };
    return IM_COL32(channel(0),channel(8),channel(16),255);
}
void style(){
    if(!styleDirty)return;
    styleDirty=false;
    const auto light=theme.light;
    bg=color(theme.background);accentInk=color(theme.accent);
    if(!light&&theme.background=="111113")bg=color("101219");
    // A neutral hierarchy leaves the actual car previews uncoloured.
    rail=light?color("FFFFFF"):tint(bg,color("C6D5F2"),.045f);
    white=color(light?"18191C":"F6F6F7");
    surface=light?tint(bg,color("101114"),.052f):tint(bg,color("BDCEF1"),.098f);
    edge=tint(surface,white,light?.103f:.102f);
    muted=tint(surface,white,contrast?.94f:light?.75f:.72f);
    if(contrast)edge=tint(surface,white,.28f);
    highlight=tint(rail,accentInk,light?.115f:.146f);
    hoverTint=tint(rail,accentInk,light?.16f:.205f);
    primaryHover=tint(accentInk,white,.145f);
    selectedText=tint(accentInk,white,light?.19f:.15f);
    amber=color(light?"9A3819":"FFD375");
    if(wallpaper.id&&opacity&&useWallText){
        auto chosen=ui::ColorConvertFloat4ToU32({wallText[0],wallText[1],wallText[2],1});
        float brightness=.2126f*wallText[0]+.7152f*wallText[1]+.0722f*wallText[2];
        float blend=light?std::min(1.f,.24f/std::max(.01f,brightness)):std::min(1.f,.17f/std::max(.01f,1-brightness));
        white=tint(white,chosen,blend);
        muted=tint(surface,white,contrast?.96f:.88f);
    }
    auto& s=ui::GetStyle();
    s.WindowPadding={0,0};s.WindowBorderSize=0;s.ScrollbarSize=10;s.ScrollbarRounding=6;
    s.FrameRounding=8;s.PopupRounding=12;s.ChildRounding=8;s.GrabRounding=6;s.FramePadding={8,7};s.ItemSpacing={0,0};s.PopupBorderSize=1;
    auto paint=[&](ImGuiCol col,ImU32 tone){s.Colors[col]=ui::ColorConvertU32ToFloat4(tone);};
    paint(ImGuiCol_ModalWindowDimBg,IM_COL32(0,0,0,155));
    paint(ImGuiCol_Text,white);paint(ImGuiCol_TextDisabled,muted);
    paint(ImGuiCol_WindowBg,bg);paint(ImGuiCol_Header,highlight);paint(ImGuiCol_HeaderHovered,edge);
    paint(ImGuiCol_HeaderActive,highlight);paint(ImGuiCol_FrameBg,surface);paint(ImGuiCol_FrameBgHovered,edge);
    paint(ImGuiCol_PopupBg,rail);paint(ImGuiCol_Border,edge);paint(ImGuiCol_NavCursor,accentInk);
    paint(ImGuiCol_TextSelectedBg,tint(surface,accentInk,.28f));
    paint(ImGuiCol_TextLink,selectedText);paint(ImGuiCol_CheckMark,accentInk);
    paint(ImGuiCol_FrameBgActive,highlight);paint(ImGuiCol_Button,surface);
    paint(ImGuiCol_ButtonHovered,edge);paint(ImGuiCol_ButtonActive,highlight);
    paint(ImGuiCol_Separator,edge);paint(ImGuiCol_DragDropTarget,accentInk);
    paint(ImGuiCol_SliderGrab,accentInk);paint(ImGuiCol_SliderGrabActive,primaryHover);
    paint(ImGuiCol_ScrollbarBg,rail);paint(ImGuiCol_ScrollbarGrab,tint(surface,white,.25f));
    s.HoverDelayShort=.075f;s.HoverDelayNormal=.125f;
    paint(ImGuiCol_ScrollbarGrabHovered,muted);paint(ImGuiCol_ScrollbarGrabActive,accentInk);
}
void setTheme(const Theme& t) {
    auto next=Theme::parse(t.encode());
    savePreference(lib,"appearance.rvtheme",next.encode());
    theme=std::move(next);
    styleDirty=true;
}
std::vector<fs::path> fontRoots;
std::map<std::string,fs::path> installed;
std::string fontStart,activeFont;
void findFonts(){
#ifdef _WIN32
    wchar_t dir[MAX_PATH]{};
    if(auto n=GetWindowsDirectoryW(dir,MAX_PATH);n&&n<MAX_PATH)
        fontRoots.push_back(fs::path(dir)/"Fonts");
    if(auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);n&&n<MAX_PATH)
        fontRoots.push_back(fs::path(dir)/"Microsoft"/"Windows"/"Fonts");
#else
    fontRoots={"/usr/share/fonts","/usr/local/share/fonts"};
    if(auto home=std::getenv("HOME")){
        fontRoots.push_back(fs::path(home)/".local/share/fonts");
        fontRoots.push_back(fs::path(home)/".fonts");
    }
    if(auto data=std::getenv("XDG_DATA_HOME");data&&fs::path(data).is_absolute())
        fontRoots.push_back(fs::path(data)/"fonts");
#endif
    if(!fontRoots.empty())fontStart=fontRoots.front().u8string();
    for(const auto& f:faces){
#ifdef _WIN32
        if(!*f.windows)continue;
        for(auto& dir:fontRoots){
            auto file=dir/f.windows;
            if(installedFont(file,fontRoots)){installed[f.name]=file;break;}
        }
#else
        if(!*f.linuxFile)continue;
        const fs::path rel(f.linuxFile);
        for(auto& dir:fontRoots){
            for(auto prefix:{"truetype","","TTF","dejavu-sans-fonts","dejavu-sans-mono-fonts","liberation","liberation2","noto"}){
                for(auto part:{rel,rel.filename()}){
                    auto file=(dir/prefix/part).lexically_normal();
                    if(installedFont(file,fontRoots)){installed[f.name]=file;break;}
                }
                if(installed.count(f.name))break;
            }
            if(installed.count(f.name))break;
        }
#endif
    }
}
// Apply a requested family between frames, never while the atlas is in use.
// Retain the two bundled fonts and at most one optional font.
void activateFont(){
    const auto key=theme.font=="Custom"?theme.font+customFace:theme.font;
    if(key==activeFont)return;
    activeFont=key;
    auto atlas=ui::GetIO().Fonts;
    regular=fonts.at("Barlow");bold=baseBold;
    for(auto it=fonts.begin();it!=fonts.end();){
        if(it->first=="Barlow"){++it;continue;}
        atlas->RemoveFont(it->second);it=fonts.erase(it);
    }
    if(theme.font=="Barlow")return;
    try{
        auto file=theme.font=="Custom"?fs::u8path(customFace):installed.at(theme.font);
        require(installedFont(file,fontRoots),"Typeface unavailable");
        auto bytes=read(file,8u<<20);
        require(standaloneTTF(bytes),"Unsupported typeface");
        void* data=IM_ALLOC(bytes.size());
        SDL_memcpy(data,bytes.data(),bytes.size());
        auto face=atlas->AddFontFromMemoryTTF(data,int(bytes.size()),16);
        require(face,"Cannot load this typeface");
        if(!face->IsGlyphInFont('A')||!face->IsGlyphInFont('0')||!face->IsGlyphInFont('a')){
            atlas->RemoveFont(face);throw std::runtime_error("Requires Latin text");
        }
        fonts[theme.font]=regular=face;
        if(theme.font=="Custom")bold=regular;
    }catch(const std::exception&){notify("Typeface unavailable. Using Barlow.");}
}
void setup(){
    fonts["Barlow"]=regular;
    findFonts();
    try {
        if(plain(lib.home/"appearance.rvtheme"))theme=Theme::parse(read(lib.home/"appearance.rvtheme",4096));
    }catch(const std::exception& e){fail(e.what(),"Saved setting unavailable");}
    try {
        if(plain(lib.home/"browser.ini")){
            std::istringstream f(read(lib.home/"browser.ini",262144));
            for(std::string row;std::getline(f,row);){
                if(!row.empty()&&row.back()=='\r')row.pop_back();
                if(row=="list")browser.grid=false;
                if(row=="motion=0")reducedMotion=true;
                if(row=="contrast=1")contrast=true;
                if(row=="larger=1")largerText=true;
                if(row=="saver=1")saver=true;
                if(row=="toggle=0")doubleToggle=false;
                if(row.rfind("font_file=",0)==0&&row.size()<=2058)customFace=row.substr(10);
                if(row=="sort=1"||row=="sort=2")browser.sort=row.back()-'0';
                if(row=="enabled=1")onlyActive=true;
                if(row.rfind("category=",0)==0)category=row.substr(9);
                if(row.rfind("selected=",0)==0&&lib.items.count(row.substr(9)))selected=row.substr(9);
                if(row.rfind("star=",0)==0)browser.stars.insert(row.substr(5));
                if(row.rfind("slot=",0)==0)slot=row.substr(5);
            }
        }
    }catch(const std::exception& e){fail(e.what(),"Saved setting unavailable");}
    style();browser.rebuild(lib);reloadProfiles();
    if(!browser.categories.count(category))category.clear();
}
void saveState(){
    std::string text=std::string(browser.grid?"grid\n":"list\n")+"slot="+slot+"\n";
    text+="sort="+std::to_string(browser.sort)+"\nenabled="+(onlyActive?"1":"0")+"\n";
    text+="motion="+std::to_string(!reducedMotion)+"\ncontrast="+std::to_string(contrast)+"\n";
    text+="larger="+std::to_string(largerText)+"\nsaver="+std::to_string(saver)+"\ntoggle="+std::to_string(doubleToggle)+"\n";
    if(!customFace.empty()&&customFace.find_first_of("\r\n")==customFace.npos)text+="font_file="+customFace+"\n";
    if(category.find_first_of("\r\n")==category.npos)text+="category="+category+"\n";
    if(!selected.empty())text+="selected="+selected+"\n";
    for(auto& id:browser.stars)text+="star="+id+"\n";
    require(text.size()<=262144,"Browser preferences are full.");
    savePreference(lib,"browser.ini",text);
}
void reloadProfiles(){
    sets=profiles.list();
    if(std::none_of(sets.begin(),sets.end(),[&](auto& p){return p.name==slot;}))slot.clear();
}
std::string current()const{return lib.active.empty()?"Vanilla":slot.empty()?"Custom selection":slot;}
void activate(const std::string& name){
    auto selectedName=name;profiles.apply(selectedName);
    slot=lib.active.empty()?"":selectedName;reloadProfiles();saveState();
    browser.dirty=true;notify("Applied "+selectedName);
}
void favorite(const std::string& id){
    if(!browser.stars.erase(id)) browser.stars.insert(id);
    browser.dirty=true;saveState();
}
void toggle(const std::string& id){
    libraryJob(lib.enabled(id)?"Disabling package":"Enabling package",[id](Library& next){
        bool on=next.enabled(id);
        next.toggle(id);
        return std::string(on?"Disabled ":"Enabled ")+next.items.at(id).title;
    },[this]{slot.clear();browser.dirty=true;saveState();});
}
void clearFilters(){category.clear();onlyActive=false;search[0]=0;browser.dirty=reveal=true;}
void go(std::string tab){
    if(tab!=section) {
        // Clear the previous gallery hit state before routing keyboard input.
        overPreview=false;
        if(tab=="Library"||tab=="Favorites"){search[0]=0;browser.dirty=reveal=true;}
        else if(section=="Library"||section=="Favorites"){
            // A newly hidden grid must not keep launching thumbnail renders.
            gallery.retain({});
            warmedView.clear();warmed.clear();
            for(auto i=images.begin();i!=images.end();){
                if(i->first!=hero&&!i->second.id)i=images.erase(i);
                else ++i;
            }
        }
        section=std::move(tab);sectionAt=SDL_GetTicks();
        if(section=="Workshop"&&editingWrap){lib.load();wrapView.registryDirty=true;}
        if(section=="Workshop"&&project.empty())listProjects();
    }
}
void tooltip(const char* text) {
    if(ui::IsItemHovered(ImGuiHoveredFlags_DelayShort)){ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(9,6));ui::SetTooltip("%s",text);ui::PopStyleVar();}
}
void field(const char* id,const char* hint,char* buf,size_t len,float x,float y,float w){
    ui::SetCursorScreenPos(pt(x,y));ui::SetNextItemWidth(w*scale);
    ui::PushStyleVar(ImGuiStyleVar_FramePadding,pt(11,10));
    ui::InputTextWithHint(id,hint,buf,len);ui::PopStyleVar();
}
void openPath(const fs::path& path) {
    std::string url="file://";
#ifdef _WIN32
    url+="/";
#endif
    for(unsigned char c:fs::absolute(path).generic_u8string()){
        if(std::isalnum(c)||c=='/'||c==':'||c=='-'||c=='_'||c=='.')url+=char(c);
        else {const char* digits="0123456789ABCDEF";url+='%';url+=digits[c>>4];url+=digits[c&15];}
    }
    require(SDL_OpenURL(url.c_str()),"Could not open path.");
}
void openFolder(const fs::path& dir){require(plain(dir,true),"Folder unavailable.");openPath(dir);}
void setProject(const fs::path& dir){
    require(!job.valid()&&!staging.valid(),"Finish the current operation before switching projects.");
    require(plain(dir,true)&&plain(dir/"mod.ini"),"Choose the project folder containing mod.ini.");
    auto next=projectStamp(dir);project=dir;stamp=next;go("Workshop");
    log="Project opened. Validate to inspect its files and dependencies.";
}
std::string taskName,healthLog="Ready to check installed packages.";
void runJob(std::string name,std::function<std::string()> work) {
    require(!job.valid()&&!staging.valid(),"Wait for the current operation.");
    taskName=std::move(name);
    job=std::async(std::launch::async,[task=std::move(work)]{
        std::string result;
        result=task();
        SDL_Event ev{};ev.type=SDL_EVENT_USER;SDL_PushEvent(&ev);
        return result;
    });
}
void checkHealth(){
    go("Health");
    runJob("Check library",[library=lib]{
        auto issues=library.health();
        std::string result=issues.empty()?"No issues found.":std::to_string(issues.size())+(issues.size()==1?" issue":" issues");
        for(auto& row:issues)result+="\n\n"+row;
        auto file=library.home.parent_path()/"mods.log";
        if(plain(file)){
            try{
                auto last=read(file,1024*1024);
                if(last.rfind("ERROR ",0)==0||last.rfind("SKIP ",0)==0||last.find("\nSKIP ")!=last.npos||last.find("\nERROR ")!=last.npos)
                    result+="\n\nPrevious launch (may already be resolved)\n"+median::modProblem(last);
            }catch(const std::exception& e){result+="\n\nCould not read previous launch log: "+std::string(e.what());}
        }
        return result;
    });
}
#include "Palette.inl"
