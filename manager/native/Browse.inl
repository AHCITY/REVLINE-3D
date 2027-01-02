// App presentation only. The browser owns the filtered index.
void browse(float x,float w,float h) {
    auto& ids=browser.ids;
    auto& grid=browser.grid;
    label(x,84,section,27,white,true,w-230);
    if(action("folder",x+w-195,81,39,34,"","folder_plus")) pick(true);
    tooltip("Install a folder");
    if(action("install",x+w-148,81,148,34,"Install files","download",highlight,accentInk)) pick(false);
    rect(x,133,w,38,surface,8);
    image(icons.at("search"),x+12,144,16,16,muted);
    ui::SetCursorScreenPos(pt(x+32,133));
    ui::SetNextItemWidth((w-75)*scale);
    if(ui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_F,ImGuiInputFlags_RouteGlobal))ui::SetKeyboardFocusHere();
    ui::PushStyleVar(ImGuiStyleVar_FramePadding,pt(6,11));
    bool queryChanged=ui::InputTextWithHint("##search","Search names, authors or tags",search,sizeof(search),
                                              ImGuiInputTextFlags_EscapeClearsAll);
    bool enterSearch=(ui::IsItemActive()||ui::IsItemDeactivated())&&ui::IsKeyPressed(ImGuiKey_Enter,false);
    ui::PopStyleVar();
    if(*search&&action("clear-search",x+w-36,136,32,32,"","x",surface,muted)){
        search[0]=0;queryChanged=true;
    }
    if(queryChanged||enterSearch)reveal=true;
    float cat=std::min(w-217,167.f);
    if(action("category",x,183,cat,32,category.empty()?"All types":category,"filter"))ui::OpenPopup("types");
    ui::SetNextWindowSizeConstraints(pt(160,0),pt(310,300));
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(12,9));
    if(ui::BeginPopup("types")){
        auto entry=[&](const std::string& k){
            ui::PushID(k.c_str());
            if(ui::Selectable(k.empty()?"All types":k.c_str(),category==k,0,pt(0,28))) {
                category=k;browser.dirty=reveal=true;
            }
            ui::PopID();
        };
        entry("");
        for(auto& k:browser.categories)entry(k);
        ui::EndPopup();
    }
    ui::PopStyleVar();
    if(action("active",x+cat+7,183,80,32,"Enabled","",onlyActive?highlight:surface,onlyActive?accentInk:muted)) {
        onlyActive=!onlyActive;browser.dirty=reveal=true;
    }
    if(action("sort",x+w-111,183,33,32,"",browser.sort==1?"stack_2":browser.sort==2?"arrow_down":"arrow_up",surface,muted)){
        browser.sort=(browser.sort+1)%3;browser.dirty=reveal=true;
    }
    tooltip(browser.sort==0?"A to Z   /   Sort by type":browser.sort==1?"Type   /   Sort Z to A":"Z to A   /   Sort A to Z");
    for(int i=0;i<2;++i) {
        bool chosen=grid==(i==0);
        if(action(i?"list":"grid",x+w-70+i*37,183,33,32,"",i?"list":"layout_grid",chosen?highlight:surface,chosen?accentInk:muted)){
            grid=!i;reveal=true;saveState();
        }
        tooltip(i?"List":"Grid");
    }
    browser.filter(lib,search,category,section=="Favorites",onlyActive);
    if(*search)label(x+116,91,std::to_string(ids.size())+(ids.size()==1?" match":" matches"),15,muted,false,w-316);
    float gap=theme.compact?8:16;
    int cols=grid?std::max(2,int((w-7)/(theme.compact?154:188))):1;
    float cell=(w-12+gap)/cols, cw=cell-gap;
    float ph=grid?std::min(152.f,cw*.5625f):(theme.compact?38:49);
    float step=grid?ph+(theme.compact?58:69)+gap:ph+(theme.compact?14:23);
    auto found=std::find(ids.begin(),ids.end(),selected);
    int idx=found==ids.end()?0:int(found-ids.begin());
    if(queryChanged||enterSearch)idx=0;
    auto keys=prompts.empty()&&!inspecting&&!ui::GetIO().WantTextInput&&!ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
    if(!ids.empty()&&keys) {
        int delta=ui::IsKeyPressed(ImGuiKey_UpArrow)?-cols:ui::IsKeyPressed(ImGuiKey_DownArrow)?cols:
            grid&&!overPreview&&ui::IsKeyPressed(ImGuiKey_LeftArrow)?-1:grid&&!overPreview&&ui::IsKeyPressed(ImGuiKey_RightArrow)?1:0;
        if(delta){idx=std::clamp(idx+delta,0,int(ids.size()-1));reveal=true;}
    }
    choose(ids.empty()?"":ids[idx]);
    if(ids.empty()) {
        label(x,252,lib.items.empty()?"Drop a mod here to begin":section=="Favorites"&&browser.stars.empty()?"Star a package to keep it here":"No matching packages",18,muted,true,w);
        if(!category.empty()||onlyActive||*search) if(action("clear",x,294,122,32,"Clear filters")) clearFilters();
    }
    if(keys&&!selected.empty()&&ui::IsKeyPressed(ImGuiKey_Space,false)) toggle(selected);
    ui::SetCursorScreenPos(pt(x,231));
    ui::BeginChild("items",pt(w,h-276),0,ImGuiWindowFlags_NoNavInputs);
    if(reveal){ui::SetScrollFromPosY((idx/cols+.5f)*step*scale,.5f);reveal=false;}
    const auto start=ui::GetCursorScreenPos();
    std::set<std::string> visible;
    if(ui::IsWindowHovered()&&(ui::IsMouseClicked(0)||ui::IsMouseClicked(1))) {
        auto m=ui::GetMousePos();
        float dx=(m.x-start.x)/scale,dy=(m.y-start.y)/scale;
        int col=int(dx/cell),i=int(dy/step)*cols+col;
        if(dx>=0&&dy>=0&&col<cols&&dx-col*cell<cw&&std::fmod(dy,step)<step-(grid?gap:4)&&i<int(ids.size()))choose(ids[i]);
    }
    int gallerySize=grid?(cw*scale*SDL_GetWindowPixelDensity(window)>375?-3:-2):-1;
    if(saver&&grid)gallerySize=-4;
    const std::string prefix=grid?(saver?"lite:":gallerySize==-3?"hd:":"g:"):"t:";
    if(warmedView!=prefix){warmed.clear();warmedView=prefix;}
    ImGuiListClipper clip;
    clip.Begin((int(ids.size())+cols-1)/cols,step*scale);
    std::string change,star;
    while(clip.Step()) for(int row=clip.DisplayStart;row<clip.DisplayEnd;++row){
        float y=start.y/scale+row*step;
        for(int col=0;col<cols;++col){
            int i=row*cols+col;
            if(i>=int(ids.size())) break;
            float left=x+cell*col, bottom=y+step-(grid?gap:4);
            auto& id=ids[i];auto& p=lib.items.at(id);
            auto key=prefix+id;
            visible.insert(key);
            if(images.try_emplace(key).second)gallery.request(key,id,gallerySize);
            ui::PushID(id.c_str());ui::SetCursorScreenPos(pt(left,y));
            ui::InvisibleButton("tile",pt(cw,bottom-y));
            bool hover=ui::IsItemHovered(),enabled=lib.enabled(id),isStar=browser.stars.count(id);
            if(hover)ui::SetMouseCursor(ImGuiMouseCursor_Hand);
            auto motion=feedback(hover,ui::IsItemActive());
            auto base=id==selected?highlight:surface;
            rect(left,y,cw,bottom-y,tint(base,id==selected?hoverTint:edge,motion.hover),9);
            if(id!=selected)
                ui::GetWindowDrawList()->AddRect(pt(left+.5f,y+.5f),pt(left+cw-.5f,bottom-.5f),tint(edge,accentInk,motion.hover*.45f),9*scale,0,scale);
            float inset=grid?6:9,iy=grid?y+4:y+(bottom-y-ph)/2,iw=grid?cw-12:ph*1.7f;
            auto& texture=images.at(key);
            texture.lastView=SDL_GetTicks();
            if(texture.id)image(texture,left+inset,iy,iw,ph,IM_COL32(255,255,255,int(160+95*entrance(texture.loaded))));
            else if(!texture.failed)skeleton(left+inset,iy,iw,ph);
            else image(icons.at("package"),left+inset+iw/2-12,iy+ph/2-12,24,24,muted);
            float tx=grid?left+12:left+iw+21,ty=grid?iy+ph+(theme.compact?7:12):y+(bottom-y-38)/2;
            label(tx,ty,p.title,17,white,true,left+cw-tx-(isStar?58:31));
            label(tx,ty+21,p.problem.empty()?p.kind+"  /  "+p.version:"Check package",15,p.problem.empty()?muted:amber,false,left+cw-tx-11);
            if(id==selected){
                const float amount=entrance(selectionAt);
                ui::GetWindowDrawList()->AddRect(pt(left+1,y+1),pt(left+cw-1,bottom-1),tint(highlight,accentInk,.5f+.5f*amount),9*scale,0,1.6f*scale);
                rect(left+1,y+5,3,(bottom-y-10)*amount,accentInk,2);
            }
            if(isStar)image(icons.at("star"),left+cw-48,ty+1,16,16,accentInk);
            auto pos=pt(left+cw-18,ty+9);
            if(enabled)ui::GetWindowDrawList()->AddCircleFilled(pos,4*scale,accentInk);
            else ui::GetWindowDrawList()->AddCircle(pos,4*scale,muted);
            if(doubleToggle&&hover&&ui::IsMouseDoubleClicked(0))change=id;
            if(hover&&ui::GetItemRectSize().x>0&&ui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ui::SetTooltip("%s\n%s",p.title.c_str(),p.author.c_str());
            ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(13,10));
            if(ui::BeginPopupContextItem("menu")) {
                if(ui::Selectable(enabled?"Disable":"Enable",false,0,pt(150,28)))change=id;
                if(ui::Selectable(isStar?"Unfavorite":"Favorite",false,0,pt(150,28)))star=id;
                if(p.kind=="Patch"&&id.rfind("patch.",0)==0&&ui::Selectable("Roll back patch",false,0,pt(150,28))){
                    confirm("Roll back patch?",id+" will return to its previous version or be removed if no earlier version is stored.","Roll back",[this,id]{
                        lib.rollbackPatch(id);slot.clear();refresh();saveState();notify("Rolled back "+id);
                    });
                }
                if(ui::Selectable("Update from file",false,0,pt(150,28))) pick(false,id);
                ui::EndPopup();
            }
            ui::PopStyleVar();
            ui::PopID();
        }
        ui::SetCursorScreenPos(pt(x,y));ui::Dummy(pt(1,step));
    }
    ui::EndChild();
    // Warm packaged artwork once per view. Never launch hidden games for unseen cards.
    if(lib.items.size()<=eagerLimit&&warmed.empty()){
        warmed.insert(prefix);
        for(const auto& [id,p]:lib.items){
            if(!p.problem.empty()||(p.gallery.empty()&&(grid||p.icon.empty())))continue;
            const auto key=prefix+id;
            warmed.insert(key);
            if(images.try_emplace(key).second)gallery.request(key,id,gallerySize,true);
        }
    }
    gallery.retain(visible,warmed);
    // Keep decoded cards across scrolling, filters and tab switches. Protect the current frame.
    size_t bytes=0;
    std::vector<std::pair<Uint64,std::string>> inactive;
    for(auto i=images.begin();i!=images.end();){
        auto& t=i->second;
        if(i->first!=hero){
            if(!t.id&&!visible.count(i->first)&&!warmed.count(i->first)){i=images.erase(i);continue;}
            bytes+=size_t(t.w)*t.h*4;
            if(t.id&&!visible.count(i->first))inactive.emplace_back(t.lastView,i->first);
        }
        ++i;
    }
    const size_t budget=(saver?32u:96u)<<20;
    if(bytes>budget){
        std::sort(inactive.begin(),inactive.end());
        for(const auto& entry:inactive){
            const auto& t=images.at(entry.second);
            bytes-=size_t(t.w)*t.h*4;
            images.erase(entry.second);
            if(bytes<=budget)break;
        }
    }
    if(!change.empty())toggle(change);
    if(!star.empty())favorite(star);
}

void inspector(float x,float w,float h) {
    rect(x,64,w,h-64,rail);rect(x,64,1,h-64,edge);
    x+=21;w-=42;
    if(selected.empty()) {
        image(icons.at("package"),x,98,28,28,muted);
        label(x,141,"Select a package",20,muted,true);return;
    }
    auto& p=lib.items.at(selected);bool active=lib.enabled(selected),star=browser.stars.count(selected);
    label(x,90,p.kind,15,accentInk,true,w-82);
    if(action("star",x+w-72,79,32,32,"","star",rail,star?amber:muted))favorite(selected);
    tooltip(star?"Remove favorite":"Add favorite");
    if(action("open",x+w-34,79,34,32,"","external_link",rail,muted)) openFolder(p.folder);
    tooltip("Open package folder");
    label(x,116,p.title,26,white,true,w);
    label(x,150,p.author+"   /   v"+p.version,15,muted,false,w);
    float ph=std::min({w*9/16,h-386,315.f}),line=183+ph;
    previewPane(p,x,178,w,ph);
    if(action("toggle",x,line+9,w-90,38,active?"Enabled":"Enable",active?"check":"plus",active?highlight:accentInk,active?accentInk:bg))toggle(selected);
    tooltip(active?"Disable this package":"Enable with required packages");
    if(action("update",x+w-82,line+9,37,38,"","refresh"))pick(false,selected);
    tooltip("Update from file");
    if(action("remove",x+w-37,line+9,37,38,"","trash",surface,muted)) {
        confirm("Archive package?","Move "+p.title+" to Archive? You can reinstall it later.","Archive",[this,id=selected]{
            bool wasActive=lib.enabled(id);
            lib.remove(id);
            if(wasActive)slot.clear();
            choose("");refresh();saveState();
            notify("Moved to Archive");
        });
    }
    tooltip("Move to Archive");
    line+=62;
    if(action("overview",x,line,82,33,"Overview","",rail,details?muted:accentInk))details=false;
    if(action("details",x+90,line,85,33,"Technical","",rail,details?accentInk:muted))details=true;
    rect(x,line+34,w,1,edge);rect(x+(details?90:0),line+33,82,2,accentInk);
    ui::SetCursorScreenPos(pt(x,line+50));
    ui::PushID(selected.c_str());
    ui::BeginChild(details?"info":"summary",pt(w,h-line-95));
    ui::PushFont(regular,17*scale);
    ui::PushTextWrapPos((w-14)*scale);
    const auto lineOf=[&](const std::string& text,ImU32 color) {
        if(text.empty()) return;
        ui::PushStyleColor(ImGuiCol_Text,color);ui::TextUnformatted(text.c_str());ui::PopStyleColor();ui::Dummy(pt(0,11));
    };
    if(details) {
        lineOf(p.id+"   /   "+p.compatibility,white);
        lineOf(p.license.empty()?"License unspecified":p.license,muted);
        auto edges=[&](const auto& deps,std::string caption) {
            for(auto& dep:deps)lineOf(caption+dep.id+" "+dep.range,muted);
        };
        edges(p.manifest.required,"Requires   ");edges(p.manifest.optional,"Optional   ");edges(p.manifest.conflicts,"Conflicts   ");
        for(auto& id:p.manifest.overrides)lineOf("Overrides   "+id,muted);
        for(auto& text:p.info)lineOf(text,muted);
        lineOf(p.tags,muted);
        lineOf(p.manifest.gameplay?"Shared with other drivers":"Local only",accentInk);
        lineOf(problem,amber);
    }else {
        lineOf(p.compatibility+"   /   "+p.kind,accentInk);
        lineOf(p.summary,white);
        if(p.description!=p.summary)lineOf(p.description,muted);
        if(p.summary.empty()&&p.description.empty())for(auto& text:p.info)lineOf(text,muted);
    }
    lineOf(p.problem,amber);
    ui::PushStyleColor(ImGuiCol_TextLink,accentInk);
    if(!p.website.empty()&&ui::TextLink("Website"))SDL_OpenURL(p.website.c_str());
    ui::PopStyleColor();
    ui::PopTextWrapPos();ui::PopFont();ui::EndChild();ui::PopID();
}
