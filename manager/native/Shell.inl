void frame(){
    auto size=ui::GetIO().DisplaySize;
    scale=std::clamp(SDL_GetWindowDisplayScale(window)/std::max(1.f,SDL_GetWindowPixelDensity(window)),1.f,3.f);
    scale=std::max(.5f,std::min({scale,size.x/914.f,size.y/568.f}));
    float width=size.x/scale,h=size.y/scale,nav=theme.flip?width-70:0,x=theme.flip?0:70;
    float w=width-70;
    style();
    regular=fonts.count(theme.font)?fonts.at(theme.font):fonts.at("Barlow");
    ui::SetNextWindowPos({0,0});ui::SetNextWindowSize(size);
    ui::PushFont(regular,16*scale);
    ui::Begin("Revline",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse);
    try {
        consume();
        if(job.valid()&&job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
            log=job.get();notify(log.substr(0,log.find('\n')));
        }
        rect(0,0,width,64,rail);rect(nav,0,70,h,rail);
        rect(nav+(theme.flip?0:69),0,1,h,edge);rect(x,63,w,1,edge);
        image(icons.at("logo"),nav+16,14,38,38);
        label(x+21,15,"REVLINE",20,white,true);
        label(x+22,37,"Content Manager",13,muted);
        if(action("command",x+160,14,std::min(312.f,w-565),36,"Find     Ctrl + K","search",surface,muted))requestFind=true;
        if(action("current",x+w-380,14,160,36,current(),"stack_2",rail,muted))go("Profiles");
        if(action("stock",x+w-214,14,72,36,"Stock","",surface,muted))lib.launch(true);
        tooltip("Launch without mods");
        if(action("play",x+w-132,14,112,36,"Play","player_play",accentInk,bg))lib.launch(false,slot);
        if(ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_O,ImGuiInputFlags_RouteGlobal))pick(false);
        static const std::map<std::string,std::string> navIcon={{"Library","package"},{"Favorites","star"},{"Profiles","stack_2"},{"Workshop","code"},{"Health","circle_check"},{"Settings","settings"}};
        int i=0;
        for(auto& tab:theme.tabs) {
            float y=83+i*58;
            if(i==5)y=h-99;
            bool active=section==tab;
            ui::PushID(tab.c_str());
            if(action("tab",nav+11,y,48,47,"",navIcon.at(tab),active?highlight:rail,active?accentInk:muted))go(tab);
            tooltip(tab.c_str());
            if(active)rect(nav+(theme.flip?67:0),y+10,3,27,accentInk);
            ui::PopID();++i;
        }
        if(section=="Library"||section=="Favorites") {
            auto pane=std::min(w-425.f,std::clamp(w*(theme.wide?.475f:.374f),366.f,theme.wide?775.f:610.f));
            browse(x+21,w-pane-34,h);
            inspector(x+w-pane,pane,h);
        }else if(section=="Profiles")profilePage(x+30,w-60,h);
        else if(section=="Settings")appearance(x+30,w-60,h);
        else tools(x+30,w-60,h);
        palette(width,h);
    }catch(const std::exception& e){notify(e.what());}
    if(SDL_GetTicks()>=expires)status.clear();
    rect(0,h-36,width,36,rail);rect(0,h-36,width,1,edge);
    std::string hint=!status.empty()?status:!lib.activationProblem.empty()?lib.activationProblem:
      job.valid()?"Working...":std::to_string(lib.items.size())+" installed     /     "+std::to_string(lib.active.size())+" enabled";
    label(22,h-25,hint,14,status.empty()&&lib.activationProblem.empty()?muted:amber,false,width-211);
    if(staging.valid()) {if(action("cancel",width-130,h-32,108,28,"Cancel","x"))cancel=true;}
    else label(width-158,h-25,"Mod API  1 + 2",14,muted,true);
    if(ui::IsMouseHoveringRect(pt(22,h-36),pt(width-166,h)))ui::SetTooltip("%s",hint.c_str());
    ui::End();ui::PopFont();
}
