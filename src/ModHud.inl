// Coordinates share a uniform scale, including ultrawide and split-screen views.
void Interface::modHud(const RunView& r) const {
    if(content.elements.empty())return;
    const auto& p=*r.player;
    const float scale=std::min(width_/1280,height_/720);
    const auto numeric=[&](const std::string& f)->double{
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
    for(int layer=0;layer<=(popup?1:0);++layer)for(const auto& e:content.elements){
        if(e.popup!=bool(layer))continue;
        if(!e.condition.empty()){
            double n=numeric(e.condition);
            if(n<e.low||n>e.high)continue;
        }
        float x=(width_-1280*scale)*.5f+e.x*scale,y=(height_-720*scale)*.5f+e.y*scale;
        float w=e.w*scale,h=e.h*scale;
        auto c=e.rgba;const auto& f=e.field;
        if(e.kind=="panel"){rect(x,y,w,h,c);continue;}
        double v=numeric(f);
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
        else if(e.kind=="action")s=actionLabels[f=="weather"?0:f=="fps"?1:f=="camera_fx"?2:3];
        else if(f=="district")s=r.district?r.district:"";
        else if(f=="time")s=timer(v);
        else s=fixed(v,f=="distance"||f=="load"||f=="combo"?2:0);
        int face=h>32*scale?2:1;
        float size=h*std::min(1.f,w/std::max(1.f,measure(s,h,face)));
        text(x,y+(h-size)*.5f,s,size,c,face);
    }
}
