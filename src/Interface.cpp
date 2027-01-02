#include "Interface.h"
#include <stb_image.h>

#include <SDL3/SDL_opengl.h>
#include "Mipmaps.h"
#include <filesystem>
#include <fstream>
#include <SDL3/SDL.h>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <algorithm>
#include <cstdio>
#include <vector>

namespace median {
namespace {
constexpr unsigned kWhite=0xf0f8f6ff, kSoft=0xa8bec9ff, kMint=0x72eed1ff;
constexpr unsigned kAmber=0xffb87dff, kRed=0xff716bff, kLine=0x60788970;
constexpr unsigned kPanel=0x08131ae6, kDeep=0x091822fa;

void rgba(unsigned c) { glColor4ub(c>>24,(c>>16)&255,(c>>8)&255,c&255); }
void rect(float x,float y,float w,float h,unsigned c) {
    if(w<=0||h<=0) return;
    rgba(c);
    glBegin(GL_QUADS);
    glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h);
    glEnd();
}
void gradient(float x,float y,float w,float h,unsigned first,unsigned last,bool vertical=false) {
    glBegin(GL_QUADS);
    rgba(first); glVertex2f(x,y);
    rgba(vertical?first:last); glVertex2f(x+w,y);
    rgba(last); glVertex2f(x+w,y+h);
    rgba(vertical?last:first); glVertex2f(x,y+h);
    glEnd();
}
void line(float x,float y,float w,unsigned c=kLine) {rect(x,y,w,1,c);}
void chip(float x,float y,float w,float h,unsigned c) {
    rgba(c);
    glBegin(GL_POLYGON);
    glVertex2f(x,y); glVertex2f(x+w-9,y); glVertex2f(x+w,y+9);
    glVertex2f(x+w,y+h); glVertex2f(x,y+h);
    glEnd();
}
std::string count(int value) {
    std::string s=std::to_string(std::max(0,value));
    for (int i=static_cast<int>(s.size())-3;i>0;i-=3) s.insert(static_cast<std::size_t>(i),",");
    return s;
}
std::string fixed(double v,int decimals=1) {
    char s[48];
    std::snprintf(s,sizeof s,"%.*f",decimals,v);
    return s;
}
std::string timer(float seconds) {
    const int n=std::max(0,static_cast<int>(std::ceil(seconds)));
    char s[24];
    std::snprintf(s,sizeof s,"%d:%02d",n/60,n%60);
    return s;
}
float top(Screen s) {
    switch (s) {
    case Screen::DriverControls: case Screen::Network: case Screen::Vehicle: return 158;
    case Screen::Home: return 155;
    case Screen::Lobby: return 159;
    case Screen::Seat: return 173;
    case Screen::TeamResults: return 465;
    case Screen::Settings: return 151;
    case Screen::Display: return 194;
    case Screen::ConfirmDisplay: return 270;
    case Screen::Garage: return 194;
    case Screen::Records: return 550;
    case Screen::Controls: return 153;
    case Screen::Results: return 462;
    case Screen::Pause: return 304;
    default: return 0;
    }
}
float spacing(Screen s) {
    if(s==Screen::Garage&&content.garageX>=0)return content.garageStep;
    if(s==Screen::Home) return 45;
    if(s==Screen::Network)return 47;
    if(s==Screen::Lobby) return 42;
    if(s==Screen::Seat) return 53;
    if(s==Screen::Controls) return 37;
    if(s==Screen::Display) return 40;
    if(s==Screen::Settings||s==Screen::Vehicle) return 30;
    if(s==Screen::Records) return 43;
    return 49;
}
float menuWidth(Screen s) {
    if(s==Screen::Controls||s==Screen::Seat) return 504;
    if(s==Screen::Network||s==Screen::Vehicle)return 508;
    if(s==Screen::Lobby) return 496;
    if(s==Screen::Records) return 640;
    if(s==Screen::Home) return 421;
    return s==Screen::Settings||s==Screen::Display||s==Screen::ConfirmDisplay ? 535 : 435;
}
float menuLeft(float width,Screen screen){
    if(screen==Screen::Garage&&content.garageX>=0)return content.garageX*std::max(0.f,width-menuWidth(screen));
    const float margin=std::max(45.f,width*.058f);
    return screen==Screen::Garage&&content.studioMesh&&content.studioRight?
        std::max(margin,width-margin-menuWidth(screen)):margin;
}
int settingsGroup(const MenuView& m,int i) {
    if(m.screen==Screen::Settings)return i<3?0:i<6?1:i<8?2:3;
    if(m.screen==Screen::Vehicle&&m.rows.size()>=13)return i<3?0:i<7?1:i<11?2:3;
    return -1;
}
float rowOffset(const MenuView& m,int i) {
    auto screen=m.screen;
    if(screen==Screen::Garage&&content.garageX>=0)return content.garageY+spacing(screen)*i;
    const int group=settingsGroup(m,i);
    if(group>=0)return 149.f+spacing(screen)*i+19*(group+1);
    return top(screen)+spacing(screen)*i+(screen==Screen::Home&&i>=5?18:screen==Screen::Lobby&&i>=6?12:0);
}
} // namespace

const char* modeTitle(Mode mode) {
    switch (mode) {
    case Mode::Flow: return "Endless";
    case Mode::Rush: return content.timed.custom()?content.timed.name.c_str():"90-Second Rush";
    default: return "Practice";
    }
}
const char* cameraTitle(int camera) {
    constexpr const char* names[]{"Chase","Cockpit","Hood","Bumper","Free Mouse Orbit"};
    return names[std::clamp(camera,0,4)];
}

bool Interface::loadFont(Font& f,int size,int weight) {
    f.pixels=size;
    f.cellW=size+8;
    f.cellH=static_cast<int>(std::ceil(size*1.40f))+6;
    f.width=256;
    f.height=128;
    while(f.width<f.cellW*16) f.width*=2;
    while(f.height<f.cellH*6) f.height*=2;
    const auto base=SDL_GetBasePath();
    if(!base) return false;
    // Only the two distributed Barlow faces are used, never untrusted mod data.
    const auto path=std::filesystem::u8path(base)/"assets"/(weight<600?"Barlow-Regular.ttf":"Barlow-Bold.ttf");
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    auto length=input.tellg();
    if(length<1024||length>1024*1024) return false;
    std::vector<unsigned char> face(static_cast<size_t>(length));
    if(!input.seekg(0).read(reinterpret_cast<char*>(face.data()),length)) return false;
    stbtt_fontinfo font{};
    if(!stbtt_InitFont(&font,face.data(),0)) return false;
    const float scale=stbtt_ScaleForMappingEmToPixels(&font,float(size));
    std::vector<unsigned char> alpha(static_cast<size_t>(f.width)*f.height);
    for(int ch=32;ch<127;++ch) {
        int x0,y0,x1,y1,advance;
        stbtt_GetCodepointHMetrics(&font,ch,&advance,nullptr);
        f.advance[ch]=static_cast<int>(std::round(scale*advance));
        stbtt_GetCodepointBitmapBox(&font,ch,scale,scale,&x0,&y0,&x1,&y1);
        const int i=ch-32;
        int x=(i%16)*f.cellW+3+x0,y=(i/16)*f.cellH+2+size+y0;
        if(x<0||y<0||x+x1-x0>f.width||y+y1-y0>f.height) return false;
        if(x1>x0&&y1>y0)
            stbtt_MakeCodepointBitmap(&font,alpha.data()+y*f.width+x,x1-x0,y1-y0,f.width,scale,scale,ch);
    }
    glGenTextures(1,&f.texture);
    if (!f.texture) return false;
    glBindTexture(GL_TEXTURE_2D,f.texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA8,f.width,f.height,0,GL_ALPHA,GL_UNSIGNED_BYTE,alpha.data());
    glBindTexture(GL_TEXTURE_2D,0);
    return glGetError()==GL_NO_ERROR;
}

bool Interface::fontSet(int tier) {
    // Rasterize small type at the display's actual pixel density. Quantized
    // tiers avoid rebuilding atlases on every pixel during a live resize.
    Font fresh[4]{};
    constexpr int sizes[]={17,19,55,13};
    constexpr int weights[]={400,600,700,600};
    for(int i=0;i<4;++i) {
        const int pixels=std::min(120,(sizes[i]*tier+2)/4);
        if(!loadFont(fresh[i],pixels,weights[i])) {
            for(auto& f:fresh) if(f.texture) glDeleteTextures(1,&f.texture);
            return false;
        }
    }
    for(auto& f:fonts_) if(f.texture) glDeleteTextures(1,&f.texture);
    for(int i=0;i<4;++i) fonts_[i]=fresh[i];
    fontTier_=tier;
    return true;
}
bool Interface::init() { return fontSet(4)&&initDial(); }
const Interface::Font& Interface::fontFor(int face,float size) const {
    return fonts_[face==1&&size<=15 ? 3 : face];
}
void Interface::release() {
    for(auto& pair:art_)if(pair.second)glDeleteTextures(1,&pair.second);
    art_.clear();
    glDeleteTextures(3,dial_);
    for(auto& id:dial_) id=0;
    for (auto& f : fonts_) if (f.texture) { glDeleteTextures(1,&f.texture); f.texture=0; }
}
void Interface::resize(int w,int h) {
    scale_=std::max(.1f,std::min(w/1280.f,h/720.f));
    int tier=std::clamp(static_cast<int>(scale_*4+.5f),3,12);
    if(tier!=fontTier_) fontSet(tier);
    width_=w/scale_; height_=h/scale_;
}
void Interface::begin() const {
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0,width_,height_,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST); glDisable(GL_FOG); glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE); glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
void Interface::end() const {
    glPopAttrib(); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
}
void Interface::text(float x,float y,const std::string& word,float size,unsigned col,int face) const {
    const Font& f=fontFor(face,size);
    if(!f.texture) return;
    const float scale=std::round(size*scale_)/(scale_*f.pixels);
    y=std::round(y*scale_)/scale_;
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,f.texture); rgba(col);
    glBegin(GL_QUADS);
    for(unsigned char original : word) {
        const int ch=original>=32&&original<127 ? original : '?';
        if(ch!=32) {
            const int i=ch-32;
            const float u=(i%16)*static_cast<float>(f.cellW),v=(i/16)*static_cast<float>(f.cellH);
            const float left=std::round((x-3*scale)*scale_)/scale_,rightEdge=left+f.cellW*scale, bottom=y+f.cellH*scale;
            glTexCoord2f(u/f.width,v/f.height); glVertex2f(left,y);
            glTexCoord2f((u+f.cellW)/f.width,v/f.height); glVertex2f(rightEdge,y);
            glTexCoord2f((u+f.cellW)/f.width,(v+f.cellH)/f.height); glVertex2f(rightEdge,bottom);
            glTexCoord2f(u/f.width,(v+f.cellH)/f.height); glVertex2f(left,bottom);
        }
        x+=f.advance[ch]*scale;
    }
    glEnd(); glDisable(GL_TEXTURE_2D);
}
float Interface::measure(const std::string& word,float size,int face) const {
    const auto& f=fontFor(face,size);
    int px=0;
    for (unsigned char ch : word) px+=f.advance[ch>=32&&ch<127 ? ch : '?'];
    return px*std::round(size*scale_)/(scale_*f.pixels);
}
void Interface::right(float x,float y,const std::string& s,float sz,unsigned c,int f) const {
    text(x-measure(s,sz,f),y,s,sz,c,f);
}
void Interface::center(float x,float y,const std::string& s,float sz,unsigned c,int f) const {
    text(x-measure(s,sz,f)*.5f,y,s,sz,c,f);
}
// Keep the arrow targets fixed while cycling names of different lengths.
static float garageSpan(const Row& row){return row.title=="Car"?300.f:180.f;}
int Interface::clickDirection(const MenuView& m,int px) const {
    if(!m.studioPage.empty()){
        int index=0;
        for(auto& it:(m.screen==Screen::Home?content.homeItems:content.studioItems))if(it.page==m.studioPage&&it.interactive()&&index++==m.focus)
            return px/scale_<it.left(width_,it.amount(m.studioClock))+it.span(width_)*.5f?-1:1;
    }
    const auto& row=m.rows[m.focus];
    if(!row.adjustable) return 1;
    const float rightEdge=menuLeft(width_,m.screen)+menuWidth(m.screen)-14;
    const float left=rightEdge-(m.screen==Screen::Garage?garageSpan(row):measure("<  "+row.value+"  >",19,1));
    const float x=px/scale_;
    return x>left-10&&x<(left+rightEdge)*.5f ? -1:1;
}

int Interface::volumeAt(const MenuView& m,int px) const {
    float t=(px/scale_-menuLeft(width_,m.screen)-menuWidth(m.screen)+263)/140.f;
    return t<0||t>1?-1:int(std::round(t*100));
}
int Interface::hit(const MenuView& m,int px,int py) const {
    if(!m.studioPage.empty()){
        float x=px/scale_,y=py/scale_;
        int index=0,result=-1;
        for(auto& it:(m.screen==Screen::Home?content.homeItems:content.studioItems))if(it.page==m.studioPage&&it.interactive()){
            float a=it.amount(m.studioClock);
            float u=x-it.left(width_,a),v=y-it.top(height_,a);
            if(a>0&&u>=0&&v>=0&&u<it.span(width_)&&v<it.high(height_))result=index;
            ++index;
        }
        return result;
    }
    const float x=px/scale_, y=py/scale_-(height_-720)*.5f;
    const float left=menuLeft(width_,m.screen);
    if(x<left||x>left+menuWidth(m.screen)) return -1;
    for(int i=0;i<static_cast<int>(m.rows.size());++i) {
        const float dy=y-rowOffset(m,i);
        if(dy>=0&&dy<spacing(m.screen)) return i;
    }
    return -1;
}

// Cache coverage at twice the design resolution. Premultiplied mipmaps keep
// the black edge of the drop shadow out of the light marks when downscaled.
bool Interface::initDial() {
    constexpr int n=512;
    std::vector<unsigned char> plate(n*n*4), fill(n*n*4);
    const auto saturate=[](float t) {return std::clamp(t,0.f,1.f);};
    const auto join=[](float a,float b) {
        const float d=std::max(0.f,7.f-std::abs(a-b));
        return std::max(a,b)+d*d/28;
    };
    const auto outline=[&](float x,float y,float r) {
        return join(r-104,join(y-86,.396f*std::abs(x)+.918f*y-95.f));
    };
    for(int j=0;j<n;++j) for(int i=0;i<n;++i) {
        const float x=(i+.5f-n/2)*.5f,y=(j+.5f-n/2)*.5f;
        const float r=std::sqrt(x*x+y*y);
        const float shadow=std::max(0.f,outline(x,y-4,std::sqrt(x*x+(y-4)*(y-4))));
        const float dist=outline(x,y,r);
        const float alpha=saturate(.5f-dist/1.18f);
        const auto px=(j*n+i)*4;
        float a=.34f*std::exp(-shadow*shadow/72.f)*(1-alpha);
        float red=0,green=0,blue=0;
        const auto layer=[&](unsigned c,float amount) {
            const float weight=amount*(c&255)/255.f;
            red=red*(1-weight)+(c>>24)*weight;
            green=green*(1-weight)+((c>>16)&255)*weight;
            blue=blue*(1-weight)+((c>>8)&255)*weight;
            a=a*(1-weight)+weight;
        };
        layer(0x06111bea,alpha);
        if(r>76&&r<105) {
            float deg=std::atan2(y,x)*static_cast<float>(180/kPi)-137;
            if(deg<-47) deg+=360;
            const float span=std::min(deg,266.f-deg)*r*.017453293f;
            const auto cover=[&](float d) {return saturate(.5f+d/.84f);};
            const float ring=cover(std::min({r-92.f,99.f-r,span}));
            const bool high=deg>=232.75f;
            layer(0xacccdc65,cover(std::min(.43f-std::abs(r-102),span)));
            layer(high?0x9b353acc:0x475761c0,ring);
            const int tick=std::clamp(static_cast<int>(std::round(deg/6.65f)),0,40);
            const bool major=tick%5==0;
            const float tickEdge=(major?1.2f:.62f)-std::abs(deg-tick*6.65f)*r*.017453293f;
            layer(tick>=35?content.redline:major?kWhite:0xb1cad8e0,
                  cover(std::min({tickEdge,r-(major?79.f:85.f),90.f-r})));
            const unsigned light=high?content.redline:content.accent;
            for(int k=0;k<4;++k)
                fill[px+k]=static_cast<unsigned char>(((light>>(24-8*k))&255)*ring+.5f);
        }
        plate[px]=static_cast<unsigned char>(red+.5f);
        plate[px+1]=static_cast<unsigned char>(green+.5f);
        plate[px+2]=static_cast<unsigned char>(blue+.5f);
        plate[px+3]=static_cast<unsigned char>(255*saturate(a)+.5f);
    }
    glGenTextures(3,dial_);
    const auto upload=[](GLuint id,int w,int h,const std::vector<unsigned char>& data) {
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        return uploadMipmaps(GL_RGBA8,w,h,GL_RGBA,data);
    };
    // A small rotating pointer texture avoids stair-stepping and discrete angle jumps.
    std::vector<unsigned char> pointer(128*32*4);
    for(int j=0;j<32;++j) for(int i=0;i<128;++i) {
        const float x=(i+.5f)*.25f,y=(j+.5f)*.25f-4;
        const float distance=std::min({x-1.f,31.f-x,x*.10f-std::abs(y)});
        const float v=saturate(.5f+distance/.92f);
        for(int c=0;c<4;++c) pointer[(j*128+i)*4+c]=static_cast<unsigned char>(255*v+.5f);
    }
    const bool ok=upload(dial_[0],n,n,plate)&&upload(dial_[1],n,n,fill)&&upload(dial_[2],128,32,pointer);
    glBindTexture(GL_TEXTURE_2D,0);
    return ok&&glGetError()==GL_NO_ERROR;
}

void Interface::dialFace(float rpm) const {
    glEnable(GL_TEXTURE_2D);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    rgba(0xffffffff);
    const auto sprite=[](GLuint id,float x,float y,float w,float h) {
        glBindTexture(GL_TEXTURE_2D,id);
        glBegin(GL_QUADS);
        glTexCoord2f(0,0);glVertex2f(x,y);
        glTexCoord2f(1,0);glVertex2f(x+w,y);
        glTexCoord2f(1,1);glVertex2f(x+w,y+h);
        glTexCoord2f(0,1);glVertex2f(x,y+h);
        glEnd();
    };
    sprite(dial_[0],-128,-128,256,256);
    const float degrees=137+266*rpm;
    glBindTexture(GL_TEXTURE_2D,dial_[1]);
    glBegin(GL_TRIANGLE_FAN);
    glTexCoord2f(.5f,.5f);glVertex2f(0,0);
    for(int i=0;i<=12;++i) {
        const float t=(134+(degrees-134)*i/12)*static_cast<float>(kPi/180);
        const float x=110*std::cos(t),y=110*std::sin(t);
        glTexCoord2f(.5f+x/256,.5f+y/256); glVertex2f(x,y);
    }
    glEnd();
    glPushMatrix();
    glRotatef(degrees,0,0,1);
    sprite(dial_[2],76,-4,32,8);
    glPopMatrix();
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
}

#include "ModHud.inl"
void Interface::drawInstruments(const RunView& r) const {
    begin();
    const Player& p=*r.player;
    const float margin=30, edge=width_-margin;
    const unsigned accent=content.accent, hot=content.redline;
    const int speed=static_cast<int>(p.speed*3.6f+.5f);
    const float rpm=std::clamp(p.rpm/8000.f,0.f,1.f);
    if(!content.hideScore||!content.hideStatus)
        gradient(0,0,width_,146,0x030910dc,0x03091000,true);
    if(!content.hideScore) {
        text(margin,23,r.district?r.district:"",13,accent,1);
        const std::string points=count(r.score);
        text(margin-1,39,points,42,kWhite,2);
        if(r.best>0&&r.mode!=Mode::Practice)
            text(margin,92,"BEST   "+count(r.best),13,0xcbdae2ff,1);
        if(r.combo>0) {
            const float left=margin+measure(points,42,2)+24;
            rect(left-11,49,1,33,0xeffffff0);
            text(left,45,fixed(r.multiplier,2)+"x",22,accent,1);
            text(left+74,51,std::to_string(r.combo)+" CHAIN",13,kWhite,1);
            rect(left,77,146,3,0x576876cf);
            rect(left,77,146*std::clamp(r.comboTime/5.2f,0.f,1.f),3,accent);
        }
        if(r.event.id&&r.eventAge<1.45f) {
            const auto grade=r.event.grade;
            const char* tag=grade==PassGrade::Razor?"RAZOR":grade==PassGrade::Close?"CLOSE PASS":"PASS";
            const float alpha=std::clamp((1.45f-r.eventAge)*3.f,0.f,1.f);
            const unsigned tint=grade==PassGrade::Razor?kAmber:accent;
            const float cx=width_*.5f;
            const std::string label=std::string(tag)+"    +"+count(r.event.points);
            const float w=measure(label,19,1)+34;
            const float y=31+7*std::max(0.f,1-r.eventAge*9);
            rect(cx-w*.5f,y,w,34,0x07121a00|static_cast<unsigned>(alpha*212));
            rect(cx-w*.5f,y,3,34,(tint&0xffffff00)|static_cast<unsigned>(alpha*255));
            center(cx,y+5,label,19,(tint&0xffffff00)|static_cast<unsigned>(alpha*255),1);
        }
    }
    if(!content.hideStatus) {
        const bool rush=r.mode==Mode::Rush;
        right(edge,22,rush?(content.timed.goal?count(content.timed.goal)+" PTS   ":"RUSH    ")+timer(r.remaining):modeTitle(r.mode),22,
              rush&&r.remaining<12?kAmber:kWhite,1);
        right(edge,54,fixed(p.s/1000,2)+" km",13,kSoft,1);
        if(r.mode!=Mode::Practice) {
            for(int i=0;i<6;++i) {
                const float fill=std::clamp(p.integrity*6-i,0.f,1.f);
                rect(edge-16-i*19,83,16,3,0x71849388);
                rect(edge-16-i*19,83,16*fill,3,p.integrity<.4f?hot:accent);
            }
        }
    }
    if(!content.hideDial) {
        const float k=content.gaugeScale;
        const float cx=content.gaugeCorner?edge-103*k:margin+103*k;
        const float cy=height_-116*k;
        glPushMatrix();
        glTranslatef(cx,cy,0);
        glScalef(k,k,1);
        dialFace(rpm);
        for(int i=0;i<=8;++i) {
            const float t=(137.f+266.f*i/8)*static_cast<float>(kPi/180);
            const float q[]={std::cos(t),std::sin(t)};
            center(q[0]*69,q[1]*69-8,std::to_string(i),13,i>=7?hot:kWhite,1);
        }
        center(0,-51,"RPM x 1000",11,kSoft,1);
        center(0,-39,std::to_string(speed),55,kWhite,2);
        center(0,21,"KM/H",13,kSoft,1);
        rect(-17,43,34,33,rpm>=.89f?hot:accent);
        center(0,42,std::to_string(p.gear),27,0x07121bff,2);
        if(r.lights) {
            const unsigned lamp=r.high?0x76c9ffff:accent;
            for(int i=0;i<3;++i) rect(-53,60+4*i,10,2,lamp);
            rgba(lamp); glBegin(GL_LINE_STRIP);
            for(int i=0;i<=12;++i) {
                const float a=static_cast<float>(kPi*i/12);
                glVertex2f(-40+9*std::sin(a),65+6*std::cos(a));
            }
            glVertex2f(-40,71);glEnd();
        }
        glPopMatrix();
    }
    for(const auto& w:content.widgets) {
        const auto& f=w.field;
        std::string value;
        if(f=="speed") value=std::to_string(speed)+" KM/H";
        if(f=="gear") value="G"+std::to_string(p.gear);
        if(f=="rpm") value=fixed(p.rpm,0)+" RPM";
        if(f=="score") value=count(r.score);
        if(f=="distance") value=fixed(p.s/1000,2)+" km";
        if(f=="time") value=timer(r.mode==Mode::Rush?r.remaining:r.elapsed);
        if(f=="district") value=r.district?r.district:"";
        if(f=="load") value=fixed(p.lateralG,2)+" G";
        if(f=="combo") value=fixed(r.multiplier,2)+"x";
        if(f=="integrity") value=fixed(p.integrity*100,0)+"%";
        text(w.x*width_/1280,w.y*height_/720,value,w.size,w.color,w.size>32?2:1);
    }
    modHud(r);
    if(r.showFps) text(margin,115,fixed(r.fps,0)+" FPS    P95 "+fixed(r.p95)+" ms",13,kSoft,1);
    if(p.offRoad) center(width_*.5f,height_*.71f,"SHOULDER    /    SCORE PAUSED",15,kAmber,1);
    if(r.cameraAge<1.1f) {
        if(content.gaugeCorner) text(margin,height_-45,cameraTitle(r.camera),15,kWhite,1);
        else right(edge,height_-45,cameraTitle(r.camera),15,kWhite,1);
    }
    end();
}

// The full-window font atlas stays resident when successive tiles differ in size.
void Interface::splitHud(int w,int h,const RunView& r,const SplitHud& s) {
    const float scale=scale_,sw=width_,sh=height_;
    scale_=std::max(.05f,std::min(w/515.f,h/466.f));
    width_=w/scale_; height_=h/scale_;
    begin();
    const auto& p=*r.player;
    const float x=16, edge=width_-x, bottom=height_-16;
    const auto color=s.tint;
    const bool rush=r.mode==Mode::Rush;
    if(content.fullHud){
        modHud(r);
        if(r.showFps)right(edge,8,fixed(r.fps,0)+" FPS",13,kWhite,1);
        if(!s.connection.empty())center(width_*.5f,70,s.connection,14,kAmber,1);
        if(p.offRoad)center(width_*.5f,height_*.7f,"SHOULDER",14,kAmber,1);
    } else {
    gradient(0,0,width_,101,0x020811f0,0x02081100,true);
    rect(0,0,width_,2,color);
    rect(0,0,2,height_,0x030a12ef);rect(width_-2,0,2,height_,0x030a12ef);
    rect(0,height_-2,width_,2,0x030a12ef);
    text(x,10,"P"+std::to_string(s.index+1)+"   "+*s.name,16,color,1);
    const auto points=count(r.score);
    text(x,29,points,29,kWhite,2);
    if(r.combo>0) {
        const float a=x+measure(points,29,2)+13;
        text(a,31,fixed(r.multiplier,2)+"x",16,color,1);
        rect(a,53,56,3,kLine);
        rect(a,53,56*r.comboTime/5.2f,3,color);
    }
    right(edge,9,rush?timer(r.remaining):fixed(p.s/1000,2)+" KM",19,rush&&r.remaining<10?kAmber:kWhite,1);
    right(edge,35,s.rank.empty()?"TEAM   "+count(s.total):s.rank,15,color,1);
    if(!s.connection.empty()) center(width_*.5f,91,s.connection,15,kAmber,1);
    if(r.mode!=Mode::Practice) {
        for(int i=0;i<6;++i) {
            rect(edge-16-i*19,60,16,4,kLine);
            rect(edge-16-i*19,60,16*std::clamp(p.integrity*6-i,0.f,1.f),4,p.integrity<.4f?kRed:color);
        }

    }
    if(r.showFps) text(x,66,fixed(r.fps,0)+" FPS    P95 "+fixed(r.p95)+" ms",14,kWhite,1);
    const float rpm=std::clamp(p.rpm/8000.f,0.f,1.f);
    if(!s.out) {
        if(!s.start) for(auto mark:s.markers) {
            if(!mark.index) continue;
            const float cx=mark.u*width_,y=mark.v*height_-30;
            if(cx<32||cx>width_-32||y<81||y>height_-120) continue;
            chip(cx-17,y,34,22,0x050d17dc);
            center(cx,y+2,"P"+std::to_string(mark.index),14,mark.color,1);
            rect(cx-9,y+21,18,2,mark.color);
        }
        const std::string speed=std::to_string(static_cast<int>(p.speed*3.6f+.5f));
        if(r.classicHud) {
            gradient(edge-186,bottom-84,202,100,0x06101900,0x061019ef,true);
            right(edge-59,bottom-68,speed,46,kWhite,2);
            right(edge,bottom-46,"KM/H",14,kSoft,1);
            right(edge,bottom-26,"G"+std::to_string(p.gear),16,color,1);
            rect(edge-154,bottom-9,154,5,kLine);rect(edge-154,bottom-9,154*rpm,5,rpm>.88f?kRed:color);
        } else {
            glPushMatrix();glTranslatef(edge-78,bottom-64,0);
            glPushMatrix();glScalef(.74f,.74f,1);dialFace(rpm);glPopMatrix();
            center(0,-43,"RPM",11,kSoft,1);
            center(0,-32,speed,42,kWhite,2);
            center(0,11,"KM/H",12,kSoft,1);
            rect(-14,31,28,25,rpm>.89f?kRed:color);
            center(0,30,std::to_string(p.gear),21,0x07121bff,2);
            if(r.lights) text(-42,34,r.high?"HI":"LO",12,r.high?0x76c9ffff:color,1);
            glPopMatrix();
        }
        if(r.event.id&&r.eventAge<1.25f) {
            chip(x,bottom-40,175,38,kDeep);
            text(x+9,bottom-33,std::string(r.event.grade==PassGrade::Razor?"RAZOR":r.event.grade==PassGrade::Close?"CLOSE":"PASS")+"   +"+count(r.event.points),18,color,1);
        } else if(r.cameraAge<1.25f||p.offRoad) {
            chip(x,bottom-37,154,34,kDeep);
            text(x+11,bottom-31,p.offRoad?"SHOULDER":cameraTitle(r.camera),16,p.offRoad?kAmber:kWhite,1);
        }
    }
    modHud(r);
    }
    if(s.start>0||s.out) {
        const float mid=width_/2,cy=height_*.45f;
        const std::string message=s.out?"OUT":
            s.start<.42f?"GO":std::to_string(static_cast<int>(std::ceil(s.start-.42f)));
        chip(mid-122,cy-34,244,70,0x041121dd);
        center(mid,cy-25,message,39,color,2);
        if(s.spectating) {
            rect(mid-122,cy+36,244,28,kDeep);
            center(mid,cy+39,"WITH   "+s.watching,16,kWhite,1);
        }
    }
    end();
    scale_=scale;width_=sw;height_=sh;
}

void Interface::award(const char* name,const char* goal,float age) const {
    const float a=std::clamp(std::min(age*5.f,(3.6f-age)*2.5f),0.f,1.f);
    auto fade=[a](unsigned c){return (c&0xffffff00u)|unsigned((c&255)*a);};
    begin();
    const float x=24,y=height_*.52f+8*(1-a);
    chip(x,y,290,76,fade(kPanel));
    rect(x,y,3,76,fade(kMint));
    text(x+15,y+8,"ACHIEVEMENT UNLOCKED",12,fade(kMint),1);
    text(x+15,y+25,name,19,fade(kWhite),1);
    text(x+15,y+50,goal,14,fade(kSoft));
    end();
}

void Interface::hud(const RunView& r) const {
    if(!r.player) return;
    if(content.fullHud){
        begin();modHud(r);
        if(r.showFps)right(width_-18,6,fixed(r.fps,0)+" FPS",13,kWhite,1);
        if(r.player->offRoad)center(width_*.5f,height_*.7f,"SHOULDER    /    SCORE PAUSED",15,kAmber,1);
        end();return;
    }
    if(!r.classicHud) {drawInstruments(r);return;}
    begin();
    const auto& p=*r.player;
    const float x=32, rightEdge=width_-33, bottom=height_-28, middle=width_*.5f;
    gradient(0,0,width_,126,0x060e18de,0x060e1800,true);
    text(x,22,r.district?r.district:"THE COAST",13,kMint,1);
    text(x,42,count(r.score),39,kWhite,2);
    if(r.mode!=Mode::Practice&&r.best) text(x,97,"BEST  "+count(r.best),13,kSoft,1);
    if (r.showFps) {
        text(x,122,fixed(r.fps,0)+" FPS  /  P95 "+fixed(r.p95)+" ms",13,kSoft,1);
    }
    right(rightEdge,23,r.mode==Mode::Rush ? (content.timed.goal?count(content.timed.goal)+" PTS  /  ":"RUSH  /  ")+timer(r.remaining) : modeTitle(r.mode),19,
          r.mode==Mode::Rush&&r.remaining<12 ? kAmber : kWhite,1);
    for(int i=0;i<6;++i) {
        const float fill=std::clamp(p.integrity*6-i,0.f,1.f);
        const float barX=rightEdge-6*19+i*19;
        rect(barX,55,16,3,0x9badb34d);
        rect(barX,55,16*fill,3,p.integrity<.40f?kRed:kMint);
    }
    right(rightEdge,64,fixed(p.s/1000,2)+" km",14,kSoft);
    if (r.combo>0) {
        chip(middle-99,26,198,47,0x0b2029e7);
        center(middle,29,fixed(r.multiplier)+"x  /  "+std::to_string(r.combo)+" CHAIN",19,kMint,1);
        rect(middle-83,61,166,2,0x52677366);
        rect(middle-83,61,166*std::clamp(r.comboTime/5.2f,0.f,1.f),2,kMint);
    }
    if(r.event.id&&r.eventAge<1.75f) {
        const unsigned tint=r.event.grade==PassGrade::Razor?kAmber:(r.event.grade==PassGrade::Close?kMint:kWhite);
        const char* name=r.event.grade==PassGrade::Razor?"RAZOR PASS":(r.event.grade==PassGrade::Close?"CLOSE PASS":"OVERTAKE");
        const float a=std::clamp((1.75f-r.eventAge)/.35f,0.f,1.f);
        const unsigned c=(tint&0xffffff00)|static_cast<unsigned>(a*255);
        center(middle,89,std::string(name)+"   +"+count(r.event.points),23,c,1);
    }
    if(p.offRoad) center(middle,height_*.70f,"SHOULDER  /  SCORE PAUSED",16,kAmber,1);
    if(r.cameraAge<1.1f) text(x,bottom-22,cameraTitle(r.camera),15,kWhite,1);
    gradient(width_-365,bottom-141,365,141,0x06101900,0x061019d2);
    right(rightEdge-63,bottom-107,count(static_cast<int>(p.speed*3.6f+.5f)),66,kWhite,2);
    text(rightEdge-52,bottom-70,"KM/H",15,kSoft,1);
    const float rpm=std::clamp(p.rpm/7600.f,0.f,1.f);
    const float bar=rightEdge-224;
    for (int i=0;i<20;++i) {
        const unsigned color=i>=17?kAmber:kMint;
        rect(bar+i*11.3f,bottom-26,8,4,static_cast<float>(i)/20.f<rpm?color:0x6886965c);
    }
    right(rightEdge,bottom-20,"GEAR  "+std::to_string(p.gear),14,kWhite,1);
    if(r.lights) {
        const unsigned indicator=r.high?0x76c9ffff:kMint;
        for(int i=0;i<3;++i) rect(bar,bottom-15+4*i,9,2,indicator);
        rgba(indicator);
        glBegin(GL_LINE_STRIP);
        for(int i=0;i<=12;++i) {
            const float angle=static_cast<float>(kPi*i/12);
            glVertex2f(bar+12+8*std::sin(angle),bottom-10+5*std::cos(angle));
        }
        glVertex2f(bar+12,bottom-5);
        glEnd();
    }
    modHud(r);
    end();
}

void Interface::menu(const MenuView& m) const {
    begin();
    if(!m.studioPage.empty()){
        int index=0;
        const auto tune=content.player.tuning.resolve(content.tune);
        for(const auto& it:(m.screen==Screen::Home?content.homeItems:content.studioItems))if(it.page==m.studioPage){
            int row=it.interactive()?index++:-1;
            float a=it.amount(m.studioClock);
            if(a<=0||m.studioDim>=1)continue;
            float x=it.left(width_,a),y=it.top(height_,a);
            const float itemWidth=it.span(width_),itemHeight=it.high(height_);
            const float alpha=a*(1-m.studioDim);
            auto fade=[alpha](unsigned c){return (c&0xffffff00u)|unsigned(alpha*(c&255));};
            unsigned bg=it.slot>=0&&m.slots[it.slot]?it.selected:it.fill;
            if(row>=0){
                if(row==m.focus)bg=it.focus;
                if(row==m.hovered)bg=it.hover;
                if(row==m.pressed)bg=it.down;
            }
            bg=fade(bg);
            auto sprite=[&](float left,float top,float w,float h,unsigned tint,int glyph=-1){
                auto key=it.style.substr(it.style.find(':')+1);
                auto [slot,fresh]=art_.try_emplace(key,0);
                auto& id=slot->second;
                if(fresh){
                    const auto& png=content.art.at(key);
                    int iw=0,ih=0,n=0;
                    auto data=stbi_load_from_memory((const unsigned char*)png.data(),int(png.size()),&iw,&ih,&n,4);
                    if(data){
                        glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,iw,ih,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
                        stbi_image_free(data);
                    }else SDL_Log("Unreadable menu image %s",key.c_str());
                }
                if(!id)return false;
                float u=glyph<0?0:(glyph%16)/16.f,v=glyph<0?0:(glyph/16)/8.f;
                float r=glyph<0?1:u+1/16.f,b=glyph<0?1:v+1/8.f;
                glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,id);rgba(tint);
                glBegin(GL_QUADS);
                glTexCoord2f(u,v);glVertex2f(left,top);glTexCoord2f(r,v);glVertex2f(left+w,top);
                glTexCoord2f(r,b);glVertex2f(left+w,top+h);glTexCoord2f(u,b);glVertex2f(left,top+h);
                glEnd();glDisable(GL_TEXTURE_2D);return true;
            };
            if(it.action!="label"){
                if(it.style.rfind("image:",0)==0){
                    if(!sprite(x,y,itemWidth,itemHeight,bg))rect(x,y,itemWidth,itemHeight,bg);
                }else if(it.style=="chip")chip(x,y,itemWidth,itemHeight,bg);
                else if(it.style=="outline"){
                    rect(x,y,itemWidth,2,bg);rect(x,y+itemHeight-2,itemWidth,2,bg);
                    rect(x,y,2,itemHeight,bg);rect(x+itemWidth-2,y,2,itemHeight,bg);
                }else rect(x,y,itemWidth,itemHeight,bg);
            }
            if(it.style.rfind("bar:",0)==0){
                auto field=it.style.substr(4);
                float n=field=="power"?tune.drive/1.5f:field=="brakes"?tune.brake/1.5f:
                    field=="grip"?tune.grip/1.5f:m.slots[std::stoi(field)]*.01f;
                rect(x,y,itemWidth*std::clamp(n,0.f,1.f),itemHeight,fade(it.focus));
            }
            if(it.action=="panel")continue;
            std::string title=it.caption;
            auto replace=[&](const std::string& token,const std::string& value){
                auto i=title.find(token);if(i!=title.npos)title.replace(i,token.size(),value);
            };
            if(title.find("{s")!=title.npos)for(int i=0;i<16;++i)
                replace("{s"+std::to_string(i)+"}",std::to_string(m.slots[i]));
            replace("{car}",content.player.name);replace("{paint}",m.heading);replace("{index}",m.subtitle);
            replace("{power}",std::to_string(int(tune.drive*100)));
            replace("{grip}",std::to_string(int(tune.grip*100)));
            replace("{brakes}",std::to_string(int(tune.brake*100)));
            float size=std::min(it.size,itemHeight*.8f);
            if(it.style.rfind("font:",0)==0&&!title.empty()){
                float cw=std::min(size*.65f,itemWidth/float(title.size()));
                float left=x+(itemWidth-cw*title.size())*.5f;
                bool loaded=true;
                for(unsigned char ch:title){
                    if(!sprite(left,y+(itemHeight-size)*.5f,cw,size,fade(it.text),ch<128?ch:63)){loaded=false;break;}
                    left+=cw;
                }
                if(loaded)continue;
            }
            size*=std::min(1.f,std::max(1.f,itemWidth-8)/std::max(1.f,measure(title,size,1)));
            center(x+itemWidth*.5f,y+(itemHeight-size*1.2f)*.5f,title,std::max(size,1.f),fade(it.text),1);
        }
        end();return;
    }
    const float x=menuLeft(width_,m.screen), y=(height_-720)*.5f, rightEdge=width_-std::max(45.f,width_*.058f);
    const float w=menuWidth(m.screen);
    rect(0,0,width_,height_,m.screen==Screen::Home||m.screen==Screen::Garage||m.screen==Screen::Seat ? 0x060e1818 : 0x060e1887);
    gradient(0,0,std::min(width_,x+w+425),height_,0x07131dfd,0x07131d00);
    if(m.screen==Screen::Home) {
        text(x-2,y+46,"REV",72,kWhite,2);
        text(x+measure("REV",72,2)-2,y+46,"LINE",72,kMint,2);
        line(x,y+386,w);
        if(m.profile&&m.profile->best(Mode::Flow)>0) {
            right(rightEdge,y+35,"ENDLESS BEST",13,kSoft,1);
            right(rightEdge,y+56,count(m.profile->best(Mode::Flow)),33,kWhite,2);
        }
    } else {
        const char* label="Paused";
        if(m.screen==Screen::Results) label=m.crashed ? "Run ended" : "Run complete";
        if(m.screen==Screen::Records) label="Local records";
        if(m.screen==Screen::Controls) label="Controls";
        if(m.screen==Screen::Lobby) label="Split screen";
        if(m.screen==Screen::Seat) label="Driver setup";
        if(m.screen==Screen::TeamResults) label="Team results";
        if(m.screen==Screen::Settings) label="Settings";
        if(m.screen==Screen::Display) label="Display";
        if(m.screen==Screen::ConfirmDisplay) label="Keep display changes?";
        if(m.screen==Screen::Garage) label="Garage";
        if(m.screen==Screen::Network) label=m.heading.c_str();
        if(m.screen==Screen::DriverControls) label="Controls";
        if(m.screen==Screen::Vehicle) label=m.heading.empty()?"Vehicle":m.heading.c_str();
        text(x,y+68,label,m.screen==Screen::ConfirmDisplay?47.f:59.f,kWhite,2);
    }
    if(m.screen==Screen::Home&&!content.packages.empty()&&m.notice.empty()) {
        text(x,y+666,std::to_string(content.packages.size())+(content.packages.size()==1?" MOD":" MODS")+
                 (content.gameplay?"   /   SEPARATE RECORDS":""),13,content.accent,1);
    }
    if(!m.notice.empty())
        text(x,y+(m.screen==Screen::ConfirmDisplay?175:m.screen==Screen::Display?147:668),m.notice,18,kAmber,1);
    if(m.screen==Screen::Pause&&m.run&&!m.team&&m.tip.empty()) {
        text(x,y+164,std::string(modeTitle(m.run->mode))+"  /  "+(m.run->district?m.run->district:"Coast"),17,kSoft);
        text(x,y+201,count(m.run->score),52,kMint,2);
    }
    if(m.screen==Screen::Results&&m.run) {
        const auto& r=*m.run;
        text(x,y+164,r.mode==Mode::Rush&&content.timed.goal?(r.score>=content.timed.goal?"TARGET REACHED":"TARGET MISSED"):m.personalBest ? "NEW PERSONAL BEST" : modeTitle(r.mode),17,m.personalBest?kAmber:kSoft,1);
        text(x,y+192,count(r.score),77,kMint,2);
        line(x,y+307,w);
        text(x,y+320,"DISTANCE",13,kSoft,1); text(x+145,y+320,"CLOSE PASSES",13,kSoft,1);
        text(x+299,y+320,"BEST CHAIN",13,kSoft,1);
        text(x,y+346,fixed(r.player ? r.player->s/1000 : 0,2)+" km",25,kWhite,1);
        text(x+145,y+346,std::to_string(r.closePasses),25,kWhite,1);
        text(x+299,y+346,std::to_string(r.bestCombo),25,kWhite,1);
        text(x,y+408,"ELAPSED  "+timer(r.elapsed)+"    /    RAZOR PASSES  "+std::to_string(r.razorPasses),15,kSoft,1);
    }
    if(m.screen==Screen::Records&&m.profile) {
        const auto& ranks=m.profile->records[static_cast<int>(m.recordMode)];
        text(x,y+165,modeTitle(m.recordMode),22,kMint,1);
        int earned=0;
        for(unsigned b=m.profile->achievements;b;b&=b-1)++earned;
        right(x+620,y+168,std::to_string(earned)+" / 20   ACHIEVEMENTS",15,kMint,1);
        text(x+57,y+220,"SCORE",13,kSoft,1);
        text(x+241,y+220,"DISTANCE",13,kSoft,1);
        text(x+370,y+220,"CLOSE",13,kSoft,1);
        text(x+467,y+220,"CHAIN",13,kSoft,1);
        text(x+560,y+220,"TIME",13,kSoft,1);
        for(int i=0;i<5;++i) {
            const auto& row=ranks[static_cast<std::size_t>(i)];
            const float ly=y+251+i*55.f;
            chip(x,ly,w,46,i==0?0x12303bdc:0x0a1822d7);
            text(x+15,ly+11,"0"+std::to_string(i+1),16,i==0?kMint:kSoft,1);
            if(row.score) {
                text(x+57,ly+8,count(row.score),22,kWhite,1);
                text(x+241,ly+11,fixed(row.distance/1000,2)+" km",16,kWhite);
                text(x+370,ly+11,std::to_string(row.close),16,kWhite);
                text(x+467,ly+11,std::to_string(row.chain),16,kWhite);
                text(x+560,ly+11,timer(static_cast<float>(row.seconds)),16,kWhite);
            } else text(x+57,ly+11,"-",16,kSoft);
        }
    }
    if(m.screen==Screen::Garage)
        text(x,y+147,m.subtitle,16,content.accent,1);
    if(m.team && m.screen==Screen::Pause) {
        rect(x,y+158,w,123,kDeep);
        text(x+14,y+174,m.subtitle,17,kSoft,1);
        text(x+14,y+205,count(m.total),46,kMint,2);
    }
    if(m.screen==Screen::TeamResults) {
        text(x,y+157,m.personalBest?"NEW TEAM BEST":m.subtitle,16,kSoft,1);
        text(x-2,y+187,count(m.total),69,kMint,2);
        text(x,y+306,"TEAM BEST    "+count(m.best),18,kWhite,1);
    }
    const float rx=rightEdge-530;
    if(m.drivers||m.screen==Screen::Lobby||m.screen==Screen::TeamResults||(m.screen==Screen::Pause&&m.team)) {
        const bool lobby=m.screen==Screen::Lobby||(m.drivers&&!m.results);
        text(rx,y+102,lobby?"DRIVERS":"SCOREBOARD",17,kWhite,1);
        if(lobby&&m.best>0) right(rightEdge,y+102,"TEAM BEST    "+count(m.best),16,kMint,1);
        line(rx,y+132,530);
        for(int i=0;i<m.count;++i) {
            const auto& d=m.seats[i];
            const float top=y+159+i*111;
            chip(rx,top,530,100,kPanel);
            rect(rx,top,4,100,d.tint);
            text(rx+18,top+12,"P"+std::to_string(d.number?d.number:i+1),19,d.tint,1);
            text(rx+65,top+11,d.name,21,kWhite,1);
            right(rightEdge-18,top+12,lobby?d.device:count(d.score),18,d.online?d.tint:kAmber,1);
            if(lobby) {
                text(rx+18,top+45,d.model+"   /   "+d.paint,16,kWhite,1);
                text(rx+18,top+70,d.keys,14,kSoft,1);
            } else {
                text(rx+18,top+55,fixed(d.distance/1000,2)+" KM",18,kSoft,1);
                text(rx+170,top+55,std::to_string(d.passes)+(d.passes==1?" PASS":" PASSES"),18,kWhite,1);
                right(rightEdge-18,top+55,std::to_string(d.combo)+" BEST CHAIN",18,kSoft,1);
            }
        }
        if(lobby) {
            chip(rx,y+608,530,38,kPanel);
            text(rx+14,y+617,m.subtitle,16,kWhite,1);
        }
    }
    if(m.screen==Screen::Seat) {
        const auto& d=m.seats[m.slot];
        chip(rx,y+559,530,72,kDeep);
        text(rx+17,y+569,"P"+std::to_string(m.slot+1)+"    "+d.name,18,d.tint,1);
        text(rx+17,y+597,d.keys,15,kWhite,1);
    }
    if(m.screen==Screen::Controls) {
        chip(rx,y+154,530,369,kPanel);
        text(rx+22,y+174,m.subtitle,23,kWhite,1);
        text(rx+22,y+222,"LIVE INPUT",14,kMint,1);
        for(int i=0;i<9;++i) {
            float left=rx+22+(i%3)*164,top=y+254+(i/3)*46;
            chip(left,top,151,37,m.held[i]?kMint:0x1b3242ff);
            text(left+10,top+8,m.rows[i+1].title,16,m.held[i]?kDeep:kWhite,1);
        }
        text(rx+22,y+412,"Choose Test inputs, then hold several controls.",16,kWhite);
        text(rx+22,y+440,"If a key stays dark, try a different binding.",16,kSoft);
        text(rx+22,y+481,"Esc   Back       F2   Frame times       F11   Display",16,kSoft);
    }
    if(!m.tip.empty()) text(x,y+646,m.tip,16,kSoft,1);
    const float step=spacing(m.screen);
    for(std::size_t i=0;i<m.rows.size();++i) {
        const Row& row=m.rows[i];
        const bool focus=static_cast<int>(i)==m.focus;
        const float rowY=y+rowOffset(m,static_cast<int>(i));
        const int group=settingsGroup(m,int(i));
        if(group>=0&&(!i||group!=settingsGroup(m,int(i)-1))){
            static const char* headings[][4]={{"DISPLAY & WEATHER","CAMERA","AUDIO","DRIVING & HUD"},{"VEHICLE","CHASE & ORBIT","AUDIO MIX","DRIVER & MODS"}};
            text(x+5,rowY-18,headings[m.screen==Screen::Vehicle][group],13,kMint,1);
        }
        const bool utility=m.screen==Screen::Home&&i>=5;
        const float label=utility?17.f:19.f;
        const float ty=rowY+(step-4-label*1.24f)*.5f;
        const bool styled=m.screen==Screen::Garage&&content.garageX>=0;
        const unsigned ink=styled?content.garageText:kWhite;
        const unsigned highlight=styled?content.garageAccent:kMint;
        if(styled){
            auto bg=focus?content.garageFocus:content.garageIdle;
            if(content.garageFlat)rect(x,rowY,w,step-4,bg);else chip(x,rowY,w,step-4,bg);
        }else if(focus||!utility) chip(x,rowY,w,step-4,focus?0x15413ff5:0x0a1924d8);
        if(focus) rect(x,rowY,3,step-4,highlight);
        if(m.screen==Screen::Lobby&&i>=6&&i<static_cast<size_t>(6+m.count))
            rect(x+5,rowY+6,3,step-16,m.seats[i-6].tint);
        if(m.screen==Screen::Controls&&i>=1&&i<=9&&m.held[i-1])
            rect(x+w-6,rowY+4,4,step-12,kMint);
        text(x+16,ty,row.title,label,focus||!utility?ink:0xc7d8dfff,1);
        if(!row.value.empty()) {
            if((m.screen==Screen::Settings&&(i==6||i==7))||(m.screen==Screen::Vehicle&&i>=7&&i<=10&&row.title.find("volume")!=std::string::npos)){
                float bx=x+w-263,by=rowY+step*.5f-4;
                rect(bx,by,140,4,kSoft);rect(bx,by,std::atoi(row.value.c_str())*1.4f,4,kMint);
                rect(bx+std::atoi(row.value.c_str())*1.4f-2,by-4,4,12,kWhite);
            }
            const bool adjust=focus&&row.adjustable;
            if(m.screen==Screen::Garage&&row.adjustable){
                float edge=x+w-14,span=garageSpan(row);
                float size=19*std::min(1.f,(span-44)/std::max(1.f,measure(row.value,19,1)));
                text(edge-span,ty+1,"<",19,focus?kMint:kSoft,1);
                right(edge,ty+1,">",19,focus?kMint:kSoft,1);
                center(edge-span*.5f,ty+1+(19-size)*.5f,row.value,size,focus?kMint:kSoft,1);
            }else right(x+w-14,ty+1,adjust?"<  "+row.value+"  >":row.value,19,focus?kMint:kSoft,1);
        } else if(focus) right(x+w-14,ty,">",19,kMint,1);
    }
    if(m.focus>=0&&m.focus<static_cast<int>(m.rows.size())&&
       ((m.screen==Screen::Home&&m.focus<5)||m.screen==Screen::Display)) {
        const auto& description=m.rows[static_cast<std::size_t>(m.focus)].description;
        if(!description.empty()) text(x,y+(m.screen==Screen::Display?607:633),description,16,0xc7d8dfff);
    }
    if(m.run&&m.run->saveError) right(rightEdge,y+677,"Could not write the local profile.",15,kAmber);
    end();
}

} // namespace median
