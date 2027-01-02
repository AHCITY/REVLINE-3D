// All callbacks run on the UI thread after the dialog has finished drawing.
struct Prompt {
    std::string heading,body,button;
    std::function<void()> accept,alternate;
};
std::deque<Prompt> prompts;
bool inspecting=false;
Uint64 modalAt=0,sectionAt=0;
bool animating=false;
struct Motion {float hover=0,press=0;int frame=0;};
std::unordered_map<ImGuiID,Motion> motion;
float entrance(Uint64 start) {
    if(!start||reducedMotion)return 1;
    float t=std::min(1.f,float(SDL_GetTicks()-start)/155.f);
    if(t<1)animating=true;
    return 1-(1-t)*(1-t)*(1-t);
}
Motion feedback(bool hover,bool down) {
    if(reducedMotion)return {float(hover),float(down),ui::GetFrameCount()};
    auto id=ui::GetItemID();
    auto it=motion.find(id);
    if(!hover&&!down&&it==motion.end())return {};
    auto& m=motion[id];
    m.frame=ui::GetFrameCount();
    const float dt=std::min(.032f,ui::GetIO().DeltaTime);
    auto approach=[&](float& t,bool on,float rate) {
        t+=(float(on)-t)*(1-std::exp(-dt*rate));
        if(std::abs(t-float(on))<.01f)t=float(on);else animating=true;
    };
    approach(m.hover,hover,30);
    approach(m.press,down,42);
    return m;
}
void spinner(float x,float y,float radius,ImU32 ink) {
    auto draw=ui::GetWindowDrawList();
    const float a=reducedMotion?0:float(SDL_GetTicks()%1050)*.005984f;
    draw->AddCircle(pt(x,y),radius*scale,tint(rail,ink,.22f),30,2*scale);
    draw->PathArcTo(pt(x,y),radius*scale,a,a+4.1f,24);
    draw->PathStroke(ink,0,2*scale);
    if(!reducedMotion)animating=true;
}
void skeleton(float x,float y,float w,float h){
    rect(x,y,w,h,rail,5);
    if(reducedMotion){image(icons.at("photo"),x+w/2-10,y+h/2-10,20,20,muted);return;}
    // One moving highlight per visible tile while it waits for the worker.
    const float t=float(SDL_GetTicks()%1300)/1300.f;
    float center=x+(t*1.8f-.4f)*w;
    auto dl=ui::GetWindowDrawList();
    auto glow=tint(rail,white,.095f);
    dl->PushClipRect(pt(x,y),pt(x+w,y+h),true);
    dl->AddRectFilledMultiColor(pt(center-w*.4f,y),pt(center,y+h),rail,glow,glow,rail);
    dl->AddRectFilledMultiColor(pt(center,y),pt(center+w*.4f,y+h),glow,rail,rail,glow);
    dl->PopClipRect();
    animating=true;
}
void confirm(std::string heading,std::string body,std::string button,std::function<void()> accept) {
    require(prompts.empty(),"Finish the open dialog first.");
    prompts.push_back({std::move(heading),std::move(body),std::move(button),std::move(accept)});
}
void fail(std::string msg,std::string title="Action failed") {
    if(msg.empty())msg="The operation did not complete.";
    if(msg.size()>12000)msg=msg.substr(0,12000)+"\n…";
    if(section=="Workshop")log=msg;
    if(section=="Health")healthLog=msg;
    if(prompts.size()<6&&(prompts.empty()||prompts.back().body!=msg))
        prompts.push_back({std::move(title),std::move(msg),"Okay",{}});
    status.clear();
}
void messages(float width,float height) {
    if(prompts.empty()||inspecting)return;
    auto& prompt=prompts.front();
    if(!ui::IsPopupOpen("##prompt")){ui::OpenPopup("##prompt");modalAt=SDL_GetTicks();}
    const float amount=entrance(modalAt);
    const float w=std::min(width-64,490.f);
    const float body=std::clamp(regular->CalcTextSizeA(17*scale,FLT_MAX,(w-66)*scale,prompt.body.c_str()).y/scale+16,40.f,height*.42f);
    const float h=body+143;
    ui::SetNextWindowPos(pt(width/2,height/2+10*(1-amount)),ImGuiCond_Always,{.5f,.5f});
    ui::SetNextWindowSize(pt(w,h));
    ui::PushStyleVar(ImGuiStyleVar_WindowRounding,10*scale);
    ui::PushStyleColor(ImGuiCol_PopupBg,rail);
    std::function<void()> accepted;
    bool closed=false;
    if(ui::BeginPopupModal("##prompt",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings)){
        auto pos=ui::GetWindowPos();
        float x=pos.x/scale,y=pos.y/scale;
        auto ink=prompt.accept?accentInk:amber;
        image(icons.at("alert_triangle"),x+23,y+22,24,24,ink);
        label(x+59,y+21,prompt.heading,22,white,true,w-85);
        ui::SetCursorScreenPos(pt(x+24,y+59));
        ui::BeginChild("message",pt(w-48,body));
        ui::PushFont(regular,17*scale);ui::PushTextWrapPos((w-66)*scale);
        ui::TextUnformatted(prompt.body.c_str());
        ui::PopTextWrapPos();ui::PopFont();ui::EndChild();
        rect(x+24,y+h-73,w-48,1,edge);
        bool dismiss=ui::IsKeyPressed(ImGuiKey_Escape,false);
        if(prompt.alternate&&action("remove-design",x+20,y+h-55,147,36,"Remove livery","",surface,amber)){
            accepted=std::move(prompt.alternate);dismiss=true;
        }
        if(prompt.accept){
            if(action("cancel",x+w-260,y+h-55,106,36,"Cancel"))dismiss=true;
            if(ui::IsWindowAppearing())ui::SetItemDefaultFocus();
        }else if(action("copy",x+24,y+h-55,120,36,"Copy details","",surface,white)){
            if(SDL_SetClipboardText(prompt.body.c_str()))notify("Details copied");
            else notify("Clipboard unavailable");
        }
        bool yes=action("okay",x+w-145,y+h-55,121,36,prompt.button,"",accentInk,bg);
        if(!prompt.accept&&ui::IsWindowAppearing())ui::SetItemDefaultFocus();
        if(dismiss||yes){
            if(yes&&!dismiss)accepted=std::move(prompt.accept);
            ui::CloseCurrentPopup();closed=true;
        }
        ui::EndPopup();
    }
    ui::PopStyleColor();ui::PopStyleVar();
    if(closed)prompts.pop_front();
    if(accepted)accepted();
}
