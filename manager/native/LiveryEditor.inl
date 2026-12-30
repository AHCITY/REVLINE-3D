#include "LiveryControls.inl"
void liveryPage(float x,float w,float h){
    auto& v=wrapView;
    auto& io=ui::GetIO();
    auto* dl=ui::GetWindowDrawList();
    const char* views[]={"Left","Right","Top","Front","Rear"};
    float side=std::clamp(w*.28f,282.f,334.f),left=w-side-16,right=x+left+16;
    const float bottom=h-56,top=188;
    if(v.loading.valid()){
        if(v.loading.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            auto m=v.loading.get();v.select(v.pending,m);
        }else{
            label(x,88,"Livery Editor",27,white,true);
            label(x,156,"Loading "+v.cars.at(v.pending).title,19,white,true,w);
            rect(x,200,w,4,surface);
            rect(x+(w-110)*(.5f+.5f*std::sin(float(ui::GetTime()*4))),200,110,4,accentInk);
            animating=true;return;
        }
    }
    if(v.registryDirty)v.open(lib,true);
    bool keys=!io.WantTextInput&&!dialog&&prompts.empty()&&!ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
    bool ctrl=keys&&io.KeyCtrl;
    if(action("back-studio",x,83,36,36,"","chevron_left")){
        if(v.dirty)confirm("Discard changes?","The applied design stays on your car.","Discard",[this]{editingWrap=false;});
        else editingWrap=false;
        return;
    }
    tooltip("Back to Workshop");
    label(x+48,87,"Livery Editor",25,white,true);
    if(v.dirty)dl->AddCircleFilled(pt(x+208,101),4*scale,accentInk);
    auto history=[&](bool redo,float at){
        bool available=!(redo?v.redo:v.undo).empty();
        bool click=action(redo?"redo":"undo",at,83,64,36,redo?"Redo":"Undo","",surface,available?white:muted);
        tooltip(redo?"Redo  Ctrl+Y":"Undo  Ctrl+Z");
        if(available&&(click||(ctrl&&ui::IsKeyPressed(redo?ImGuiKey_Y:ImGuiKey_Z,false))))v.history(redo);
    };
    history(false,x+w-500);history(true,x+w-430);
    if(action("import-design",x+w-349,83,108,36,"Import","download")){
        if(v.dirty)confirm("Replace draft?","Import a design for the current car and replace unsaved edits?","Import",[this]{pick(false,"@wrap");});
        else pick(false,"@wrap");
    }
    tooltip("Open a ZIP or .rvlivery for this model. Artwork is included.");
    if(action("export-design",x+w-234,83,108,36,"Export","archive")){
        auto path=liveryZip::destination(lib.home,v.cars.at(v.car).title,false);
        liveryZip::Writer zip;
        zip.add("Livery/Design.rvlivery",wrap::pack(v.id,v.layers));
        zip.save(path);openFolder(path.parent_path());
    }
    tooltip("Share one ZIP with all layers and original PNGs");
    if(action("apply-design",x+w-119,83,119,36,"Apply","check",accentInk,bg)||(ctrl&&ui::IsKeyPressed(ImGuiKey_S,false))){
        v.save(wrap::path(v.id));v.savedRevision=v.revision;v.dirty=false;
        notify("Design applied. Restart the game to load it.");
    }
    tooltip("Save to this car  Ctrl+S");
    int next=-1;
    ui::SetCursorScreenPos(pt(x,137));ui::SetNextItemWidth((left-166)*scale);
    if(ui::BeginCombo("##vehicle",v.cars[v.car].title.c_str(),ImGuiComboFlags_HeightRegular)){
        for(int i=0;i<int(v.cars.size());i++){
            ui::PushID(i);
            if(ui::Selectable(v.cars[i].title.c_str(),i==v.car))next=i;
            if(i==v.car)ui::SetItemDefaultFocus();
            ui::PopID();
        }
        ui::EndCombo();
    }
    if(next>=0&&next!=v.car){
        if(v.dirty)confirm("Change vehicle?","This discards the current draft.","Change",[this,next]{wrapView.request(next);});
        else v.request(next);
        return;
    }
    ui::SetCursorScreenPos(pt(x+left-156,137));ui::SetNextItemWidth(156*scale);
    if(ui::BeginCombo("##basepaint",median::paintName(v.paint))){
        for(int i=0;i<median::kPaintCount;i++)if(ui::Selectable(median::paintName(i),i==v.paint))v.paint=i;
        ui::EndCombo();
    }
    tooltip("Preview paint only. Choose your driving color in the garage.");
    if(action("artwork",right,134,side-141,37,"Add PNG","plus",highlight,accentInk)){
        require(v.layers.size()<10,"Ten layers in use. Remove one first.");pick(false,"@png");
    }
    tooltip("Add transparent artwork to the selected projection");
    if(action("template-menu",right+side-133,134,133,37,"Template","archive"))ui::OpenPopup("Paint template");
    tooltip("Export a mesh guide or load a painted template PNG");
    int choice=0;
    if(ui::BeginPopup("Paint template")){
        if(ui::MenuItem("Export template kit"))choice=1;
        if(ui::BeginMenu("Import side PNG")){
            for(int i=0;i<5;++i)if(ui::MenuItem(views[i]))choice=10+i;
            ui::EndMenu();
        }
        if(ui::MenuItem("Import full canvas"))choice=2;
        if(ui::MenuItem("Empty Template Livery"))choice=3;
        ui::EndPopup();
    }
    if(choice==1){
        auto path=liveryZip::destination(lib.home,v.cars.at(v.car).title,true);
        atlas::exportKit(v,path);openFolder(path.parent_path());
    }
    if(choice>=10)pick(false,"@side"+std::to_string(choice-10));
    if(choice==2)confirm("Import painted template?","Replace layers with this car's painted PNG. You can undo before leaving.","Choose PNG",[this]{pick(false,"@template");});
    if(choice==3&&!v.layers.empty())confirm("Empty Template Livery?","Clear this draft. Apply to save the empty design.","Clear",[this]{
        wrapView.remember();wrapView.layers.clear();wrapView.active=0;wrapView.selected=false;
    });
    rect(x,top,left,bottom-top,rail,10);
    float tab=(left-24)/6;
    for(int i=-1;i<5;i++){
        bool current=i<0?v.studio:!v.studio&&v.view==i;
        auto title=i<0?"Orbit":views[i];
        if(action(title,x+14+(i+1)*tab,top+12,tab-4,31,title,"",current?highlight:rail,current?accentInk:muted))v.focus(i);
        tooltip(i<0?"Orbit the car without moving artwork":"Face this panel. Drag artwork in the matching view.");
    }
    float cy=top+53,ch=bottom-cy-49;
    v.pos=pt(x+9,cy);v.span=pt(left-18,ch);
    auto end=pt(x+left-9,cy+ch);
    auto upper=tint(surface,white,.035f),lower=tint(surface,white,.15f);
    dl->AddRectFilledMultiColor(v.pos,end,upper,upper,lower,lower);
    if(v.grid)for(int i=1;i<12;i++){
        auto col=tint(surface,white,i==6?.24f:.14f);
        float fx=v.pos.x+v.span.x*i/12.f,fy=v.pos.y+v.span.y*i/12.f;
        dl->AddLine({fx,v.pos.y},{fx,end.y},col);
        dl->AddLine({v.pos.x,fy},{end.x,fy},col);
    }
    auto ease=[&](float& value,float target){
        if(reducedMotion||std::abs(value-target)<.15f)value=target;
        else {value+=(target-value)*(1-std::exp(-17.f*std::min(io.DeltaTime,.08f)));animating=true;}
    };
    ease(v.yaw,v.targetYaw);ease(v.pitch,v.targetPitch);
    ui::SetCursorScreenPos(v.pos);
    ui::InvisibleButton("canvas",v.span,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight|ImGuiButtonFlags_MouseButtonMiddle);
    bool hover=ui::IsItemHovered(),down=ui::IsItemActive();
    dl->AddCallback(LiveryView::render,&v);
    liveryInput(keys,hover,down);
    label(x+20,cy+10,v.studio?"ORBIT":std::string(views[v.view])+" panel",14,white,true);
    label(x+left-76,cy+10,std::to_string(int(v.zoom*100))+"%",14,white,true);
    if(action("reset-view",x+12,bottom-40,63,30,"Fit"))v.focus(v.studio?-1:v.view);
    if(action("grid-view",x+81,bottom-40,65,30,"Grid","",v.grid?highlight:surface,v.grid?accentInk:white))v.grid=!v.grid;
    if(action("snapping",x+152,bottom-40,64,30,"Snap","",v.snap?highlight:surface,v.snap?accentInk:white))v.snap=!v.snap;
    tooltip("Snap drags to 5 cm and 15 degrees. Hold Ctrl to invert.");
    if(action("handles",x+222,bottom-40,83,30,"Handles","",v.handles?highlight:surface,v.handles?accentInk:white))v.handles=!v.handles;
    tooltip("Drag a corner to scale or the top handle to rotate in a panel view");
    if(action("shortcuts",x+left-110,bottom-40,98,30,"Controls"))ui::OpenPopup("controls");
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,pt(16,14));
    if(ui::BeginPopup("controls")){
        ui::TextUnformatted("CAMERA");
        ui::TextUnformatted("0  Orbit     1-5  Panels     F  Fit     G  Grid");
        ui::TextUnformatted("Wheel  Zoom to pointer   /   Right drag  Orbit");
        ui::TextUnformatted("Middle or Shift + drag  Pan");
        ui::Separator();ui::TextUnformatted("ARTWORK");
        ui::TextUnformatted("Drag  Move   /   Corners  Scale   /   Top handle  Rotate");
        ui::TextUnformatted("Arrows  Nudge     Q/E  Rotate     -/+  Scale");
        ui::TextUnformatted("Alt  Fine steps     Shift  Large steps     S  Snap");
        ui::TextUnformatted("Ctrl + click a number to enter a precise value");
        ui::Separator();ui::TextUnformatted("LAYERS");
        ui::TextUnformatted("PgUp/PgDn  Select    H  Hide    L  Lock    M  Mirror");
        ui::TextUnformatted("Ctrl+D  Copy    Delete  Remove    Ctrl+S  Apply");
        ui::TextUnformatted("Ctrl+Z  Undo     Ctrl+Y  Redo");
        ui::EndPopup();
    }
    ui::PopStyleVar();
    rect(right,top,side,bottom-top,rail,10);
    label(right+15,top+13,"Layers",19,white,true);
    label(right+side-72,top+15,std::to_string(v.layers.size())+" / 10",15,muted);
    if(v.layers.empty()){
        label(right+15,top+68,"Start with a PNG",18,white,true);
        label(right+15,top+99,"Choose a panel, then add artwork.",15,muted,false,side-24);
        label(right+15,top+125,"Up to 2048 px per side.",15,muted);
        label(right+15,top+170,"Or import a saved .rvlivery",15,muted);
        label(right+15,top+192,"made for this vehicle.",15,muted);
        return;
    }
    bool copy=false,opposite=false,remove=false;
    int order=0;
    ui::SetCursorScreenPos(pt(right+12,top+46));
    ui::PushStyleVar(ImGuiStyleVar_ItemSpacing,pt(5,6));
    ui::PushStyleVar(ImGuiStyleVar_FramePadding,pt(7,5));
    ui::BeginChild("layer-controls",pt(side-22,bottom-top-55));
    auto full=ui::GetContentRegionAvail().x;
    float listHeight=std::min(float(v.layers.size())*41.f,h>740?132.f:84.f);
    ui::BeginChild("stack",ImVec2(full,listHeight*scale));
    for(int i=int(v.layers.size())-1;i>=0;i--){
        auto& l=v.layers[i];ui::PushID(i);
        auto p=ui::GetCursorScreenPos();
        float rowWidth=ui::GetContentRegionAvail().x;
        if(ui::Selectable("##select",v.selected&&i==v.active,0,ImVec2(rowWidth-53*scale,35*scale))){
            v.selected=true;v.active=i;v.focus(l.side);
        }
        auto* list=ui::GetWindowDrawList();
        float ratio=26*scale/std::max(l.art->w,l.art->h);
        float ax=ratio*l.art->w/2,ay=ratio*l.art->h/2;
        list->AddImage(ImTextureID(l.art->texture),{p.x+19*scale-ax,p.y+17*scale-ay},{p.x+19*scale+ax,p.y+17*scale+ay});
        std::string text=std::to_string(i+1)+"   "+views[l.side]+"   "+std::to_string(int(l.opacity*100))+"%";
        list->AddText({p.x+39*scale,p.y+9*scale},l.hidden?muted:white,text.c_str());
        ui::SameLine();
        if(ui::Button(l.hidden?"Show":"Hide",pt(47,34))){v.remember();l.hidden=!l.hidden;}
        ui::PopID();
    }
    ui::EndChild();
    if(!v.selected){
        ui::TextWrapped("Select a layer to edit its placement.");
        ui::EndChild();ui::PopStyleVar(2);return;
    }
    auto& l=v.layers[v.active];
    float third=(full-10*scale)/3;
    if(ui::Button("Copy",{third,0})||(ctrl&&ui::IsKeyPressed(ImGuiKey_D,false)))copy=true;
    tooltip("Duplicate the selected artwork");ui::SameLine();
    ui::BeginDisabled(v.active+1==int(v.layers.size()));
    if(ui::Button("Raise",{third,0}))order=1;
    ui::EndDisabled();ui::SameLine();
    ui::BeginDisabled(v.active==0);
    if(ui::Button("Lower",{third,0}))order=-1;
    ui::EndDisabled();
    ui::Checkbox("Lock transform",&l.locked);tooltip("Protect placement while editing. This lock lasts for the current session.");
    ui::BeginDisabled(l.locked);
    ui::Separator();
    ui::TextUnformatted("Projection");
    ui::SameLine();ui::SetNextItemWidth(-1);
    int panel=l.side;
    if(ui::Combo("##panel",&panel,views,5)){
        v.remember();l.side=panel;v.center(l);v.focus(panel);
    }
    auto control=[&](const char* name,float& value,float low,float high,float step,const char* format){
        ui::PushID(name);
        ui::AlignTextToFramePadding();ui::TextUnformatted(name);ui::SameLine(90*scale);
        ui::SetNextItemWidth(-1);
        float n=value;
        bool changed=ui::DragFloat("##precise",&n,step,low,high,format,ImGuiSliderFlags_AlwaysClamp);
        if(changed&&std::isfinite(n)){
            if(!v.adjusting){v.remember();v.adjusting=true;}
            value=std::clamp(n,low,high);
        }
        if(ui::IsItemDeactivated())v.adjusting=false;
        tooltip("Drag to adjust. Ctrl + click to type an exact value. Hold Alt for finer movement.");
        ui::PopID();
    };
    control("X",l.x,-6,6,.005f,"%.3f m");
    control("Y",l.y,-6,6,.005f,"%.3f m");
    control("Width",l.width,.05f,12,.01f,"%.3f m");
    control("Rotation",l.angle,-180,180,.5f,"%.1f deg");
    float alpha=l.opacity*100;
    control("Opacity",alpha,0,100,.4f,"%.1f %%");
    if(alpha!=l.opacity*100)l.opacity=alpha*.01f;
    float half=(full-5*scale)*.5f;
    if(ui::Button(l.mirror?"Unmirror":"Mirror",{half,0})){v.remember();l.mirror=!l.mirror;}
    tooltip("Flip the artwork horizontally");ui::SameLine();
    ui::BeginDisabled(l.side>1);
    if(ui::Button("Other side",{half,0}))opposite=true;
    tooltip("Duplicate symmetrically on the opposite door");
    ui::EndDisabled();
    if(ui::Button("Fit panel",{half,0})){
        v.remember();l.x=0;l.y=l.side==2?0:v.height*.5f;l.width=std::clamp(l.side<2?v.length:v.width,.05f,12.f);v.focus(l.side);
    }
    ui::SameLine();
    remove=ui::Button("Remove",{half,0});
    if(ui::Button("Center on paint",{full,0})){v.remember();v.center(l);v.focus(l.side);}
    tooltip("Return the selected graphic to a paintable surface on this panel");
    ui::EndDisabled();
    ui::EndChild();ui::PopStyleVar(2);
    if(copy||opposite)v.clone(opposite);
    else if(!l.locked&&(remove||(keys&&ui::IsKeyPressed(ImGuiKey_Delete,false)))){
        v.remember();v.layers.erase(v.layers.begin()+v.active);v.active=std::max(0,v.active-1);
    }else if(order){
        v.remember();std::swap(v.layers[v.active],v.layers[v.active+order]);v.active+=order;
    }
}
