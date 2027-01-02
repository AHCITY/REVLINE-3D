#include "LabelGlyph.h"
#include "World.h"
#include "Vehicles.h"

#include "GameTypes.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL.h>
#include "Mipmaps.h"
#include <stb_image.h>
#include "PBRShaders.h"
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace median {
namespace {

constexpr float pi = 3.14159265359f;
constexpr double sectorLength = 80.0;
const double& districtLength=content.stageLength;
constexpr int districtCount = 6;
constexpr float highwayEdge = kShoulderEdge;

struct Rgb { float r, g, b; };

float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
float blend(float a, float b, float t) { return a + (b - a) * t; }
float smooth(float a, float b, float x) {
    const float t = saturate((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

Rgb rgb(int r, int g, int b) {
    return {r / 255.0f, g / 255.0f, b / 255.0f};
}

Rgb hexRgb(unsigned c) { return rgb(c>>16,(c>>8)&255,c&255); }
Rgb blend(Rgb a, Rgb b, float t) {
    return {blend(a.r,b.r,t), blend(a.g,b.g,t), blend(a.b,b.b,t)};
}

Rgb shade(Rgb a, float value) { return {a.r * value, a.g * value, a.b * value}; }
} // namespace

#include "Instances.inl"

namespace {

void color(Rgb c, float alpha = 1.0f) { glColor4f(c.r, c.g, c.b, alpha); }
void point(float x, float y, float z) { glVertex3f(x, y, z); }

std::uint32_t hash(std::uint32_t n) {
    n ^= n >> 16U;
    n *= 0x7feb352dU;
    n ^= n >> 15U;
    n *= 0x846ca68bU;
    return n ^ (n >> 16U);
}

float random(std::uint32_t n) { return float(hash(n) & 0xffffffU) / 16777215.0f; }

int district(double s) {
    if(!content.stages.empty()) return content.stages[content.stage(s)].biome;
    const auto index = static_cast<std::int64_t>(std::floor(std::max(0.0, s) / districtLength));
    return static_cast<int>(index % districtCount);
}

bool isCoast(int d) { return d==0 || d==5; }
bool isHarbor(int d) { return d==1 || d==4; }

float districtWeight(double s,bool (*match)(int)) {
    constexpr double edge=92.0;
    const double nextBoundary=std::floor((s+edge)/districtLength)*districtLength;
    const float t=smooth(-edge,edge,static_cast<float>(s-nextBoundary));
    const float before=match(district(nextBoundary-.5)) ? 1.0f : 0.0f;
    const float after=match(district(nextBoundary+.5)) ? 1.0f : 0.0f;
    return blend(before,after,t);
}

float nightAt(double s) { return content.condition(s,false); }
float rainAt(double s) { return content.condition(s,true); }

Rgb horizon(float dark, float rain) {
    return blend(blend(hexRgb(content.sky),rgb(63,90,120),dark),rgb(66,88,103),rain * .65f);
}

// Dimensions for procedural props are in metres. Geometry is emitted into one sector list.
void quad(float x0,float y0,float z0,float x1,float y1,float z1,
          float x2,float y2,float z2,float x3,float y3,float z3) {
    point(x0,y0,z0); point(x1,y1,z1); point(x2,y2,z2); point(x3,y3,z3);
}

// Only tagged Ultra lists need per-primitive material changes.
thread_local bool tagProps=false;
void box(float x, float y, float z, float width, float height, float depth, Rgb c) {
    if(auto* batch=inst::recording){
        batch->add(inst::Solid,x,y,z,width,height,depth,c);
        return;
    }
    const float l=x-width*.5f, r=x+width*.5f, b=z-depth*.5f, f=z+depth*.5f, t=y+height;
    // The compatibility shader derives normals from geometry. The X
    // component identifies the same material as the instanced path.
    if(tagProps)glNormal3f(1,0,0);
    color(c);
    quad(l,y,f,r,y,f,r,t,f,l,t,f);
    color(shade(c,.72f));
    quad(r,y,b,l,y,b,l,t,b,r,t,b);
    quad(l,y,b,l,y,f,l,t,f,l,t,b);
    color(shade(c,.58f));
    quad(r,y,f,r,y,b,r,t,b,r,t,f);
    color(shade(c,1.19f));
    quad(l,t,f,r,t,f,r,t,b,l,t,b);
    color(shade(c,.46f));
    quad(l,y,b,r,y,b,r,y,f,l,y,f);
    if(tagProps)glNormal3f(0,0,0);
}

struct Strip {
    double s0, s1, origin;
    float left, right, nearY, farY;
};

void strip(const Strip& s) {
    const float x0 = trackX(s.s0,0,s.origin), x1 = trackX(s.s1,0,s.origin);
    const float z0 = trackZ(s.s0,s.origin), z1 = trackZ(s.s1,s.origin);
    quad(x0+s.left,s.nearY,z0,x0+s.right,s.nearY,z0,
         x1+s.right,s.farY,z1,x1+s.left,s.farY,z1);
}

void wall(double s0,double s1,double origin,float lateral,float bottom,float top) {
    const float x0=trackX(s0,lateral,origin), x1=trackX(s1,lateral,origin);
    const float z0=trackZ(s0,origin), z1=trackZ(s1,origin);
    quad(x0,bottom,z0,x1,bottom,z1,x1,top,z1,x0,top,z0);
}

void texPoint(float x,float y,float z,float u,float v) {
    glTexCoord2f(u,v);
    point(x,y,z);
}

void softQuad(float x,float y,float z,float rx,float ry) {
    texPoint(x-rx,y-ry,z,0,0); texPoint(x+rx,y-ry,z,1,0);
    texPoint(x+rx,y+ry,z,1,1); texPoint(x-rx,y+ry,z,0,1);
}



void lettering(const char* label,float x,float y,float z,float size) {
    for (; *label; ++label, x += size * 6) {
        const auto rows = glyph(*label);
        for (int row=0; row<7; ++row) for (int col=0; col<5; ++col) {
            if (!(rows[row] & (16 >> col))) continue;
            const float l = x + col * size, t = y - row * size;
            quad(l,t-size,z,l+size,t-size,z,l+size,t,z,l,t,z);
        }
    }
}

// Static scenery is compiled on the render thread in sector-local coordinates.
double sceneryOrigin=0;
bool excludedAt(const char* kind,double at,float lateral){
    if(content.exclusions.empty())return false;
    const double period=content.stages.empty()?9240.:content.stageLength*content.stages.size();
    for(const auto& e:content.exclusions){
        float dx=e.lateral-lateral;
        if(std::abs(dx)>e.radius||(e.kind!=kind&&e.kind!="all"))continue;
        double dz=std::remainder(at-e.at,period);
        if(dx*dx+dz*dz<=e.radius*e.radius)return true;
    }
    return false;
}
bool excluded(const char* kind,float x,float z){
    if(content.exclusions.empty())return false;
    double at=sceneryOrigin-z;
    return excludedAt(kind,at,x-trackX(at,0,sceneryOrigin));
}
void sign(float x,float z,int districtIndex,double s) {
    if(excludedAt("sign",s,0))return;
    constexpr std::array<const char*, districtCount> names = {"COASTAL", "SERRIN PORT", "CROWN RIDGE",
                                                              "WEST CHANNEL", "INNER HARBOR", "STILLWATER"};
    const auto steel = rgb(99,112,118);
    box(x-9.45f,0,z,.28f,7.2f,.3f,steel);
    box(x+9.45f,0,z,.28f,7.2f,.3f,steel);
    box(x,6.9f,z,19.5f,.32f,.46f,steel);
    box(x-2.85f,5.27f,z+.24f,8.2f,1.64f,.14f,rgb(35,114,111));
    box(x+4.5f,5.27f,z+.24f,5.3f,1.64f,.14f,rgb(38,87,111));
    color(rgb(197,230,218));
    const float front = z + .319f;
    lettering(content.stages.empty()?names[districtIndex]:content.stages[content.stage(s)].sign.c_str(),x-6.4f,6.47f,front,.077f);
    lettering("M12 NORTH",x+2.28f,6.47f,front,.071f);
    quad(x-6.4f,5.66f,front,x+.33f,5.66f,front,x+.33f,5.76f,front,x-6.4f,5.76f,front);
    quad(x+2.28f,5.66f,front,x+6.59f,5.66f,front,x+6.59f,5.76f,front,x+2.28f,5.76f,front);
}

float treeHeight(std::uint32_t seed) { return content.treeScale*(4.2f+random(seed)*8.5f); }

void conifer(float x,float y,float z,float height,std::uint32_t seed) {
    if(excluded("tree",x,z))return;
    if(!content.scenery.trees)return;
    const float w = height * (.19f + random(seed+8)*.1f);
    box(x,y,z,.22f,height*.47f,.22f,rgb(72,65,64));
    if(auto* batch=inst::recording){
        const int layers=batch->coarse?1:3;
        for(int i=0;i<layers;++i){
            const float radius=w*(1.f-.19f*i);
            const auto pine=shade(hexRgb(content.foliage),.82f+random(seed+i)*.31f);
            batch->add(inst::Needles,x,y+height*(.22f+.17f*i),z,
                       radius,height*(batch->coarse?.8f:.46f),radius,pine);
        }
        return;
    }
    for (int level=0; level<3; ++level) {
        const float width = w * (1.0f - level*.19f);
        const float low = y + height*(.22f + level*.17f), high = y + height*(.68f + level*.17f);
        const auto pine = shade(hexRgb(content.foliage), .82f + random(seed + level)*.31f);
        color(pine);
        quad(x-width,low,z+width,x+width,low,z+width,x,high,z,x,high,z);
        quad(x-width,low,z-width,x-width,low,z+width,x,high,z,x,high,z);
        color(shade(pine,.67f));
        quad(x+width,low,z+width,x+width,low,z-width,x,high,z,x,high,z);
        quad(x+width,low,z-width,x-width,low,z-width,x,high,z,x,high,z);
    }
}

void hillside(float x,float z,float radius,float height,std::uint32_t seed) {
    if(excluded("hill",x,z))return;
    if(!content.scenery.relief)return;
    const float xTop=x+radius*(random(seed+13)-.5f)*.6f;
    const float zTop=z+radius*(random(seed+19)-.5f)*.5f;
    constexpr int facets=11;
    std::array<float,facets+1> ringX{},ringZ{},shelfX{},shelfZ{},shelfY{};
    for (int i=0;i<facets;++i) {
        const float angle=2*pi*i/facets;
        const float reach=radius*blend(.72f,1.18f,random(seed+32+i));
        ringX[i]=x+reach*std::cos(angle);
        ringZ[i]=z+reach*std::sin(angle);
        const float shelf=blend(.54f,.81f,random(seed+91+i));
        shelfX[i]=blend(xTop,ringX[i],shelf);
        shelfZ[i]=blend(zTop,ringZ[i],shelf);
        shelfY[i]=height*blend(.24f,.53f,random(seed+115+i));
    }
    ringX[facets]=ringX[0]; ringZ[facets]=ringZ[0];
    shelfX[facets]=shelfX[0]; shelfZ[facets]=shelfZ[0]; shelfY[facets]=shelfY[0];
    const auto gravel=rgb(75,92,98);
    const auto stone=rgb(78,91,99);
    for (int i=0;i<facets;++i) {
        const float value=.81f+random(seed+44+i)*.29f;
        color(shade(gravel,value*.73f));
        point(ringX[i],-.9f,ringZ[i]); point(ringX[i+1],-.9f,ringZ[i+1]);
        color(shade(gravel,value));
        point(shelfX[i+1],shelfY[i+1],shelfZ[i+1]); point(shelfX[i],shelfY[i],shelfZ[i]);
        color(shade(stone,value*.94f));
        point(shelfX[i],shelfY[i],shelfZ[i]); point(shelfX[i+1],shelfY[i+1],shelfZ[i+1]);
        color(shade(stone,value*1.1f));
        point(xTop,height,zTop); point(xTop,height,zTop);
    }
}

void towerBand(float x,float z,float base,float top,float lowRadius,float highRadius,Rgb c) {
    constexpr int faces=12;
    for(int i=0;i<faces;++i) {
        const float a=i*2*pi/faces,b=(i+1)*2*pi/faces;
        color(shade(c,.65f + .35f*(.5f+.5f*std::sin(a))));
        quad(x+std::sin(a)*lowRadius,base,z+std::cos(a)*lowRadius,
             x+std::sin(b)*lowRadius,base,z+std::cos(b)*lowRadius,
             x+std::sin(b)*highRadius,top,z+std::cos(b)*highRadius,
             x+std::sin(a)*highRadius,top,z+std::cos(a)*highRadius);
    }
}

void lighthouse(float x,float z) {
    box(x,-3.4f,z,18,.85f,14,rgb(99,108,113));
    towerBand(x,z,-2.55f,2.4f,2.3f,2.0f,rgb(201,186,169));
    towerBand(x,z,2.4f,7.0f,2.0f,1.65f,rgb(143,84,82));
    towerBand(x,z,7.0f,14.9f,1.65f,1.23f,rgb(202,187,171));
    towerBand(x,z,14.9f,15.35f,1.23f,1.61f,rgb(68,76,90));
    towerBand(x,z,15.35f,17.15f,1.25f,1.25f,rgb(236,182,106));
    for(int side:{-1,1}) {
        box(x+side*.68f,15.35f,z+.96f,.09f,1.84f,.09f,rgb(67,74,90));
        box(x+side*.96f,15.35f,z+.68f,.09f,1.84f,.09f,rgb(67,74,90));
    }
    box(x,10.5f,z+1.33f,.43f,1.2f,.15f,rgb(64,78,85));
    towerBand(x,z,17.15f,17.49f,1.5f,1.52f,rgb(64,72,86));
    towerBand(x,z,17.49f,19.0f,1.52f,.08f,rgb(93,88,95));
    box(x,19,z,.094f,1.3f,.094f,rgb(82,79,90));
}

void dockCrane(float x,float z,float scale) {
    if(excluded("crane",x,z))return;
    const auto steel=rgb(117,103,93);
    box(x,-.72f,z,11*scale,1.28f,5.6f*scale,rgb(70,83,89));
    box(x,0,z,3.3f*scale,28*scale,3.3f*scale,steel);
    box(x,26.5f*scale,z,5.5f*scale,3.1f*scale,4.6f*scale,rgb(160,126,100));
    box(x+6*scale,29*scale,z,42*scale,.95f*scale,1.35f*scale,rgb(149,127,98));
    box(x-12*scale,28*scale,z,5*scale,2.65f*scale,3.37f*scale,shade(steel,.78f));
    box(x+.16f,27*scale,z,.24f,8.4f*scale,.24f,steel);
    box(x+23*scale,19*scale,z,.065f,10.2f*scale,.065f,rgb(68,76,85));
    box(x+23*scale,18.4f*scale,z,1.1f,.7f,.42f,rgb(215,163,108));
    color(rgb(145,121,100));
    quad(x-13*scale,29.2f*scale,z,x,35.1f*scale,z,x,35.4f*scale,z,x-13*scale,29.4f*scale,z);
    quad(x,35.1f*scale,z,x+27*scale,29.2f*scale,z,x+27*scale,29.4f*scale,z,x,35.4f*scale,z);
}

// Stock scenery is baked into the same 80 m sectors as the existing landmarks.
// Keep the larger silhouettes identical when distant sectors switch to low detail.
void outcrop(float x,float y,float z,float radius,float height,Rgb stone,std::uint32_t seed) {
    if(excluded("rock",x,z))return;
    constexpr int count=7;
    float px=0,pz=0,tx=0,tz=0,ty=0;
    for(int j=0;j<=count;++j) {
        const int k=j%count;
        const float a=2*pi*k/count, r=radius*(.78f+.22f*random(seed+k));
        const float dx=r*std::cos(a), dz=r*std::sin(a);
        const float nx=x+dx,nz=z+dz*.76f;
        const float sx=x+dx*.55f+radius*.12f,sz=z+dz*.35f;
        const float sy=y+height*(.5f+.36f*random(seed+21+k));
        if(j) {
            color(shade(stone,.63f+.35f*random(seed+j+12)));
            quad(px,y,pz,nx,y,nz,sx,sy,sz,tx,ty,tz);
            color(shade(stone,.94f+.19f*random(seed+j+17)));
            quad(tx,ty,tz,sx,sy,sz,x,y+height,z,x,y+height,z);
        }
        px=nx;pz=nz;tx=sx;tz=sz;ty=sy;
    }
}

void sailboat(float x,float z,float size,float night) {
    if(excluded("boat",x,z))return;
    const float water=-2.82f,deck=water+.91f*size;
    const auto canvas=blend(rgb(238,214,181),rgb(106,129,150),night);
    const auto wood=blend(rgb(92,73,65),rgb(35,47,61),night);
    const float top=deck+11*size;
    color(wood);
    quad(x-4*size,water,z,x+3*size,water,z,x+5*size,deck,z,x-5*size,deck,z);
    box(x,deck,z,.105f,11*size,.12f,wood);
    color(canvas);
    quad(x+.13f,deck+size,z,x+4*size,deck+.6f*size,z,x+.13f,top,z,x+.13f,top,z);
    color(shade(canvas,.79f));
    quad(x-.14f,deck+size,z,x-4.7f*size,deck+.3f*size,z,x-.14f,top-2*size,z,x-.14f,top-2*size,z);
    box(x,top,z,.19f,.22f,.18f,rgb(247,201,133));
    color(shade(canvas,.73f));
    quad(x-7*size,-2.765f,z+1,x+5*size,-2.765f,z+1,x+5*size,-2.765f,z+.64f,x-7*size,-2.765f,z+.81f);
}

// Draw just the two visible facades. The long wall faces the highway on either bank.
void facade(float x,float z,int side,float w,float d,float low,float high,
            float from,float to,Rgb paint,float offset=.055f) {
    const float a=x+side*(.5f-from)*w,b=x+side*(.5f-to)*w;
    const float front=z+d*.5f+offset,inner=x-side*(w*.5f+offset);
    float nearZ=z+(.5f-from)*d,farZ=z+(.5f-to)*d;
    if(auto* batch=inst::recording){
        batch->add(inst::PanePair,a,low,front,b-a,high-low,farZ-nearZ,paint,inner,nearZ);
        return;
    }
    if(tagProps)glNormal3f(2,0,0);
    color(paint);
    quad(a,low,front,b,low,front,b,high,front,a,high,front);
    color(shade(paint,.86f));
    quad(inner,low,nearZ,inner,low,farZ,inner,high,farZ,inner,high,nearZ);
    if(tagProps)glNormal3f(0,0,0);
}

void warehouse(float x,float z,int side,float night,int quality) {
    const auto frame=blend(rgb(129,142,143),rgb(66,82,99),night);
    const auto doors=shade(frame,.57f);
    const auto glass=blend(rgb(159,166,154),rgb(255,185,110),night);
    for(int j=0;j<4;++j) {
        float start=.035f+j*.25f;
        facade(x,z,side,24,17,-.75f,2.72f,start,start+.178f,doors);
        facade(x,z,side,24,17,3.79f,4.88f,start,start+.178f,glass);
        if(quality) {
            facade(x,z,side,24,17,-.76f,5.64f,start-.029f,start-.009f,frame);
            for(int k=0;k<3;++k)
                facade(x,z,side,24,17,.26f+k*.78f,.34f+k*.78f,start,start+.178f,shade(frame,.8f),.1f);
            facade(x,z,side,24,17,3.79f,4.88f,start+.083f,start+.094f,doors,.1f);
        }
    }
    box(x-side*12.63f,3.08f,z,1.46f,.21f,16,shade(frame,.85f));
    box(x+side*4,7.14f,z,6,.92f,3.5f,doors);
}

void freight(float x,float z,int side,float y,std::uint32_t seed,int quality) {
    if(excluded("freight",x,z))return;
    static const Rgb colors[]={rgb(151,86,69),rgb(63,104,114),rgb(177,133,82),rgb(116,131,134)};
    auto c=colors[hash(seed)%4];
    box(x,y,z,3.15f,2.84f,9.4f,c);
    if(!quality)return;
    for(int j=0;j<9;++j)
        facade(x,z,side,3.15f,9.4f,y+.16f,y+2.67f,.035f+j*.11f,.063f+j*.11f,shade(c,.62f));
    for(float t:{.05f,.93f})facade(x,z,side,3.15f,9.4f,y+.08f,y+2.75f,t,t+.022f,shade(c,1.23f),.085f);
    facade(x,z,side,3.15f,9.4f,y+1.9f,y+2.28f,.12f,.24f,rgb(196,183,150),.1f);
}

void tower(float x,float y,float z,float width,float height,float depth,std::uint32_t seed,int quality,
           int side,float night) {
    if(excluded("city",x,z))return;
    const auto base=shade(rgb(65,81,91),.63f+random(seed+9)*.78f);
    const bool glass=hash(seed)%3!=0;
    const auto rim=blend(shade(base,1.29f),rgb(113,133,149),.28f);
    box(x,y,z,width,height,depth,base);
    box(x+.2f,y+height,z,width*.58f,1.35f,depth*.61f,shade(base,.76f));
    box(x,y+height-.43f,z,width+.46f,.45f,depth+.46f,rim);
    if(quality&&glass) {
        box(x-width*.19f,y+height+1.32f,z,width*.17f,1.43f,depth*.37f,shade(base,.91f));
        facade(x,z,side,width,depth,y+.2f,y+height-.5f,.025f,.064f,rim);
    }
    const int floors=int((height-1)/3.05f);
    const int bays=std::clamp(int(width/2.4f),3,6);
    for(int floor=0;floor<floors;floor+=quality?1:2) {
        float row=y+1.12f+floor*3.05f;
        float top=row+(glass?1.66f:1.22f);
        const auto reflection=blend(shade(base,.59f),rgb(104,132,148),(.24f+.5f*floor/floors)*(1-night*.52f));
        if(glass)facade(x,z,side,width,depth,row,top,.078f,.93f,reflection);
        const auto windows=seed+floor*97;
        for(int j=0;j<bays;++j) {
            const float start=.09f+j*.84f/bays;
            const auto lit=random(windows+j)>.76f-.25f*night;
            if(!lit&&glass&&quality<2)continue;
            auto light=random(windows+j+43)>.32f?rgb(246,193,126):rgb(163,205,213);
            const auto pane=lit?shade(light,.68f+random(windows+j+68)*.32f):shade(reflection,.78f);
            facade(x,z,side,width,depth,row+.05f,top-.05f,start,start+(glass?.73f:.49f)/bays,pane,.12f);
        }
    }
    if(height>31)facade(x,z,side,width,depth,y+height-1.23f,y+height-.96f,.08f,.92f,
                        hash(seed+12)%2?rgb(118,192,200):rgb(217,163,112));
}

void arcade(float x,float z,int side,std::uint32_t seed,int quality) {
    if(excluded("city",x,z))return;
    const bool warm=hash(seed)%2==0;
    const auto light=warm?rgb(240,176,105):rgb(122,191,202);
    const auto wall=warm?rgb(81,76,77):rgb(62,80,93);
    const float roof=4.5f+random(seed+1)*3;
    box(x,-.9f,z,8,roof+.9f,16,wall);
    box(x,roof,z,8.45f,.32f,16.45f,shade(wall,1.26f));
    box(x-side*4.5f,2.78f,z,1.3f,.38f,16.4f,shade(wall,.85f));
    for(int j=0;j<6;++j) {
        const float start=.032f+j*.16f;
        facade(x,z,side,8,16,-.37f,2.55f,start,start+.126f,
               random(seed+19+j)>.42f?shade(light,.65f):rgb(34,54,67));
        if(quality)facade(x,z,side,8,16,3.62f,roof-.33f,start,start+.126f,rgb(39,57,70));
    }
    box(x-side*5.17f,2.89f,z,.08f,.17f,15.8f,light);
    if(seed%3==0) {
        // Recessed apartments above the retail frontage.
        const int floors=2+int(hash(seed+7)%3);
        float base=roof+.31f;
        box(x,base,z,7.55f,floors*3.1f,14.4f,shade(wall,1.3f));
        for(int k=0;k<floors;++k) {
            float y=base+k*3.1f;
            box(x,y,z,8.17f,.23f,15.12f,wall);
            for(int bay=0;bay<4;++bay) {
                float u=.04f+bay*.24f;
                facade(x,z,side,7.55f,14.4f,y+.58f,y+2.43f,u,u+.18f,
                       random(seed+11*k+bay)>.7f?shade(light,.83f):rgb(38,52,65));
            }
        }
        box(x,base+3.1f*floors,z,7.98f,.25f,14.98f,wall);
    } else if(quality) {
        box(x+side,roof+.31f,z+2,3,1.25f,5,shade(wall,.86f));
        if(seed%2) {
            for(float end:{-1.f,1.f})box(x-side*4.55f,-.79f,z+end*7.54f,.25f,3.6f,.29f,wall);
            for(int j=0;j<4;++j)
                box(x-side*4.13f,4+j*.47f,z, .23f,.11f,15.92f,shade(wall,1.6f));
        }
    }
}
bool hasLamp(std::int64_t index) { return index % 4 == 0 || (district(index*10.0)==4 && index%4==2); }

float lampPower(float night){
    return content.streetLights==2?0.f:content.streetLights==1?1.f:smooth(.22f,.56f,night);
}
void lamp(float x,float z,int side,bool warm,float power) {
    if(content.lampMesh){
        for(const auto& t:*content.lampMesh){
            color(shade(hexRgb(t.rgb&0xffffff),(t.rgb&0x2000000)?.15f+.85f*power:t.shade));
            for(auto p:t.v)point(x+side*p.x,p.y,z+p.z);
            auto p=t.v[2];point(x+side*p.x,p.y,z+p.z);
        }
        return;
    }
    const float head=x-side*1.8f;
    const auto steel=rgb(99,116,120);
    box(x,0,z,.17f,7.4f,.17f,steel);
    box(x,0,z,.31f,.88f,.31f,shade(steel,.92f));
    box(x-side*.95f,7.28f,z,2.12f,.12f,.12f,steel);
    box(head,7.18f,z,.54f,.24f,.31f,shade(steel,.78f));
    box(head,7.15f,z,.44f,.061f,.24f,blend(steel,warm ? rgb(255,207,144) : rgb(205,248,253),power));
}

void bridge(float x,float z,bool port) {
    if(excluded("bridge",x,z))return;
    const auto concrete=port ? rgb(104,116,113) : rgb(122,118,112);
    box(x-12.3f,-.7f,z,1.32f,8.0f,2.45f,concrete);
    box(x+12.3f,-.7f,z,1.32f,8.0f,2.45f,concrete);
    box(x,6.5f,z,36.0f,1.0f,6.25f,concrete);
    box(x,7.5f,z+3.06f,36.0f,.89f,.18f,shade(concrete,1.15f));
    box(x,7.5f,z-3.06f,36.0f,.89f,.18f,shade(concrete,1.15f));
    box(x,6.48f,z+2.95f,35.9f,.12f,.2f,rgb(182,158,119));
}

bool galleryRoof(double center) {
    const double local=std::fmod(std::max(0.,center),districtLength);
    return local>340&&local<536&&district(center)==2&&!excludedAt("tunnel",center,0);
}
// Use the same 10 m grid, spans and biome tests as the sector compiler.
float exposureAt(double s) {
    if(!content.scenery.structures)return 1;
    const double center=10.*std::round(s*.1);
    if(galleryRoof(center))return 0;
    float exposure=smooth(3.125f,5.5f,float(std::abs(std::remainder(s-300.,530.))));
    if(exposure<1&&excludedAt("bridge",center,0))exposure=1;
    const double next=center+(s<center?-10:10);
    if(galleryRoof(next))exposure*=smooth(5,9,float(std::abs(s-next)));
    return exposure;
}
void gallery(double s,double origin) {
    const float x=trackX(s,0,origin), z=trackZ(s,origin);
    const auto rock=rgb(106,115,113);
    box(x-10.9f,-.8f,z,1.65f,6.6f,7.6f,rock);
    box(x+10.9f,-.8f,z,.92f,6.6f,2.2f,rock);
    box(x,5.8f,z,24.45f,.62f,10.03f,shade(rock,.8f));
    box(x-6.5f,5.68f,z,.79f,.1f,.3f,rgb(239,205,150));
    box(x+6.5f,5.68f,z,.79f,.1f,.3f,rgb(239,205,150));
}

} // namespace

const char* districtName(double s) {
    if(!content.stages.empty()) return content.stages[content.stage(s)].name.c_str();
    static constexpr std::array<const char*,districtCount> names = {
        "Breakwater Coast", "Serrin Port", "Crown Ridge", "West Channel", "Inner Harbor", "Stillwater Span"
    };
    return names[district(s)];
}

namespace {
float turn(float from,float to){return std::remainder(to-from,360.f);}
// Interpolate around the car (radius and azimuth) so a move never cuts through
// it. Yaw is blended as an offset from "looking at the car".
StudioShot arc(const StudioShot& a,const StudioShot& b,float u){
    const float deg=57.29578f;
    const float az=std::atan2(a.side,a.ahead)*deg,bz=std::atan2(b.side,b.ahead)*deg;
    const float angle=az+turn(az,bz)*u;
    const float radius=std::hypot(a.side,a.ahead)*(1-u)+std::hypot(b.side,b.ahead)*u;
    const float ao=turn(std::atan2(-a.side,-a.ahead)*deg,a.yaw),bo=turn(std::atan2(-b.side,-b.ahead)*deg,b.yaw);
    StudioShot r=a;
    r.duration=1;
    r.side=radius*std::sin(angle/deg);r.ahead=radius*std::cos(angle/deg);
    r.height=a.height+(b.height-a.height)*u;
    r.yaw=std::atan2(-r.side,-r.ahead)*deg+ao+turn(ao,bo)*u;
    r.pitch=a.pitch+(b.pitch-a.pitch)*u;r.roll=a.roll+turn(a.roll,b.roll)*u;
    r.fov=a.fov+(b.fov-a.fov)*u;
    return r;
}
// ease: settle on each key (page tracks). Without it the move keeps a constant
// pace, which suits a continuous turntable style orbit.
StudioShot sample(const std::vector<StudioShot>& shots,float clock,bool ease){
    float length=0;
    for(auto& key:shots)length+=key.duration;
    float t=std::fmod(clock,length);
    size_t n=0;
    while(n+1<shots.size()&&t>=shots[n].duration){t-=shots[n].duration;++n;}
    float u=t/shots[n].duration;
    if(ease)u=u*u*(3-2*u);
    return arc(shots[n],shots[(n+1)%shots.size()],u);
}
}

StudioShot WorldRenderer::studioCamera(const RoadView& view){
    const auto page=content.studioShots.find(view.studioPage);
    if(page==content.studioShots.end()){studioPose_={};return {};}
    if(view.studioPage!=studioLast_){
        // Carry the camera from wherever it is into the new page track.
        studioFrom_=studioPose_;studioLast_=view.studioPage;studioSince_=0;
    }
    studioSince_+=std::clamp(view.dt,0.f,.1f);
    auto play=[](const auto& entry,float clock){
        auto it=content.tracks.find(entry.first);
        if(it==content.tracks.end())return sample(entry.second,clock,entry.first!="idle");
        return sample(entry.second,clock*it->second.speed,it->second.ease);
    };
    StudioShot shot=play(*page,view.studioClock);
    const float handover=content.handover;
    if(studioFrom_.duration&&studioSince_<handover){
        float u=studioSince_/handover;
        shot=arc(studioFrom_,shot,u*u*(3-2*u));
    }
    const auto idle=content.studioShots.find("idle");
    if(idle!=content.studioShots.end()&&view.studioIdle>0){
        const float w=std::clamp(view.studioIdle,0.f,1.f);
        shot=arc(shot,play(*idle,view.studioIdleClock),w*w*(3-2*w));
    }
    // Protect the body envelope, including long modded trucks. Preserve
    // overhead inspection shots and authored close-ups outside that envelope.
    const auto& car=view.car?*view.car:content.player;
    if(shot.height<std::max(1.6f,car.bodyHeight)+.1f){
        const float d=std::max(std::abs(shot.side)/(car.halfWidth+.16f),
                               std::abs(shot.ahead)/(car.halfLength+.16f));
        if(d>0&&d<1){shot.side/=d;shot.ahead/=d;}
    }
    studioPose_=shot;
    return shot;
}

void WorldRenderer::updateCamera(const RoadView& view) {
    const int requested=view.camera==4?0:std::clamp(view.camera,0,3);
    const float step=std::clamp(view.dt,0.0f,.1f);
    time_=std::fmod(time_+step,1000.0f);
    const float carYaw=roadHeading(view.s)+view.yaw;
    constexpr float transition=.18f;
    bool cut=(step==0&&requested!=cameraIndex_)||!cameraReady_ || view.menu!=cameraInMenu_ || std::abs(view.s-cameraOrigin_)>65;
    if(cut) {
        cameraIndex_=requested;
        cameraFade_=0;
    } else {
        if(cameraFade_==0 && !view.menu && requested!=cameraIndex_) cameraFade_=transition;
        if(cameraFade_>0) {
            const float before=cameraFade_;
            cameraFade_=std::max(0.0f,cameraFade_-step);
            if(before>=transition*.5f && cameraFade_<transition*.5f) {
                cameraIndex_=requested;
                cut=true;
            }
        }
    }
    cameraInMenu_=view.menu;
    const int index=cameraIndex_;
    constexpr std::array<float,4> fore={-7.4f,-.14f,.64f,2.37f};
    constexpr std::array<float,4> heights={2.68f,1.14f,1.22f,.54f};
    constexpr std::array<float,4> across={0,-.34f,0,0};
    constexpr std::array<float,4> pitch={-.085f,-.035f,-.031f,-.005f};
    const float pace=smooth(24,75,view.speed);
    const float rough=smooth(6.84f,8.9f,std::abs(view.lateral));
    const float impact=std::clamp(view.impact,0.0f,1.0f);
    const float shake=index==1?0.f:std::sin(time_*45)*(impact*.013f + rough*pace*.005f);
    const float tracking=1.0f-std::exp(-step*15.0f);
    const bool chase=index==0&&!view.menu;
    const float lens=view.menu ? 55.0f : (chase ? std::clamp(view.chaseFov,45.0f,80.0f)
                                               : std::clamp(view.firstPersonFov,50.0f,95.0f));
    float heading=carYaw;
    float ahead=view.menu ? -8.9f : fore[index];
    float side=view.menu ? -1.1f : across[index];
    float height=view.menu ? 3.85f : heights[index];
    float tilt=(view.menu ? pitch[0] : pitch[index])+shake*.19f;
    const CarModel& model=view.car?*view.car:content.player;
    if(index==2&&!view.menu){
        ahead=model.hoodMount();
        height=model.hoodEye()+view.heave*.45f;
        tilt=-.058f-.054f*std::max(0.f,height-1.45f);
    }
    if((model.body||view.car)&&!view.menu) {
        if(index==3) ahead=model.halfLength+.15f;
        if(index==0) ahead-=model.halfLength-2.22f;
    }
    if(view.garage) {
        // Stationary three-quarter preview keeps the selected paint in daylight.
        ahead=-5.35f; side=-3.58f; height=2.03f; tilt=-.196f;
    }
    if(model.sizeAware()){
        const float roof=model.bodyHeight;
        const float tall=std::max(0.f,roof-1.55f);
        const float stretch=std::max(0.f,model.halfLength-2.22f);
        if(view.menu){
            const float fit=std::max({1.f,model.halfLength/2.5f,roof/1.95f,model.halfWidth/1.12f});
            ahead*=fit;side*=fit;height=std::min(4.85f,height+.8f*tall);
            if(view.garage)tilt=-std::atan2(height-.48f*roof,std::hypot(ahead,side));
        }else if(index==0){
            height=std::min(4.95f,height+.98f*tall);
            ahead-=tall*.95f+.28f*stretch;
            tilt-=.018f*tall;
            const float compact=std::clamp((2.22f-model.halfLength)*.8f,0.f,.8f);
            ahead+=compact;
            height-=.5f*compact;
        }else if(index==3)height=std::max(.35f,model.beamHeight);
    }
    if(chase) {
        // Track bends separately from the car's lateral path. This keeps a quick
        // change of steering from whipping the horizon through the full body yaw.
        const float target=roadHeading(view.s+view.speed*.105f)+view.yaw*.54f;
        if(cut) {
            chaseAngle_=target;
            chaseAngularSpeed_=0;
            chaseLateral_=view.lateral;
            chaseSpeed_=view.speed;
            chaseLoad_=0;
        }
        // Closed-form critically damped spring on heading, stable through stalls.
        constexpr float frequency=16.5f;
        const float error=std::remainder(chaseAngle_-target,2*pi);
        const float slope=chaseAngularSpeed_+frequency*error;
        const float decay=std::exp(-frequency*step);
        chaseAngle_=target+(error+slope*step)*decay;
        chaseAngularSpeed_=(chaseAngularSpeed_-frequency*slope*step)*decay;
        heading=chaseAngle_;

        // Only the lateral component trails. A lag on absolute world position
        // would pull the car to one side on long bends and at high speeds.
        chaseLateral_=blend(chaseLateral_,view.lateral,1-std::exp(-step*14.f));
        side=std::clamp((chaseLateral_-view.lateral)*.38f,-.19f,.19f);

        // Braking brings the camera in and up slightly. Filter the response to
        // changes in speed so a shift or collision cannot produce a camera jump.
        const float accel=step>.0001f ? (view.speed-chaseSpeed_)/step : 0;
        chaseSpeed_=view.speed;
        const float load=std::clamp(accel/(accel<0 ? 13.f : 7.f),-1.f,1.f);
        chaseLoad_=blend(chaseLoad_,load,1-std::exp(-step*7.f));
        const float narrow=1-smooth(45,58,lens);
        ahead-=.58f*narrow-.35f*smooth(60,80,lens)+pace*.34f+chaseLoad_*.17f;
        height-=pace*.09f+chaseLoad_*.085f;
        tilt+=chaseLoad_*.011f-narrow*.018f;
    }
    if(!view.menu&&model.cameras[index].height>0){
        const auto& mount=model.cameras[index];
        side=mount.right; height=mount.height; ahead=mount.forward; tilt=mount.pitch;
    }
    if(chase){
        side+=view.offsetX;
        height=std::clamp(height+view.offsetY,.55f,5.1f);
        if(view.camera==4){
            heading+=view.orbitYaw;
            float radius=std::max(std::hypot(ahead,side),std::hypot(model.halfLength,model.halfWidth)+1.5f);
            ahead=-std::sqrt(radius*radius-side*side);
            float target=std::max(.75f,model.bodyHeight*.48f);
            height=std::clamp(height+radius*std::tan(view.orbitPitch),.55f,5.1f);
            tilt=-std::atan2(height-target,radius);
        }
    }
    const bool neck=index==1&&!view.menu&&view.cameraFx;
    if(cut||!neck){
        neckSide_=neckLong_=neckLook_=neckShock_=0;
        neckSpeed_=view.speed;
    }
    if(neck){
        // Eye travel in metres, angles in radians. Keep head motion bounded
        // independently from the chassis and never integrate camera impulses.
        const float speedWeight=smooth(3,23,view.speed);
        const float load=std::abs(view.loadSide)>.001f?view.loadSide:view.steer*speedWeight*.5f;
        const float g=(view.speed-neckSpeed_)/std::max(.001f,step*9.81f);
        neckSpeed_=view.speed;
        const float filter=1.f-std::exp(-step*9.f);
        neckSide_=blend(neckSide_,std::clamp(load,-1.2f,1.2f),filter);
        neckLong_=blend(neckLong_,std::clamp(.6f*view.loadLong+.4f*g,-1.f,1.f),filter);
        neckLook_=blend(neckLook_,view.steer*speedWeight,1-std::exp(-step*6.f));
        neckShock_=blend(neckShock_,impact,1.f-std::exp(-step*18.f));
        float ripple=float(std::sin(view.s*.49)+.5*std::sin(view.s*1.07));
        side-=.017f*neckSide_;
        ahead-=.035f*neckLong_;
        height+=std::clamp(view.heave*.5f,-.009f,.009f)+speedWeight*ripple*(.00075f+rough*.0017f);
        height+=neckShock_*.007f*std::sin(time_*31);
        heading+=neckLook_*.025f;
        tilt+=.010f*neckLong_+neckShock_*.012f*std::cos(time_*25);
    }
    StudioShot shot{};
    if(view.garage) shot=studioCamera(view);
    else {studioLast_.clear();studioPose_=studioFrom_={};}
    float orbit=0;
    if(view.garage&&content.studioMesh){
        const float phase=2*pi*time_/content.studioPeriod;
        orbit=std::sin(phase)*content.studioOrbit*pi/180;
        side=content.studioSide*std::cos(orbit)+content.studioAhead*std::sin(orbit);
        ahead=content.studioAhead*std::cos(orbit)-content.studioSide*std::sin(orbit);
        height=content.studioHeight+content.studioBob*std::cos(phase);
        tilt=std::atan2(content.studioTarget-height,std::hypot(side,ahead));
    }
    if(shot.duration){side=shot.side;ahead=shot.ahead;height=shot.height;}
    cameraOrigin_=view.s;
    cameraOriginX_=roadCenter(view.s);
    eyeX_=cameraOriginX_+view.lateral+ahead*std::sin(heading)+side*std::cos(heading);
    eyeS_=view.s+ahead*std::cos(heading)-side*std::sin(heading);
    eyeY_=height+shake*.15f;
    yaw_=view.showroom?heading+.59f:view.garage?heading+.32f:view.menu?heading-.095f:heading;
    if(view.garage&&content.studioMesh)yaw_=heading+std::atan2(-side,-ahead)+(content.studioRight?.19f:-.19f);
    else if(chase) yaw_+=std::atan2(-side,-ahead);
    const float roll=index==1?-.006f*neckSide_:(index==0||view.menu)?0:-.008f*view.steer*pace;
    pitch_=(cut||step==0) ? tilt : blend(pitch_,tilt,tracking);
    roll_=cut ? roll : blend(roll_,roll,tracking);
    // Keep menu and first-person FOV fixed, including at their configured limits.
    const float framing=chase ? std::min(80.f,lens+pace*1.3f) : lens;
    fov_=(cut||step==0) ? framing : blend(fov_,framing,tracking);
    if(view.garage&&content.studioMesh&&content.studioFov>0){
        yaw_=heading+orbit+content.studioYaw*pi/180;
        pitch_=content.studioPitch*pi/180;
        roll_=content.studioRoll*pi/180;
        fov_=content.studioFov;
    }
    if(shot.duration){
        yaw_=heading+shot.yaw*pi/180;
        pitch_=shot.pitch*pi/180;
        roll_=shot.roll*pi/180;
        fov_=shot.fov;
    }
    if(view.capture.height>0){
        eyeX_=cameraOriginX_+view.capture.side;
        eyeY_=view.capture.height;eyeS_=view.s+view.capture.ahead;
        yaw_=view.capture.yaw;pitch_=view.capture.pitch;roll_=0;fov_=55;
    }
    cameraDistance_=static_cast<float>(view.s-eyeS_);
    cameraReady_=true;
}

bool WorldRenderer::visible(double s,float x,float y,float radius,float* u,float* v) const {
    const float dx=static_cast<float>(roadCenter(s)-eyeX_)+x;
    const float dz=static_cast<float>(eyeS_-s);
    const float dy=y-eyeY_;
    const float ax=cosYaw_*dx+sinYaw_*dz;
    const float az=-sinYaw_*dx+cosYaw_*dz;
    const float ay=cosPitch_*dy+sinPitch_*az;
    const float depth=sinPitch_*dy-cosPitch_*az;
    if(depth+radius<.085f || depth-radius>visibleDepth_) return false;
    const float bx=cosRoll_*ax+sinRoll_*ay;
    const float by=-sinRoll_*ax+cosRoll_*ay;
    if(u&&v&&depth>.085f) {
        *u=.5f+.5f*bx/(depth*tangentX_);
        *v=.5f-.5f*by/(depth*tangentY_);
    }
    // Expand the frustum conservatively by the object's bounding sphere.
    return std::abs(bx)<=std::max(0.0f,depth)*tangentX_+radius*sideExpansion_ &&
           std::abs(by)<=std::max(0.0f,depth)*tangentY_+radius*verticalExpansion_;
}

void WorldRenderer::loadTextures(int quality) {
    const auto upload = [](unsigned& id,int size,GLenum format,GLint internal,
                           const std::vector<unsigned char>& data,bool repeat) {
        glGenTextures(1,&id);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,repeat ? GL_REPEAT : GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,repeat ? GL_REPEAT : GL_CLAMP);
        uploadMipmaps(internal,size,size,format,data);
    };

    constexpr GLenum textureAnisotropy=0x84FE,maxTextureAnisotropy=0x84FF;
    if (!asphalt_) {
        constexpr int size=512;
        std::vector<unsigned char> data(size*size);
        for (int y=0;y<size;++y) for (int x=0;x<size;++x) {
            const auto id = static_cast<std::uint32_t>(y*size+x);
            // Three scales of aggregate keep detail both under the bumper and down the lane.
            float grain=206 + 98*(random(id+211)-.5f)
                + 62*(random((y/3)*size+x/3+353)-.5f) + 24*(random((y/11)*size+x/11+677)-.5f);
            if(content.surfaceType==1)grain=238+35*(random(id)-.5f)+16*(random(x/8+size*(y/8))-.5f);
            if(content.surfaceType==2)grain=227+13*(random(id)-.5f)+7*std::sin(x*.42f+y*.024f);
            if(content.surfaceType==3)grain=(y%128<2?176:219)+24*(random(id)-.5f);
            data[id]=static_cast<unsigned char>(std::clamp(grain,0.f,255.f));
        }
        upload(asphalt_,size,GL_LUMINANCE,GL_LUMINANCE8,data,true);
        const auto* extensions=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        if(extensions&&std::strstr(extensions,"GL_EXT_texture_filter_anisotropic"))
            glGetFloatv(maxTextureAnisotropy,&anisotropy_);
    }

    if (!glow_) {
        constexpr int size=64;
        std::vector<unsigned char> data(size*size);
        for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
            const float u = (x+.5f)/size*2-1, v = (y+.5f)/size*2-1;
            const float falloff=saturate(1-u*u-v*v);
            data[y*size+x]=static_cast<unsigned char>(falloff*falloff*falloff*255);
        }
        upload(glow_,size,GL_ALPHA,GL_ALPHA8,data,false);
    }

    if (!clouds_) {
        constexpr int size=128;
        std::vector<unsigned char> data(size*size);
        for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
            const float u = (x+.5f)/size*2-1, v = (y+.5f)/size*2-1;
            const float strand = std::sin(u*8+v*.4f)*.12f + std::sin(u*13-v*1.2f)*.065f;
            const float density=std::pow(saturate(1-u*u-std::pow(v+strand,2.0f)),2.1f);
            const float detail=.77f + .14f*std::sin(v*21+u*3) + .09f*std::sin(v*38-u*13);
            data[y*size+x]=static_cast<unsigned char>(density*detail*255);
        }
        upload(clouds_,size,GL_ALPHA,GL_ALPHA8,data,false);
    }
    if(textureQuality_!=quality) {
        textureQuality_=quality;
        if(anisotropy_>1) {
            glBindTexture(GL_TEXTURE_2D,asphalt_);
            glTexParameterf(GL_TEXTURE_2D,textureAnisotropy,std::min(anisotropy_,static_cast<float>(2<<quality)));
        }
    }
}

#include "Sky.inl"
#include "SkyLife.inl"
void WorldRenderer::drawSky(const RoadView& view) const {
    constexpr float distance=1200;
    constexpr std::array<float,8> elev={-2200,-725,-130,0,100,260,1050,2200};
    const auto mist=horizon(night_,rain_);
    const auto zenith=blend(blend(rgb(65,82,127),rgb(11,21,42),night_),rgb(34,48,70),rain_);
    const std::array<Rgb,8> palette = {shade(mist,.71f),shade(mist,.71f),shade(mist,.88f),mist,
        blend(blend(rgb(238,167,135),rgb(61,83,122),night_),rgb(65,82,105),rain_),
        blend(blend(rgb(163,147,166),rgb(30,50,81),night_),rgb(52,69,91),rain_),zenith,zenith};

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    if(skyTexture_||content.skyMesh){
        const float n=starNight();
        if(skyDayTexture_&&n<.999f)customSky(skyDayTexture_,0,1);
        if(n>.001f){
            if(skyDayTexture_&&n<.999f){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);}
            customSky(skyTexture_,skyFace_,skyDayTexture_?n:1.f);
            glDisable(GL_BLEND);
            if(content.skyLife)skyLife(n*(1-.75f*rain_));
        }
        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);return;
    }
    static const auto ring=[] {
        std::array<std::array<float,2>,28> vertices{};
        for(int i=0;i<28;++i) {
            const float angle=(i-14)*2*pi/28;
            vertices[i]={std::sin(angle)*distance,-std::cos(angle)*distance};
        }
        return vertices;
    }();
    glBegin(GL_QUADS);
    for(int band=0;band+1<static_cast<int>(elev.size());++band) for(int i=0;i<28;++i) {
        const auto& a=ring[i];
        const auto& b=ring[(i+1)%28];
        color(palette[band]);
        point(a[0],elev[band],a[1]); point(b[0],elev[band],b[1]);
        color(palette[band+1]);
        point(b[0],elev[band+1],b[1]); point(a[0],elev[band+1],a[1]);
    }
    glEnd();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,glow_);
    const float sunX=-245.0f;
    const float sunY=blend(126.0f,64.0f,night_);
    const float sunFade=(1.0f-smooth(.36f,.8f,night_))*(1-rain_);
    glBegin(GL_QUADS);
    color(rgb(255,175,110),sunFade*.48f);
    softQuad(sunX,sunY,-1020,284,207);
    color(rgb(255,213,156),sunFade*.42f);
    softQuad(sunX,sunY,-1019,114,104);
    glEnd();
    glDisable(GL_TEXTURE_2D);

    if(sunFade>.01f) {
        glBegin(GL_TRIANGLE_FAN);
        color(rgb(255,233,188),sunFade);
        point(sunX,sunY,-1018);
        for(int i=0;i<=32;++i) {
            const float a=2*pi*i/32;
            point(sunX+24*std::cos(a),sunY+24*std::sin(a),-1018);
        }
        glEnd();
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,clouds_);
    const auto cloud = blend(rgb(222,160,161),rgb(64,78,108),night_);
    glBegin(GL_QUADS);
    for(unsigned i=0;i<16;++i) {
        const float x=blend(-1180,1180,random(i*17+292));
        const float y=blend(80,550,random(i*19+15));
        const float stretch=blend(95,460,random(i*5+91));
        const float thickness=blend(6.5f,42.0f,random(i*11+67));
        color(shade(cloud,.78f),(.31f + rain_*.17f)*content.cloudScale);
        softQuad(x+time_*.36f,y+thickness*.13f,-1001,stretch,thickness);
        color(blend(cloud,rgb(236,177,150),.27f*(1-night_)),.47f*content.cloudScale);
        softQuad(x+time_*.36f,y,-1000,stretch*.91f,thickness*.81f);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);

    const float starlight=smooth(.54f,.94f,night_)*(1-rain_);
    if(starlight>.01f) {
        glBegin(GL_POINTS);
        for(unsigned i=0;i<115;++i) {
            color(rgb(208,222,243),starlight*(.17f+.72f*random(i*13+51)));
            point(blend(-1210,1210,random(i*17+29)),blend(147,760,random(i*9+15)),-996);
        }
        glEnd();
    }
    glDisable(GL_BLEND);

    // A closed angular horizon belongs to the sky, with radii and profile
    // independent of the road's fog and draw distances.
    struct Peak { float x,y,z; };
    constexpr int samples=128;
    static const auto headlands=[] {
        std::array<std::array<Peak,samples>,3> rings{};
        for(int layer=0;layer<3;++layer) {
            const float radius=1260.0f-layer*110.0f;
            for(int i=0;i<samples;++i) {
                const float a=i*2*pi/samples;
                const float angle=std::remainder(a+.05f*layer,2*pi);
                const float valley=smooth(.05f,.34f,std::abs(angle));
                const float seaGap=smooth(.09f,.43f,std::abs(std::remainder(a-1.0f+.20f*layer,2*pi)));
                const float ridge=.5f+.5f*std::sin(a*9+layer*1.12f);
                const float detail=.5f+.5f*std::sin(a*23+layer*.94f);
                const float relief=22+130*ridge*ridge+36*detail+12*random(i+layer*173);
                const float elevation=relief*valley*seaGap*(.52f+layer*.14f)-12;
                rings[layer][i]={radius*std::sin(a),elevation,-radius*std::cos(a)};
            }
        }
        return rings;
    }();
    const float drift=static_cast<float>(std::sin(view.s*.00022));
    for(int layer=0;layer<3&&content.mountainScale>0&&content.scenery.relief;++layer) {
        const auto tint=blend(mist,blend(rgb(79,95,117),rgb(37,58,83),night_),.25f+layer*.19f);
        const auto base=blend(tint,mist,.60f);
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=samples;++i) {
            const auto& p=headlands[layer][i%samples];
            const float x=p.x+drift*layer*27;
            color(base);
            point(x,-58,p.z);
            color(tint);
            point(x,p.y*content.mountainScale,p.z);
        }
        glEnd();
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void WorldRenderer::compileSector(Sector& sector,std::int64_t index,int quality) {
    if(!sector.list) sector.list=glGenLists(1);
    if(!sector.list) return;
    sector.index=index;
    sector.detail=quality;
    const auto slot=std::size_t(&sector-sectors_.data());
    sector.instanced=instances.stats.active;
    tagProps=quality==3&&!sector.instanced;
    if(sector.instanced)instances.capture(slot,quality==0);
    const double start=index*sectorLength, end=start+sectorLength;
    sceneryOrigin=start;
    const float dark=nightAt(start+sectorLength*.5);
    const int region=district(start+sectorLength*.5);
    const bool coast=region==0 || region==5;
    const bool harbor=region==1 || region==4;
    const bool ridge=region==2 || region==3;
    const bool stock=content.stages.empty()&&content.knots.empty()&&(content.props.empty()||!content.exclusions.empty());
    const auto rock=blend(rgb(93,103,104),rgb(42,57,69),dark);
    const auto rail=blend(rgb(167,168,164),rgb(94,113,125),dark*.82f);
    const int step=quality>0 ? 8 : 10;
    const double roadX=roadCenter(start);
    const auto pavementAt=[](double s) {
        const auto base=content.surfaceType==1?rgb(227,234,242):content.surfaceType==2?rgb(164,191,211):
            content.surfaceType==3?rgb(151,152,153):hexRgb(content.asphalt);
        return blend(base,content.surfaceType?shade(base,.5f):rgb(41,51,68),nightAt(s));
    };

    glNewList(sector.list,GL_COMPILE);
    glPushAttrib(GL_CURRENT_BIT);
    glNormal3f(0,1,0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,asphalt_);
    constexpr std::array<float,15> edges={0,.59f,.91f,1.75f,2.58f,2.94f,3.5f,4.09f,
        4.42f,5.25f,6.09f,6.44f,7.0f,7.52f,8.75f};
    constexpr std::array<float,11> liteEdges={0,.87f,1.75f,2.63f,3.5f,4.37f,5.25f,6.13f,7.0f,7.52f,8.75f};
    const float* widths=quality ? edges.data() : liteEdges.data();
    const int midpoint=static_cast<int>(quality ? edges.size() : liteEdges.size())-1;
    const auto asphaltShade=[](float x) {
        const float local=std::fmod(std::abs(x),3.5f);
        const float groove=1.0f-smooth(.02f,.49f,std::abs(std::abs(local-1.75f)-.84f));
        return std::abs(x)>7.0f ? 1.02f : 1.005f-groove*.12f;
    };
    std::array<float,edges.size()> wear{};
    for(int i=0;i<=midpoint;++i) wear[i]=asphaltShade(widths[i]);
    for(double s=start;s<end;s+=step) {
        const double next=s+step;
        const float x0=static_cast<float>(roadCenter(s)-roadX),x1=static_cast<float>(roadCenter(next)-roadX);
        const float z0=trackZ(s,start), z1=trackZ(next,start);
        const float t0=static_cast<float>(s-start)*.4f, t1=static_cast<float>(next-start)*.4f;
        const auto nearColor=pavementAt(s),farColor=pavementAt(next);
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=-midpoint;i<=midpoint;++i) {
            const int k=std::abs(i);
            const float offset=widths[k]*(i<0 ? -1 : 1);
            color(shade(nearColor,wear[k]));
            texPoint(x0+offset,0,z0,offset*.36f,t0);
            color(shade(farColor,wear[k]));
            texPoint(x1+offset,0,z1,offset*.36f,t1);
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);

    glNormal3f(0,0,0);
    glBegin(GL_QUADS);
    for(double s=start;s<end;s+=step) {
        const double next=s+step;
        const float x0=static_cast<float>(roadCenter(s)-roadX),x1=static_cast<float>(roadCenter(next)-roadX);
        const float z0=trackZ(s,start),z1=trackZ(next,start);
        for(int side : {-1,1}) {
            if(!content.scenery.terrain||excludedAt("terrain",s,side*12.f))continue;
            struct Bank { float y; Rgb stone,terrain; float coastal; };
            const auto at=[side](double p) {
                const float light=nightAt(p),water=side>0 ? districtWeight(p,isCoast) : 0;
                const auto land=blend(blend(rgb(87,98,96),rgb(37,61,67),light),
                    blend(rgb(96,106,111),rgb(45,59,73),light),districtWeight(p,isHarbor));
                const auto sea=blend(rgb(100,126,145),rgb(39,69,96),light);
                return Bank{blend(-.79f,-2.8f,water),blend(rgb(110,105,96),rgb(52,67,74),light),
                            blend(land,sea,water),water};
            };
            const Bank a=at(s),b=at(next);
            constexpr std::array<float,5> offsets{highwayEdge,15.9f,49,173,650};
            constexpr std::array<float,5> shoreline{1,.78f,.99f,1.10f,1.11f};
            const auto bankPoint=[&](const Bank& bank,int edge,float x,float z) {
                color(edge==0 ? bank.stone : shade(bank.terrain,blend(1.03f,shoreline[edge],bank.coastal)));
                point(x+offsets[edge]*side,edge==0?-.025f:bank.y,z);
            };
            for(int i=1;i<static_cast<int>(offsets.size());++i) {
                bankPoint(a,i-1,x0,z0); bankPoint(b,i-1,x1,z1);
                bankPoint(b,i,x1,z1); bankPoint(a,i,x0,z0);
            }
        }

        // The raised edges stay readable from the bumper and in the rain.
        color(shade(rail,.55f));
        wall(s,next,start,-highwayEdge,.02f,.67f);
        color(shade(rail,.78f));
        wall(s,next,start,-highwayEdge-.21f,.05f,.68f);
        color(shade(rail,1.07f));
        strip({s,next,start,-highwayEdge-.22f,-highwayEdge,.67f,.67f});

        color(shade(rail,.71f));
        wall(s,next,start,highwayEdge,.39f,.58f);
        color(shade(rail,1.12f));
        strip({s,next,start,highwayEdge,highwayEdge+.12f,.56f,.56f});
        color(shade(rail,.57f));
        wall(s,next,start,highwayEdge+.12f,.38f,.56f);
    }

    glColor3f(.79f-dark*.18f,.79f-dark*.14f,.76f-dark*.08f);
    for(double s=start;s<end;s+=step) {
        const double next=s+step;
        strip({s,next,start,6.91f,7.045f,.017f,.017f});
    }
    color(blend(rgb(237,191,113),rgb(161,143,102),dark));
    for(double s=start;s<end;s+=step) {
        const double next=s+step;
        strip({s,next,start,-7.055f,-6.92f,.017f,.017f});
        strip({s,next,start,-7.52f,-7.462f,.016f,.016f});
    }

    const auto dash=blend(rgb(223,218,210),rgb(187,192,195),dark*.8f);
    const float halfDash=content.dashWidth*.5f;
    for(double s=start;s<end;s+=10) {
        const double tip=s+.16+content.dashLength;
        for(int boundary=-1;boundary<=1;++boundary) {
            const float x=boundary*kLaneWidth;
            color(dash);
            strip({s+.16,tip,start,x-halfDash,x+halfDash,.017f,.017f});
            if(quality) {
                color(rgb(237,219,171));
                strip({tip+.16,tip+.33,start,x-.064f,x+.064f,.017f,.017f});
            }
        }
    }

    for(double s=start+15;s<end;s+=23) {
        const float x=trackX(s,0,start), z=trackZ(s,start);
        color(blend(rgb(176,165,148),rgb(96,110,117),dark));
        quad(x+7.45f,.018f,z,x+7.59f,.018f,z,x+8.60f,.018f,z-1.3f,x+8.45f,.018f,z-1.3f);
    }

    for(double s=start+2;s<end;s+=quality>0 ? 5 : 8) {
        const float x=trackX(s,0,start), z=trackZ(s,start);
        box(x+highwayEdge+.08f,-.08f,z,.145f,.66f,.13f,rail);
        color(rgb(241,206,154));
        quad(x+highwayEdge-.018f,.437f,z+.22f,x+highwayEdge+.135f,.437f,z+.22f,
             x+highwayEdge+.135f,.551f,z+.22f,x+highwayEdge-.018f,.551f,z+.22f);
        color(rgb(224,168,88));
        quad(x-highwayEdge-.133f,.439f,z+.28f,x-highwayEdge+.008f,.439f,z+.28f,
             x-highwayEdge+.008f,.586f,z+.28f,x-highwayEdge-.133f,.586f,z+.28f);
    }

    for(double s=start;s<end;s+=10.0) {
        const auto tick=static_cast<std::int64_t>(s/10.0);
        const float x=trackX(s,0,start), z=trackZ(s,start);
        if(content.scenery.lights&&hasLamp(tick)&&!excludedAt("lamp",s,tick%8==0?9.62f:-9.62f)) {
            const int side=tick%8==0 ? 1 : -1;
            lamp(x+side*9.62f,z,side,region!=4,lampPower(nightAt(s)));
        }
        if(!content.scenery.structures)continue;
        if(tick%27==14) sign(x,z,region,s);
        if(tick%53==30) bridge(x,z,harbor);
        if(coast && tick%67==26) {
            lighthouse(x+44.5f,z);
            if(stock&&districtWeight(s,isCoast)>.99f) {
                outcrop(x+44.5f,-3.1f,z,11.4f,3.25f,rock,unsigned(tick));
                outcrop(x+54,-3.1f,z+2,7.1f,2.13f,rock,unsigned(tick+63));
                box(x+48,-1.18f,z+1,4.6f,2.85f,4.8f,rgb(172,153,135));
                box(x+48,1.65f,z+1,5,.36f,5.25f,rgb(101,72,71));
            }
        }
        if(content.scenery.city&&region==1 && tick%36==15) dockCrane(x+52,z,1.0f);
        if(content.scenery.city&&region==1 && tick%36==23 && quality) dockCrane(x+82,z,.9f);
        if(galleryRoof(s)) gallery(s,start);
    }

    if(content.scenery.structures&&(stock||region==4)) {
        const auto seed=hash(static_cast<std::uint32_t>(index)+3482u);
        const double at=start+18+42*random(seed);
        const float z=trackZ(at,start),x=trackX(at,0,start);
        if(content.scenery.terrain&&coast&&districtWeight(at,isCoast)>.99f) {
            if(seed%3==0) {
                sailboat(x+76+random(seed+6)*32,z,.95f+random(seed+5)*.58f,dark);
                if(seed%2)sailboat(x+126,z-19,.88f,dark);
            } else if(seed%4==1) {
                outcrop(x+34,-3.18f,z,8,2.22f,rock,seed);
                outcrop(x+28,-3.18f,z+7,5,1.56f,rock,seed+8);
            }
        }
        if(content.scenery.relief&&ridge&&districtWeight(at,isCoast)<.01f) {
            // A second ridgeline behind the trees, leaving occasional long views.
            if(seed%4) hillside(x+85+random(seed+4)*32,z,54,14+random(seed+12)*31,seed+2);
            outcrop(x+24,-1,z,7.7f,2.7f+random(seed+17)*3,rock,seed);
            if(seed%3==0) {
                // Ridge maintenance lodge with a pitched metal roof.
                float cx=x+46;
                box(cx,-.91f,z,11,5.3f,18,shade(rgb(121,89,70),1-.35f*dark));
                for(float sign:{-1.f,1.f}){
                    color(shade(rock,sign<0?1.28f:1.04f));
                    quad(cx,7,z-10,cx,7,z+10,cx+sign*6.35f,4,z+10,cx+sign*6.35f,4,z-10);
                    float end=z+sign*9;
                    color(rgb(91,75,66));
                    quad(cx-5.6f,4.35f,end,cx+5.6f,4.35f,end,cx,7,end,cx,7,end);
                }
                for(int i=0;i<4;++i)facade(cx,z,1,11,18,1,3.25f,.06f+i*.24f,.21f+i*.24f,rgb(217,174,113));
                box(cx+2,5,z+4,.82f,3.42f,.96f,rock);
            }
        }
        if(harbor&&content.scenery.city) {
            if(region==1&&seed%2) {
                const float sx=x-101;
                for(int i=-1;i<=1;++i) {
                    const float cx=sx+i*10.8f;
                    towerBand(cx,z,-1,18,4.83f,4.83f,rgb(148,155,153));
                    towerBand(cx,z,14,15.5f,4.92f,4.92f,rgb(171,82,59));
                    towerBand(cx,z,18,20.6f,4.83f,.25f,rgb(96,109,114));
                }
                box(sx,20.5f,z,25,.58f,1.34f,rgb(93,94,94));
            }
            for(int side:{-1,1}) {
                const float offset=side*(119+random(seed+side+14)*39);
                const float height=(region==4?38.f:17.f)+random(seed+side+29)*(region==4?46.f:26.f);
                const auto glass=blend(rgb(89,102,113),rgb(41,54,75),dark);
                box(x+offset,-1,z,27,height,28,glass);
                box(x+offset+side*4,height-1,z,14,6,18,shade(glass,.84f));
                for(float row=7;row<height-3;row+=6)
                    facade(x+offset,z,side,27,28,row,row+.8f,.08f,.92f,shade(glass,1.55f));
            }
        }
    }
    for(int i=0;i<4;++i) {
        const auto seed=static_cast<std::uint32_t>(index)*149U+static_cast<unsigned>(i)*67U+641U;
        const double s=start+10+i*19+random(seed)*7;
        const float x=trackX(s,0,start), z=trackZ(s,start);
        if(harbor) {
            if(!content.scenery.city)continue;
            const int side=i%3==0 ? -1 : 1;
            const auto steel=rgb(99,116,122);
            const float shift=side*blend(31,84,random(seed+12));
            if((stock||region==4)&&districtWeight(s,isHarbor)>.98f) {
                // Staggered frontage leaves openings to the cranes and skyline.
                const double at=start+10+20*i;
                float cx=trackX(at,0,start),cz=trackZ(at,start);
                const int bank=(i%2==0)?1:-1;
                if(region==4) {
                    // Reserve the whole frontage bay around mapped landmarks.
                    auto freeBay=[&](int sign){
                        for(const auto& prop:content.props)
                            if(sign*prop.lateral>0&&std::abs(prop.lateral)<36&&
                               std::abs(std::remainder(at-prop.at,districtLength*(content.stages.empty()?6:content.stages.size())))<18)return false;
                        return true;
                    };
                    if(freeBay(bank))arcade(cx+bank*17.9f,cz,bank,seed,quality);
                    if(freeBay(-bank)){
                        float edge=cx-bank*14.9f;
                        box(edge,-.86f,cz,5,.41f,17,shade(steel,.78f));
                        if(i%2||seed%5<3)conifer(edge,-.46f,cz,5+random(seed+17)*4,seed);
                        if(quality){
                            box(edge,-.45f,cz+6,.14f,4,.14f,steel);
                            box(edge,3.48f,cz+6,.49f,.19f,.49f,rgb(246,201,135));
                            box(edge,-.46f,cz-5,2.1f,.88f,5,shade(hexRgb(content.foliage),.82f));
                        }
                        if(seed%4!=1){
                            float h=7+random(seed+9)*13;
                            float base=edge-bank*8;
                            box(base,-.85f,cz,9,h,14,shade(steel,.62f));
                            box(base,h-.86f,cz,9.35f,.32f,14.4f,steel);
                            for(float y=1;y<h-2;y+=3.1f)
                                facade(base,cz,-bank,9,14,y,y+1.13f,.06f,.94f,
                                       random(seed+int(y))>.73f?rgb(192,149,94):rgb(49,84,100));
                        }
                    }
                } else if(i%2==1) {
                    freight(cx+bank*16,cz,bank,-.84f,seed,quality);
                    if(random(seed+14)>.38f)freight(cx+bank*16,cz,bank,2,seed+17,quality);
                }
            }
            if(region==1 && i%2==0) {
                box(x+shift,-.85f,z,24,6.5f,17,shade(steel,.66f));
                box(x+shift,5.65f,z,24.65f,1.5f,18.2f,steel);
                color(rgb(222,171,119));
                quad(x+shift-9,2.9f,z+8.53f,x+shift+9,2.9f,z+8.53f,x+shift+9,3.13f,z+8.53f,x+shift-9,3.13f,z+8.53f);
                warehouse(x+shift,z,side,dark,quality);
                freight(x+side*16,z,side,-.8f,seed,quality);
                if(quality>=2&&std::abs(shift)>36)
                    freight(x+side*20,z,side,-.8f,seed+28,quality);
            } else {
                const float h=blend(17,region==4 ? 66.0f : 38.0f,random(seed+3));
                tower(x+shift,-.86f,z,blend(7.0f,16.0f,random(seed+2)),h,12.0f,seed,quality,side,dark);
                if(quality && h>31) {
                    box(x+shift+.2f,h-.07f,z,.17f,3.1f,.17f,steel);
                    box(x+shift+.2f,h+3.03f,z,.26f,.22f,.28f,rgb(219,69,69));
                }
            }
        } else {
            if(stock&&content.scenery.relief) {
                const int bank=ridge&&i%2==0?1:-1;
                const float baseX=x+bank*(17.9f+random(seed+71)*8);
                const float h=3.8f+random(seed+72)*5.7f;
                if(i%2==0||ridge)conifer(baseX,-.94f,z+4,h,seed+80);
                if(quality) {
                    conifer(baseX+bank*3,-.94f,z+8,h*.72f,seed+67);
                    outcrop(x+bank*15.8f,-.92f,z-2,2.8f,1.55f+random(seed+33)*1.9f,
                            i%2?rock:shade(hexRgb(content.foliage),1.35f-dark*.54f),seed);
                }
            }
            const float bankX=blend(34,93,random(seed+11));
            if(i%2==0 || ridge) {
                hillside(x-bankX,z+9,bankX*.66f,blend(8,ridge ? 57.0f : 25.0f,random(seed+5)),seed);
            }
            if(ridge || i%2==1) {
                const float height=treeHeight(seed+8);
                const float treeX=x-blend(12.8f,25,random(seed+7));
                conifer(treeX,-.88f,z,height,seed);
                if(quality) conifer(treeX-3.7f,-.89f,z-4.1f,height*.76f,seed+16);
                if(ridge) conifer(x+blend(12.5f,37,random(seed+16)),-.89f,z+13,height*.8f,seed+41);
            }
            if(content.scenery.terrain&&coast && quality && districtWeight(s,isCoast)>.995f) {
                for(unsigned j=0;j<(quality>=2 ? 10u : 4u);++j) {
                    const float waterX=x+blend(18,164,random(seed+413+j*19));
                    const float length=blend(2.4f,12,random(seed+17+j*99));
                    const float waterZ=z+blend(-8,8,random(seed+28+j*13));
                    const auto foam=blend(rgb(148,164,171),rgb(61,89,112),dark);
                    color(shade(foam,.85f + random(seed+23+j*39)*.12f));
                    quad(waterX,-2.79f,waterZ,waterX+length,-2.79f,waterZ,
                         waterX+length,-2.79f,waterZ-.19f,waterX,-2.79f,waterZ-.19f);
                }
            }
        }
    }
    glEnd();
    const double period=content.stages.empty()?9240.:content.stageLength*content.stages.size();
    for(const auto& prop:content.props) {
        const double at=prop.at+std::ceil((start-prop.at)/period)*period;
        if(at<start||at>=end) continue;
        glPushMatrix();
        glTranslatef(trackX(at,prop.lateral,start),prop.y,trackZ(at,start));
        glRotatef(prop.angle,0,1,0);
        glScalef(prop.scale,prop.scale,prop.scale);
        glBegin(GL_TRIANGLES);
        for(const auto& tri:*prop.mesh) {
            if(tri.rgb&0x2000000) color(hexRgb(tri.rgb&0xffffff));
            else color(shade(tri.rgb>0xffffff?hexRgb(content.foliage):hexRgb(tri.rgb),tri.shade*(1-.52f*dark)));
            for(auto p:tri.v) point(p.x,p.y,p.z);
        }
        glEnd();
        glPopMatrix();
    }
    glPopAttrib();
    glEndList();
    tagProps=false;
    // A failed upload disables capture, so this retry emits a complete list.
    if(sector.instanced&&!instances.upload(slot))compileSector(sector,index,quality);
}

void WorldRenderer::drawLandmarks(double s,double originS,float distance,int quality) {
    static_assert(std::tuple_size<decltype(sectors_)>::value==64);
    instances.beginPass();
    ultra.beginScenery();
    const auto first=static_cast<std::int64_t>(std::floor((s-75)/sectorLength));
    const auto last=static_cast<std::int64_t>(std::floor((s+distance)/sectorLength));
    for(auto index=first;index<=last;++index) {
        const int detail=index*sectorLength-s>(quality==3?525.:quality>=2?380.0:325.0) ? 0 : quality;
        // Adjacent views can see the same stretch at different detail levels.
        // Retain both versions and evict only the least recently drawn sector.
        auto* chosen=&sectors_[0];
        for(auto& candidate:sectors_) {
            if(candidate.list && candidate.index==index && candidate.detail==detail) {
                chosen=&candidate;
                break;
            }
            if(candidate.stamp<chosen->stamp) chosen=&candidate;
        }
        auto& sector=*chosen;
        const auto slot=std::size_t(chosen-sectors_.data());
        if(!sector.list || sector.index!=index || sector.detail!=detail ||
           sector.instanced!=instances.stats.active || (sector.instanced&&!instances.resident(slot)))
            compileSector(sector,index,detail);
        sector.stamp=++access_;
        if(sector.list) {
            const float x=static_cast<float>(roadCenter(index*sectorLength)-cameraOriginX_);
            const float z=trackZ(index*sectorLength,originS);
            if(sector.instanced)instances.queue(slot,x,z);
            glPushMatrix();
            glTranslatef(x,0,z);
            glCallList(sector.list);
            glPopMatrix();
        }
    }
    ultra.endScenery();
    instances.draw(ultra,tangentX_,tangentY_,distance);
}

WorldRenderer::StreetLight WorldRenderer::streetLight(double s,double origin) const {
    if(!content.scenery.lights)return {};
    // The same poles as compileSector. Fade to zero before a nearest-light switch.
    auto tick=static_cast<std::int64_t>(std::floor(s/10));
    auto a=tick,b=tick+1;
    while(!hasLamp(a))--a;
    while(!hasLamp(b))++b;
    auto i=s-a*10.<b*10.-s?a:b;
    const double here=i*10.;
    if(excludedAt("lamp",here,i%8==0?9.62f:-9.62f))return {};
    float weight=1-smooth(.12f,.5f,float(std::abs(here-s)/((b-a)*10.)));
    return {trackX(here,i%8==0?7.82f:-7.82f,origin),trackZ(here,origin),
            weight*exposureAt(here)*lampPower(nightAt(here)),district(here)==4};
}

std::array<std::array<float,4>,6> WorldRenderer::atmosphereLights(double s) const {
    std::array<std::array<float,4>,6> lights{};
    if(!content.scenery.lights||lampPower(night_)<=0)return lights;
    int count=0;
    const auto start=static_cast<std::int64_t>(std::floor((s-18)/10.));
    for(auto tick=start;tick<start+21&&count<6;++tick){
        if(!hasLamp(tick)||excludedAt("lamp",tick*10.,tick%8==0?9.62f:-9.62f))continue;
        const double at=tick*10.;
        float strength=lampPower(nightAt(at))*exposureAt(at)*(1-smooth(75,100,float(at-s)));
        if(strength<=0)continue;
        lights[count++]={trackX(at,tick%8==0?7.82f:-7.82f,s),5.75f,trackZ(at,s),
                         district(at)==4?-strength:strength};
    }
    return lights;
}

void WorldRenderer::drawLightPools(double s,double originS,float distance,int quality) const {
    if(!content.scenery.lights)return;
    const auto firstLamp=static_cast<std::int64_t>(std::floor((s-26)/10));
    constexpr std::array<float,4> glowRadius{105.0f,224.0f,310.0f,435.f};
    const auto lastLamp=static_cast<std::int64_t>(std::ceil((s+std::min(distance,glowRadius[quality]))/10));
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,glow_);
    glBegin(GL_QUADS);
    for(auto i=firstLamp;i<=lastLamp;++i) {
        if(!hasLamp(i)||excludedAt("lamp",i*10.,i%8==0?9.62f:-9.62f)) continue;
        const double here=i*10.0;
        const int side=i%8==0 ? 1 : -1;
        const auto light=district(here)==4 ? rgb(137,206,228) : rgb(243,184,115);
        const float x=trackX(here,side*7.82f,originS), z=trackZ(here,originS);
        float power=lampPower(nightAt(here));
        if(power<=0)continue;
        const float intensity=power*(.07f + night_*.18f + rain_*.1f);
        color(light,intensity);
        const float left=side==1 ? x-10.0f : x-2.7f;
        const float right=side==1 ? x+2.7f : x+10.0f;
        texPoint(left,.0085f,z+15.7f,0,0); texPoint(right,.0085f,z+15.7f,1,0);
        texPoint(right,.0085f,z-15.7f,1,1); texPoint(left,.0085f,z-15.7f,0,1);
        if(rain_>.05f&&quality&&here>s-5&&here<s+102) {
            const float mid=x-side*2.18f;
            for(int j=0;j<3;++j){
                const float radius=.35f+.46f*j, len=5.7f+4.7f*j;
                const float dz=z+j*1.7f;
                color(light,power*rain_*night_*(.29f-.065f*j));
                texPoint(mid-radius,.011f,dz+len,0,0);texPoint(mid+radius,.011f,dz+len,1,0);
                texPoint(mid+radius,.011f,dz-len,1,1);texPoint(mid-radius,.011f,dz-len,0,1);
            }
        }
        color(light,power*(.25f+night_*.29f));
        softQuad(x,7.21f,z+.17f,1.25f,1.13f);
        if(quality==3&&power>.1f){
            color(light,power*(.052f+rain_*.084f));
            softQuad(x,6.9f,z+.14f,3.6f,3.22f);
            color(light,power*(.026f+rain_*.058f));
            softQuad(x-side*1.2f,3.48f,z,3.55f,4.26f);
        }
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void WorldRenderer::draw(const RoadView& view,int width,int height) {
    if (width<=0 || height<=0) return;
    if(std::abs(cameraOrigin_-view.s)>75){glassWet_=0;wiperPhase_=0;washedArc_=0;}
    updateCamera(view);
    const int quality=std::clamp(view.quality,0,3);
    loadTextures(quality);loadSky();
    studioActive=view.garage&&bool(content.studioMesh);
    night_=studioActive?content.studioNight:nightAt(view.s);
    rain_=view.weather&&content.precipitation==0 ? rainAt(view.s) : 0.0f;
    const auto& fx=content.weatherFx;
    weatherTime_+=std::clamp(view.dt,0.f,.1f);
    if(view.weather&&content.precipitation==0&&fx.period>0)
        rain_=blend(rain_,fx.peak,float(.5-.5*std::cos(2*pi*weatherTime_/fx.period)));
    if(view.weather&&content.storm>0)night_=std::min(1.f,night_+content.storm*.45f);
    // Integrate travel per viewport. Multiplying elapsed time by current speed
    // caused streaks to jump across the screen whenever the car accelerated.
    const float dt=std::clamp(view.dt,0.f,.1f);
    if(rain_>.02f)rainTravel_+=dt;
    float water=rain_*exposureAt(view.s);
    if(!view.weather)glassWet_=0;
    else glassWet_+=(water-glassWet_)*(1-std::exp(-dt*(water>glassWet_?4.f:1.8f)));
    if(view.menu||!view.weather)washedArc_=0;
    if(glassWet_>.03f||wiperPhase_>0){
        wiperPhase_+=dt*(.40+.57*glassWet_)*(view.car?*view.car:content.player).glass.speed;
        if(view.weather&&!view.menu&&glassWet_>.03f)
            washedArc_=std::max(washedArc_,wiperPhase_>=.5?1.f:.5f-.5f*std::cos(float(wiperPhase_)*6.2831853f));
        if(wiperPhase_>=1)wiperPhase_=glassWet_>.03f?wiperPhase_-1.:0.;
    }
    constexpr std::array<float,4> draws={515,745,995,1210};
    // Fade to the horizon before the last visible sector, then skip fully
    // obscured sectors. Keep the sky and the nearby traffic range independent.
    const float distance=draws[quality]*.925f*content.drawScale-rain_*109;
    const float rear=smooth(.15f,.95f,1.f-std::cos(yaw_-roadHeading(view.s)));
    const float fogDistance=blend((distance-34)*(1-.25f*rain_*rain_),58.f,rear);
    // A living sky keeps distant fog close to black so OLED black stays seamless.
    const auto sky=content.skyLife&&skyTexture_?
        blend(horizon(night_,rain_),rgb(6,9,16),starNight()*.9f):horizon(night_,rain_);
    glViewport(view.viewportX,view.viewportY,width,height);
    glClearColor(sky.r,sky.g,sky.b,1);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    constexpr double nearClip=.085;
    tangentY_=std::tan(fov_*pi/360.0f);
    if(view.seats>1) {
        // Preserve lane visibility in portrait tiles and avoid fisheye edges on wide strips.
        float aspect=static_cast<float>(width)/height;
        const float correction=std::clamp(std::sqrt(1.778f/aspect),.77f,1.36f);
        const bool chase=cameraIndex_==0;
        tangentY_=std::clamp(tangentY_*correction,chase?.514f:.35f,chase?1.1f:1.46f);
    }
    tangentX_=tangentY_*width/height;
    sideExpansion_=std::sqrt(1+tangentX_*tangentX_);
    verticalExpansion_=std::sqrt(1+tangentY_*tangentY_);
    visibleDepth_=fogDistance;
    sinYaw_=std::sin(yaw_); cosYaw_=std::cos(yaw_);
    sinPitch_=std::sin(pitch_); cosPitch_=std::cos(pitch_);
    sinRoll_=std::sin(roll_); cosRoll_=std::cos(roll_);
    const double top=nearClip*tangentY_;
    const double right=nearClip*tangentX_;
    glFrustum(-right,right,-top,top,nearClip,2100);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-roll_*180/pi,0,0,1);
    glRotatef(-pitch_*180/pi,1,0,0);
    glRotatef(yaw_*180/pi,0,1,0);
    if(!(view.garage&&content.studioMesh))drawSky(view);
    glTranslatef(-static_cast<float>(eyeX_-cameraOriginX_),-eyeY_,-trackZ(eyeS_,view.s));

    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE,GL_LINEAR);
    glFogf(GL_FOG_START,blend(blend(79.0f,40.0f,rain_),12.f,rear));
    glFogf(GL_FOG_END,fogDistance);
    const GLfloat fog[]={sky.r,sky.g,sky.b,1};
    glFogfv(GL_FOG_COLOR,fog);
    glHint(GL_FOG_HINT,quality>=2 ? GL_NICEST : GL_FASTEST);
    ultra.pbrRequested=view.pbr;
    instances.beginFrame(quality>=2&&view.instancing);
    graphics.begin(view,width,height);
    if(ultra.enable(quality==3)){
        ultra.frame(night_,rain_,districtWeight(view.s,isHarbor));
        if(!content.emitters.empty())ultra.lights(view.lateral,float(roadHeading(view.s)),view.garage&&bool(content.studioMesh));
    }
    if(view.garage&&content.studioMesh){
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
        glDisable(GL_TEXTURE_2D);glDisable(GL_CULL_FACE);glDisable(GL_FOG);
        glPushMatrix();glTranslatef(view.lateral,0,0);
        glRotatef(-float(roadHeading(view.s)*180/pi),0,1,0);
        const bool lit=ultra.ready&&ultra.studio.id&&!content.emitters.empty();
        if(lit){
            ultra.studio.use();
            Ultra::set(ultra.studio.params,content.studioRough,content.studioMetal,content.studioAmbient,0);
        }
        if(!studioList_)studioList_=glGenLists(1);
        if(!studioList_||studioSource_!=content.studioMesh||studioLight_!=night_){
            studioSource_=content.studioMesh;studioLight_=night_;
            if(studioList_)glNewList(studioList_,GL_COMPILE);
            glBegin(GL_TRIANGLES);
            for(auto& t:*content.studioMesh){
                glTexCoord3f(0,0,(t.rgb&0x2000000)?1.f:0.f);
                color(shade(hexRgb(t.rgb==0x1000000?0x85888b:t.rgb&0xffffff),(t.rgb&0x2000000)?1.f:t.shade*(1-.65f*night_)));
                for(auto p:t.v)point(p.x,p.y,p.z);
            }
            glEnd();
            if(studioList_)glEndList();
        }
        if(studioList_)glCallList(studioList_);
        if(!content.layers.empty())drawLayers(view);
        if(lit)Ultra::end();
        glPopMatrix();glPopAttrib();return;
    }
    if(fx.waves>0&&content.scenery.terrain){
        glBegin(GL_QUADS);
        for(double s=std::floor((view.s-65)/4)*4;s<view.s+225;s+=4){
            if(districtWeight(s,isCoast)<.999f||excludedAt("terrain",s,12))continue;
            auto wave=[&](double along,float across){
                double phase=weatherTime_*fx.frequency;
                float crest=float(.5+.3*std::sin(.26*along+.48*across+phase)+.2*std::sin(.55*along-.19*across+1.7*phase));
                color(shade(blend(rgb(100,126,145),rgb(39,69,96),night_),.8f+crest*.5f));
                point(float(roadCenter(along)-cameraOriginX_)+across,-2.79f+crest*fx.waves,trackZ(along,view.s));
            };
            for(float x=16;x<112;x+=3){wave(s,x);wave(s+4,x);wave(s+4,x+3);wave(s,x+3);}
        }
        glEnd();
    }
    drawLandmarks(view.s,view.s,fogDistance,quality);
    drawLightPools(view.s,view.s,distance,quality);
}

#include "StudioLayers.inl"
#include "Rain.inl"

void WorldRenderer::drawEffects(const RoadView& view,int width,int height) const {
    if(width<=0 || height<=0 || view.menu || (view.impact<.02f && cameraFade_==0)) return;
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,width,height,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    if(view.impact>.02f) {
        const float alpha=std::clamp(view.impact,0.0f,1.0f)*.35f;
        const float band=height*.19f;
        glBegin(GL_QUADS);
        glColor4f(.8f,.17f,.09f,alpha);
        glVertex2f(0,0); glVertex2f(static_cast<float>(width),0);
        glColor4f(.8f,.17f,.09f,0);
        glVertex2f(static_cast<float>(width),band); glVertex2f(0,band);
        glVertex2f(0,height-band); glVertex2f(static_cast<float>(width),height-band);
        glColor4f(.8f,.17f,.09f,alpha);
        glVertex2f(static_cast<float>(width),static_cast<float>(height)); glVertex2f(0,static_cast<float>(height));
        glEnd();
    }

    if(cameraFade_>0) {
        const float alpha=1-smooth(.025f,.09f,std::abs(cameraFade_-.09f));
        glColor4f(.035f,.049f,.064f,alpha);
        glBegin(GL_QUADS);
        glVertex2i(0,0); glVertex2i(width,0); glVertex2i(width,height); glVertex2i(0,height);
        glEnd();
    }

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}

void WorldRenderer::release() {
    for(auto& pair:layerLists_)if(pair.second)glDeleteLists(pair.second,1);
    for(auto& pair:layerTextures_)if(pair.second)glDeleteTextures(1,&pair.second);
    layerLists_.clear();layerTextures_.clear();
    if(studioList_)glDeleteLists(studioList_,1);
    studioList_=0;studioSource_.reset();
    instances.release();
    graphics.release();
    ultra.release();
    for(auto& sector:sectors_) {
        if(sector.list) glDeleteLists(sector.list,1);
        sector={};
    }
    const GLuint textures[]={asphalt_,glow_,clouds_,skyTexture_,skyDayTexture_};
    glDeleteTextures(5,textures);skyTexture_=0;skyDayTexture_=0;skyChecked_=false;
    asphalt_=glow_=clouds_=0;
    textureQuality_=-1;
    anisotropy_=1;
    resetCamera();
}

} // namespace median
