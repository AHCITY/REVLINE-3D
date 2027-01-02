void frame(){
    auto size=ui::GetIO().DisplaySize;
    scale=std::clamp(SDL_GetWindowDisplayScale(window)/std::max(1.f,SDL_GetWindowPixelDensity(window)),1.f,3.f);
    scale=std::max(.5f,std::min({scale,size.x/914.f,size.y/568.f}));
    float width=size.x/scale,h=size.y/scale,nav=theme.flip?width-70:0,x=theme.flip?0:70;
    const float railWidth=width>=1390?170.f:70.f;
    nav=theme.flip?width-railWidth:0;x=theme.flip?0:railWidth;
    float w=width-railWidth;
    animating=false;
    for(auto it=motion.begin();it!=motion.end();) {
        if(it->second.frame+1<ui::GetFrameCount()||(!it->second.hover&&!it->second.press))it=motion.erase(it);
        else ++it;
    }
    style();
    regular=fonts.count(theme.font)?fonts.at(theme.font):fonts.at("Barlow");
    ui::SetNextWindowPos({0,0});ui::SetNextWindowSize(size);
    ui::PushFont(regular,16*scale);
    ui::Begin("Revline",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse);
    try {
        consume();
        if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            bool scan=taskName=="Check library";
            auto publishLibrary=std::move(finishLibrary);
            finishLibrary={};
            std::string message;
            auto& result=publishLibrary?message:scan?healthLog:log;
            try{
                result=job.get();
                if(publishLibrary)publishLibrary();
                notify(result.substr(0,result.find('\n')));
                if(scan&&result.rfind("No issues found.",0)!=0)fail(result,"Library issues");
            }catch(const std::exception& e){result=e.what();fail(result,taskName+" failed");}
        }
        if(finishLibrary){
            if(!ui::IsPopupOpen("##library-work"))ui::OpenPopup("##library-work");
            ui::SetNextWindowPos(pt(width/2-148,h/2-34));
            ui::SetNextWindowSize(pt(296,68));
            if(ui::BeginPopupModal("##library-work",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove)){
                spinner(width/2-118,h/2,10,accentInk);
                label(width/2-94,h/2-11,taskName,17,white,true,229);
                ui::EndPopup();
            }
        }else if(ui::IsPopupOpen("##library-work")&&ui::BeginPopupModal("##library-work")){
            ui::CloseCurrentPopup();ui::EndPopup();
        }
        if(desk!=Desk::Closed){
            drawDesk(width,h);
            messages(width,h);
            ui::End();ui::PopFont();return;
        }
        if(wallpaper.id&&opacity){
            float ratio=std::max(width/wallpaper.w,h/wallpaper.h);
            float u=width/(2*ratio*wallpaper.w),v=h/(2*ratio*wallpaper.h);
            ui::GetWindowDrawList()->AddImage(ImTextureID(wallpaper.id),pt(0,0),size,
                {.5f-u,.5f-v},{.5f+u,.5f+v},IM_COL32(255,255,255,opacity*(theme.light?114:132)/100));
        }
        rect(0,0,width,64,rail);rect(nav,0,railWidth,h,rail);
        rect(nav+(theme.flip?0:railWidth-1),0,1,h,edge);rect(x,63,w,1,edge);
        image(icons.at("logo"),nav+16,14,38,38);
        if(railWidth>70)label(nav+64,20,"REVLINE",19,white,true);
        label(x+21,15,railWidth>70?section:"REVLINE",20,white,true);
        label(x+22,37,"Content Manager",13,muted);
        if(action("command",x+160,14,std::min(312.f,w-565),36,"Find     Ctrl + K","search",surface,muted))requestFind=true;
        if(action("current",x+w-380,14,160,36,current(),"stack_2",rail,muted))go("Profiles");
        if(action("stock",x+w-214,14,72,36,"Stock","",surface,muted))lib.launch(true);
        tooltip("Launch without mods");
        if(action("play",x+w-132,14,112,36,"Play","player_play",accentInk,bg))playSelection();
        if(prompts.empty()&&!inspecting&&ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_O,ImGuiInputFlags_RouteGlobal))pick(false);
        static const std::map<std::string,std::string> navIcon={{"Library","package"},{"Favorites","star"},{"Profiles","stack_2"},{"Workshop","code"},{"Health","circle_check"},{"Settings","settings"}};
        int i=0;
        for(auto& tab:theme.tabs) {
            float y=83+i*58;
            if(i==5)y=h-99;
            bool active=section==tab;
            ui::PushID(tab.c_str());
            if(action("tab",nav+11,y,railWidth-22,47,railWidth>70?tab:"",navIcon.at(tab),active?highlight:rail,active?accentInk:muted))go(tab);
            if(prompts.empty()&&!inspecting&&!ui::GetIO().WantTextInput&&
               !ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)&&
               ui::Shortcut(ImGuiMod_Ctrl|(ImGuiKey_1+i),ImGuiInputFlags_RouteGlobal))go(tab);
            tooltip((tab+"   Ctrl+"+std::to_string(i+1)).c_str());
            if(active)rect(nav+(theme.flip?railWidth-3:0),y+10,3,27,accentInk);
            ui::PopID();++i;
        }
        float slide=(1-entrance(sectionAt))*9;
        x+=slide;w-=slide;
        if(section=="Library"||section=="Favorites") {
            auto pane=std::min(w-425.f,std::clamp(w*(theme.wide?.475f:.374f),366.f,theme.wide?775.f:610.f));
            auto previewHeight=std::min({(pane-42)*9/16,h-386,315.f});
            overPreview=ui::IsMouseHoveringRect(pt(x+w-pane+21,178),pt(x+w-21,178+previewHeight));
            browse(x+21,w-pane-34,h);
            inspector(x+w-pane,pane,h);
        }else if(section=="Profiles")profilePage(x+30,w-60,h);
        else if(section=="Settings")appearance(x+30,w-60,h);
        else tools(x+30,w-60,h);
        if(prompts.empty()&&!inspecting)palette(width,h);
        expandedPreview(width,h);
    }catch(const std::exception& e){fail(e.what(),section=="Workshop"?"Workshop error":"Action failed");}
    if(SDL_GetTicks()>=expires)status.clear();
    rect(0,h-36,width,36,rail);rect(0,h-36,width,1,edge);
    std::string hint=!status.empty()?status:!lib.activationProblem.empty()?lib.activationProblem:
      job.valid()?"Working...":std::to_string(lib.items.size())+" installed     /     "+std::to_string(lib.active.size())+" enabled";
    if(status.empty()&&lib.activationProblem.empty()&&lib.installedCars&&!job.valid()&&!staging.valid())
        hint+="     /     Garage mods  "+std::to_string(lib.enabledCars())+" of "+std::to_string(lib.installedCars)+" enabled";
    bool busy=job.valid()||staging.valid();
    if(busy)spinner(26,h-18,7,accentInk);
    label(busy?44:22,h-26,busy?(job.valid()?taskName+"…":"Checking packages…"):hint,15,status.empty()&&lib.activationProblem.empty()?muted:amber,false,width-211);
    if(staging.valid()) {if(action("cancel",width-130,h-32,108,28,"Cancel","x"))cancel=true;}
    else {
        std::string badge="Mod API  1 / 2 / 3";
        for(const auto& id:lib.active){
            auto it=lib.items.find(id);
            if(it==lib.items.end()||!it->second.problem.empty()||!it->second.manifest.capabilities.count("manager"))continue;
            for(const auto& [key,value]:it->second.manifest.entries)if(key=="manager.readout"){
                if(value=="enabled")badge=std::to_string(lib.active.size())+" enabled";
                if(value=="cars")badge=std::to_string(lib.installedCars)+" cars";
                if(value=="packages")badge=std::to_string(lib.items.size())+" packages";
            }
        }
        label(width-158,h-25,badge,14,muted,true);
    }
    if(ui::IsMouseHoveringRect(pt(22,h-36),pt(width-166,h)))ui::SetTooltip("%s",hint.c_str());
    try {messages(width,h);}catch(const std::exception& e){fail(e.what());}
    ui::End();ui::PopFont();
}
