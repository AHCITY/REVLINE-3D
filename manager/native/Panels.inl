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
    if(!remove.empty())confirm("Archive profile?","Move "+remove+" to Archive? Your installed files stay in place.","Archive",[this,remove]{
        profiles.remove(remove);reloadProfiles();saveState();
    });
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
    if(showPreferences){
        label(x,87,"Preferences",28,white,true);
        if(action("back",x+w-155,84,155,34,"Appearance","chevron_left"))showPreferences=false;
        const float gap=std::clamp((h-212)/5.f,65.f,86.f);
        float y=top;
        auto toggle=[&](const char* id,const char* name,const char* hint,bool& value){
            rect(x,y,w,gap-6,rail,7);
            label(x+16,y+10,name,17,white,true,w-155);
            label(x+16,y+32,hint,15,muted,false,w-155);
            if(action(id,x+w-113,y+(gap-38)/2,96,32,value?"On":"Off",value?"check":"",value?highlight:surface,value?accentInk:muted)){
                value=!value;styleDirty=true;saveState();
            }
            y+=gap;
        };
        toggle("text","Larger text","Increase the size of labels and package details.",largerText);
        toggle("contrast","Higher contrast","Strengthen secondary text, dividers and control outlines.",contrast);
        toggle("motion","Reduce motion","Skip transitions and keep loading indicators still.",reducedMotion);
        toggle("saver","Lightweight previews","Use smaller thumbnails. Full-size gallery images stay available.",saver);
        toggle("double","Double-click to enable","Allow double-clicking a package to toggle it on or off.",doubleToggle);
        label(x,y+8,"Preferences stay on this computer when sharing a theme.",15,muted,false,w);
        return;
    }
    label(x,87,"Appearance",28,white,true);
    if(action("preferences",x+174,84,148,34,"Preferences","settings",rail,accentInk))showPreferences=true;
    if(action("wall",x+330,84,112,34,"Wallpaper","",surface,accentInk))ui::OpenPopup("Wallpaper");
    bool chooseWall=false,resetWall=false,saveOpacity=false;
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(18,16));
    ui::PushStyleVar(ImGuiStyleVar_ItemSpacing,pt(10,9));
    if(ui::BeginPopup("Wallpaper")){
        ui::TextUnformatted("Workspace wallpaper");
        ui::Separator();
        ui::TextDisabled("PNG / JPEG / WebP / GIF / BMP");
        chooseWall=ui::Button(wallpaper.id?"Change image":"Choose image",pt(190,36));ui::SameLine();
        ui::BeginDisabled(!wallpaper.id);
        resetWall=ui::Button("Reset",pt(100,36));
        ui::Separator();
        ui::SetNextItemWidth(300*scale);
        if(ui::SliderInt("##wallpaper",&opacity,0,100,"Image strength   %d%%"))styleDirty=true;
        saveOpacity=ui::IsItemDeactivatedAfterEdit();
        ui::SetNextItemWidth(300*scale);
        ui::SliderInt("##panels",&panelOpacity,0,100,"Panel opacity   %d%%");
        bool saveStyle=ui::IsItemDeactivatedAfterEdit();
        if(ui::Checkbox("Custom text color",&useWallText))saveStyle=styleDirty=true;
        if(useWallText){
            ui::SetNextItemWidth(300*scale);
            if(ui::ColorEdit3("##wallInk",wallText,ImGuiColorEditFlags_DisplayHex))styleDirty=true;
            saveStyle|=ui::IsItemDeactivatedAfterEdit();
            ui::TextDisabled("Color adapts for contrast.");
        }
        ui::EndDisabled();
        if(saveStyle)localAsset("wall-style",std::to_string(panelOpacity)+" "+std::to_string(useWallText)+" "+
            std::to_string(wallText[0])+" "+std::to_string(wallText[1])+" "+std::to_string(wallText[2]));
        if(chooseWall||resetWall)ui::CloseCurrentPopup();
        ui::EndPopup();
    }
    ui::PopStyleVar(2);
    if(saveOpacity)localAsset("opacity",std::to_string(opacity));
    if(chooseWall)pick(false,"@wall");
    if(resetWall){
        fs::remove(lib.home/"wallpaper.img");fs::remove(lib.home/"opacity");opacity=35;
        if(wallpaper.id)glDeleteTextures(1,&wallpaper.id);
        wallpaper.id=0;panelOpacity=78;useWallText=false;styleDirty=true;fs::remove(lib.home/"wall-style");
    }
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
    label(x,fy,"Typeface",16,white,true);
    float fx=x+left*.325f,fw=left*.675f;
    auto family=theme.font;
    if(family=="Custom"&&!customFace.empty())family=fs::u8path(customFace).stem().u8string();
    if(action("font-family",fx,fy-9,fw-44,34,family,"",rail,selectedText))ui::OpenPopup("Typeface");
    tooltip("Choose an installed typeface");
    if(action("custom-ttf",fx+fw-37,fy-9,37,34,"","folder_plus",surface,accentInk))pick(false,"@font");
    tooltip("Choose a custom .ttf in a trusted system or user Fonts folder");
    ui::SetNextWindowSizeConstraints(pt(fw,0),pt(std::max(344.f,fw),310));
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(12,10));
    if(ui::BeginPopup("Typeface")){
        auto entry=[&](const std::string& name){
            if(ui::Selectable(name.c_str(),theme.font==name,0,pt(0,27)))next.font=name;
            if(ui::IsWindowAppearing()&&theme.font==name)ui::SetItemDefaultFocus();
        };
        entry("Barlow");
        if(!customFace.empty())entry("Custom");
        for(auto& face:faces)if(installed.count(face.name))entry(face.name);
        ui::EndPopup();
    }
    ui::PopStyleVar();
    next.compact=group("spacing",x,fy+49+spacing*.6f,left,"Density",{"Standard","Compact"},theme.compact);
    if(!fonts.count(theme.font))label(x,fy+91+spacing*.6f,"Using Barlow on this computer",14,muted);
    else if(fy+112+spacing*.6f<h-38)label(x,fy+91+spacing*.6f,"Preview    REVLINE   /   ABC abc   0123456789",16,white,false,left);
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
    if(section=="Workshop"&&editingWrap){liveryPage(x,w,h);return;}
    bool health=section=="Health";
    const auto& text=health?healthLog:log;
    rect(x,y,w,h,rail,7);
    label(x+18,y+14,health?"Results":"Output",17,white,true);
    if(action("copy",x+w-147,y+7,67,30,"Copy","",rail,muted)){
        require(SDL_SetClipboardText(text.c_str()),"Could not copy the report.");notify("Report copied");
    }
    if(action("clear",x+w-79,y+7,67,30,"Clear","",rail,muted))(health?healthLog:log).clear();
    rect(x+17,y+44,w-34,1,edge);
    if(job.valid()&&(taskName=="Check library")==health){
        spinner(x+28,y+70,8,accentInk);label(x+50,y+61,taskName+"…",16,white);return;
    }
    ui::SetCursorScreenPos(pt(x+18,y+57));
    ui::BeginChild(health?"health-log":"workshop-log",pt(w-34,h-66));
    ui::PushTextWrapPos((w-55)*scale);
    ui::TextUnformatted(text.empty()?"No messages":text.c_str());
    ui::PopTextWrapPos();ui::EndChild();
}

#include "LiveryEditor.inl"
void tools(float x,float w,float h){
    if(section=="Workshop"&&editingWrap){liveryPage(x,w,h);return;}
    bool health=section=="Health";
    if(health)label(x,88,"Library health",28,white,true);
    else if(action("mod-desk",x,86,152,35,"Mod Workshop","code",accentInk,bg)){desk=Desk::Start;return;}
    if(health){
        if(action("scan",x+w-175,84,175,38,"Check library","circle_check",accentInk,bg))checkHealth();
        if(action("refresh",x+w-310,84,124,38,"Refresh","refresh")){lib.load();refresh();notify("Library refreshed");}
        label(x,147,"Checks manifests, assets, dependencies and the enabled selection.",16,muted,false,w);
        if(action("archive-selection",x+w-513,84,193,38,"Archive selection","archive"))
            confirm("Reset selection?","Back up enabled.txt to Archive and disable all mods? Packages and profiles stay in place.","Reset",[this]{
                auto file=lib.archiveSelection();slot.clear();refresh();saveState();
                healthLog="Selection reset. Backup saved to "+file.u8string();
            });
        report(x,185,w,h-243);
        return;
    }
    float toolbar=86.f;
    if(action("open-livery",x+w-620,toolbar,132,35,"Livery Editor","palette")){
        lib.load();wrapView.open(lib);editingWrap=true;return;
    }
    if(action("patch-update",x+w-480,toolbar,132,35,"Patch Update","download"))pick(false,"@patch");
    if(action("docs",x+w-110,toolbar,110,35,"Guide","external_link")) {
        auto path=lib.game.parent_path()/"Modding.md";
        require(plain(path),"See Modding.md in the source or portable build.");openPath(path);
    }
    if(action("projects",x+w-224,toolbar,106,35,"Projects","folder_plus"))openFolder(projectRoot(lib));
    if(action("exports",x+w-340,toolbar,108,35,"Exports","archive")){
        auto out=lib.home/"Exports";fs::create_directory(out);openFolder(out);
    }
    const bool working=job.valid()||staging.valid();
    if(project.empty()){
        if(kind!="music"){
        label(x,153,"New project",19,white,true);
        label(x+136,155,"Use a unique ID such as studio.coast",16,muted);
        field("##id","Project ID",projectId,sizeof projectId,x,187,w-195);
        if(action("create",x+w-184,187,184,36,"Create project","plus",accentInk,bg)){
            require(!working,"Wait for the current job to finish.");
            setProject(createProject(lib,projectId,kind));projectId[0]=0;
            notify("Project created");return;
        }
        }
        struct Template {const char *id,*name,*compact,*icon,*description;};
        static const Template templates[]={
            {"hud","Instruments","HUD","settings","Shift colors, a smaller dial and a district label."},
            {"vehicle","Vehicle","Vehicle","car","A touring coupe with custom trim, lamps and a matching traffic model."},
            {"physics","Handling","Handling","tool","Softer steering and firmer brakes for Sport handling."},
            {"route","Highway","Highway","road","A two-district highway with an evening shower."},
            {"environment","Environment","Scenery","photo","A blue-hour sky and cool asphalt."},
            {"performance","Performance","FPS","settings","A 60 FPS cap and balanced view distance."},
            {"music","Music","Music","archive","MP3, WAV, OGG Vorbis or FLAC. Up to six minutes. Restart the game after changes."}
        };
        constexpr int count=IM_ARRAYSIZE(templates);
        auto span=(w-8*(count-1))/count;
        for(int i=0;i<count;++i){
            auto& t=templates[i];bool on=kind==t.id;
            if(action(t.id,x+i*(span+8),240,span,38,span<115?t.compact:t.name,span<142?"":t.icon,
                      on?highlight:surface,on?accentInk:white))kind=t.id;
        }
        for(auto& t:templates)if(kind==t.id)label(x,294,t.description,16,muted,false,w);
        if(kind=="music"){
            label(x,153,plain(lib.home/"menu.pcm")?"Custom music   /   All modes":"Music   /   Game default",19,white,true);
            if(action("soundtrack",x,187,158,36,"Import","download",accentInk,bg))pick(false,"@music");
            if(action("restore-track",x+168,187,130,36,"Reset","refresh")){
                fs::remove(lib.home/"menu.pcm");notify("Default music restored. Restart the game.");
            }
            return;
        }
        if(action("directory",x,336,163,36,"Open project","folder_plus"))pick(true,"@project");
        label(x+183,345,"Choose an existing folder containing mod.ini",16,muted,false,w-340);
        if(action("scan-projects",x+w-123,336,123,36,"Refresh","refresh"))listProjects();
        if(projects.empty()){
            label(x,416,"No local projects yet",18,white,true);
            label(x,448,"New projects appear here. Creating a project leaves your installed mods untouched.",16,muted,false,w);
        }else{
            label(x,401,"Local projects",18,white,true);
            ui::SetCursorScreenPos(pt(x,438));ui::BeginChild("projects",pt(w,h-488));
            std::string open;
            ImGuiListClipper rows;rows.Begin(int(projects.size()),48*scale);
            while(rows.Step())for(int i=rows.DisplayStart;i<rows.DisplayEnd;++i){
                auto y=ui::GetCursorScreenPos().y/scale;
                ui::PushID(i);
                if(ui::InvisibleButton("project",pt(w-14,48),ImGuiButtonFlags_EnableNav))open=projects[i];
                auto m=feedback(ui::IsItemHovered(),ui::IsItemActive());
                if(ui::IsItemHovered())ui::SetMouseCursor(ImGuiMouseCursor_Hand);
                rect(x,y,w-14,44,tint(rail,edge,m.hover),5);
                if(ui::IsItemFocused()&&ui::GetIO().NavVisible)rect(x,y+5,3,34,accentInk);
                image(icons.at("code"),x+13,y+12,19,19,accentInk);
                label(x+45,y+12,projects[i],17,white,true,w-110);
                image(icons.at("chevron_right"),x+w-51,y+12,19,19,muted);
                ui::PopID();
            }
            ui::EndChild();
            if(!open.empty())setProject(projectRoot(lib)/fs::u8path(open));
        }
    }else{
        label(x,157,project.filename().u8string(),21,white,true,w-380);
        if(action("directory",x+w-302,166,148,35,"Open project","folder_plus"))pick(true,"@project");
        if(action("close-project",x+w-143,166,143,35,"Close project","x")){
            require(!working,"Wait for the current job to finish.");
            project.clear();stamp.clear();log="Ready";listProjects();return;
        }
        label(x,196,project.u8string(),16,muted,false,w);
        if(ui::IsMouseHoveringRect(pt(x,195),pt(x+w,218)))ui::SetTooltip("%s",project.u8string().c_str());
        if(action("validate",x,240,136,38,"Validate","circle_check",accentInk,bg))
            runJob("Validation",[library=lib,path=project]{return validateProject(library,path);});
        if(action("zip",x+146,240,133,38,"Export ZIP","archive"))
            runJob("ZIP export",[library=lib,path=project]{return "Exported package\n\n"+exportProject(library,path).u8string();});
        if(action("test",x+289,240,176,38,"Install for testing","download"))install({project.u8string()},{});
        if(action("edit",x+475,240,142,38,"Project files","external_link"))openFolder(project);
        if(action("rescan",x+627,240,126,38,"Refresh","refresh")){
            setProject(project);notify("Project refreshed");
        }
        report(x,302,w,h-355);
    }
}
