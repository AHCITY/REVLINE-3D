Browser browser;
Profiles profiles{lib};
std::vector<Profile> sets;
Theme theme;
std::string section="Library",slot,log="Ready",kind="hud",stamp;
fs::path project;
char title[64]{},projectId[65]{},find[128]{};
int command=0;
bool focusFind=false,requestFind=false;
std::future<std::string> job;
std::map<std::string,ImFont*> fonts;

static ImU32 color(const std::string& hex) {
    auto v=std::stoul(hex,nullptr,16);
    return IM_COL32((v>>16)&255,(v>>8)&255,v&255,255);
}
void style(){
    const auto light=theme.light;
    bg=color(theme.background);mint=color(theme.accent);
    rail=color(light?"FFFFFF":"171C23");surface=color(light?"E2E8F0":"202730");
    highlight=color(light?"C9DFE0":"213D3C");edge=color(light?"CCD5DF":"323C49");
    white=color(light?"12212C":"F1F4F7");muted=color(light?"46596C":"ACB8C6");
    amber=color(light?"8E3900":"FFBC7C");
    auto& s=ui::GetStyle();
    s.WindowPadding={0,0};s.WindowBorderSize=0;s.ScrollbarSize=9;s.ScrollbarRounding=5;
    s.FrameRounding=5;s.PopupRounding=7;s.FramePadding={8,7};s.ItemSpacing={0,0};s.PopupBorderSize=1;
    auto paint=[&](ImGuiCol col,ImU32 tone){s.Colors[col]=ui::ColorConvertU32ToFloat4(tone);};
    paint(ImGuiCol_Text,white);paint(ImGuiCol_TextDisabled,muted);
    paint(ImGuiCol_WindowBg,bg);paint(ImGuiCol_Header,highlight);paint(ImGuiCol_HeaderHovered,edge);
    paint(ImGuiCol_HeaderActive,highlight);paint(ImGuiCol_FrameBg,surface);paint(ImGuiCol_FrameBgHovered,edge);
    paint(ImGuiCol_PopupBg,rail);paint(ImGuiCol_Border,edge);paint(ImGuiCol_NavCursor,mint);
    paint(ImGuiCol_ScrollbarBg,rail);paint(ImGuiCol_ScrollbarGrab,edge);
    paint(ImGuiCol_ScrollbarGrabHovered,muted);paint(ImGuiCol_ScrollbarGrabActive,mint);
}
void setTheme(const Theme& t) {
    theme=Theme::parse(t.encode());
    savePreference(lib,"appearance.rvtheme",theme.encode());
}
void setup(){
    fonts["Barlow"]=regular;
    auto family=[&](std::string name,const fs::path& file) {
        if(!plain(file))return;
        try {
            auto bytes=read(file,8<<20);
            auto ptr=IM_ALLOC(bytes.size());SDL_memcpy(ptr,bytes.data(),bytes.size());
            if(auto f=ui::GetIO().Fonts->AddFontFromMemoryTTF(ptr,int(bytes.size()),16))fonts[name]=f;
        }catch(const std::exception&){}
    };
#ifdef _WIN32
    wchar_t dir[MAX_PATH]{};
    if(auto n=GetWindowsDirectoryW(dir,MAX_PATH);n&&n<MAX_PATH){
        auto path=fs::path(dir)/"Fonts";
        family("System",path/"segoeui.ttf");family("Mono",path/"consola.ttf");
    }
#else
    for(auto dir:{"/usr/share/fonts/truetype/dejavu","/usr/share/fonts/dejavu","/usr/share/fonts/TTF","/usr/share/fonts/dejavu-sans-fonts","/usr/share/fonts/dejavu-sans-mono-fonts"}) {
        if(!fonts.count("System"))family("System",fs::path(dir)/"DejaVuSans.ttf");
        if(!fonts.count("Mono"))family("Mono",fs::path(dir)/"DejaVuSansMono.ttf");
    }
#endif
    try {
        if(plain(lib.home/"appearance.rvtheme"))theme=Theme::parse(read(lib.home/"appearance.rvtheme",4096));
        if(plain(lib.home/"browser.ini")){
            std::istringstream f(read(lib.home/"browser.ini",262144));
            for(std::string row;std::getline(f,row);){
                if(row=="list")browser.grid=false;
                if(row.rfind("star=",0)==0)browser.stars.insert(row.substr(5));
                if(row.rfind("slot=",0)==0)slot=row.substr(5);
            }
        }
    }catch(const std::exception& e){notify(e.what());}
    style();browser.rebuild(lib);reloadProfiles();
}
void saveState(){
    std::string text=std::string(browser.grid?"grid\n":"list\n")+"slot="+slot+"\n";
    for(auto& id:browser.stars)text+="star="+id+"\n";
    savePreference(lib,"browser.ini",text);
}
void reloadProfiles(){
    sets=profiles.list();
    if(std::none_of(sets.begin(),sets.end(),[&](auto& p){return p.name==slot&&p.problem.empty()&&p.ids==lib.active;}))slot.clear();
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
    bool on=lib.enabled(id);lib.toggle(id);slot.clear();browser.dirty=true;saveState();
    notify(std::string(on?"Disabled ":"Enabled ")+lib.items.at(id).title);
}
void clearFilters(){category.clear();onlyActive=false;search[0]=0;browser.dirty=reveal=true;}
void go(std::string tab){
    if(tab!=section) {section=std::move(tab);clearFilters();}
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
    auto next=projectStamp(dir);project=dir;stamp=next;go("Workshop");log="Project opened. Validate to inspect assets and budgets.";
}
void runJob(std::function<std::string()> work) {
    require(!job.valid()&&!staging.valid(),"Wait for the current operation.");
    job=std::async(std::launch::async,[task=std::move(work)]{
        std::string result;
        try{result=task();}catch(const std::exception& e){result=e.what();}
        SDL_Event ev{};ev.type=SDL_EVENT_USER;SDL_PushEvent(&ev);
        return result;
    });
}
void checkHealth(){
    go("Health");
    runJob([library=lib]{
        auto issues=library.health();
        std::string result=issues.empty()?"No issues found.":std::to_string(issues.size())+" issues";
        for(auto& row:issues)result+="\n\n"+row;
        return result;
    });
}
void palette(float width,float height){
    if(requestFind||ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_K,ImGuiInputFlags_RouteGlobal)){
        ui::OpenPopup("Commands");requestFind=false;focusFind=true;command=0;find[0]=0;
    }
    ui::SetNextWindowPos(pt((width-566)/2,height*.15f));
    ui::SetNextWindowSize(pt(566,std::min(420.f,height*.72f)));
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(17,17));
    std::function<void()> execute;
    if(ui::BeginPopup("Commands",ImGuiWindowFlags_NoScrollbar)){
        bool resetScroll=focusFind;
        if(focusFind){ui::SetKeyboardFocusHere();focusFind=false;}
        if(ui::IsKeyPressed(ImGuiKey_Escape,false))ui::CloseCurrentPopup();
        ui::SetNextItemWidth(-1);
        bool changed=ui::InputTextWithHint("##command","Find content, profiles or actions",find,sizeof find);
        if(changed)command=0;
        auto q=lower(find);
        using Choice=std::pair<std::string,std::function<void()>>;
        std::vector<Choice> choices;
        auto add=[&](std::string title,std::function<void()> fn){
            if(lower(title).find(q)!=std::string::npos)choices.emplace_back(title,std::move(fn));
        };
        add("Launch Revline",[&]{lib.launch(false,slot);});add("Play stock",[&]{lib.launch(true);});
        add("Install files",[&]{pick(false);});add("Check library",[&]{checkHealth();});
        for(auto tab:theme.tabs)add("Go to   /   "+tab,[this,tab]{go(tab);});
        for(auto& p:sets)add("Apply profile   /   "+p.name,[this,n=p.name]{activate(n);});
        for(auto& [id,keywords]:browser.index){
            auto& p=lib.items.at(id);
            if(keywords.find(q)!=std::string::npos){
                choices.emplace_back(p.kind+"   /   "+p.title+"   /   "+id,[this,id]{go("Library");clearFilters();choose(id);});
            }
            add((lib.enabled(id)?"Disable   /   ":"Enable   /   ")+p.title+"   /   "+id,[this,id]{toggle(id);});
        }
        int prev=command;
        if(ui::IsKeyPressed(ImGuiKey_UpArrow))--command;
        if(ui::IsKeyPressed(ImGuiKey_DownArrow))++command;
        command=std::clamp(command,0,std::max(0,int(choices.size())-1));
        if(!choices.empty()&&ui::IsKeyPressed(ImGuiKey_Enter,false))execute=choices[command].second;
        ui::Dummy(pt(1,12));ui::BeginChild("results");
        if(choices.empty())ui::TextUnformatted("No matches");
        if(command!=prev||changed||resetScroll)ui::SetScrollFromPosY((command+.5f)*34*scale,.5f);
        ImGuiListClipper clip;clip.Begin(int(choices.size()),34*scale);
        while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i){
            ui::PushID(i);auto p=ui::GetCursorScreenPos();
            if(ui::Selectable("##pick",i==command,0,pt(0,34)))execute=choices[i].second;
            label(p.x/scale+10,p.y/scale+8,choices[i].first,16,i==command?mint:white,false,484);
            ui::PopID();
        }
        ui::EndChild();
        if(execute)ui::CloseCurrentPopup();
        ui::EndPopup();
    }
    ui::PopStyleVar();
    if(execute)execute();
}
