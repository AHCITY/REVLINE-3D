void profilePage(float x,float w,float h) {
    label(x,88,"Profiles",28,white,true);
    if(action("import",x+w-243,84,104,36,"Import","download"))pick(false,"@profile");
    if(action("snapshot",x+w-131,84,131,36,"Restore point","archive")) {
        auto name=profiles.snapshot();reloadProfiles();notify("Saved "+name);
    }
    label(x,138,std::to_string(lib.active.size())+" enabled    /    "+current(),16,muted);
    field("##name","New profile name",title,sizeof title,x,174,w-194);
    if(action("save",x+w-184,174,184,36,"Save current selection","device_floppy",mint,bg)){
        auto name=profiles.save(title);title[0]=0;reloadProfiles();activate(name);
    }
    ui::SetCursorScreenPos(pt(x,234));
    ui::BeginChild("sets",pt(w,h-284));
    std::string apply,remove,exportName;
    ImGuiListClipper clip;
    clip.Begin(int(sets.size()),81*scale);
    while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i) {
        auto& p=sets[i];
        auto y=ui::GetCursorScreenPos().y/scale;
        ui::PushID(i);
        rect(x,y,w-14,72,p.name==current()?highlight:surface,6);
        image(icons.at(p.restore?"archive":p.builtin?"package":"stack_2"),x+16,y+23,24,24,p.name==current()?mint:muted);
        label(x+56,y+12,p.name,18,white,true,w-300);
        std::string list;
        for(auto& id:p.ids) list+=(list.empty()?"":", ")+id;
        label(x+56,y+40,p.problem.empty()?(list.empty()?"Original game":list):p.problem,14,p.problem.empty()?muted:amber,false,w-300);
        if(ui::IsMouseHoveringRect(pt(x,y),pt(x+w-250,y+70)))ui::SetTooltip("%s",p.problem.empty()?list.c_str():p.problem.c_str());
        if(!p.builtin){
            if(action("export",x+w-108,y+18,35,35,"","external_link",rail,muted))exportName=p.name;
            tooltip("Export to Manager / Exports");
            if(action("remove",x+w-65,y+18,35,35,"","trash",rail,muted))remove=p.name;
            tooltip("Archive profile");
        }
        if(action("apply",x+w-218,y+18,102,35,p.restore?"Restore":"Apply","",rail,mint))apply=p.name;
        ui::SetCursorScreenPos(pt(x,y));ui::Dummy(pt(1,81));ui::PopID();
    }
    ui::EndChild();
    if(!apply.empty())activate(apply);
    if(!remove.empty()&&confirm("Archive "+remove+"?")){profiles.remove(remove);reloadProfiles();saveState();}
    if(!exportName.empty()){auto file=profiles.exportFile(exportName);notify("Exported "+file.filename().u8string());openFolder(file.parent_path());}
}

void appearance(float x,float w,float h){
    label(x,88,"Appearance",28,white,true);
    if(action("reset",x+w-353,85,118,34,"Reset","refresh"))setTheme(Theme{});
    if(action("import",x+w-226,85,108,34,"Import","download"))pick(false,"@theme");
    if(action("export",x+w-109,85,109,34,"Export","external_link")) {
        auto dir=lib.home/"Exports";fs::create_directory(dir);require(plain(dir,true),"Invalid Exports folder");
        auto out=dir/("Appearance-"+std::to_string(SDL_GetTicksNS())+".rvtheme");
        require(!fs::exists(out),"Theme exists.");write(out,theme.encode());openFolder(dir);
    }
    float mid=x+w*.58f,tw=w*.55f;
    Theme t=theme;
    label(x,150,"Palette",18,white,true);
    for(int i=0;i<2;++i){
        if(action(i?"Light":"Dark",x+i*(tw/2+3),184,tw/2-3,37,i?"Light":"Dark","",i==int(t.light)?highlight:surface,i==int(t.light)?mint:muted)){
            t.light=i;t.accent=i?"006756":"65E7C3";t.background=i?"F1F4F8":"101419";
        }
    }
    const char* tones[][5]={{"65E7C3","7DBFFF","BAAEFF","FFB271","FF9CA8"},{"006756","1754AB","6236AB","934014","9B2446"}};
    for(int i=0;i<5;++i){
        auto v=tones[int(t.light)][i];
        ui::PushID(i);
        if(action("swatch",x+i*(tw+6)/5,235,(tw+6)/5-6,29,"",v==t.accent?"check":"",color(v),bg))t.accent=v;
        ui::PopID();
    }
    label(x,290,"Interface",18,white,true);
    if(action("font",x,322,tw,36,"Typeface     /     "+t.font))t.font=t.font=="Barlow"?"System":t.font=="System"?"Mono":"Barlow";
    if(action("density",x,366,tw,36,t.compact?"Compact rows":"Comfortable rows","list"))t.compact=!t.compact;
    if(action("width",x,410,tw,36,t.wide?"Wide inspector":"Standard inspector","layout_grid"))t.wide=!t.wide;
    if(action("side",x,454,tw,36,t.flip?"Navigation on right":"Navigation on left","menu_2"))t.flip=!t.flip;
    label(mid,150,"Navigation",18,white,true);
    for(int i=0;i<int(t.tabs.size());++i) {
        float y=184+i*51;ui::PushID(i);
        rect(mid,y,x+w-mid,44,surface,5);
        label(mid+14,y+14,t.tabs[i],16,white,true);
        if(i>0&&action("up",x+w-80,y+4,35,36,"","arrow_up",surface,muted))std::swap(t.tabs[i-1],t.tabs[i]);
        if(i<5&&action("down",x+w-40,y+4,35,36,"","arrow_down",surface,muted))std::swap(t.tabs[i+1],t.tabs[i]);
        ui::PopID();
    }
    if(t.encode()!=theme.encode())setTheme(t);
}

void report(float x,float y,float w,float h) {
    rect(x,y,w,h,rail,6);
    ui::SetCursorScreenPos(pt(x+18,y+15));
    ui::BeginChild("log",pt(w-34,h-30));
    ui::PushTextWrapPos((w-55)*scale);
    ui::TextUnformatted(job.valid()?"Working...":log.c_str());
    ui::PopTextWrapPos();ui::EndChild();
}
void tools(float x,float w,float h){
    bool health=section=="Health";
    label(x,88,health?"Library health":"Workshop",28,white,true);
    if(health){
        if(action("scan",x+w-175,84,175,38,"Check library","circle_check",mint,bg))checkHealth();
        if(action("refresh",x+w-310,84,124,38,"Refresh","refresh")){lib.load();refresh();notify("Library refreshed");}
        label(x,147,"Checks manifests, assets, dependencies and the enabled selection.",16,muted,false,w);
        report(x,185,w,h-243);
        return;
    }
    if(action("docs",x+w-176,86,176,35,"Modding guide","external_link")) {
        auto path=lib.game.parent_path()/"Modding.md";
        require(plain(path),"See Modding.md in the source or portable build.");openPath(path);
    }
    if(action("projects",x+w-311,86,126,35,"Projects","folder_plus"))openFolder(projectRoot(lib));
    field("##id","New project ID",projectId,sizeof projectId,x,155,w-370);
    if(action("type",x+w-356,155,144,36,kind=="hud"?"Instruments":kind=="physics"?"Physics":"Highway","stack_2"))
        kind=kind=="hud"?"physics":kind=="physics"?"route":"hud";
    if(action("create",x+w-200,155,200,36,"Create project","plus",mint,bg)){
        setProject(createProject(lib,projectId,kind));projectId[0]=0;openFolder(project);
    }
    if(action("directory",x,222,145,35,"Open project","folder_plus"))pick(true,"@project");
    label(x+165,231,project.empty()?"Choose a project folder":project.u8string(),15,muted,false,w-175);
    if(!project.empty()) {
        if(action("validate",x,274,130,36,"Validate","check"))runJob([library=lib,path=project]{return validateProject(library,path);});
        if(action("zip",x+140,274,135,36,"Export ZIP","archive"))runJob([library=lib,path=project]{return "Exported   "+exportProject(library,path).u8string();});
        if(action("test",x+285,274,176,36,"Install for testing","download"))install({project.u8string()},{});
        if(action("edit",x+471,274,134,36,"Edit files","external_link"))openFolder(project);
    }
    report(x,332,w,h-386);
}
