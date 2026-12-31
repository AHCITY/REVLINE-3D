// Coordinates share a uniform scale, including ultrawide and split-screen views.
void Interface::modHud(const RunView& r) const {
    if(content.elements.empty())return;
    const auto& p=*r.player;
    const float scale=std::min(width_/1280,height_/720);
    const auto numeric=[&](const std::string& f)->double{
        if(f=="steer")return p.steer;
        if(f=="slip")return p.slip;
        if(f=="long_g")return p.longitudinalG;
        if(f=="impact")return p.impact;
        if(f=="offroad")return p.offRoad?1:0;
        if(f=="lane_offset")return p.x;
        if(f=="speed")return p.speed*3.6;
        if(f=="mph")return p.speed*2.236936;
        if(f=="gear")return p.gear;
        if(f=="rpm")return p.rpm;
        if(f=="score")return r.score;
        if(f=="best")return r.best;
        if(f=="chain")return r.combo;
        if(f=="load")return p.lateralG;
        if(f=="distance")return p.s/1000;
        if(f=="combo")return r.multiplier;
        if(f=="fps")return r.fps;
        if(f=="time")return r.mode==Mode::Rush?r.remaining:r.elapsed;
        return p.integrity*100;
    };
    for(int layer=0;layer<=(popup?2:0);++layer)for(size_t i=0;i<content.elements.size();++i){
        const auto& e=content.elements[i];
        if(layer!=(e.interactive()?2:e.popup?1:0))continue;
        if(!e.condition.empty()){
            double n=e.conditionSlot>=0?popupState.items[e.conditionSlot].local:numeric(e.condition);
            if(n<e.low||n>e.high)continue;
        }
        if(!e.second.empty()){
            double n=e.secondSlot>=0?popupState.items[e.secondSlot].local:numeric(e.second);
            if(n<e.secondLow||n>e.secondHigh)continue;
        }
        const auto box=e.bounds(width_,height_);
        const float x=box.x,y=box.y,w=box.w,h=box.h;
        auto c=e.rgba;const auto& f=e.field;
        if(e.kind=="panel"){rect(x,y,w,h,c);continue;}
        if(e.kind=="glass"){
            // Tinted translucent pane with a narrow specular edge and light falloff.
            auto tint=[&](int lift,int alpha){
                auto channel=[&](int bit){return std::min(255u,((c>>bit)&255)+lift)<<bit;};
                return channel(24)|channel(16)|channel(8)|unsigned((c&255)*alpha/255);
            };
            gradient(x,y,w,h,tint(24,235),tint(0,206),true);
            rect(x,y,w,std::min(h,scale),tint(136,180));
            rect(x,y,std::min(w,scale),h,tint(69,120));
            continue;
        }
        if(e.interactive()){
            const auto& row=popupState.items[i];
            const bool focus=popupState.focus==int(i);
            const bool slider=e.kind=="slider",toggle=e.kind=="toggle";
            const unsigned accent=row.locked?kSoft:c;
            const float pad=std::min(w*.05f,8*scale);
            const float switchW=toggle?std::min(w*.22f,36*scale):0;
            if(e.kind!="action")rect(x,y,w,h,focus?0x263f50ee:0x08141ed9);
            if(focus)rect(x,y,std::min(3*scale,w),h,kMint);
            if(toggle){
                float a=x+w-pad-switchW,b=y+h*.5f-switchW*.22f;
                rect(a,b,switchW,switchW*.44f,row.fraction?accent:0x627783ff);
                rect(a+switchW*(row.fraction?.61f:.05f),b+.05f*switchW,.34f*switchW,.34f*switchW,0x0c1722ff);
            }
            if(slider){
                const float a=x+w*.05f,b=y+h*.77f;
                rect(a,b,.9f*w,3*scale,0x688397c0);
                rect(a,b,.9f*w*row.fraction,3*scale,accent);
                rect(a+.9f*w*row.fraction-3*scale,b-3*scale,6*scale,9*scale,kWhite);
            }
            const float labelH=slider?h*.63f:h;
            const float font=std::min(labelH*.77f,24*scale);
            const float available=w-2*pad-(toggle?switchW+pad:0);
            const float size=font*std::min(1.f,available/std::max(.001f,measure(row.label,font,1)));
            text(x+pad,y+(labelH-size)*.5f,row.label,size,row.locked?kSoft:e.kind=="action"?c:kWhite,1);
            continue;
        }
        double v=e.fieldSlot>=0?popupState.items[e.fieldSlot].local:numeric(f);
        float t=std::clamp(float(v/e.limit),0.f,1.f);
        if(e.kind=="bar"){rect(x,y,w*t,h,c);continue;}
        if(e.kind=="lights"){
            for(int i=0;i<12;++i)rect(x+i*w/12,y,w/14,h,t*12>=i+1?(i>=10?content.redline:c):kLine);
            continue;
        }
        if(e.kind=="dial"){
            const float radius=w*.5f;
            auto point=[&](float u,float d){
                float a=(.75f+u*1.5f)*float(kPi);
                glVertex2f(x+radius*(1+d*std::cos(a)),y+radius*(1+d*std::sin(a)));
            };
            glBegin(GL_QUAD_STRIP);
            for(int i=0;i<=96;++i){
                float u=i/96.f;rgba(u<=t?c:kLine);point(u,.98f);point(u,.92f);
            }
            glEnd();
            rgba(c);glBegin(GL_QUADS);
            for(int i=0;i<=40;++i){
                float u=i/40.f,d=i%5?.84f:.74f;
                point(u-.002f,d);point(u+.002f,d);point(u+.002f,.90f);point(u-.002f,.90f);
            }
            glEnd();
            rgba(content.redline);glBegin(GL_TRIANGLES);
            point(t,.94f);point(t-.31f,.042f);point(t+.31f,.042f);glEnd();
            continue;
        }
        std::string s;
        if(e.kind=="label")s=f;
        else if(f=="district")s=r.district?r.district:"";
        else if(f=="time")s=timer(v);
        else s=fixed(v,f=="distance"||f=="load"||f=="long_g"||f=="steer"||f=="impact"||f=="slip"||f=="lane_offset"||f=="combo"?2:0);
        int face=h>32*scale?2:1;
        float size=h*std::min(1.f,w/std::max(1.f,measure(s,h,face)));
        text(e.centered?x+.5f*(w-measure(s,size,face)):x,y+(h-size)*.5f,s,size,c,face);
    }
}
