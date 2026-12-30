void liveryPage(float x,float w,float h){
    auto& v=wrapView;
    label(x,88,v.dirty?"Livery Editor  *":"Livery Editor",26,white,true);
    if(action("return-workshop",x+w-148,84,148,36,"Workshop","chevron_left")){
        if(v.dirty)confirm("Discard changes?","The applied design stays on your car.","Discard",[this]{editingWrap=false;});
        else editingWrap=false;
        return;
    }
    if(action("save-wrap",x+w-284,84,126,36,"Apply","check",accentInk,bg)){
        v.save(wrap::path(v.id));v.dirty=false;notify("Saved. Restart the game to see your design.");
    }
    if(action("export-wrap",x+w-423,84,129,36,"Export","archive")){
        auto folder=lib.home/"Exports";
        v.save(folder/(v.id+"-"+std::to_string(SDL_GetTicks())+".rvlivery"));
        openFolder(folder);
    }
    if(action("load-wrap",x+w-569,84,136,36,"Import","folder_plus")){
        if(v.dirty)confirm("Replace this draft?","Import a saved design for this car.","Import",[this]{pick(false,"@wrap");});
        else pick(false,"@wrap");
    }
    int next=-1;
    ui::SetCursorScreenPos(pt(x,143));ui::SetNextItemWidth((w-235)*scale);
    if(ui::BeginCombo("##vehicle",v.cars[v.car].title.c_str())){
        for(int i=0;i<int(v.cars.size());i++){
            ui::PushID(i);
            if(ui::Selectable(v.cars[i].title.c_str(),i==v.car))next=i;
            ui::PopID();
        }
        ui::EndCombo();
    }
    if(next>=0&&next!=v.car){
        if(v.dirty)confirm("Switch car?","Discard this unsaved design?","Switch",[this,next]{wrapView.select(next);});
        else v.select(next);
        return;
    }
    if(action("add-art",x+w-219,138,219,38,"Add PNG","plus"))pick(false,"@png");
    float left=w-265;
    const char* views[]={"Left","Right","Top","Front","Rear"};
    for(int i=0;i<5;i++)
        if(action(views[i],x+i*left/5,196,left/5-4,34,views[i],"",v.view==i?accentInk:surface,v.view==i?bg:white))v.view=i;
    rect(x,242,left-4,h-344,surface,10);
    v.pos=pt(x+4,246);v.span=pt(left-12,h-352);
    ui::GetWindowDrawList()->AddCallback(LiveryView::render,&v);
    ui::GetWindowDrawList()->AddCallback(ImDrawCallback_ResetRenderState,nullptr);
    label(x,h-91,"Paint only  /  Select a view before adding a PNG.",15,muted,false,left);
    ui::SetCursorScreenPos(pt(x+left+10,196));
    ui::BeginChild("layers",pt(255,h-264));
    ui::Text("Layers   %d / 10",int(v.layers.size()));
    if(v.layers.empty())ui::TextWrapped("Add a transparent PNG or import a .rvlivery for this vehicle.");
    else{
        ui::PushItemWidth(-1);
        if(ui::BeginCombo("##layer",("Layer "+std::to_string(v.active+1)).c_str())){
            for(int i=0;i<int(v.layers.size());i++){
                auto title=std::to_string(i+1)+"   "+views[v.layers[i].side];
                if(ui::Selectable(title.c_str(),i==v.active)){v.active=i;v.view=v.layers[i].side;}
            }
            ui::EndCombo();
        }
        auto& l=v.layers[v.active];
        ui::Text("Panel");
        if(ui::Combo("##panel",&l.side,views,5)){v.view=l.side;v.dirty=true;}
        auto slide=[&](const char* title,float& n,float lo,float hi){
            ui::TextUnformatted(title);ui::PushID(title);
            if(ui::SliderFloat("##value",&n,lo,hi,"%.2f",ImGuiSliderFlags_AlwaysClamp)){
                n=std::clamp(n,lo,hi);v.view=l.side;v.dirty=true;
            }
            ui::PopID();
        };
        float across=l.side<2?v.length:v.width;
        slide("Horizontal",l.x,-across*.5f,across*.5f);
        slide("Vertical",l.y,l.side==2?-v.length*.5f:0.f,l.side==2?v.length*.5f:v.height);
        slide("Width (m)",l.width,.05f,std::min(12.f,across*1.5f));
        slide("Rotation",l.angle,-180,180);
        if(ui::Button("Fit panel")){
            l.x=0;l.y=l.side==2?0:v.height*.5f;l.width=across;v.dirty=true;v.view=l.side;
        }
        ui::SameLine();
        if(ui::Button("Remove")){
            v.layers.erase(v.layers.begin()+v.active);v.active=std::max(0,v.active-1);v.dirty=true;
        }
        ui::PopItemWidth();
    }
    ui::EndChild();
}
