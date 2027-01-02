// Living night sky (render.skylife) and day/night panorama blend (render.skyday).
// Every motion is a pure function of time_, so split-screen views and reflections agree.
// time_ wraps at 1000 s: every period below divides 1000 to keep the loop seamless.
namespace {
struct Dir{float x,y,z;};
Dir skyDir(float az,float el){return {std::sin(az)*std::cos(el),std::sin(el),-std::cos(az)*std::cos(el)};}
// A soft camera-facing sprite, or a thin spike when sx and sy differ.
void sprite(Dir d,float sx,float sy){
    constexpr float R=1000;
    const float flat=std::max(.001f,std::sqrt(d.x*d.x+d.z*d.z));
    const Dir r{-d.z/flat,0,d.x/flat};
    const Dir u{r.y*d.z-r.z*d.y,r.z*d.x-r.x*d.z,r.x*d.y-r.y*d.x};
    for(int c=0;c<4;++c){
        const float a=(c==1||c==2)?1.f:-1.f,b=c>=2?1.f:-1.f;
        glTexCoord2f(a*.5f+.5f,b*.5f+.5f);
        point(R*d.x+r.x*a*sx+u.x*b*sy,R*d.y+u.y*b*sy,R*d.z+r.z*a*sx+u.z*b*sy);
    }
}
Rgb starTint(float k){
    return k<.28f?rgb(166,190,255):k<.70f?rgb(240,244,255):k<.88f?rgb(255,236,205):rgb(255,200,150);
}
}
void WorldRenderer::skyLife(float alpha)const{
    if(alpha<=.01f)return;
    const float t=time_;
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,glow_);
    glBegin(GL_QUADS);
    // Small stars drifting in three parallax layers, one to three turns per loop.
    for(unsigned i=0;i<content.starCount;++i){
        const int layer=i%3;
        const float az=random(i*17+5)*2*pi+content.starDrift*t*2*pi*float(layer+1)/1000.f;
        const float el=std::asin(blend(.035f,.82f,random(i*29+11)));
        const float period=std::array<float,4>{4,5,8,10}[i%4];
        const float twinkle=1-content.twinkle+content.twinkle*std::sin(2*pi*t/period+i*2.4f);
        const float size=1.15f+layer*.38f+random(i*7+3)*.8f;
        color(starTint(random(i*13+1)),alpha*twinkle*(.45f+.22f*layer)*smooth(0,.12f,el));
        sprite(skyDir(az,el),size,size);
    }
    // Shining stars that slowly bloom and dim, with four-point flares.
    for(unsigned i=0;i<18;++i){
        const Dir d=skyDir((random(i*41+7)-.5f)*(i<12?2.4f:2*pi),.07f+random(i*53+9)*.48f);
        const float period=std::array<float,4>{5,8,10,20}[i%4];
        const float p=.5f+.5f*std::sin(2*pi*t/period+i*1.7f);
        const float a=alpha*(.25f+.75f*p*p*p);
        const auto tint=starTint(random(i*61+2));
        const float len=9+15*p;
        color(tint,a*.22f);sprite(d,11,11);
        color(tint,a);sprite(d,2.8f,2.8f);
        color(tint,a*.8f);sprite(d,len,.9f);sprite(d,.9f,len);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    if(!content.meteors){glDisable(GL_BLEND);return;}
    // Travellers with fading trails: quick shooting stars plus one slow comet.
    struct Path{float period,offset,flight,az0,el0,az1,el1,tail,width;};
    static const Path paths[]={
        {12.5f,1.f,1.6f, -.55f,.46f, -.10f,.22f, .55f,1.7f},
        {20.f,8.f,1.9f,   .70f,.52f,  .24f,.26f, .55f,2.0f},
        {25.f,15.f,1.4f,  .02f,.40f,  .42f,.31f, .65f,1.5f},
        {50.f,33.f,2.4f,-1.30f,.58f, -.70f,.20f, .50f,2.4f},
        {100.f,0.f,80.f, -.85f,.20f,  .90f,.37f, .17f,3.0f}};
    for(int n=0;n<5;++n){
        const Path& p=paths[n];
        const float q=std::fmod(t+p.period-p.offset,p.period)/p.flight;
        if(q>1+p.tail)continue;
        const bool comet=n==4;
        const float head=std::min(q,1.f),tail=std::max(0.f,q-p.tail);
        const float fade=(1-smooth(1.f,1+p.tail,q))*smooth(0,.08f,q);
        const auto tint=comet?rgb(120,225,255):rgb(205,222,255);
        const auto at=[&](float k){
            return Dir(skyDir(blend(p.az0,p.az1,k),blend(p.el0,p.el1,k)+(comet?.06f*std::sin(k*pi):0.f)));
        };
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=40;++i){
            const float f=i/40.f,k=blend(tail,head,f);
            const Dir d=at(k);
            const float w=p.width*(.15f+.85f*f);
            color(tint,alpha*fade*f*f*(comet?.65f:.9f));
            point(1000*d.x,1000*d.y+w,1000*d.z);point(1000*d.x,1000*d.y-w,1000*d.z);
        }
        glEnd();
        if(q<=1){
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,glow_);
            glBegin(GL_QUADS);
            const float size=p.width*3.4f;
            color(tint,alpha*fade*.5f);sprite(at(head),size*2,size*2);
            color(rgb(255,255,255),alpha*fade);sprite(at(head),size*.7f,size*.7f);
            glEnd();
            glDisable(GL_TEXTURE_2D);
        }
    }
    glDisable(GL_BLEND);
}
