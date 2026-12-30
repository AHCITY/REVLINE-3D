// All screen-to-panel input uses the same orthographic scale as the renderer.
void liveryInput(bool keys,bool hover,bool down){
    auto& v=wrapView;
    auto& io=ui::GetIO();
    auto hit=[&](ImGuiKey key){return keys&&!io.KeyCtrl&&ui::IsKeyPressed(key,false);};
    for(int i=0;i<=5;i++)if(hit(ImGuiKey(ImGuiKey_0+i)))v.focus(i-1);
    if(hit(ImGuiKey_F))v.focus(v.studio?-1:v.view);
    if(hit(ImGuiKey_G))v.grid=!v.grid;
    if(hit(ImGuiKey_S))v.snap=!v.snap;
    float u=2*v.extent()/v.span.y;
    ImVec2 origin{v.pos.x+v.span.x*.5f,v.pos.y+v.span.y*.5f};
    auto cursor=io.MousePos;
    if(hover&&io.MouseWheel){
        v.zoom=std::clamp(v.zoom*std::pow(1.16f,io.MouseWheel),.5f,6.f);
        float after=2*v.extent()/v.span.y;
        v.panX+=(cursor.x-origin.x)*(after-u);
        v.panY-=(cursor.y-origin.y)*(after-u);
        u=after;
    }
    if(hover&&ui::IsMouseDoubleClicked(0))v.focus(v.studio?-1:v.view);
    if(ui::IsMouseClicked(0))v.clickCandidate=hover&&!io.KeyShift&&!ui::IsMouseDoubleClicked(0);
    if(ui::IsMouseDragging(0)||io.MouseDown[1]||io.MouseDown[2])v.clickCandidate=false;
    if(ui::IsMouseReleased(0)&&hover&&v.clickCandidate&&v.grip<=0&&io.MouseDragMaxDistanceSqr[0]<io.MouseDragThreshold*io.MouseDragThreshold){
        v.pickPending=true;v.pickPos=cursor;animating=true;
    }
    if(!io.MouseDown[0]){v.dragging=false;v.grip=-1;}
    if(v.selected&&!v.layers.empty()&&keys&&!io.WantTextInput&&!io.KeyCtrl){
        if(hit(ImGuiKey_PageUp)||hit(ImGuiKey_PageDown)){
            v.active=std::clamp(v.active+(hit(ImGuiKey_PageUp)?1:-1),0,int(v.layers.size())-1);
            v.focus(v.layers[v.active].side);
        }
        auto& l=v.layers[v.active];
        if(hit(ImGuiKey_L))l.locked=!l.locked;
        if(hit(ImGuiKey_H)){v.remember();l.hidden=!l.hidden;}
        if(!l.locked){
            if(hit(ImGuiKey_M)){v.remember();l.mirror=!l.mirror;}
            auto axis=[&](ImGuiKey plus,ImGuiKey minus){return int(ui::IsKeyPressed(plus))-int(ui::IsKeyPressed(minus));};
            int dx=axis(ImGuiKey_RightArrow,ImGuiKey_LeftArrow),dy=axis(ImGuiKey_UpArrow,ImGuiKey_DownArrow);
            int rotate=axis(ImGuiKey_Q,ImGuiKey_E),resize=axis(ImGuiKey_Equal,ImGuiKey_Minus);
            if(dx||dy||rotate||resize){
                if(!v.nudging)v.remember();
                v.nudging=true;
                float step=io.KeyAlt?.001f:io.KeyShift?.05f:.01f;
                l.x=std::clamp(l.x+dx*step,-6.f,6.f);l.y=std::clamp(l.y+dy*step,-6.f,6.f);
                l.angle=std::remainder(l.angle+rotate*(io.KeyAlt?.1f:io.KeyShift?15.f:1.f),360.f);
                l.width=std::clamp(l.width+resize*step,.05f,12.f);
            }else if(!ui::IsKeyDown(ImGuiKey_LeftArrow)&&!ui::IsKeyDown(ImGuiKey_RightArrow)&&
                !ui::IsKeyDown(ImGuiKey_UpArrow)&&!ui::IsKeyDown(ImGuiKey_DownArrow)&&!ui::IsKeyDown(ImGuiKey_Q)&&
                !ui::IsKeyDown(ImGuiKey_E)&&!ui::IsKeyDown(ImGuiKey_Minus)&&!ui::IsKeyDown(ImGuiKey_Equal))v.nudging=false;
        }
    }
    bool ready=v.selected&&!v.studio&&!v.layers.empty()&&v.layers[v.active].side==v.view&&!v.layers[v.active].hidden&&
        !v.layers[v.active].locked&&v.yaw==v.targetYaw&&v.pitch==v.targetPitch;
    if(hover)ui::SetMouseCursor(ready?ImGuiMouseCursor_ResizeAll:ImGuiMouseCursor_Hand);
    if(down&&(io.MouseDown[2]||(io.MouseDown[0]&&io.KeyShift))){
        v.panX+=u*io.MouseDelta.x;v.panY-=u*io.MouseDelta.y;return;
    }
    if(down&&(io.MouseDown[1]||(io.MouseDown[0]&&!ready))&&(io.MouseDelta.x||io.MouseDelta.y)){
        v.studio=true;v.targetYaw=v.yaw+=io.MouseDelta.x*.4f;
        v.targetPitch=v.pitch=std::clamp(v.pitch+io.MouseDelta.y*.4f,0.f,90.f);return;
    }
    if(!ready)return;
    auto& l=v.layers[v.active];
    float sx=v.model.body?1:v.model.halfWidth/.94f,sz=v.model.body?1:v.model.halfLength/2.22f;
    float ax=(l.side<2?sz:sx)/u,ay=(l.side==2?sz:1.f)/u;
    ImVec2 mid{origin.x+v.panX/u+l.x*ax,origin.y-(v.panY-(l.side==2?0:v.height*.5f))/u-l.y*ay};
    float rad=l.angle*.01745329252f,c=std::cos(rad),s=std::sin(rad);
    auto screen=[&](float x,float y){return ImVec2{mid.x+(c*x-s*y)*ax,mid.y-(s*x+c*y)*ay};};
    float hw=l.width*.5f,hh=hw*l.art->h/l.art->w;
    ImVec2 corners[]={screen(-hw,-hh),screen(hw,-hh),screen(hw,hh),screen(-hw,hh)};
    ImVec2 rotate=screen(0,hh+24*scale/ay);
    auto nearPoint=[&](ImVec2 p){return std::hypot(cursor.x-p.x,cursor.y-p.y)<10*scale;};
    int grip=0;
    if(v.handles){
        auto* dl=ui::GetWindowDrawList();
        dl->PushClipRect(v.pos,{v.pos.x+v.span.x,v.pos.y+v.span.y},true);
        for(int i=0;i<4;i++){
            dl->AddLine(corners[i],corners[(i+1)%4],accentInk,1.5f*scale);
            if(nearPoint(corners[i]))grip=1;
        }
        dl->AddLine(screen(0,hh),rotate,accentInk,1.5f*scale);
        if(nearPoint(rotate))grip=2;
        auto handle=[&](ImVec2 p){
            dl->AddCircleFilled(p,6*scale,rail);
            dl->AddCircleFilled(p,(nearPoint(p)?5.f:3.5f)*scale,accentInk);
        };
        for(auto p:corners)handle(p);
        handle(rotate);dl->PopClipRect();
        if(hover&&grip)ui::SetMouseCursor(grip==1?ImGuiMouseCursor_ResizeNWSE:ImGuiMouseCursor_Hand);
    }
    if(down&&ui::IsMouseClicked(0)){
        v.grip=grip;v.start=cursor;v.startX=l.x;v.startY=l.y;v.startAngle=l.angle;v.startWidth=l.width;
    }
    if(!down||v.grip<0||!ui::IsMouseDragging(0))return;
    if(!v.dragging){v.remember();v.dragging=true;}
    auto snapped=[&](float value,float step){return v.snap!=io.KeyCtrl?std::round(value/step)*step:value;};
    auto delta=[&](ImVec2 p){return ImVec2{(p.x-mid.x)/ax,(mid.y-p.y)/ay};};
    auto a=delta(v.start),b=delta(cursor);
    if(v.grip==1){
        float ratio=std::hypot(b.x,b.y)/std::max(.001f,std::hypot(a.x,a.y));
        l.width=std::clamp(snapped(v.startWidth*ratio,.05f),.05f,12.f);
    }else if(v.grip==2){
        float turn=(std::atan2(b.y,b.x)-std::atan2(a.y,a.x))*57.29578f;
        l.angle=std::remainder(snapped(v.startAngle+turn,15.f),360.f);
    }else{
        l.x=std::clamp(snapped(v.startX+(cursor.x-v.start.x)/ax,.05f),-6.f,6.f);
        l.y=std::clamp(snapped(v.startY-(cursor.y-v.start.y)/ay,.05f),-6.f,6.f);
    }
}
