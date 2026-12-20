void profilePage(float x,float w,float h) {
    label(x,88,"Profiles",28,white,true);
    if(action("import",x+w-243,84,104,36,"Import","download"))pick(false,"@profile");
    if(action("snapshot",x+w-131,84,131,36,"Restore point","archive")) {
        auto name=profiles.snapshot();reloadProfiles();notify("Saved "+name);
    }
    label(x,138,std::to_string(lib.active.size())+" enabled    /    "+current(),16,muted);
    field("##name","New profile name",title,sizeof title,x,174,w-194);
    if(action("save",x+w-184,174,184,36,"Save current selection","device_floppy",accentInk,bg)){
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
        image(icons.at(p.restore?"archive":p.builtin?"package":"stack_2"),x+16,y+23,24,24,p.name==current()?accentInk:muted);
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
        if(action("apply",x+w-218,y+18,102,35,p.restore?"Restore":"Apply","",rail,accentInk))apply=p.name;
        ui::SetCursorScreenPos(pt(x,y));ui::Dummy(pt(1,81));ui::PopID();
    }
    ui::EndChild();
    if(!apply.empty())activate(apply);
    if(!remove.empty()&&confirm("Archive "+remove+"?")){profiles.remove(remove);reloadProfiles();saveState();}
    if(!exportName.empty()){auto file=profiles.exportFile(exportName);notify("Exported "+file.filename().u8string());openFolder(file.parent_path());}
}

void appearance(float x,float w,float h){
    // Lay out in logical pixels down to the 800x520 window, then bound line lengths.
    float full=std::min(w,1120.f);
    x+=(w-full)/2;w=full;
    const float spacing=std::clamp((h-566)*.068f,0.f,20.f);
    const float left=std::floor(w*.515f),rx=x+left+48,rw=w-left-48;
    const float top=145+spacing*.5f;
    auto dl=ui::GetWindowDrawList();
    label(x,87,"Appearance",28,white,true);
    if(action("reset",x+w-332,84,98,34,"Reset","refresh",bg,muted))setTheme(Theme{});
    if(action("import",x+w-226,84,108,34,"Import","download"))pick(false,"@theme");
    if(action("export",x+w-109,84,109,34,"Export","external_link")){
        auto dir=lib.home/"Exports";fs::create_directory(dir);require(plain(dir,true),"Invalid Exports folder");
        auto out=dir/("Appearance-"+std::to_string(SDL_GetTicksNS())+".rvtheme");
        require(!fs::exists(out),"Theme exists.");write(out,theme.encode());openFolder(dir);
    }
    Theme next=theme;
    label(x,top,"Color mode",18,white,true);
    float tile=(left-12)/2,ty=top+30,th=93+spacing;
    for(int i=0;i<2;++i){
        float px=x+i*(tile+12);
        bool on=i==int(theme.light);
        ui::SetCursorScreenPos(pt(px,ty));
        if(ui::InvisibleButton(i?"Light":"Dark",pt(tile,th),ImGuiButtonFlags_EnableNav))next.mode(i);
        bool hovered=ui::IsItemHovered();
        if(hovered)ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        // Miniature window previews use the selected hue in each mode.
        auto base=color(i?"FBFBFC":"141416"),panel=color(i?"E5E5EA":"2D2D31");
        auto tone=color(theme.accentFor(i));
        rect(px,ty,tile,th,on?highlight:surface,8);
        rect(px+7,ty+7,tile-14,th-44,base,4);
        rect(px+7,ty+7,23,th-44,panel,3);
        rect(px+15,ty+14,7,7,tone,2);
        rect(px+15,ty+28,7,7,tint(base,i?0xff000000:0xffffffff,.34f),2);
        rect(px+38,ty+14,tile*.31f,6,tint(base,i?0xff000000:0xffffffff,.63f),2);
        rect(px+tile-46,ty+13,30,9,tone,2);
        for(int n=0;n<3;++n)rect(px+38+n*(tile-48)/3,ty+28,(tile-60)/3,th-72,n?panel:tint(panel,tone,.42f),3);
        label(px+13,ty+th-26,i?"Light":"Dark",16,on?selectedText:white,true);
        if(on)image(icons.at("check"),px+tile-31,ty+th-28,18,18,accentInk);
        if(on||hovered||ui::IsItemFocused())dl->AddRect(pt(px+1,ty+1),pt(px+tile-1,ty+th-1),on?accentInk:muted,7*scale,0,1.5f*scale);
    }
    auto y=ty+th+20+spacing;
    std::string name="Custom";
    for(auto& a:accents)if(theme.accent==a.forMode(theme.light))name=a.name;
    label(x,y,"Accent",18,white,true);
    label(x+79,y+2,name+"   /   #"+theme.accent,15,muted);
    float gap=std::min(54.f,(left-36)/7);
    float yy=y+29;
    for(int i=0;i<7;++i){
        auto& a=accents[i];auto hex=a.forMode(theme.light);
        auto pos=pt(x+18+gap*i,yy+18);
        ui::SetCursorScreenPos(pt(x+gap*i,yy));
        if(ui::InvisibleButton(a.name,pt(36,36),ImGuiButtonFlags_EnableNav))next.selectAccent(hex);
        bool on=theme.accent==hex;
        if(ui::IsItemHovered())ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if(on||ui::IsItemHovered()||ui::IsItemFocused())dl->AddCircle(pos,17*scale,on?accentInk:muted,36,2*scale);
        dl->AddCircleFilled(pos,13*scale,color(hex),36);
        if(on)image(icons.at("check"),x+10+gap*i,yy+10,16,16,bg);
        tooltip(a.name);
    }
    if(action("custom",x+7*gap,yy,36,36,"","palette",surface,white)){
        auto c=ui::ColorConvertU32ToFloat4(accentInk);
        custom[0]=c.x;custom[1]=c.y;custom[2]=c.z;
        ui::OpenPopup("Custom accent");
    }
    tooltip("Custom color");
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(16,14));
    if(ui::BeginPopup("Custom accent")){
        ui::TextUnformatted("Custom accent"); ui::Dummy(pt(0,10));
        ui::SetNextItemWidth(233*scale);
        ui::ColorPicker3("##rgb",custom,ImGuiColorEditFlags_NoSidePreview|ImGuiColorEditFlags_DisplayHex|ImGuiColorEditFlags_NoOptions);
        auto rgb=Theme::hex(unsigned(custom[0]*255+.5f),unsigned(custom[1]*255+.5f),unsigned(custom[2]*255+.5f));
        auto adjusted=Theme::tone(rgb,theme.light);
        ui::Dummy(pt(0,8));ui::TextUnformatted(rgb==adjusted?"Preview":"Adjusted for contrast");
        ui::Dummy(pt(0,7));
        ui::PushStyleColor(ImGuiCol_Button,color(adjusted));ui::PushStyleColor(ImGuiCol_ButtonHovered,tint(color(adjusted),white,.12f));
        ui::PushStyleColor(ImGuiCol_Text,bg);
        if(ui::Button(("Apply    #"+adjusted).c_str(),pt(233,34))){next.selectAccent(adjusted);ui::CloseCurrentPopup();}
        ui::PopStyleColor(3);ui::EndPopup();
    }
    ui::PopStyleVar();
    auto group=[&](const char* key,float xx,float row,float span,const char* title,const Names& labels,int index){
        label(xx,row,title,16,white,true);
        float start=xx+span*.325f,part=(span*.675f)/labels.size();
        int result=index;ui::PushID(key);
        rect(start,row-10,part*labels.size(),36,rail,6);
        for(size_t i=0;i<labels.size();++i){
            bool on=int(i)==index;
            if(action(labels[i].c_str(),start+part*i+2,row-8,part-4,32,labels[i],"",on?highlight:rail,on?accentInk:muted))result=int(i);
        }
        ui::PopID();return result;
    };
    auto fy=yy+68+spacing;
    Names families{"Barlow"};
    for(auto family:{"System","Mono"})if(fonts.count(family)||theme.font==family)families.emplace_back(family);
    int fi=0;
    for(size_t i=0;i<families.size();++i)if(families[i]==theme.font)fi=int(i);
    if(auto n=group("typeface",x,fy,left,"Typeface",families,fi);n!=fi)next.font=families[n];
    next.compact=group("spacing",x,fy+49+spacing*.6f,left,"Density",{"Standard","Compact"},theme.compact);
    if(!fonts.count(theme.font))label(x,fy+91+spacing*.6f,"Using Barlow on this computer",14,muted);
    float step=40+spacing*.65f;
    label(rx,top,"Layout",18,white,true);
    next.flip=group("rail",rx,top+42,rw,"Sidebar",{"Left","Right"},theme.flip);
    next.wide=group("inspector",rx,top+42+step+5,rw,"Details",{"Standard","Wide"},theme.wide);
    auto ny=top+126+spacing*1.25f;
    label(rx,ny,"Sidebar order",18,white,true);
    static const char* arrows[]={"arrow_up","arrow_down"};
    for(int i=0;i<6;++i) {
        float row=ny+30+step*i;ui::PushID(i);
        label(rx+2,row+8,theme.tabs[i],16,white);
        for(int j=0;j<2;++j){
            int target=i+(j?1:-1);
            if(target<0||target>5)continue;
            if(action(arrows[j],rx+rw-72+j*38,row,34,32,"",arrows[j],bg,muted))std::swap(next.tabs[i],next.tabs[target]);
            tooltip(j?"Move down":"Move up");
        }
        if(i!=5)rect(rx,row+step-4,rw,1,surface);
        ui::PopID();
    }
    if(next.encode()!=theme.encode())setTheme(next);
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
        if(action("scan",x+w-175,84,175,38,"Check library","circle_check",accentInk,bg))checkHealth();
        if(action("refresh",x+w-310,84,124,38,"Refresh","refresh")){lib.load();refresh();notify("Library refreshed");}
        label(x,147,"Checks manifests, assets, dependencies and the enabled selection.",16,muted,false,w);
        if(action("archive-selection",x+w-513,84,193,38,"Archive selection","archive")&&
           confirm("Back up enabled.txt to Archive and disable all mods? Installed packages and profiles stay in place.")){
            auto file=lib.archiveSelection();slot.clear();refresh();saveState();
            log="Selection reset. Backup saved to "+file.u8string();
        }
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
    if(action("create",x+w-200,155,200,36,"Create project","plus",accentInk,bg)){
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
