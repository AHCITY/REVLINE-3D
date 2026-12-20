void commandList(){
    choices.clear();
    Query q(find);
    auto add=[&](std::string name,std::string caption,std::string icon,std::function<void()> fn) {
        int rank=q.rank(name);
        if(rank>=0)choices.push_back({name,caption,icon,{},rank,std::move(fn)});
    };
    add("Play Revline",current(),"player_play",[this]{lib.launch(false,slot);});
    add("Play stock","Original game","player_play",[this]{lib.launch(true);});
    add("Install files","ZIP, INI or OBJ","download",[this]{pick(false);});
    add("Check library","Packages and dependencies","circle_check",[this]{checkHealth();});
    static const char* glyphs[]={"package","star","stack_2","code","circle_check","settings"};
    int pos=0;
    for(auto& tab:Theme{}.tabs)add(tab,"Go to page",glyphs[pos++],[this,tab]{go(tab);});
    for(auto& p:sets)add(p.name,"Apply profile","stack_2",[this,n=p.name]{activate(n);});
    bool enable=q.phrase=="enable"||q.phrase.rfind("enable ",0)==0;
    bool disable=q.phrase=="disable"||q.phrase.rfind("disable ",0)==0;
    if(enable||disable)q=Query(q.phrase.substr(std::min(q.phrase.size(),size_t(enable?7:8))));
    for(auto& doc:browser.index){
        int score=q.rank(doc.title,doc.slug,doc.meta);
        if(score<0)continue;
        auto& p=lib.items.at(doc.id);
        const auto icon=p.vehiclePreview?"car":p.kind=="Highway"?"road":p.kind=="Instruments"?"settings":"package";
        if(enable||disable) {
            if(lib.enabled(doc.id)!=disable)continue;
            choices.push_back({p.title,enable?"Enable package":"Disable package",enable?"plus":"check",doc.id,score,
                [this,id=doc.id]{toggle(id);}});
        }else{
            choices.push_back({p.title,p.kind+"   /   "+p.author,icon,doc.id,score,
                [this,id=doc.id]{go("Library");clearFilters();choose(id);}});
        }
    }
    std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){return a.score>b.score;});
}
void palette(float width,float height){
    if(requestFind||ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_K,ImGuiInputFlags_RouteGlobal)){
        ui::OpenPopup("Commands");requestFind=false;focusFind=true;command=0;find[0]=0;modalAt=SDL_GetTicks();
    }
    if(!ui::IsPopupOpen("Commands")){choices.clear();return;}
    const float w=580,h=std::min(472.f,height*.77f);
    float x=(width-w)/2,y=(height-h)*.39f+(1-entrance(modalAt))*12;
    ui::SetNextWindowPos(pt(x,y));
    ui::SetNextWindowSize(pt(w,h));
    ui::PushStyleVar(ImGuiStyleVar_PopupRounding,10*scale);
    std::function<void()> execute;
    if(ui::BeginPopup("Commands",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoMove)){
        bool resetScroll=focusFind;
        if(ui::IsKeyPressed(ImGuiKey_Escape,false))ui::CloseCurrentPopup();
        image(icons.at("search"),x+20,y+20,20,20,accentInk);
        ui::SetCursorScreenPos(pt(x+49,y+10));ui::SetNextItemWidth((w-116)*scale);
        if(focusFind){ui::SetKeyboardFocusHere();focusFind=false;}
        ui::PushStyleVar(ImGuiStyleVar_FramePadding,pt(6,12));
        ui::PushStyleColor(ImGuiCol_FrameBg,rail);
        bool changed=ui::InputTextWithHint("##command","Find content, profiles or actions",find,sizeof find);
        ui::PopStyleColor();ui::PopStyleVar();
        if(action("close",x+w-47,y+13,34,34,"","x",rail,muted))ui::CloseCurrentPopup();
        if(changed)command=0;
        if(resetScroll||changed||choices.empty())commandList();
        rect(x,y+60,w,1,edge);
        int prev=command;
        if(ui::IsKeyPressed(ImGuiKey_UpArrow))--command;
        if(ui::IsKeyPressed(ImGuiKey_DownArrow))++command;
        command=std::clamp(command,0,std::max(0,int(choices.size())-1));
        if(!choices.empty()&&ui::IsKeyPressed(ImGuiKey_Enter,false)){
            auto& choice=choices[command];
            if(ui::GetIO().KeyCtrl&&!choice.id.empty())execute=[this,id=choice.id]{toggle(id);};
            else execute=choice.run;
        }
        ui::SetCursorScreenPos(pt(x+10,y+70));ui::BeginChild("results",pt(w-20,h-116),0,ImGuiWindowFlags_NoNavInputs);
        if(choices.empty()){
            label(x+24,y+101,"No matches",19,white,true);
            label(x+24,y+132,"Try a name, author, category or tag.",16,muted);
        }
        if(command!=prev||changed||resetScroll)ui::SetScrollFromPosY((command+.5f)*55*scale,.5f);
        ImGuiListClipper clip;clip.Begin(int(choices.size()),55*scale);
        while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i){
            auto& item=choices[i];
            ui::PushID(i);auto p=ui::GetCursorScreenPos();
            if(ui::InvisibleButton("pick",pt(w-33,55)))execute=item.run;
            if(ui::IsItemHovered()){
                ui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if(ui::GetIO().MouseDelta.x||ui::GetIO().MouseDelta.y)command=i;
            }
            float left=p.x/scale,top=p.y/scale;
            bool chosen=i==command;
            rect(left,top,w-33,52,chosen?highlight:rail,6);
            image(icons.at(item.icon),left+13,top+16,20,20,chosen?accentInk:muted);
            label(left+47,top+6,item.title,17,chosen?selectedText:white,true,436);
            label(left+47,top+27,item.caption,15,muted,false,436);
            if(chosen)image(icons.at("chevron_right"),left+w-69,top+17,18,18,accentInk);
            ui::PopID();
        }
        ui::EndChild();
        rect(x,y+h-39,w,1,edge);
        bool package=!choices.empty()&&!choices[command].id.empty();
        label(x+20,y+h-27,std::to_string(choices.size())+(choices.size()==1?" match":" matches"),14,muted);
        if(package)label(x+w-300,y+h-27,lib.enabled(choices[command].id)?"Ctrl + Enter   Disable":"Ctrl + Enter   Enable",14,muted);
        label(x+w-133,y+h-27,"Enter   Select",14,muted,true);
        if(execute)ui::CloseCurrentPopup();
        ui::EndPopup();
    }
    ui::PopStyleVar();
    if(execute)execute();
}
