// Workshop is hosted inside the existing Manager context and uses the game preview worker.
enum class Desk { Closed,Start,New,Three,Two,Edit,Fetch,Export };
Desk desk=Desk::Closed;
fs::path draft;
std::vector<char> source=std::vector<char>(median::maxManifestBytes+1);
std::string subject,feedbackText,baseline,previewAngle;
Names previewAngles{""};
struct DraftFrame {Image image;median::CarModel car;};
std::future<DraftFrame> live;
LiveryView carStudio;
bool orbitable=false;
std::shared_ptr<std::atomic<bool>> abandon;
Texture studio;
float splitAt=.49f,drawerWidth=0,zoom=1;
bool drawer=false,dirtyCode=false,captured=false,hasPreview=false;
Uint64 modified=0,savedAt=0;
Names history,redoCode;
size_t revision=0,requested=0;
bool deskBusy()const{
    return desk==Desk::Edit&&(live.valid()||revision!=requested||(dirtyCode&&SDL_GetTicks()-savedAt>=300000));
}
std::string locateIssue(const std::string& error)const{
    std::istringstream lines(source.data());
    std::string line;
    size_t n=0;
    while(std::getline(lines,line)){
        ++n;
        auto first=line.find_first_not_of(" \t\r");
        if(first==line.npos||line[first]=='#'||line[first]==';')continue;
        auto equal=line.find('=',first);
        auto key=line.substr(first,equal-first);
        if(equal==line.npos||equal==first||line.find_first_not_of(" \t\r",equal+1)==line.npos||
           line.size()>4096||error.find("'"+key+"'")!=error.npos)
            return "Line "+std::to_string(n)+"   "+error;
    }
    return error;
}
void changed(){
    dirtyCode=true;modified=SDL_GetTicks();++revision;
    if(abandon)*abandon=true;
}
void saveDraft(){
    if(draft.empty())return;
    if(dirtyCode){
        auto ini=draft/"mod.ini";
        require(plain(draft,true)&&plain(ini)&&read(ini,median::maxManifestBytes)==baseline,
                "Project changed outside Workshop. Copy the editor text before reloading.");
        Temporary temp(draft.parent_path());
        std::string text(source.data());
        write(temp.dir/"saved.ini",text);
        require(median::replaceFile(temp.dir/"saved.ini",ini),"Could not save project.");
        baseline=text;dirtyCode=false;
    }
    savedAt=SDL_GetTicks();
    savePreference(lib,"desk.ini",draft.filename().u8string()+"\n"+subject+"\n"+std::to_string(splitAt)+" "+std::to_string(drawer));
}
void openDraft(fs::path path,std::string type){
    require(plain(path,true)&&plain(path/"mod.ini"),"Choose a project containing mod.ini.");
    auto text=read(path/"mod.ini",median::maxManifestBytes);
    require(text.find('\0')==text.npos,"Expected UTF-8 manifest.");
    std::copy(text.begin(),text.end(),source.begin());source[text.size()]=0;
    previewAngle.clear();previewAngles={""};draft=path;baseline=text;subject=type;desk=Desk::Edit;hasPreview=false;
    history.clear();redoCode.clear();feedbackText.clear();zoom=1;captured=false;
    changed();dirtyCode=false;saveDraft();
}
void loadDesk(const fs::path& file){
    saveDraft();
    auto root=projectRoot(lib);
    auto path=file.filename()=="mod.ini"?file.parent_path():file;
    if(plain(path,true)&&path.parent_path()==root){openDraft(path,"Custom");return;}
    Temporary batch(root);
    auto ids=lib.stage(path,batch);
    require(ids.size()==1,"Choose one mod folder from the bundle.");
    auto dest=root/ids.front();
    for(int n=1;fs::exists(dest);++n)dest=root/(ids.front()+"-copy"+std::to_string(n));
    fs::rename(batch.dir/"new"/ids.front(),dest);
    openDraft(dest,"Custom");
}
void createDesk(std::string type){
    saveDraft();
    auto id="draft."+std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto path=createProject(lib,id,type=="Car"||type=="Interior"||type=="Traffic Cars"?"vehicle":
        type=="Handling"?"physics":type=="HUD"||type=="UI"?"hud":type=="World Scenery"?"route":"environment");
    auto ini=path/"mod.ini";
    auto text=read(ini,median::maxManifestBytes);
    text.replace(0,5,"api=3");
    if(type=="Traffic Cars"){
        auto fleet=text.substr(text.find("traffic.0="));
        text.resize(text.find("capabilities="));
        text+="capabilities=vehicle\nx.type=Traffic\n"+fleet;
    }
    if(type=="Garage"||type=="Skybox"||type=="Weather"||type=="Graphics"||type=="Custom"){
        text.resize(text.find("capabilities="));
        text+="x.type="+type+"\n";
        if(type=="Weather")text+="capabilities=weather\nrain=0.5\n";
        else if(type=="Custom")text+="capabilities=environment\nsky=789BCB\n";
        else{
            text+="capabilities=graphics\nrender.light=1,0.25,1,0,1\n";
            if(type=="Garage"){
                auto example=lib.game.parent_path()/"examples"/"halo.studio";
                if(plain(example,true)&&plain(example/"halo.obj")&&plain(example/"mod.ini")){
                    auto demo=read(example/"mod.ini",median::maxManifestBytes);
                    text+=demo.substr(demo.find("render.garage="));
                    write(path/"halo.obj",read(example/"halo.obj",1u<<20));
                }else text+="# render.garage=studio.obj\n# render.camera=0,-5,1.6,0,-8,0,55\n";
            }
            if(type=="Skybox")text+="# render.skybox=night.png\nrender.skylife=on\n";
        }
    }
    write(ini,text);
    openDraft(path,type);
}
void deskPreview(){
    if(live.valid()&&live.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        try{
            auto frame=live.get();
            if(requested==revision){
                if(frame.car.body){
                    carStudio.testing=true;
                    carStudio.cars={{"Project",draft,-1,{}}};
                    carStudio.select(0,std::move(frame.car));
                    orbitable=true;
                }else{
                    if(frame.image.width)studio.set(frame.image);
                    orbitable=false;
                }
                hasPreview=orbitable||frame.image.width>0;
                feedbackText=hasPreview?"":"No visual preview for these settings.";
            }
        }catch(const std::exception& e){if(requested==revision)feedbackText=locateIssue(e.what());}
    }
    if(live.valid()||requested==revision||SDL_GetTicks()-modified<550)return;
    requested=revision;
    std::string code(source.data());
    previewAngles={"","Drive","Cabin","Garage"};
    try{
        auto parsed=median::parseManifest(code);
        if(parsed.claims.count("render.garage")||parsed.claims.count("render.garage_item"))previewAngles.push_back("Studio");
        if(parsed.claims.count("render.home_item"))previewAngles.push_back("Home");
        if(std::any_of(parsed.entries.begin(),parsed.entries.end(),[](auto& p){return p.first=="prop";})){
            previewAngles.push_back("Prop");previewAngles.push_back("Reverse");
        }
        if(std::find(previewAngles.begin(),previewAngles.end(),previewAngle)==previewAngles.end())previewAngle.clear();
    }catch(const std::exception& e){feedbackText=locateIssue(e.what());hasPreview=false;return;}
    abandon=std::make_shared<std::atomic<bool>>(false);
    live=std::async(std::launch::async,[copy=lib,folder=draft,code,type=subject,angle=previewAngle,stop=abandon]{
        Temporary tmp(copy.home);
        auto dir=tmp.dir/"source";fs::create_directory(dir);
        write(dir/"mod.ini",code);
        auto parsed=median::parseManifest(code);
        size_t remaining=64u<<20;
        require(plain(folder,true),"Project folder unavailable");
        for(const auto& name:projectAssets(parsed)){
            if(*stop)return DraftFrame{};
            require(name.size()<=64&&!name.empty()&&name.front()!='.'&&
                name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==name.npos,
                "Invalid project asset name");
            auto file=folder/fs::u8path(name);
            require(plain(file),"Missing project asset: "+name);
            auto bytes=read(file,std::min<size_t>(remaining,32u<<20));
            remaining-=bytes.size();
            write(dir/fs::u8path(name),bytes);
        }
        if(angle.empty()&&type!="Interior")for(const auto& entry:parsed.entries){
            if(entry.first=="car"||entry.first=="player"){
                validateProject(copy,dir);
                return DraftFrame{{},median::liveryModel(dir)};
            }
        }
        return DraftFrame{previewProject(copy,dir,[stop]{return stop->load();},type=="Interior",angle),{}};
    });
}

void editSource(const std::string& code,bool record=true){
    require(code.size()<=median::maxManifestBytes,"Manifest too long.");
    if(record){history.emplace_back(source.data());redoCode.clear();}
    std::copy(code.begin(),code.end(),source.begin());source[code.size()]=0;changed();
}
void deskDrop(const Names& files){
    if(desk!=Desk::Edit){loadDesk(fs::u8path(files.at(0)));return;}
    for(auto& file:files){
        auto p=fs::u8path(file);
        if(plain(p,true)||p.filename()=="mod.ini"||lower(p.extension().u8string())==".zip"){loadDesk(p);continue;}
        require(plain(p),"Select a regular asset.");
        auto name=lower(p.filename().u8string()),ext=lower(p.extension().u8string());
        require(name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")==name.npos&&name.front()!='.',"Use simple asset names without spaces.");
        bool mesh=ext==".glb"||ext==".fbx"||ext==".obj";
        require(mesh||ext==".png"||ext==".wav"||ext==".jpg"||ext==".webp","Unsupported project asset.");
        require(!fs::exists(fs::symlink_status(draft/name)),"Asset already exists.");
        write(draft/name,read(p,mesh?32u<<20:12u<<20));
        std::string text(source.data());
        if(mesh&&subject=="Garage"){
            auto a=text.find("\nrender.garage=");
            if(a==text.npos)text+="\nrender.garage="+name+"\n";
            else text.replace(a+1,text.find('\n',a+1)-a-1,"render.garage="+name);
        }
        else if(ext==".png"&&subject=="Garage")text+="\nrender.image="+name+"\n";
        else if((mesh||ext==".png")&&subject=="Skybox")text+="\nrender.skybox="+name+"\n";
        else if(mesh&&subject=="Interior")text+="\nfinish.object="+name+",0,0.8,-0.6,1,0,0,0,FFFFFF\n";
        else if(mesh&&(subject=="Car"||subject=="Traffic Cars")){
            auto start=text.find(subject=="Car"?"\ncar=":"\ntraffic.0=");
            require(start!=text.npos,"Insert the model filename in the vehicle declaration.");
            auto a=text.find(',',start),b=text.find(',',a+1);
            require(a!=text.npos&&b!=text.npos,"Check vehicle declaration.");
            text.replace(a+1,b-a-1,name);
        }else text+="\n# Asset: "+name+"\n";
        editSource(text);drawer=true;
    }
}
void closeDesk(){
    saveDraft();if(abandon)*abandon=true;
    draft.clear();desk=Desk::Closed;captured=false;
}
void drawDesk(float width,float h){
    const bool edit=desk==Desk::Edit;
    const float w=edit?width:560,top=edit?0:(h-352)/2,left=edit?0:(width-560)/2;
    if(!edit)rect(0,0,width,h,IM_COL32(0,0,0,61));
    rect(left,top,w,edit?h:352,bg,edit?0:12);
    auto button=[&](const char* id,float x,float y,float span,const std::string& name,bool on=false){
        return action(id,left+x,top+y,span,34,name,"",on?accentInk:surface,on?bg:white);
    };
    bool esc=ui::IsKeyPressed(ImGuiKey_Escape,false)&&prompts.empty();
    if(esc&&captured){captured=false;esc=false;}
    if(button("desk-close",w-48,12,34,"X")||esc){
        if(desk==Desk::Export||desk==Desk::Fetch)desk=Desk::Edit;else closeDesk();
        return;
    }
    if(!edit){
        bool back=desk!=Desk::Start;
        if(back&&(button("desk-back",16,12,64,"Back")||ui::IsKeyPressed(ImGuiKey_Backspace,false))){
            desk=desk==Desk::New?Desk::Start:desk==Desk::Export||desk==Desk::Fetch?Desk::Edit:Desk::New;return;
        }
        label(left+(back?96:24),top+18,desk==Desk::Start?"Mod Workshop":desk==Desk::Fetch?"Fetch":desk==Desk::Export?"Export mod":"New Project",21,white,true);
        if(desk==Desk::Start){
            label(left+24,top+55,"Create or open a mod project.",16,muted);
            label(left+24,top+101,"START",13,muted,true);
            if(action("new",left+24,top+126,250,100,"New Project","plus"))desk=Desk::New;
            if(action("folder",left+286,top+126,250,100,"Load Project","folder_plus"))pick(true,"@desk");
            if(button("packed",286,239,250,"Open ZIP or mod.ini"))pick(false,"@desk");
            label(left+24,top+307,"Open a work in progress or a finished mod.",14,muted);
            label(left+443,top+307,"Esc   Close",14,muted);
            if(plain(lib.home/"desk.ini")&&button("resume",24,239,250,"Resume last project")){
                std::istringstream info(read(lib.home/"desk.ini",1024));
                std::string id,type;std::getline(info,id);std::getline(info,type);
                require(!id.empty()&&id!="."&&id!=".."&&fs::u8path(id).filename()==fs::u8path(id),"Invalid saved project.");
                info>>splitAt>>drawer;openDraft(projectRoot(lib)/fs::u8path(id),type);
            }
        }else if(desk==Desk::New){
            if(button("3d",24,141,165,"3D"))desk=Desk::Three;
            if(button("2d",197,141,165,"2D"))desk=Desk::Two;
            if(button("custom",370,141,166,"Custom"))createDesk("Custom");
        }else if(desk==Desk::Export){
            label(left+24,top+80,"Export a validated ZIP to the Exports folder.",17,muted);
            label(left+24,top+115,"Bundle includes the required installed dependencies.",16,muted);
            for(int i=0;i<2;++i)if(button(i?"bundle":"single",24+260*i,175,252,i?"Bundled":"Separate",i==0)){
                saveDraft();auto file=exportProject(lib,draft,i==1);desk=Desk::Edit;
                feedbackText="Exported "+file.filename().u8string();openFolder(file.parent_path());return;
            }
        }else if(desk==Desk::Fetch){
            ui::SetCursorScreenPos(pt(left+24,top+66));ui::BeginChild("fetch-items",pt(512,254));
            fs::path choice;
            for(auto& [id,p]:lib.items){
                bool supported=subject=="Custom";
                for(auto& [key,value]:p.manifest.entries){
                    if(subject=="Car")supported|=key=="car"||key=="player";
                    if(subject=="Traffic Cars")supported|=key.rfind("traffic.",0)==0;
                    if(subject=="Interior")supported|=key.rfind("finish.",0)==0;
                    if(subject=="Garage")supported|=key=="render.garage";
                    if(subject=="Skybox")supported|=key=="render.skybox";
                }
                static const std::map<std::string,std::string> caps={{"UI","hud"},{"HUD","hud"},{"Handling","physics"},{"Graphics","graphics"},{"Weather","weather"},{"World Scenery","map"}};
                if(caps.count(subject))supported|=p.manifest.capabilities.count(caps.at(subject))>0;
                if(supported&&p.problem.empty()&&ui::Selectable((p.title+"   /   "+id).c_str(),false,0,pt(500,32)))choice=p.folder;
            }
            ui::EndChild();
            if(!choice.empty()){auto type=subject;loadDesk(choice);subject=type;saveDraft();}
        }else{
            const Names names=desk==Desk::Three?Names{"Car","Traffic Cars","World Scenery","Garage","Interior","Skybox","Weather","Graphics"}:Names{"HUD","Handling","UI"};
            for(size_t i=0;i<names.size();++i){
                float x=left+24+130*(i%4),y=top+84+100*(i/4);
                if(action(names[i].c_str(),x,y,122,92,names[i])){createDesk(names[i]);return;}
            }
        }
        return;
    }

    deskPreview();
    if(dirtyCode&&SDL_GetTicks()-savedAt>=300000){savedAt=SDL_GetTicks();saveDraft();}
    rect(0,0,width-54,56,rail);
    label(18,16,"Mod Workshop   /   "+subject+"   /   "+draft.filename().u8string(),17,white,true,width-560);
    if(button("return",width-540,11,84,"Projects")){closeDesk();desk=Desk::Start;return;}
    if(button("fetch",width-447,11,83,"Fetch")){desk=Desk::Fetch;return;}
    if(button("save",width-356,11,86,"Save")||ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_S))saveDraft();
    if(button("import",width-261,11,90,"Import"))pick(false,"@asset");
    if(button("export",width-162,11,101,"Export",true)){desk=Desk::Export;return;}
    if(button("files",6,64,40,drawer?"<":">"))drawer=!drawer;
    float goal=drawer?std::clamp(width-770.f,144.f,200.f):0;
    if(reducedMotion)drawerWidth=goal;else drawerWidth+=(goal-drawerWidth)*std::min(1.f,ui::GetIO().DeltaTime*30);
    if(std::abs(drawerWidth-goal)<1)drawerWidth=goal;else animating=true;
    float x=48+drawerWidth,space=width-x-8;
    float pane=std::clamp(space*splitAt,336.f,space-320);
    if(drawerWidth>24){
        rect(48,56,drawerWidth,h-88,rail);
        label(57,72,"Files",16,white,true,drawerWidth-12);
        ui::SetCursorScreenPos(pt(54,108));ui::BeginChild("file-list",pt(drawerWidth-8,h-150));
        for(auto& entry:fs::directory_iterator(draft)){
            auto name=entry.path().filename().u8string();
            auto ext=lower(entry.path().extension().u8string());
            ui::PushStyleColor(ImGuiCol_Text,ext==".ini"?white:ext==".png"?IM_COL32(139,218,182,255):accentInk);
            if(ui::Selectable(name.c_str()))SDL_SetClipboardText(name.c_str());
            ui::PopStyleColor();
        }
        ui::EndChild();
    }
    rect(x,56,space+8,48,rail);label(x+12,72,"mod.ini",16,white,true);
    auto swapEdit=[&](Names& from,Names& to){
        if(from.empty())return;
        to.emplace_back(source.data());editSource(from.back(),false);from.pop_back();
    };
    if(button("undo",x+pane-148,63,66,"Undo"))swapEdit(history,redoCode);
    if(button("redo",x+pane-76,63,66,"Redo"))swapEdit(redoCode,history);
    ui::SetCursorScreenPos(pt(x,104));
    std::string before(source.data());
    ui::PushFont(fonts.count("Mono")?fonts.at("Mono"):regular,15*scale);
    if(ui::InputTextMultiline("##manifest",source.data(),source.size(),pt(pane,h-136),ImGuiInputTextFlags_AllowTabInput)){
        if(history.empty()||SDL_GetTicks()-modified>450)history.push_back(before);
        if(history.size()>256)history.erase(history.begin());
        redoCode.clear();changed();
    }
    ui::PopFont();
    float grip=x+pane,px=grip+8,pw=width-px,ph=h-136;
    ui::SetCursorScreenPos(pt(grip,56));ui::InvisibleButton("split",pt(8,h-88));
    bool drag=ui::IsItemActive();
    if(drag||ui::IsItemHovered())ui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if(drag)splitAt=std::clamp((ui::GetIO().MousePos.x/scale-x)/space,0.f,1.f);
    rect(grip+3,56,2,h-88,drag?accentInk:edge);
    if(action("desk-angle",px+7,62,102,34,previewAngle.empty()?"Auto":previewAngle,"refresh",rail,accentInk)){
        auto i=std::find(previewAngles.begin(),previewAngles.end(),previewAngle);
        previewAngle=i==previewAngles.end()||++i==previewAngles.end()?std::string{}:*i;
        if(abandon)*abandon=true;
        ++revision;modified=0;zoom=1;captured=false;hasPreview=false;
    }
    tooltip("Cycle preview camera. Auto enables the interactive car view.");
    if(live.valid())spinner(px+128,79,8,accentInk);
    rect(px,104,pw,ph,surface);
    if(hasPreview){
        ui::SetCursorScreenPos(pt(px,104));ui::InvisibleButton("preview-control",pt(pw,ph));
        if(ui::IsItemClicked())captured=true;
        if(captured){
            if(ui::IsMouseClicked(0)&&!ui::IsItemHovered())captured=false;
            zoom=std::clamp(zoom+.1f*ui::GetIO().MouseWheel+.03f*(int(ui::IsKeyDown(ImGuiKey_W))-int(ui::IsKeyDown(ImGuiKey_S))),1.f,4.f);
        }
        ui::PushClipRect(pt(px,104),pt(width,h-32),true);
        if(orbitable){
            if(captured){
                const auto& io=ui::GetIO();
                if(ui::IsMouseDragging(0)){
                    carStudio.yaw+=io.MouseDelta.x*.45f;
                    carStudio.pitch=std::clamp(carStudio.pitch+io.MouseDelta.y*.4f,-80.f,85.f);
                }
                carStudio.yaw+=io.DeltaTime*95*(int(ui::IsKeyDown(ImGuiKey_D))-int(ui::IsKeyDown(ImGuiKey_A)));
            }
            carStudio.span=pt(pw,ph);carStudio.pos=pt(px,104);carStudio.zoom=zoom;
            ui::GetWindowDrawList()->AddCallback(LiveryView::render,&carStudio);
            ui::GetWindowDrawList()->AddCallback(ImDrawCallback_ResetRenderState,nullptr);
        }else image(studio,px-(zoom-1)*pw/2,104-(zoom-1)*ph/2,pw*zoom,ph*zoom);
        ui::PopClipRect();
        if(!live.valid())label(px+112,73,orbitable?(captured?"Drag / A D   Zoom W S   Esc":"Click to orbit"):captured?"Scroll or W/S to zoom   Esc":"Click to zoom",14,muted,false,pw-118);
    }else label(px+22,104+ph*.5f,live.valid()?"Preparing preview...":"No preview",18,muted);
    rect(0,h-32,width,32,rail);
    label(16,h-25,dirtyCode?"Modified":"Saved",14,dirtyCode?amber:muted);
    label(108,h-25,feedbackText,14,amber,false,width-126);
    if(feedbackText.rfind("Line ",0)==0){
        rect(px+12,112,pw-24,34,rail,6);
        label(px+22,120,feedbackText,15,amber,true,pw-44);
    }
    if(!feedbackText.empty()&&ui::IsMouseHoveringRect(pt(108,h-32),pt(width,h)))ui::SetTooltip("%s",feedbackText.c_str());
}

