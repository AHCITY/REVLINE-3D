#include "Vehicles.h"
#include "World.h"
#include "Livery.h"
#include <chrono>
#include <map>

#include <SDL3/SDL_opengl.h>
#include <algorithm>

namespace median {
struct PaintList {
    std::string id;
    wrap::Layers layers;
    GLuint list=0;
    ~PaintList(){if(list)glDeleteLists(list,1);}
    explicit PaintList(const CarModel& model):id(wrap::key(model)){
        try{
            auto file=wrap::path(id);
            if(!std::filesystem::is_regular_file(file)||isLink(file)||isLink(file.parent_path()))return;
            auto n=std::filesystem::file_size(file);
            if(n>wrap::maxFile)return;
            std::string raw(n,0);
            if(!std::ifstream(file,std::ios::binary).read(raw.data(),n))return;
            layers=wrap::unpack(id,raw);
            if(layers.empty())return;
            auto paint=wrap::geometry(model);
            glPushAttrib(GL_TEXTURE_BIT);
            try{for(auto& layer:layers)layer.art->upload();}
            catch(...){glPopAttrib();throw;}
            glPopAttrib();
            list=glGenLists(1);
            if(list){
                glNewList(list,GL_COMPILE);
                wrap::overlay(layers,*paint);
                glEndList();
            }
        }catch(const std::exception&){layers.clear();}
    }
};
namespace {
struct V { float x, y, z; };
struct Color { float r, g, b; int role=0; };
bool baking=false;
V face(V a,V b,V c){
    V u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
    V n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    float d=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
    return d>1e-9f?V{n.x/d,n.y/d,n.z/d}:V{0,1,0};
}
void normal(V n){glNormal3f(n.x,n.y,n.z);}
constexpr Color paintColors[] {
    {.07f,.62f,.56f}, {.70f,.23f,.12f}, {.55f,.62f,.69f}, {.20f,.24f,.35f},
    {.86f,.76f,.54f}, {.39f,.19f,.41f}, {.70f,.75f,.73f}, {.22f,.37f,.51f}
};
constexpr const char* names[] {"Lagoon", "Vermilion", "Titanium", "Graphite",
                               "Sandstone", "Plum", "Ceramic", "Glacier"};
constexpr Color rubber{.025f,.031f,.040f,4};
constexpr Color aero{.047f,.061f,.072f};
constexpr Color glass{.15f,.26f,.32f,2};
constexpr Color trim{.61f,.68f,.73f,3};

using shells::Shape;
// These are visual variants of the six network body classes. No variant
// changes the footprint, traffic AI or the order of random simulation draws.
enum TrafficShell { Cab=8, Metro, Pickup, Courier, Expedition, Saloon, Flatbed };
int trafficShell(int base,std::uint32_t id) {
    if(!id)return base;
    const auto pick=(id*0x9e3779b9u)>>29;
    switch(base) {
        case 0:return id%3==0?6:base;
        case 1:return !pick?Cab:pick==2||pick==3?Saloon:pick==5||pick==6?7:base;
        case 2:return pick<4?Metro:base;
        case 3:return pick<3?Pickup:pick==4||pick==5?Expedition:base;
        case 4:return pick<4?Courier:base;
        case 5:return pick<3?Flatbed:base;
        default:return base;
    }
}
Color rgbColor(unsigned c) {
    return {float((c>>16)&255)/255.f,float((c>>8)&255)/255.f,float(c&255)/255.f};
}
Color shellPaint(int body,int paint) {
    if(body==Cab)return {.98f,.57f,.08f};
    if(body<Metro)return paintColors[paint];
    // Fleet enamels are deliberately more subdued than the original sport paints.
    constexpr Color enamel[]={{.12f,.32f,.27f},{.55f,.13f,.11f},{.39f,.47f,.52f},{.13f,.18f,.25f},
                              {.64f,.53f,.36f},{.29f,.12f,.18f},{.79f,.81f,.77f},{.16f,.32f,.51f}};
    return enamel[paint];
}
using shells::shapes;
constexpr int shellCount=sizeof(shapes)/sizeof(*shapes);
int nativeShell(const CarModel& m,int original) {
    switch(m.style){
        case CarModel::Style::Sable:return 1;
        case CarModel::Style::Rally:return 2;
        case CarModel::Style::Kestrel:return 6;
        case CarModel::Style::Arden:return 7;
        default:return original;
    }
}

int bodyIndex(Body body) { return std::clamp(static_cast<int>(body), 0, 5); }
int paintIndex(int paint) { return std::clamp(paint, 0, kPaintCount-1); }
void color(Color c, float light = 1, float alpha = 1) {
    if(baking){glTexCoord2f(float(c.role),0);light=1;}
    glColor4f(std::min(1.f,c.r*light),std::min(1.f,c.g*light),std::min(1.f,c.b*light),alpha);
}
void vert(V v) { glVertex3f(v.x,v.y,v.z); }
void quad(V a, V b, V c, V d) { if(baking)normal(face(a,b,c));vert(a); vert(b); vert(c); vert(d); }
V blend(V a,V b,float t) {
    return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
}
void window(V a,V b,V c,V d,V offset,float u0,float u1,float v0,float v1,bool reflection) {
    const auto at=[&](float u,float v) {
        const V p=blend(blend(a,b,u),blend(d,c,u),v);
        return V{p.x+offset.x,p.y+offset.y,p.z+offset.z};
    };
    const float mid=v0+(v1-v0)*.64f;
    if(baking)normal(face(a,b,c));
    color(glass,.50f);
    vert(at(u0,v0)); vert(at(u1,v0));
    color(glass,.96f);
    vert(at(u1,mid)); vert(at(u0,mid));
    vert(at(u0,mid)); vert(at(u1,mid));
    color(glass,reflection ? 1.68f : 1.25f);
    vert(at(u1,v1)); vert(at(u0,v1));
    if(reflection&&!baking) {
        color({.25f,.42f,.46f},1.2f);
        quad(at(u0+.02f,v1),at(u1-.02f,v1),at(u1-.02f,v1-.022f),at(u0+.02f,v1-.022f));
    }
}

void box(float x0,float y0,float z0,float x1,float y1,float z1,Color c) {
    glBegin(GL_QUADS);
    color(c,1.15f); quad({x0,y1,z0},{x1,y1,z0},{x1,y1,z1},{x0,y1,z1});
    color(c,.77f); quad({x0,y0,z0},{x0,y1,z0},{x0,y1,z1},{x0,y0,z1});
    color(c,.86f); quad({x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1});
    color(c,.54f); quad({x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1});
    color(c,.91f); quad({x0,y0,z0},{x1,y0,z0},{x1,y1,z0},{x0,y1,z0});
    color(c,.98f); quad({x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1});
    glEnd();
}

using Ring = std::array<V,8>;
Ring waist(float z,float w,float top,float bottom) {
    return {{{-w*.85f,top,z},{w*.85f,top,z},{w,top-.10f,z},{w,bottom+.09f,z},
             {w*.87f,bottom,z},{-w*.87f,bottom,z},{-w,bottom+.09f,z},{-w,top-.10f,z}}};
}
void skin(const Ring& a,const Ring& b,Color paint,const Ring& prev,const Ring& next) {
    constexpr float lights[] {1.28f,1.05f,.70f,.56f,.36f,.49f,.77f,1.11f};
    for (int f=0; f<8; ++f) {
        const int n=(f+1)%8;
        color(paint,lights[f]);
        if(!baking){quad(a[f],a[n],b[n],b[f]);continue;}
        // Interpolate along the body, keeping the creases across the belt line hard.
        const V N=face(a[f],a[n],b[n]);
        auto pairNormal=[&](V adjacent,V p){
            if(N.x*adjacent.x+N.y*adjacent.y+N.z*adjacent.z<.82f)adjacent=N;
            normal({N.x+adjacent.x-.24f*p.x,N.y+adjacent.y-.12f*(p.y-.48f),
                    N.z+adjacent.z-.05f*p.z});vert(p);
        };
        V before=face(prev[f],prev[n],a[n]),after=face(b[f],b[n],next[n]);
        pairNormal(before,a[f]);pairNormal(before,a[n]);
        pairNormal(after,b[n]);pairNormal(after,b[f]);
    }
}
void cap(const Ring& ring,Color c) {
    glEnd();
    glBegin(GL_POLYGON);
    if(baking)glNormal3f(0,0,1);
    color(c,.83f);
    for (V v : ring) vert(v);
    glEnd();
    glBegin(GL_QUADS);
}

// Near-range trim is compiled once per body and paint. Keep moving parts
// (wheels, brake lights and signals) separate from the stationary shell.
void finishBody(int body,const Shape& sh,Color paint,bool distant) {
    const bool sport=body==6,estate=body==7,van=body==4||body==Courier,truck=body==5||body==Flatbed;
    const bool hatch=body==2||body==3||body==Metro||body==Expedition||estate;
    const Color graphite{.105f,.125f,.15f},alloy{.39f,.46f,.51f};
    if(sport) {
        // Flying buttresses and a recessed vented engine cover.
        box(-.52f,.872f,1.19f,.52f,.914f,1.91f,aero);
        for(float s:{-1.f,1.f}) {
            glBegin(GL_QUADS);
            color(paint,1.09f);
            quad({s*.51f,1.206f,.29f},{s*.6f,1.206f,.29f},{s*.79f,.858f,1.86f},{s*.53f,.862f,1.85f});
            color(paint,.7f);
            quad({s*.6f,1.206f,.29f},{s*.72f,.84f,.64f},{s*.79f,.85f,1.85f},{s*.79f,.858f,1.86f});
            glEnd();
            box(s*.50f-.024f,.84f,1.88f,s*.50f+.024f,1.02f,1.98f,aero);
        }
        box(-.844f,1.016f,1.85f,.844f,1.064f,2.055f,graphite);
        if(!distant) for(int j=0;j<6;++j)
            box(-.48f,.909f,1.23f+j*.108f,.48f,.929f,1.276f+j*.108f,graphite);
    }
    if(hatch||van) {
        box(-sh.cabinWidth*.88f,sh.roof-.036f,sh.backTop-.02f,sh.cabinWidth*.88f,sh.roof+.023f,sh.backTop+.19f,paint);
        if(estate||body==3) for(float s:{-1.f,1.f})
            box(.52f*s-.027f,sh.roof-.034f,sh.windshieldTop+.22f,.52f*s+.027f,sh.roof+.05f,sh.backTop-.06f,alloy);
    }
    if(distant)return;
    if(!truck){
        const float lip=sh.rear-.094f;
        box(-.739f,lip-.039f,2.169f,.739f,lip,2.202f,paint);
        box(-.222f,.464f,2.18f,.222f,.621f,2.19f,graphite);
        box(-.075f,lip-.072f,2.192f,.075f,lip-.041f,2.202f,alloy);
        if(estate||body==1)
            box(-.425f,sh.rear-.204f,2.181f,.425f,sh.rear-.185f,2.196f,{.5f,.048f,.047f});
        if(hatch||van) {
            box(-.18f,sh.roof-.067f,sh.backTop+.13f,.18f,sh.roof-.038f,sh.backTop+.19f,{.66f,.046f,.04f});
            box(-.33f,sh.rear+.022f,sh.backBase,.19f,sh.rear+.043f,sh.backBase+.023f,rubber);
        }
    }
    if(sport) {
        box(-.81f,.567f,2.173f,.81f,.708f,2.188f,aero);
        for(int i=-2;i<=2;++i)
            box(i*.059f-.01f,.626f,2.188f,i*.059f+.01f,.657f,2.20f,alloy);
    }
    if(body==1||estate||body==Cab||body==Saloon){
        // Chrome beltline and rear quarter glass above the second door.
        box(-.775f,sh.rear-.119f,2.199f,.775f,sh.rear-.099f,2.207f,alloy);
        for(float s:{-1.f,1.f}){
            box(.897f*s-.011f,.645f,.694f,.897f*s+.011f,.675f,.896f,trim);
            box(.895f*s-.008f,.36f,.271f,.895f*s+.008f,.685f,.284f,graphite);
        }
    }
    if(body==2||estate||body==3||body==Metro||body==Expedition) {
        for(float s:{-1.f,1.f}) {
            const float x=s*.755f;
            box(x-.045f,.48f,2.171f,x+.045f,sh.rear-.22f,2.191f,aero);
            box(x-.024f,.512f,2.192f,x+.024f,sh.rear-.198f,2.199f,{.63f,.046f,.035f});
        }
    }
    if((van||truck)&&body!=Flatbed&&body!=Courier){
        for(float s:{-1.f,1.f}){
            float x=s*(truck?.926f:.758f);
            box(x-.009f,1.22f,-.54f,x+.009f,1.35f,1.79f,{.91f,.54f,.22f});
            box(s*.65f-.082f,.407f,2.186f,s*.65f+.082f,.44f,2.201f,{.78f,.08f,.032f});
        }
    }
    for(float sign:{-1.f,1.f}){
        if(!truck){
            // Wheel arch lips follow the tire radius and the individual axle positions.
            glBegin(GL_QUADS);
            for(float end:{-1.f,1.f}) {
                float z=end*sh.axle+(end>0&&body==0?.14f:0.f);
                for(int j=0;j<14;++j) {
                    auto arc=[&](int k,float r,float x) {
                        float a=-.27f+3.68f*k/14;
                        return V{sign*x,sh.tire+r*std::sin(a),z+r*std::cos(a)};
                    };
                    color(body==3||body==Pickup||body==Expedition||van?graphite:paint,.65f+.5f*std::sin(j*.24f));
                    quad(arc(j,sh.tire+.019f,.966f),arc(j+1,sh.tire+.019f,.966f),
                         arc(j+1,sh.tire+.055f,.95f),arc(j,sh.tire+.055f,.95f));
                }
            }
            color(graphite);
            quad({sign*.911f,.242f,-.91f},{sign*.911f,.322f,-.89f},{sign*.916f,.322f,.93f},{sign*.924f,.235f,.99f});
            if(sport) {
                color(aero);
                quad({sign*.9f,.44f,.49f},{sign*.907f,.66f,.29f},{sign*.934f,.75f,.9f},{sign*.93f,.41f,.86f});
            }
            glEnd();
        }
        if(!truck&&!van&&body!=Pickup) {
            float x=sign*(sport?.32f:.553f);
            const float y=sport?.366f:.316f;
            // Rolled stainless tips with dark bores, facing the chase camera.
            glBegin(GL_QUADS);
            for(int j=0;j<12;++j){
                auto end=[&](int i,float r,float z){
                    float a=i*float(kPi)/6;
                    return V{x+std::cos(a)*r*1.3f,y+std::sin(a)*r,z};
                };
                color(alloy,.72f+.46f*std::sin(j*.52f));
                quad(end(j,.058f,2.17f),end(j+1,.058f,2.17f),end(j+1,.058f,2.245f),end(j,.058f,2.245f));
                color(trim);
                quad(end(j,.058f,2.245f),end(j+1,.058f,2.245f),end(j+1,.043f,2.245f),end(j,.043f,2.245f));
                color(rubber);
                quad(end(j,.043f,2.244f),end(j+1,.043f,2.244f),{x,y,2.244f},{x,y,2.244f});
            }
            glEnd();
        }
    }
    if(sport||body==0||body==2)
        for(int j=-2;j<=2;++j)box(j*.115f-.01f,.212f,1.97f,j*.115f+.01f,.332f,2.215f,graphite);
}

// The large fittings survive the LOD change. Their fine seams and fasteners
// are recorded in the near display list only.
void fleetTrim(int body,const Shape& sh,Color paint,bool distant) {
    constexpr Color rail{.38f,.42f,.45f}, amber{1,.61f,.12f}, charcoal{.095f,.12f,.15f};
    switch(body) {
    case Cab:
        box(-.27f,1.49f,-.22f,.27f,1.548f,.06f,aero);
        box(-.217f,1.548f,-.19f,.217f,1.663f,.036f,{1,.865f,.53f});
        if(!distant) {
            for(float side:{-1.f,1.f}) {
                const float x=.898f*side;
                for(int j=0;j<11;++j) {
                    float z=-.734f+j*.144f,y=.474f+.068f*(j%2);
                    box(x-.005f,y,z,x+.005f,y+.068f,z+.138f,charcoal);
                }
            }
            // Route medallion on the roof light.
            box(-.157f,1.592f,.035f,.157f,1.619f,.039f,aero);
        }
        break;
    case Metro:
        box(-.66f,sh.roof-.039f,-.505f,.66f,sh.roof+.015f,1.39f,charcoal);
        box(-.756f,.783f,2.18f,.756f,.836f,2.198f,aero);
        if(!distant) {
            box(-.71f,.348f,2.21f,.71f,.396f,2.226f,rail);
            box(-.033f,1.49f,.95f,.033f,1.573f,1.108f,charcoal);
        }
        break;
    case Pickup:
        // Corrugated liner, double-wall tailgate and bed rails.
        box(-.76f,1.f,.515f,.76f,1.043f,2.09f,charcoal);
        for(float side:{-1.f,1.f}){
            const float x=.782f*side;
            box(x-.069f,.894f,.404f,x+.069f,1.145f,2.14f,paint);
            box(x-.076f,1.145f,.4f,x+.076f,1.177f,2.145f,aero);
        }
        box(-.784f,.915f,2.021f,.784f,1.143f,2.161f,paint);
        box(-.805f,1.143f,2.02f,.805f,1.177f,2.165f,aero);
        if(!distant) {
            box(-.139f,.979f,2.16f,.139f,1.041f,2.17f,charcoal);
            for(int rib=-4;rib<=4;++rib)
                box(.14f*rib-.02f,1.042f,.55f,.14f*rib+.02f,1.064f,2.02f,rubber);
        }
        break;
    case Courier:
        for(float side:{-1.f,1.f}){
            float x=side*.614f;
            box(x-.064f,sh.roof-.03f,-.95f,x+.064f,sh.roof+.052f,1.82f,charcoal);
            if(!distant) {
                for(float y:{1.23f,1.86f}){
                    const float z=sh.backBase-(sh.backBase-sh.backTop)*(y-sh.rear)/(sh.roof-sh.rear);
                    box(x-.053f,y,z-.016f,x+.053f,y+.071f,z+.03f,rail);
                }
                box(x-.08f,2.066f,1.965f,x+.08f,2.114f,2.006f,{.8f,.077f,.045f});
            }
        }
        if(!distant)box(.042f,1.24f,2.046f,.166f,1.293f,2.079f,charcoal);
        break;
    case Expedition:
        // Roof basket, low-profile travel case and running boards.
        for(float side:{-1.f,1.f}){
            float x=side*.563f;
            box(x-.046f,sh.roof-.031f,-.49f,x+.046f,sh.roof+.066f,1.46f,charcoal);
            if(!distant)box(side*.932f-.037f,.238f,-.823f,side*.932f+.037f,.293f,.823f,rail);
        }
        for(float z:{-.343f,1.13f})box(-.624f,1.845f,z,.624f,1.894f,z+.077f,rail);
        box(-.483f,1.89f,-.495f,.483f,2.066f,1.331f,charcoal);
        box(-.452f,2.065f,-.432f,.452f,2.112f,1.277f,aero);
        break;
    case Saloon:
        box(-.53f,sh.roof-.022f,-.393f,.53f,sh.roof+.004f,.491f,glass);
        if(!distant) {
            box(-.79f,.355f,2.211f,.79f,.384f,2.224f,trim);
            box(-.52f,.37f,-2.245f,.52f,.601f,-2.231f,aero);
            for(int i=-7;i<=7;++i)
                box(.064f*i-.009f,.384f,-2.248f,.064f*i+.009f,.595f,-2.245f,rail);
        }
        break;
    case Flatbed:
        box(-.784f,.30f,-.63f,.784f,.661f,2.117f,aero);
        box(-.929f,.63f,-.642f,.929f,.772f,2.158f,rail);
        box(-.893f,.77f,-.643f,.893f,1.678f,-.534f,charcoal);
        box(-.914f,.761f,2.073f,.914f,1.14f,2.147f,rail);
        for(float side:{-1.f,1.f}){
            float x=.89f*side;
            box(x-.034f,.76f,-.619f,x+.034f,1.14f,2.09f,rail);
            if(!distant)for(float z:{-.58f,.28f,1.14f,2.011f}){
                box(x-.046f,.71f,z,x+.046f,1.156f,z+.043f,charcoal);
                box(x-.049f,.727f,z,x+.049f,.774f,z+.036f,amber);
            }
        }
        for(float z:{-.413f,.72f}) {
            box(-.711f,.772f,z,.711f,1.352f,z+.94f,{.54f,.36f,.208f});
            if(!distant)box(-.716f,.77f,z+.43f,.716f,1.365f,z+.468f,amber);
        }
        break;
    }
}

void shell(int body, Color paint, bool distant=false) {
    const Shape sh=shapes[body];
    const bool rig=body==5||body==Flatbed;
    const float tail=rig ? -.62f : 2.18f;
    Ring rings[] {waist(-2.22f,.78f,sh.hood-.08f,.32f),
                  waist(-1.95f,.91f,sh.hood,.25f),
                  waist(-1.37f,.95f,sh.hood+.025f,.22f),
                  waist(-.80f,.89f,sh.hood+.06f,.23f),
                  waist(rig ? -.71f : .96f,.89f,sh.rear,.23f),
                  waist(rig ? -.65f : 1.50f,.95f,sh.rear+.015f,.23f),
                  waist(rig ? -.63f : 1.96f,.92f,sh.rear-.02f,.25f),
                  waist(tail,.82f,sh.rear-.08f,.31f)};
    glBegin(GL_QUADS);
    for (int i=0;i<7;++i) skin(rings[i],rings[i+1],paint,rings[std::max(0,i-1)],rings[std::min(7,i+2)]);
    cap(rings[0],paint); cap(rings[7],paint);
    const float w=sh.cabinWidth;
    const V fl{-w,sh.hood+.04f,sh.windshieldBase}, fr{w,sh.hood+.04f,sh.windshieldBase};
    const V tl{-w*.82f,sh.roof-.03f,sh.windshieldTop}, tr{w*.82f,sh.roof-.03f,sh.windshieldTop};
    const V rl{-w*.86f,sh.roof,sh.backTop}, rr{w*.86f,sh.roof,sh.backTop};
    const V bl{-w,sh.rear-.018f,sh.backBase}, br{w,sh.rear-.018f,sh.backBase};
    color(paint,1.21f); quad(tl,tr,rr,rl);
    color(aero); quad(fl,fr,tr,tl); quad(rl,rr,br,bl); quad(fl,tl,rl,bl); quad(fr,tr,rr,br);
    window(fl,fr,tr,tl,{0,.005f,-.010f},.047f,.953f,.07f,.91f,true);
    if(body==Courier) {
        color(paint,.87f);
        quad(bl,br,rr,rl);
        color(aero);
        quad({-.012f,sh.rear,bl.z+.008f},{.012f,sh.rear,bl.z+.008f},
             {.012f,sh.roof,rl.z+.008f},{-.012f,sh.roof,rl.z+.008f});
    } else window(bl,br,rr,rl,{0,.006f,.010f},.061f,.939f,.12f,.94f,true);
    for (const float sign : {-1.f,1.f}) {
        const V a=sign<0?fl:fr, b=sign<0?bl:br, c=sign<0?rl:rr, d=sign<0?tl:tr;
        if(body==Courier) {
            color(paint,sign>0?.87f:.75f);
            quad(a,b,c,d);
            window(a,b,c,d,{sign*.016f,0,0},.04f,.335f,.06f,.78f,false);
            color({.945f,.55f,.12f});
            const V st{sign*.015f,0,0};
            auto stripe=[&](float u,float v){
                V p=blend(blend(a,b,u),blend(d,c,u),v);
                return V{p.x+st.x,p.y,p.z};
            };
            quad(stripe(.362f,.41f),stripe(1,.57f),stripe(1,.68f),stripe(.362f,.515f));
        } else {
            window(a,b,c,d,{sign*.012f,0,0},.08f,.56f,.12f,.91f,false);
        }
        if(body==7||body==3||body==4||body==Expedition) {
            window(a,b,c,d,{sign*.012f,0,0},.59f,.79f,.12f,.91f,false);
            window(a,b,c,d,{sign*.012f,0,0},.82f,.94f,.12f,.91f,false);
        } else if(body!=Courier)window(a,b,c,d,{sign*.012f,0,0},.59f,.94f,.12f,.91f,false);
        color(paint,.42f);
        quad({sign*.925f,.35f,-.91f},{sign*.914f,.43f,-.72f},
             {sign*.914f,.46f,.81f},{sign*.936f,.34f,1.03f});
        color(trim,.65f);
        quad({sign*.893f,sh.hood-.035f,.035f},{sign*.894f,sh.hood-.035f,.225f},
             {sign*.894f,sh.hood-.065f,.225f},{sign*.893f,sh.hood-.065f,.035f});
    }
    glEnd();

    finishBody(body,sh,paint,distant);
    if(body>=Cab)fleetTrim(body,sh,paint,distant);
    if(distant) {
        // Subpixel trim and cabin fittings are omitted beyond the near range.
        // The silhouette, window shape, color and light positions stay identical.
        if(body==5) box(-.92f,.57f,-.63f,.92f,2.37f,2.13f,
            {paint.r*.32f+.25f,paint.g*.32f+.26f,paint.b*.32f+.25f});
        box(-.89f,.015f,sh.axle-.13f,.89f,.34f,sh.axle+.14f,rubber);
        box(-.21f,.49f,2.183f,.21f,.605f,2.199f,trim);
        return;
    }
    if(body==0) {
        glBegin(GL_QUADS);
        for (float sign : {-1.f,1.f}) {
            color(paint,1.41f);
            quad({sign*.178f,sh.hood+.073f,-.82f},{sign*.223f,sh.hood+.075f,-.82f},
                 {sign*.365f,sh.hood+.011f,-1.95f},{sign*.348f,sh.hood+.015f,-1.95f});
            color(paint,.92f);
            quad({sign*.223f,sh.hood+.075f,-.82f},{sign*.252f,sh.hood+.069f,-.82f},
                 {sign*.391f,sh.hood+.007f,-1.95f},{sign*.365f,sh.hood+.011f,-1.95f});
            color(paint,.78f);
            quad({sign*.72f,sh.rear+.022f,1.23f},{sign*.728f,sh.rear+.022f,1.23f},
                 {sign*.754f,sh.rear-.024f,1.99f},{sign*.744f,sh.rear-.023f,1.99f});
        }
        glEnd();
        box(-.773f,sh.rear-.018f,1.978f,.773f,sh.rear+.014f,2.111f,paint);
        box(-.076f,sh.rear+.023f,1.73f,.076f,sh.rear+.025f,1.766f,trim);
        box(-.635f,.324f,2.203f,.635f,.368f,2.242f,aero);
        for (int i=0;i<3;++i)
            box(-.32f+i*.32f,.304f,2.208f,-.296f+i*.32f,.366f,2.235f,trim);
    }
    box(-.64f,.37f,-2.237f,.64f,.49f,-2.213f,aero);
    for (int i=0;i<3;++i)
        box(-.58f,.389f+i*.029f,-2.246f,.58f,.398f+i*.029f,-2.23f,trim);
    for (float sign : {-1.f,1.f}) {
        const float x0=sign*.77f, x1=sign*.99f;
        box(sign*.836f-.046f,sh.hood-.034f,sh.windshieldBase+.12f,
            sign*.836f+.046f,sh.hood+.11f,sh.windshieldBase+.20f,aero);
        box(std::min(x0,x1),sh.hood+.09f,sh.windshieldBase+.094f,
            std::max(x0,x1),sh.hood+.18f,sh.windshieldBase+.29f,paint);
        box(std::min(x0,x1)+.020f,sh.hood+.103f,sh.windshieldBase+.282f,
            std::max(x0,x1)-.020f,sh.hood+.161f,sh.windshieldBase+.294f,glass);
    }
    box(-.69f,.32f,2.17f,.69f,.44f,2.22f,aero);
    box(-.21f,.49f,2.183f,.21f,.605f,2.199f,trim);
    for (int i=0;i<5;++i)
        box(-.146f+i*.063f,.518f,2.197f,-.120f+i*.063f,.57f,2.205f,aero);

    if (body==5) {
        const Color panel{paint.r*.32f+.25f,paint.g*.32f+.26f,paint.b*.32f+.25f};
        box(-.92f,.57f,-.63f,.92f,2.37f,2.13f,panel);
        box(-.84f,.64f,2.125f,.84f,2.30f,2.152f,{.37f,.41f,.43f});
        for (int line=0;line<13;++line)
            box(-.83f,.68f+line*.12f,2.15f,.83f,.694f+line*.12f,2.158f,{.48f,.53f,.55f});
        box(-.013f,.7f,2.15f,.014f,2.28f,2.168f,trim);
        box(-.91f,.62f,2.139f,.91f,.654f,2.166f,{.72f,.34f,.12f});
    }
}

void groundShadow() {
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    // Flatten the core under the chassis, soften the penumbra beyond each axle.
    glBegin(GL_TRIANGLE_FAN);
    color({.012f,.016f,.021f},1,.73f);
    vert({0,.026f,0});
    for(int i=0;i<=24;++i) {
        const float a=static_cast<float>(i*kPi/12);
        vert({1.05f*std::cos(a),.026f,1.86f*std::sin(a)});
    }
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=24;++i) {
        const float a=static_cast<float>(i*kPi/12);
        color({.012f,.016f,.021f},1,.73f);
        vert({1.05f*std::cos(a),.026f,1.86f*std::sin(a)});
        color({.012f,.016f,.021f},1,0);
        vert({1.35f*std::cos(a),.026f,2.42f*std::sin(a)});
    }
    glEnd();
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void buildWheel(int segments,int style=0,Color trim=median::trim,bool tinted=false) {
    for (int i=0;i<segments;++i) {
        const float a=static_cast<float>(i*2*kPi/segments);
        const float b=static_cast<float>((i+1)*2*kPi/segments);
        const auto p=[](float x,float r,float t){ return V{x,std::cos(t)*r,std::sin(t)*r}; };
        glBegin(GL_QUADS);
        color(rubber,.82f+.29f*std::max(0.f,std::cos(a))); quad(p(-.095f,1,a),p(.095f,1,a),p(.095f,1,b),p(-.095f,1,b));
        color(rubber,1.56f); quad(p(.095f,1,a),p(.144f,.88f,a),p(.144f,.88f,b),p(.095f,1,b));
        quad(p(-.095f,1,a),p(-.144f,.88f,a),p(-.144f,.88f,b),p(-.095f,1,b));
        color(rubber); quad(p(.144f,.88f,a),p(.144f,.68f,a),p(.144f,.68f,b),p(.144f,.88f,b));
        color(trim,.68f); quad(p(.144f,.72f,a),p(.151f,.65f,a),p(.151f,.65f,b),p(.144f,.72f,b));
        glEnd();
        glBegin(GL_TRIANGLES);
        color(aero,1.67f); vert({.145f,0,0}); vert(p(.145f,.64f,a)); vert(p(.145f,.64f,b));
        glEnd();
        glBegin(GL_QUADS);
        color(trim,.89f);
        quad(p(.156f,.18f,a),p(.156f,.18f,b),p(.156f,.11f,b),p(.156f,.11f,a));
        color(trim,1.06f);
        if(style&&i%(style==1?5:style==2?3:6)==0){
            const float spoke=style==1?.11f:style==2?.058f:.20f;
            const float offset=style==2?.14f:0.f;
            color(tinted?trim:style==1?Color{.45f,.50f,.54f}:style==2?trim:Color{.89f,.86f,.78f});
            quad(p(.161f,.16f,a-.27f),p(.161f,.16f,a+.27f),
                 p(.155f,.68f,a+offset+spoke),p(.155f,.68f,a+offset-spoke));
        }else if(!style&&i%(segments>=30?6:2)==0){
            for(float offset:{-.079f,.079f}){
                quad(p(.161f,.16f,a+offset-.14f),p(.161f,.16f,a+offset+.14f),
                     p(.155f,.67f,a+2*offset+.05f),p(.155f,.67f,a+2*offset-.05f));
            }
        }
        glEnd();
    }
}

// Only geometry is shared. Each draw supplies its own finish, trim and lighting.
unsigned neutralBody(Ultra& renderer,int b,bool hood,int slot,const Mesh& mesh){
    static_assert(2*shellCount+11<=48);
    auto& g=renderer.geometry[mesh?2*shellCount+slot:b+(hood?shellCount:0)];
    if(g.list&&g.source==mesh)return g.list;
    if(g.list)glDeleteLists(g.list,1);
    g={glGenLists(1),mesh};
    if(!g.list)return 0;
    glNewList(g.list,GL_COMPILE);
    baking=true;
    if(mesh){
        glBegin(GL_TRIANGLES);
        for(const auto& t:*mesh){
            auto point=[&](int i){auto v=t.v[i];return V{v.x,v.y,v.z};};
            normal(face(point(0),point(1),point(2)));
            Color c=rgbColor(t.rgb);
            c.role=t.rgb==0x1000000?1:t.rgb==0x3000000?3:(t.rgb&0x2000000)?5:0;
            color(c);
            for(int i=0;i<3;i++)vert(point(i));
        }
        glEnd();
    }else shell(b,{1,1,1,1},hood);
    baking=false;
    glEndList();
    return g.list;
}

struct TailLights {float y,z,height;Color color;};
TailLights rearLights(const Shape& sh,bool truck,bool brake,const CarModel* model){
    Color c=model&&model->taillamp?rgbColor(model->taillamp):
        brake?Color{1,.13f,.11f}:Color{.82f,.13f,.12f};
    const float gain=model?(brake?1.25f:.8f):1.f;
    return {(truck?.465f:sh.rear-.24f)+(model?model->rearLampY:0),model?model->rearZ+model->rearLampZ:2.194f,(brake?.069f:.053f)*(model?model->lampHeight:1.f),
            {std::min(1.f,c.r*gain),std::min(1.f,c.g*gain),std::min(1.f,c.b*gain)}};
}
constexpr float lampCenter=.6075f;

void lamps(const Shape& sh, bool brake, bool front, float night, int signal, float signalTime, bool glow, bool truck,const CarModel* model=nullptr) {
    const auto rear=rearLights(sh,truck,brake,model);
    const float back=rear.y;
    const Color red=rear.color;
    const Color white=model&&model->headlamp?rgbColor(model->headlamp):Color{.33f+night*.66f,.38f+night*.62f,.42f+night*.58f};
    for (float side : {-1.f,1.f}) {
        const float mid=side*(lampCenter+(model?model->lampOffset:0.f));
        const float span=.1975f*(model?model->lampWidth:1.f);
        const float lo=mid-span,hi=mid+span;
        glBegin(GL_QUADS);
        const float z=front?(model?-model->frontZ+model->frontLampZ:-2.229f):rear.z;
        const float y=front ? sh.hood-.192f+(model?model->frontLampY:0) : back;
        color(aero);
        quad({lo-.037f,y-.023f,z},{hi+.027f,y-.023f,z},{hi+.027f,y+.096f,z},{lo-.037f,y+.096f,z});
        const float top=y+(front?(brake?.069f:.053f)*(model?model->lampHeight:1.f):rear.height);
        color(front ? white : red,model&&front?.4f+.6f*night:1.f);
        if(model&&model->roundLamps){
            for(float j:{-.47f,.47f})for(int n=0;n<16;++n){
                auto point=[&](int i,float r){
                    float a=i*float(kPi/8);
                    return V{mid+span*j+std::cos(a)*r,(top+y)*.5f+std::sin(a)*r,z+(front?-.005f:.005f)};
                };
                float radius=.044f*model->lampHeight;
                quad(point(n,radius),point(n+1,radius),point(n+1,radius*.59f),point(n,radius*.59f));
            }
        }else quad({lo,y,z+(front ? -.004f : .005f)},{hi,y,z+(front ? -.004f : .005f)},
             {hi,top,z+(front ? -.004f : .005f)},{lo,top,z+(front ? -.004f : .005f)});
        if(!model&&glow) {
            const float edge=z+(front?-.007f:.008f);
            color(front?white:red,brake?1.45f:1.15f);
            quad({lo,y+.066f,edge},{hi,y+.066f,edge},{hi,y+.081f,edge},{lo,y+.081f,edge});
            color(aero,.66f);
            for(int j=1;j<4;++j) {
                const float split=lo+(hi-lo)*j*.25f;
                quad({split,y,edge},{split+.013f,y,edge},{split+.013f,top,edge},{split,top,edge});
            }
        }
        const float level=(signal==2||signal==static_cast<int>(side))?blink(signalTime):0;
        const float sx=side*.758f,sz=z+(front?-.011f:.012f);
        if(level>0) {
            const float power=.21f+.79f*level;
            color({1.f,.54f,.055f},power);
            quad({sx-.079f,y-.005f,sz},{sx+.079f,y-.005f,sz},
                 {sx+.079f,y+.078f,sz},{sx-.079f,y+.078f,sz});
            color({1.f,.85f,.37f},level);
            quad({sx-.064f,y+.024f,sz},{sx+.064f,y+.024f,sz},
                 {sx+.064f,y+.05f,sz},{sx-.064f,y+.05f,sz});
        }
        glEnd();
        if(glow&&(level>0||(front&&night>.1f))) {
            glDepthMask(GL_FALSE); glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            const auto halo=[&](float x,Color c,float gain,float size) {
                glBegin(GL_TRIANGLE_FAN);
                const float depth=sz+(front?-.012f:.012f);
                color(c,1,gain);vert({x,y+.036f,depth});color(c,1,0);
                for(int i=0;i<=16;++i) {
                    float t=i*.39269908f;
                    vert({x+std::cos(t)*size,y+.036f+std::sin(t)*size*.56f,depth});
                }
                glEnd();
            };
            if(front&&night>.1f) halo(mid,model?white:Color{.88f,.94f,1},night*.53f,.37f);
            if(level>0) halo(sx,{1,.43f,.038f},level*.7f,.32f);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_BLEND);glDepthMask(GL_TRUE);
        }
        if (!glow || front || night < .12f) continue;
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glBegin(GL_TRIANGLE_FAN);
        const float center=(lo+hi)*.5f;
        color(red,1,.18f*night+(brake ? .17f : 0)); vert({center,y+.033f,z+.015f});
        color(red,1,0);
        for (int i=0;i<=12;++i) {
            const float t=static_cast<float>(i*kPi/6);
            vert({center+std::cos(t)*.34f,y+.033f+std::sin(t)*.16f,z+.015f});
        }
        glEnd();
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
}

enum class Cabin { Coupe, Touring, Rally, Custom };
using Steering=CarModel::Steering;
using Cluster=CarModel::Cluster;

Color upholstery(unsigned rgb,Color fallback,float shade) {
    auto c=rgb<=0xffffff?rgbColor(rgb):fallback;
    // Matte materials follow cabin light. Keep even white leather out of clipping.
    const float light=shade*std::min(1.f,.52f/std::max({.01f,c.r,c.g,c.b}));
    return {c.r*light,c.g*light,c.b*light};
}

Color backlight(unsigned rgb,Color fallback) {
    Color c=rgb<=0xffffff?rgbColor(rgb):fallback;
    // Lift dark custom tints towards white to preserve contrast on the LCD.
    const float luma=.213f*c.r+.715f*c.g+.072f*c.b;
    const float tint=.45f/std::max(.45f,1.f-luma);
    return {1-(1-c.r)*tint,1-(1-c.g)*tint,1-(1-c.b)*tint};
}

void steeringAxis(float steering) {
    glTranslatef(-.34f,.851f,-.435f);
    glRotatef(-14,1,0,0);
    glRotatef(-std::clamp(steering,-1.f,1.f)*53,0,0,1);
}

// Axial gradients approximate the broad reflection of satin metal and
// the narrower rolled edges of the leather without a texture or shader.
void wheelRim(float steering,Steering spec,Color accent,Color hide,float shade) {
    const bool rally=spec==Steering::Rally, touring=spec==Steering::Touring;
    const bool classic=spec==Steering::Classic;
    const Color metal=classic||touring?Color{.72f,.67f,.59f}:trim;
    glPushMatrix();
    steeringAxis(steering);
    if(spec==Steering::Sport) for(float side:{-1.f,1.f}) {
        const float x=.127f*side;
        box(x-.009f,-.021f,-.022f,x+.009f,-.004f,.021f,rubber);
        box(x-.012f,-.025f,-.027f,x+.012f,.055f,-.018f,metal);
        box(x-.007f,.039f,-.018f,x+.007f,.042f,-.016f,rubber);
        if(side>0)box(x-.0015f,.034f,-.018f,x+.0015f,.047f,-.016f,rubber);
    }
    // Leave a clear sightline above the spokes at full input.
    const auto point=[&](float t,float r,float z) {
        float y=std::sin(t);
        if(classic&&r>.1f) r=.18f+(r-.18f)*.74f;
        return V{r*std::cos(t),r*(touring||classic?y:std::max(y,rally?-.85f:-.93f)),z};
    };
    constexpr int segments=64;
    struct Band {float radius,z,light;};
    constexpr Band bands[]={{.197f,-.006f,.28f},{.197f,.023f,.75f},{.191f,.035f,1.3f},
                            {.181f,.039f,1.f},{.166f,.035f,.70f},{.161f,.026f,.42f},{.161f,-.006f,.28f}};
    glBegin(GL_QUADS);
    for (int i=0;i<segments;++i) {
        const float a=static_cast<float>(2*i*kPi/segments), b=static_cast<float>(2*(i+1)*kPi/segments);
        const auto rim=[&](Band band,float t) {
            color(hide,band.light*(1.25f+.58f*std::sin(t)));
            vert(point(t,band.radius,band.z));
        };
        for(int n=1;n<7;++n) {
            rim(bands[n-1],a);rim(bands[n-1],b);rim(bands[n],b);rim(bands[n],a);
        }
        color(accent,touring?.58f:.45f);
        quad(point(a,.167f,.036f),point(a+.052f,.167f,.036f),
             point(a+.062f,.164f,.034f),point(a+.010f,.164f,.034f));
    }
    for(float side:{-1.f,1.f}){
        if(classic||rally) {
            color(metal,shade*(classic?.86f:.53f));
            vert({side*.171f,classic?-.024f:.007f,.018f});vert({side*.029f,.015f,.027f});
            color(metal,.23f*shade);
            vert({side*.028f,-.024f,.028f});vert({side*.167f,classic?-.054f:-.022f,.017f});
            if(classic) {
                color(hide,.62f);
                quad({side*.158f,-.031f,.023f},{side*.03f,.006f,.031f},
                     {side*.03f,-.010f,.031f},{side*.158f,-.046f,.023f});
                continue;
            }
            for(int k=0;k<3;++k) {
                const float x=side*(.075f+.030f*k),r=.009f-.0015f*k;
                color(rubber);
                const auto hole=[&](int n) {
                    float a=float(n*kPi/4);
                    return V{x+r*std::cos(a),-.006f+r*std::sin(a),.031f};
                };
                for(int j=0;j<8;j+=2) quad({x,-.006f,.031f},hole(j),hole(j+1),hole(j+2));
            }
        } else {
            color(metal,shade*.78f);
            vert({side*.168f,.012f,.018f});vert({side*.024f,.017f,.027f});
            color(metal,.20f*shade);
            vert({side*.028f,-.036f,.028f});vert({side*.166f,-.031f,.017f});
            color(aero);
            quad({side*.155f,.005f,.025f},{side*.048f,.012f,.030f},
                 {side*.049f,-.028f,.030f},{side*.155f,-.026f,.025f});
            for(int k=0;k<3;++k){
                float x=side*(.083f+.022f*k);
                color(k==1?accent:metal,.78f);
                quad({x,-.005f,.031f},{x+side*.012f,-.005f,.031f},{x+side*.012f,-.008f,.031f},{x,-.008f,.031f});
            }
        }
        float split=touring?.009f:0, bottom=rally?-.158f:-.17f;
        color(metal,shade*.49f);
        quad({side*split,-.025f,.026f},{side*.036f,-.024f,.026f},
             {side*(rally?.019f:.046f),bottom,.018f},{side*split,bottom,.018f});
    }
    if(!touring&&!classic){
        color(accent);
        quad({-.010f,.164f,.040f},{.010f,.164f,.040f},{.010f,.195f,.040f},{-.010f,.195f,.040f});
    }
    glEnd();
    glBegin(GL_TRIANGLE_FAN);
    color(hide,1.68f);vert({0,.012f,.054f});
    for(int i=0;i<=32;++i){
        float t=float(i*kPi/16);
        color(hide,.95f+.44f*std::sin(t));vert(point(t,rally?.050f:classic?.053f:.063f,.040f));
    }
    glEnd();
    glBegin(GL_QUADS);
    for(int i=0;i<3;++i){
        const float x=-.021f+.011f*i;
        color(i==2?accent:trim);
        quad({x,-.007f,.055f},{x+.007f,-.007f,.055f},{x+.017f,.010f,.055f},{x+.010f,.010f,.055f});
    }
    glEnd();
    glPopMatrix();
}

void dial(float cx, float cy, float rpm,Color accent) {
    const auto p=[=](float t,float r,float depth){return V{cx+std::cos(t)*r,cy+std::sin(t)*r,depth};};
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=40;++i) {
        const float t=static_cast<float>(i*kPi/20);
        color(trim,.53f+.26f*std::sin(t)); vert(p(t,.057f,-.742f));
        color(aero); vert(p(t,.050f,-.740f));
    }
    glEnd();
    glBegin(GL_TRIANGLE_FAN);
    color({.022f,.031f,.042f}); vert({cx,cy,-.740f});
    for (int i=0;i<=32;++i) {
        float a=static_cast<float>(i*kPi/16);
        color({.13f,.18f,.22f},.15f+.78f*std::max(0.f,std::sin(a-.37f)));
        vert(p(a,.051f,-.740f));
    }
    glEnd();
    glBegin(GL_QUADS);
    for (int i=0;i<17;++i) {
        const float t=static_cast<float>((1.25-1.5*i/16)*kPi);
        color(i>12 ? Color{1.f,.32f,.16f} : i%4==0?Color{.86f,.94f,.98f}:accent);
        const float r=i%4==0?.033f:.040f;
        quad(p(t-.032f,r,-.737f),p(t+.032f,r,-.737f),p(t+.025f,.047f,-.737f),p(t-.025f,.047f,-.737f));
    }
    const float t=static_cast<float>((1.25-1.5*std::clamp(rpm,0.f,1.f))*kPi);
    color({1.f,.47f,.21f}); quad(p(t-1.57f,.002f,-.733f),p(t+1.57f,.002f,-.733f),
        p(t+.026f,.042f,-.733f),p(t-.026f,.042f,-.733f));
    glEnd();
}

void dashboardNumber(float x,float y,int value,Color accent,int digitsToDraw=3) {
    constexpr unsigned digits[]{0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    constexpr std::array<std::array<float,4>,7> bars{{
        {{.002f,.033f,.016f,.036f}},{{.016f,.019f,.019f,.034f}},{{.016f,.003f,.019f,.018f}},
        {{.002f,0,.016f,.003f}},{{0,.003f,.003f,.018f}},{{0,.019f,.003f,.034f}},
        {{.002f,.017f,.016f,.020f}}}};
    value=std::max(value,0);
    glBegin(GL_QUADS);
    for(int column=digitsToDraw-1;column>=0;--column) {
        const unsigned mask=digits[value%10];
        for(std::size_t i=0;i<bars.size();++i) {
            const auto& p=bars[i];
            const float at=x+.025f*column;
            color(mask&(1u<<i)?accent:Color{.06f,.10f,.12f});
            quad({at+p[0],y+p[1],-.73f},{at+p[2],y+p[1],-.73f},
                 {at+p[2],y+p[3],-.73f},{at+p[0],y+p[3],-.73f});
        }
        value/=10;
    }
    glEnd();
}

void instruments(const Player& player,Cluster layout,Color accent,Color satin) {
    const bool twin=layout==Cluster::Twin, sport=layout==Cluster::Sport;
    const float revs=player.rpm/7750;
    // All layouts occupy the same recessed panel, including the shift lamps.
    if(twin||sport) {
        glPushMatrix();
        glTranslatef(-.34f,.854f,0);
        glScalef(.92f,.92f,1);
        dial(-.122f,0,revs,accent);
        if(twin) dial(.122f,0,player.speed/87,accent);
        glPopMatrix();
    }
    const float scale=twin?1.f:sport?1.48f:1.80f;
    glPushMatrix();
    glTranslatef(twin?-.392f:sport?-.399f:-.4345f,twin?.836f:.824f,0);
    glScalef(scale,scale,1);
    dashboardNumber(0,0,static_cast<int>(std::abs(player.speed)*3.6f+.5f),twin?accent:Color{.90f,.96f,1});
    if(layout==Cluster::Digital){
        box(.080f,-.004f,-.742f,.111f,.041f,-.735f,accent);
        box(.082f,-.002f,-.735f,.109f,.039f,-.734f,aero);
    } else box(.074f,-.002f,-.741f,.076f,.037f,-.729f,satin);
    dashboardNumber(.086f,0,player.gear,accent,1);
    glPopMatrix();
    const int ticks=twin?12:sport?18:26;
    const float pitch=twin?.0084f:sport?.010f:.009f;
    const float x0=sport?-.402f:-.34f-.5f*ticks*pitch;
    for(int i=0;i<ticks;++i) {
        const float x=x0+pitch*i;
        const float top=twin?.89f:sport?.899f:.901f+.009f*i/ticks;
        box(x,layout==Cluster::Digital?.896f:.884f,-.746f,x+.75f*pitch,top,-.739f,
            i<ticks*revs?(i*5>4*ticks?Color{1,.18f,.09f}:accent):aero);
    }
}

void dashAccessory(CarModel::Accessory kind,const Player& player,Color accent,Color paint) {
    if(kind==CarModel::Accessory::None)return;
    // One fixed mount on the passenger side, clear of glass and the cluster.
    box(.029f,.834f,-.819f,.149f,.849f,-.752f,rubber);
    if(kind==CarModel::Accessory::Gauge){
        box(.064f,.849f,-.803f,.114f,.879f,-.771f,aero);
        glPushMatrix();
        glTranslatef(.089f,.888f,-.026f);
        glScalef(.63f,.63f,1);
        dial(0,0,player.rpm/7750,accent);
        glPopMatrix();
    }else{
        box(.036f,.856f,-.806f,.142f,.870f,-.765f,paint);
        box(.056f,.870f,-.802f,.112f,.886f,-.769f,glass);
        box(.063f,.886f,-.802f,.107f,.889f,-.769f,paint);
        box(.084f,.87f,-.77f,.087f,.886f,-.768f,paint);
        box(.036f,.864f,-.768f,.046f,.869f,-.764f,trim);
        box(.134f,.864f,-.768f,.142f,.869f,-.764f,{.95f,.15f,.08f});
        for(float x:{.057f,.122f}) {
            glBegin(GL_TRIANGLE_FAN);
            color(trim);vert({x,.86f,-.760f});
            for(int i=0;i<=16;++i) {
                const float a=float(i*kPi/8);
                color(rubber);vert({x+.011f*std::cos(a),.86f+.011f*std::sin(a),-.763f});
            }
            glEnd();
        }
    }
}
#include "CockpitMods.inl"
} // namespace

// Reuse one immutable list per validated OBJ and material pair, across
// spectator switches and local seats. The active context owns these lists.
void Vehicles::cabinPart(const Mesh& source,unsigned paint,unsigned trimColor,float shade)const{
    if(!source)return;
    unsigned list=0;
    for(const auto& part:cabinParts_){
        if(part.mesh==source&&part.paint==paint&&part.trim==trimColor){
            list=part.list;
            break;
        }
    }
    if(!list){
        list=glGenLists(1);
        if(list){
            auto& slot=cabinParts_[nextCabinPart_++%cabinParts_.size()];
            if(slot.list)glDeleteLists(slot.list,1);
            glNewList(list,GL_COMPILE);
            cockpitMod::attachment(source,paint,trimColor);
            glEndList();
            slot={source,paint,trimColor,list};
        }
    }
    // Apply continuous daylight attenuation without building a new list for
    // every time of day. Vertex colors already include face lighting.
    glPushAttrib(GL_LIGHTING_BIT|GL_ENABLE_BIT|GL_CURRENT_BIT);
    const GLfloat ambient[]={shade,shade,shade,1};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT,ambient);
    glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_COLOR_MATERIAL);glEnable(GL_LIGHTING);
    if(list)glCallList(list);
    else cockpitMod::attachment(source,paint,trimColor);
    glPopAttrib();
}

const char* paintName(int paint) { return names[paintIndex(paint)]; }

void BodyMotion::step(const Player& before,const Player& now) {
    constexpr float dt=static_cast<float>(kStep);
    // Damped sprung mass, integrated at 120 Hz. Roll follows lateral acceleration
    // including bends in the road, not the position of the steering wheel.
    const auto spring=[](float& position,float& velocity,float target,float omega) {
        velocity+=dt*(omega*omega*(target-position)-1.92f*omega*velocity);
        position+=dt*velocity;
    };
    const float accel=std::clamp((now.speed-before.speed)/dt,-15.f,9.f);
    const float yawRate=(now.yaw-before.yaw+roadHeading(now.s)-roadHeading(before.s))/dt;
    const float side=std::clamp(now.dynamic?now.lateralG*9.81f:yawRate*now.speed,-12.f,12.f);
    spring(roll,rollRate,.132f*side,14.5f);
    spring(pitch,pitchRate,.103f*accel,14.f);
    const float terrain=static_cast<float>(.006*std::sin(.44*now.s)+.003*std::sin(.81*now.s));
    const float rough=now.offRoad?static_cast<float>(.014*std::sin(1.46*now.s)):0;
    spring(lift,liftRate,terrain*.64f+rough-.00065f*std::abs(accel)-.015f*now.impact,17.f);
}

bool Vehicles::playerReady() const {
    if(boundPlayer_!=content.player.body)return false;
    if(!content.player.body)return custom_[6]==0;
    return custom_[6]!=0;
}
void Vehicles::selectPlayer() {
    if(playerReady())return;
    releaseTeam();
    compiledPaints_.erase(custom_[6]);
    if(custom_[6]) glDeleteLists(custom_[6],kPaintCount);
    custom_[6]=0;
    compileCar(6);
}

void Vehicles::compileCar(int i) {
    custom_[i]=compileModel(i==6?content.player:content.traffic[i]);
    if(i==6)boundPlayer_=content.player.body;
}

void Vehicles::releaseTeam() {
    seat_=-1;
    for(int i=0;i<4;++i) {
        if(owned_[i])compiledPaints_.erase(teamLists_[i]);
        if(owned_[i]&&teamLists_[i]) glDeleteLists(teamLists_[i],kPaintCount);
        owned_[i]=false;
        teamLists_[i]=0;
    }
}
void Vehicles::prepareTeam(const std::array<CarModel,4>& models,int count) {
    releaseTeam();
    team_=models;
    for(int i=0;i<count;++i) {
        const auto& mesh=team_[i].body;
        if(!mesh) continue;
        if(mesh==content.player.body) teamLists_[i]=custom_[6];
        for(int j=0;j<i;++j) if(mesh==team_[j].body) teamLists_[i]=teamLists_[j];
        if(!teamLists_[i]) {
            teamLists_[i]=compileModel(team_[i]);
            owned_[i]=true;
        }
    }
}
unsigned Vehicles::compileModel(const CarModel& model) {
    if(!model.body) return 0;
    const unsigned base=glGenLists(kPaintCount);
    if(!base) return 0;
    return base;
}

void Vehicles::init(WorldRenderer& world) {
    world_=&world;
    for(int i=0;i<7;++i) compileCar(i);
    bodies_ = glGenLists(2*shellCount*kPaintCount);
    wheels_ = glGenLists(5);
    shadow_=glGenLists(1);
    if(shadow_) {glNewList(shadow_,GL_COMPILE); groundShadow(); glEndList();}
    // Height attenuation for headlight spill across the rear of traffic.
    // The axes encode night intensity and incident light on the paint.
    unsigned char ramp[64*64];
    for(int y=0;y<64;++y) for(int x=0;x<64;++x)
        ramp[y*64+x]=static_cast<unsigned char>(255-118*(x/63.f)*(1-y/63.f));
    glGenTextures(1,&lightRamp_);
    glBindTexture(GL_TEXTURE_2D,lightRamp_);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F); // CLAMP_TO_EDGE
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_LUMINANCE8,64,64,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,ramp);
    glBindTexture(GL_TEXTURE_2D,0);
    if (bodies_)
        for (int b=0;b<shellCount;++b)
            for (int p=0;p<kPaintCount;++p) {
                glNewList(bodies_+b*kPaintCount+p,GL_COMPILE);
                shell(b,shellPaint(b,p));
                glEndList();
                glNewList(bodies_+(shellCount+b)*kPaintCount+p,GL_COMPILE);
                shell(b,shellPaint(b,p),true);
                glTexCoord2f(0,0);
                lamps(shapes[b],false,false,0,0,0,false,b==5);
                glEndList();
            }
    if (wheels_)
        for (int i=0;i<5;++i) {
            glNewList(wheels_+i,GL_COMPILE);
            buildWheel(i ? 30 : 10,i?i-1:0);
            glEndList();
        }
}

void Vehicles::release() {
    if(swatchList_)glDeleteLists(swatchList_,1);
    swatchList_=0;swatch_=-1;swatchBody_.reset();
    compiledPaints_.clear();
    finishes_={};
    for(auto& part:cabinParts_){
        if(part.list)glDeleteLists(part.list,1);
        part={};
    }
    nextCabinPart_=0;
    glDeleteTextures(3,glass_);glass_[0]=glass_[1]=glass_[2]=0;
    releaseTeam();
    for(auto& base:custom_) { if(base) glDeleteLists(base,kPaintCount); base=0; }
    if (bodies_) glDeleteLists(bodies_,2*shellCount*kPaintCount);
    if (wheels_) glDeleteLists(wheels_,5);
    if(shadow_) glDeleteLists(shadow_,1);
    if(lightRamp_) glDeleteTextures(1,&lightRamp_);
    bodies_=wheels_=shadow_=lightRamp_=0;
}

void Vehicles::headlights(double s,float lateral,float yaw,float night,const std::vector<Car>* traffic) {
    if(!lights_) return;
    const float power=(.092f+.221f*night)*(high_?1.33f:1.f);
    const float angle=roadHeading(s)+yaw;
    const float sn=std::sin(angle),cs=std::cos(angle);
    beamX_=lateral;
    beamSn_=sn; beamCs_=cs;
    beamStop_=100;
    const float reach=(high_?78.f:41.f)*std::clamp(1+motion_.pitch*.067f,.85f,1.1f);
    beamReach_=reach;
    const auto& model=seat_<0?content.player:team_[seat_];
    const float nose=model.body?model.frontZ*model.halfLength/2.22f:model.halfLength+.01f;
    const float separation=(.6075f+model.lampOffset)*model.halfWidth/.94f;
    // Each lamp casts its own penumbra. A car crossing the centre line
    // should shadow only the rays it covers, never truncate both cones.
    struct Blocker {float x,z,width;};
    std::array<Blocker,16> blockers{};
    size_t count=0;
    if(traffic)for(const auto& c:*traffic){
        float dz=float(c.s-s);
        if(dz<.01f||dz>reach+10)continue;
        float dx=trackX(c.s,c.x,s)-lateral;
        float x=dx*cs-dz*sn,z=dz*cs+dx*sn-c.halfLength;
        if(z<nose-.45f||z>reach+nose||std::abs(x)>c.halfWidth+2.f+z*.115f)continue;
        if(std::abs(x)<c.halfWidth)beamStop_=std::min(beamStop_,z);
        if(count<blockers.size())blockers[count++]={x,z,c.halfWidth};
    }
    if(beamCount_<beams_.size())
        beams_[beamCount_++]={s,lateral,sn,cs,reach,beamStop_,high_?1.25f:.83f};
    // Radiance, beam spread and range sampled in vehicle space. Transform both
    // lamps, including their separation, before clipping to the road shoulders.
    constexpr std::array<std::array<float,3>,9> beam{{
        {{0,.20f,0}},{{.036f,.58f,.42f}},{{.094f,1.31f,.87f}},
        {{.19f,1.95f,1}},{{.30f,2.53f,.81f}},{{.46f,3.19f,.59f}},
        {{.66f,3.92f,.37f}},{{.88f,4.71f,.15f}},{{1,5.17f,0}}}};
    const auto point=[&](const std::array<float,3>& sample,float side,float ratio) {
        const float d=nose+sample[0]*reach;
        const float offset=side*(separation+.012f*(d-nose))+ratio*sample[1];
        const double ahead=s+cs*d-sn*offset;
        const float edge=trackX(ahead,0,s);
        const float x=std::clamp(lateral+sn*d+cs*offset,edge-kShoulderEdge,edge+kShoulderEdge);
        float fade=1;
        const float lamp=side*separation;
        for(size_t j=0;j<count;++j){
            const auto& c=blockers[j];
            if(d<=c.z-.85f)continue;
            float t=std::clamp((c.z-nose)/std::max(.05f,d-nose),0.f,1.f);
            float gap=std::abs(lamp+(offset-lamp)*t-c.x)-c.width;
            const float penumbra=.13f+.26f*(1-t)+.008f*c.z;
            float edgeLight=std::clamp(.5f+.5f*gap/penumbra,0.f,1.f);
            float shadow=std::clamp((d-c.z+.85f)/1.45f,0.f,1.f);
            fade=std::min(fade,1-.975f*shadow*(1-edgeLight*edgeLight*(3-2*edgeLight)));
        }
        color(model.headlamp?rgbColor(model.headlamp):high_?Color{.82f,.91f,1.f}:Color{1.f,.92f,.75f},1,
              power*sample[2]*std::pow(1-ratio*ratio,2.f)*fade);
        vert({x,.012f,trackZ(ahead,s)});
    };
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    for(float side:{-1.f,1.f}) {
        for(std::size_t i=1;i<beam.size();++i) {
            glBegin(GL_QUAD_STRIP);
            for(int column=-7;column<=7;++column) {
                point(beam[i-1],side,column/7.f); point(beam[i],side,column/7.f);
            }
            glEnd();
        }
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Vehicles::beginCars(float night) const {
    beamActive_=lights_;beamHigh_=high_;
    if(night>.01f&&lightRamp_) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,lightRamp_);
        glTexCoord2f(0,0);
    }
}

void Vehicles::draw(const Car& car, double origin, float night, int detail, bool player,
                    float steer,bool ghost,bool hoodOnly) const {
    const int base=bodyIndex(car.body), p=paintIndex(car.paint);
    const bool extra=player&&seat_<0&&car.paint>=kPaintCount&&car.paint-kPaintCount<int(content.palette.size());
    const Color pigment=extra?rgbColor(content.palette[car.paint-kPaintCount].rgb):paintColors[p];
    const auto& model=player?(seat_<0?content.player:team_[seat_]):content.traffic[base];
    const unsigned custom=player?(seat_<0?custom_[6]:teamLists_[seat_]):custom_[base];
    // Derive variants from the replicated traffic ID without consuming simulation RNG.
    const int b=custom?base:player?nativeShell(model,base):trafficShell(base,car.id);
    Shape shape=shapes[b];
    const float lengthScale=car.halfLength/2.22f, widthScale=car.halfWidth/.94f;
    if(custom) {
        shape.tire=model.tire; shape.axle=model.rear/lengthScale;
        shape.hood=model.beamHeight+.192f; shape.rear=model.tailHeight+.24f;
    }
    const float track=custom?std::min(model.track+model.stance,model.halfWidth+.01f)/widthScale:.823f;
    const float distance=static_cast<float>(car.s-origin);
    const auto axle=[&](float sign) { if(custom) return (sign<0?-model.front:model.rear)/lengthScale; return sign*shape.axle+(b==0&&sign>0?.14f:0.f); };
    if (distance < -70 || distance > (detail<=0 ? 550 : detail>=3 ? 1260 : 910)) return;
    const float signalTime=car.signal?car.signalTime:frameTime_;
    const float yaw=-static_cast<float>((roadHeading(car.s)+car.yaw)*180/kPi);
    glPushMatrix();
    if(ghost) {
        // Screen-door transparency keeps the driver's silhouette readable without
        // sorting the individual body panels. Bias coincident paint toward the peer.
        static const auto mask=[]{
            std::array<GLubyte,128> bits{};
            for(int i=0;i<128;++i) bits[i]=(i/4)%2?0x55:0xaa;
            return bits;
        }();
        glPushAttrib(GL_POLYGON_BIT|GL_POLYGON_STIPPLE_BIT|GL_ENABLE_BIT);
        glEnable(GL_POLYGON_STIPPLE);glPolygonStipple(mask.data());
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
    }
    glTranslatef(trackX(car.s,car.x,origin),0,trackZ(car.s,origin));
    glRotatef(yaw,0,1,0);
    glScalef(car.halfWidth/.94f,1,car.halfLength/2.22f);
    const bool distant=!ghost&&distance>(detail>=3?210:detail==2?155:detail==1?117:96);
    if(distant&&bodies_&&!custom) {
        glTexCoord2f(night,0);
        glCallList(bodies_+(shellCount+b)*kPaintCount+p);
        if(car.signal||car.braking)
            lamps(shape,car.braking,false,night,car.signal,signalTime,false,b==5);
        glPopMatrix();
        return;
    }
    auto& ultra=world_->ultra;
    const float range=std::abs(distance);
    const bool advanced=detail==3&&ultra.ready&&!ghost&&range<155;
    WorldRenderer::StreetLight pole{};
    float open=1;
    if(advanced){
        open=world_->rainExposure(car.s);
        pole=world_->streetLight(car.s,origin);
        const float cs=std::cos(yaw*float(kPi/180)),sn=std::sin(yaw*float(kPi/180));
        const float offsetX=trackX(car.s,car.x,origin)-pole.x,offsetZ=-distance-pole.z;
        const float twilight=std::clamp((night-.36f)/.44f,0.f,1.f);
        const float sun=open*(1-twilight*twilight*(3-2*twilight))*(1-ultra.wet);
        const float lamp=(content.streetLights==1?1.f:night)*pole.strength*open;
        const float dx=sun*.69f+lamp*.12f*offsetX,dz=sun*2.88f+lamp*.12f*offsetZ;
        float sx=(cs*dx-sn*dz)/widthScale,sz=(sn*dx+cs*dz)/lengthScale;
        float shadowPower=std::min(.59f,.43f*sun+.39f*lamp);
        if(world_->studioActive&&!content.emitters.empty()){
            const auto& key=content.emitters.front();
            const auto d=key.kind=="directional"?key.aim:Vertex{-key.pos.x,-key.pos.y,-key.pos.z};
            float reach=std::max(.5f,model.bodyHeight*.55f)/std::max(.25f,-d.y);
            float c=std::cos(car.yaw),s=std::sin(car.yaw);
            sx=std::clamp(reach*(c*d.x+s*d.z)/widthScale,-1.2f,1.2f);
            sz=std::clamp(reach*(c*d.z-s*d.x)/lengthScale,-1.4f,1.4f);
            shadowPower=std::min(.58f,key.strength*.12f);
        }
        const auto fade=[range](float end,float span){return std::clamp((end-range)/span,0.f,1.f);};
        const auto& u=ultra.receiver;
        glPushAttrib(GL_TEXTURE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_ENABLE_BIT);
        glBindTexture(GL_TEXTURE_2D,ultra.noise);
        glEnable(GL_BLEND);glDepthMask(GL_FALSE);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        u.use();
        const float ca=std::cos(car.yaw),sa=std::sin(car.yaw);
        Ultra::set(u.extra,car.x,float(std::remainder(car.s,1000.)),ca*widthScale,-sa*lengthScale);
        Ultra::set(u.params,track,axle(-1),axle(1),0);
        Ultra::set(u.light,fade(65,24),fade(155,30),.32f*(1-fade(100,60)),0);
        Ultra::set(u.paint,sx,sz,.48f+.2f*lamp,shadowPower*fade(110,45));
        const auto surface=[](float x0,float z0,float x1,float z1,float role){
            glBegin(GL_QUADS);glTexCoord2f(role,0);
            quad({x0,.022f,z0},{x1,.022f,z0},{x1,.022f,z1},{x0,.022f,z1});
            glEnd();
        };
        surface(-1.95f+std::min(0.f,sx),-3.15f+std::min(0.f,sz),
                 1.95f+std::max(0.f,sx),3.15f+std::max(0.f,sz),0);
        if(ultra.wet>.01f&&open>0&&range<82&&!hoodOnly){
            const auto rear=rearLights(shape,!custom&&b==5,car.braking,custom?&model:nullptr);
            const auto bulb=[&](int location,float x){
                // Same pitch, roll and heave about the body pivot as the lamp quads.
                float a=player?motion_.pitch*float(kPi/180):0;
                float r=player?motion_.roll*float(kPi/180):0;
                float y=rear.y+.5f*rear.height-.41f,z=rear.z+.005f;
                float h=y*std::cos(a)-z*std::sin(a);
                Ultra::set(location,x*std::cos(r)-h*std::sin(r),
                    .41f+(player?motion_.lift:0)+x*std::sin(r)+h*std::cos(r),
                    y*std::sin(a)+z*std::cos(a),0);
            };
            float center=lampCenter+(custom?model.lampOffset:0.f);
            bulb(u.params,-center);bulb(u.light,center);
            Ultra::set(u.trim,sa*widthScale,ca*lengthScale,0,0);
            Ultra::set(u.tint,rear.color.r,rear.color.g,rear.color.b,
                ultra.wet*open*(.75f+1.46f*night)*(car.braking?1.85f:1.f)*fade(82,24));
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            // Follow the virtual lamp image even when passing a car in another lane.
            const float vx=world_->eyeOffsetX()-trackX(car.s,car.x,origin);
            const float vz=world_->eyeOffsetZ()+distance;
            const float ex=(cs*vx-sn*vz)/widthScale,ez=(sn*vx+cs*vz)/lengthScale;
            const float height=std::max(.025f,rear.y+rear.height*.5f);
            const float fraction=height/(height+std::max(.08f,world_->eyeHeight()));
            const float centerX=ex*fraction,centerZ=rear.z+(ez-rear.z)*fraction;
            const float extent=std::min(12.f,1.6f+.25f*std::abs(ez-rear.z));
            const float radius=std::min(7.f,2.1f+.24f*std::abs(ex));
            if(ez>rear.z)surface(centerX-radius,centerZ-extent,centerX+radius,centerZ+extent,1);
        }
        Ultra::end();
        glPopAttrib();
    }else if(distance<155) {
        if(detail==3&&distance<90){
            glPushMatrix();
            glTranslatef((1-night)*1.25f,.001f,.42f);
            glScalef(1.10f,1,1.16f);
            if(shadow_)glCallList(shadow_);
            glPopMatrix();
        }
        if(shadow_) glCallList(shadow_);
        else groundShadow();
    }
    if(custom&&model.underglow&&std::abs(distance)<52&&!ghost){
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
        glDisable(GL_TEXTURE_2D);glDepthMask(GL_FALSE);glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        const Color glow=rgbColor(model.underglow);
        // Nested rounded bands give the rocker panels and both bumpers one
        // continuous pool of light, without overlapping additive fans at corners.
        const float power=(.10f+.49f*night)*std::min(1.f,(52-range)/14.f);
        const float widths[]={.04f,.28f,.52f,.77f,1.08f};
        const float gains[]={.78f,1,.58f,.19f,0};
        for(int band=0;band<4;++band){
            glBegin(GL_QUAD_STRIP);
            for(int point=0;point<=36;++point){
                int corner=(point%36)/9;
                float a=float(kPi*.5)*(corner+(point%9)/8.f);
                const float x=(corner==0||corner==3)?.72f:-.72f,z=corner<2?1.87f:-1.87f;
                for(int i=band;i<=band+1;++i){
                    color(glow,1,power*gains[i]);
                    vert({x+widths[i]*std::cos(a),.027f,z+widths[i]*std::sin(a)});
                }
            }
            glEnd();
        }
        glPopAttrib();
    }
    // Keep the tire contact shadows and unsprung wheels on the pavement.
    if(!advanced&&distance<55) {
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glBegin(GL_QUADS);
        color(rubber,1,.66f);
        for(float side:{-1.f,1.f}) for(float ax:{-1.f,1.f}) {
            const float x=side*track,z=axle(ax);
            quad({x-.16f,.024f,z-.23f},{x+.16f,.024f,z-.23f},
                 {x+.16f,.024f,z+.23f},{x-.16f,.024f,z+.23f});
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    glPushMatrix();
    if(player) {
        glTranslatef(0,.41f+motion_.lift,0);
        glRotatef(motion_.roll,0,0,1);
        glRotatef(motion_.pitch,1,0,0);
        glTranslatef(0,-.41f,0);
    }
    if(night>.01f&&lightRamp_) {
        glTexCoord2f(night,0);
        if(beamActive_&&distance>1&&distance<92) {
            const float dx=trackX(car.s,car.x,origin)-beamX_;
            const float along=distance*beamCs_+dx*beamSn_-car.halfLength;
            const float offset=std::abs(dx*beamCs_-distance*beamSn_);
            const float cone=std::clamp((1.75f+along*.083f-offset)*.9f,0.f,1.f);
            const float gain=along>0&&along<beamStop_+1.f ?
                cone*std::clamp(1.4f-along/beamReach_*1.4f,0.f,1.f):0.f;
            const GLfloat falloff[]={0,-gain,0,(beamHigh_?2.05f:1.44f)*gain};
            glTexGeni(GL_T,GL_TEXTURE_GEN_MODE,GL_OBJECT_LINEAR);
            glTexGenfv(GL_T,GL_OBJECT_PLANE,falloff);
            glEnable(GL_TEXTURE_GEN_T);
        }
    }
    const unsigned neutral=advanced&&range<85?
        neutralBody(ultra,b,hoodOnly,player?7+seat_:base,custom?model.body:Mesh{}):0;
    if(neutral){
        // Each viewport samples the strongest unblocked beam once per car.
        float beamGain=0;
        for(size_t i=0;i<beamCount_;++i){
            const auto& beam=beams_[i];
            float dz=float(car.s-beam.s);
            if(dz<1||dz>92)continue;
            float dx=trackX(car.s,car.x,beam.s)-beam.x;
            float along=dz*beam.cs+dx*beam.sn-car.halfLength;
            if(along<=0||along>beam.stop+1)continue;
            float offset=std::abs(dx*beam.cs-dz*beam.sn);
            float cone=std::clamp((1.75f+along*.083f-offset)*.9f,0.f,1.f);
            beamGain=std::max(beamGain,beam.power*cone*std::clamp(1.4f-along/beam.reach*1.4f,0.f,1.f));
        }
        const auto& u=ultra.finish;
        const Color baseColor=custom||extra?pigment:shellPaint(b,p);
        const Color metal=custom&&model.trim<=0xffffff?rgbColor(model.trim):trim;
        const bool satin=p==3,solid=p==1||p==6||b==Cab;
        glPushAttrib(GL_TEXTURE_BIT|GL_CURRENT_BIT|GL_ENABLE_BIT);
        glDisable(GL_TEXTURE_GEN_T);
        glBindTexture(GL_TEXTURE_2D,ultra.noise);
        u.use();
        Ultra::set(u.paint,baseColor.r,baseColor.g,baseColor.b,solid?.04f:satin?.32f:.52f);
        Ultra::set(u.trim,metal.r,metal.g,metal.b,1-.46f*night);
        Ultra::set(u.light,pole.x,7.15f,pole.z,open);
        Ultra::set(u.tint,pole.cool?.63f:1.f,pole.cool?.9f:.72f,pole.cool?1.f:.44f,pole.strength*open);
        Ultra::set(u.params,satin?.52f:solid?.38f:.31f,satin?.32f:1.f,beamGain,
                   std::clamp((85-range)/30.f,0.f,1.f));
        glPushMatrix();
        if(custom)glScalef(1/widthScale,1,1/lengthScale);
        glCallList(neutral);
        glPopMatrix();
        Ultra::end();
        glPopAttrib();
    }else if(extra&&!custom){
        if(!swatchList_)swatchList_=glGenLists(1);
        if(!swatchList_||swatch_!=car.paint||swatchBody_||swatchShell_!=b||swatchHood_!=hoodOnly){
            if(swatchList_)glNewList(swatchList_,GL_COMPILE);
            shell(b,pigment,hoodOnly);
            if(swatchList_)glEndList();
            swatch_=car.paint;swatchBody_.reset();swatchShell_=b;swatchHood_=hoodOnly;
        }
        if(swatchList_)glCallList(swatchList_);
    }else if(custom) {
        glPushMatrix();
        glScalef(1/widthScale,1,1/lengthScale);
        // glGenLists reserves names. Only compile a finish when first shown.
        auto& paints=compiledPaints_[custom];
        if(extra&&!swatchList_)swatchList_=glGenLists(1);
        const auto list=extra?swatchList_:custom+p;
        if(extra?(!list||swatch_!=car.paint||swatchBody_!=model.body):!(paints&(1u<<p))){
            if(list)glNewList(list,GL_COMPILE);
            glBegin(GL_TRIANGLES);
            for(const auto& t:*model.body) {
                const unsigned c=t.rgb;
                color(c==0x3000000?rgbColor(model.trim<=0xffffff?model.trim:0x99a8b5):c==0x1000000?pigment:Color{((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f},(c&0x2000000)?1.f:t.shade);
                for(auto v:t.v) glVertex3f(v.x,v.y,v.z);
            }
            glEnd();
            if(list)glEndList();
            if(extra){swatch_=car.paint;swatchBody_=model.body;}
            else paints|=1u<<p;
        }
        if(list)glCallList(list);
        glPopMatrix();
    } else if(hoodOnly) {
        // The closed shell shares the real bonnet contour without detached
        // wheel-arch trim or the exterior mirror and wheel assemblies.
        if(bodies_)glCallList(bodies_+(shellCount+b)*kPaintCount+p);
        else shell(b,shellPaint(b,p),true);
    } else if (bodies_) glCallList(bodies_+b*kPaintCount+p); else shell(b,shellPaint(b,p));
    if(night>.01f&&lightRamp_) {
        if(beamActive_&&distance>1&&distance<92) glDisable(GL_TEXTURE_GEN_T);
        glTexCoord2f(0,0);
    }
    if(player&&!ghost&&!hoodOnly&&range<95&&(!model.body||custom)){
        if(draftPaint){
            glPushMatrix();
            if(custom)glScalef(1/widthScale,1,1/lengthScale);
            draftPaint(draftData);
            glPopMatrix();
        }else{
            auto& paint=finishes_[seat_+1];
            if(!paint||paint->id!=wrap::key(model))paint=std::make_shared<PaintList>(model);
            if(paint->list){
                glPushMatrix();
                if(custom)glScalef(1/widthScale,1,1/lengthScale);
                glCallList(paint->list);
                glPopMatrix();
            }
        }
    }
    lamps(shape,car.braking,false,night,car.signal,signalTime,detail>0&&distance<165,!custom&&b==5,custom?&model:nullptr);
    if(!hoodOnly&&distance<3) lamps(shape,false,true,player?(high_?1.f:lights_?.70f:0.f):night,car.signal,signalTime,true,b==5,custom?&model:nullptr);
    glPopMatrix();
    if(hoodOnly&&!ghost){glPopMatrix();return;}
    if(distance>95&&!ghost) {
        box(-.89f,.015f,shape.axle-.13f,.89f,.34f,shape.axle+.14f,rubber);
        glPopMatrix();
        return;
    }
    const int fine=detail>0&&distance<43;
    const int rimStyle=custom?int(model.rims):b==Expedition||b==Pickup?3:b==Saloon||b==Cab?2:b==Metro||b==6?1:0;
    const float turn=static_cast<float>(std::fmod(-car.s*180/(kPi*shape.tire),360.0));
    for (float side : {-1.f,1.f}) {
        const int axles=custom&&model.tandem>0?3:2;
        for(int i=0;i<axles;++i){
            const float ax=i==0?-1.f:1.f;
            glPushMatrix();
            glTranslatef(side*track,shape.tire,axle(ax)+(i==2?model.tandem/lengthScale:0));
            if(custom) glScalef(1/widthScale,1,1/lengthScale);
            if(custom){
                const auto& off=model.wheelOffset[(i?2:0)+(side>0)];
                glTranslatef(side*off.x,off.y,off.z);
            }
            if (ax<0 && player) glRotatef(-steer*(15.f-9.f*std::clamp(car.speed/42.f,0.f,1.f)),0,1,0);
            if(custom)glRotatef(-side*model.camber,0,0,1);
            glRotatef(turn,1,0,0);
            glScalef(side*(custom?model.tireWidth:1.f),shape.tire,shape.tire);
            if(custom&&fine&&model.wheelMesh){
                glPushAttrib(GL_ENABLE_BIT);
                glDisable(GL_CULL_FACE);
                cabinPart(model.wheelMesh,model.rimColor?model.rimColor:0xaeb8c0,
                          model.trim<=0xffffff?model.trim:0x25292f,1.f-.44f*night);
                glPopAttrib();
            }else if(custom&&fine&&model.rimColor)buildWheel(30,rimStyle,rgbColor(model.rimColor),true);
            else if (wheels_) glCallList(wheels_+(fine?1+rimStyle:0)); else buildWheel(fine ? 30 : 10,fine?rimStyle:0);
            glPopMatrix();
        }
    }
    if(car.signal&&std::abs(distance)<55&&!ghost) {
        const float glow=blink(signalTime);
        if(glow>0) {
            glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_TEXTURE_2D);glDepthMask(GL_FALSE);glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            for(int side:{-1,1}) for(float end:{-1.f,1.f}) {
                if(car.signal!=2&&car.signal!=side) continue;
                const float cx=side*.875f;
                const float z=end*(custom?(end<0?model.frontZ:model.rearZ):2.22f);
                glBegin(GL_TRIANGLE_FAN);
                color({1,.34f,.025f},1,glow*(.09f+.24f*night));vert({cx,.026f,z});
                color({1,.34f,.025f},1,0);
                for(int n=0;n<=14;++n) {
                    const float a=n*.448799f;
                    vert({cx+std::cos(a)*.73f,.026f,z+end*.28f+std::sin(a)*1.36f});
                }
                glEnd();
            }
            glPopAttrib();
        }
    }
    if(ghost) glPopAttrib();
    glPopMatrix();
}

namespace {
std::string servicePanel(const std::string& key){
    const auto split=key.rfind('-');
    if(split==std::string::npos||split==0||split>64)return "OFFLINE";
    auto id=key.substr(0,split);
    if(id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=id.npos)return "OFFLINE";
    using Clock=std::chrono::steady_clock;
    struct Cached {Clock::time_point next;std::string text;};
    static std::map<std::string,Cached> cache;
    auto& item=cache[id];
    if(Clock::now()<item.next)return item.text;
    item.next=Clock::now()+std::chrono::seconds(2);
    item.text="OFFLINE";
    try{
        namespace fs=std::filesystem;
        static const auto folder=dataRoot()/"Panels";
        auto file=folder/(id+".txt");
        if(isLink(folder)||isLink(file)||!fs::is_regular_file(file)||fs::file_size(file)>16)return item.text;
        auto age=fs::file_time_type::clock::now()-fs::last_write_time(file);
        if(age<std::chrono::seconds(-2)||age>std::chrono::seconds(40))return item.text;
        char buf[17]{};
        std::ifstream in(file,std::ios::binary);in.read(buf,17);
        std::string message(buf,size_t(in.gcount()));
        if(!message.empty()&&message.size()<=16&&message.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ")==message.npos)
            item.text=message;
    }catch(const std::exception&){}
    return item.text;
}
// The outer corner tapers toward the door. Texture coordinates follow
// the same contour so the reflection is masked rather than stretched.
void mirror(float side,unsigned texture,float night,bool extended) {
    const float rim[][2]={{0,.18f},{.055f,.02f},{.79f,0},{.97f,.09f},{1,.26f},{.96f,.78f},{.86f,.96f},{.26f,1},{.04f,.85f},{0,.65f}};
    if(extended){
        glBegin(GL_QUAD_STRIP);
        color(rubber,1-.4f*night);
        for(int i=0;i<=10;++i){
            const float u=rim[i%10][0],v=rim[i%10][1];
            vert({.926f+(u-.5f)*.215f*1.095f,.925f+(v-.5f)*.101f*1.095f,-.716f+u*.069f});
            vert({.926f+(u-.5f)*.146f,.925f+(v-.5f)*.072f,-.74f});
        }
        glEnd();
    }
    for(int layer=0;layer<2;++layer){
        if(layer){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);color({.91f,.96f,1.f});}
        else color({.05f,.07f,.09f},1-.4f*night);
        float size=layer?1:1.095f;
        glBegin(GL_POLYGON);
        for(auto& pt:rim){
            float u=pt[0],v=pt[1];
            glTexCoord2f(side>0?u:1-u,v);
            vert({.926f+(u-.5f)*.215f*size,.925f+(v-.5f)*.101f*size,-.716f+u*.069f+layer*.003f});
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
}
} // namespace

// Reuse the tile before the main sky clear. No readback or extra world simulation.
void Vehicles::wings(const std::vector<Car>& cars,double s,float x,float yaw,int vx,int vy){
    if(!glass_[0]){
        glGenTextures(3,glass_);
        glPushAttrib(GL_TEXTURE_BIT);
        for(auto id:glass_){
            glBindTexture(GL_TEXTURE_2D,id);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,192,96,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
        }
        glPopAttrib();
    }
    const auto& cabin=seat_<0?content.player:team_[seat_];
    if(cabin.physicalMirror)rearView(cars,s,x,content.condition(s,false),vx,vy,192,96,false,yaw,true,2.f);
    if(!cabin.wingVisible)return;
    for(int i=0;i<2;++i){
        rearView(cars,s,x,content.condition(s,false),vx,vy,192,96,false,yaw,false,i?1.f:-1.f);
    }
}

void Vehicles::rearView(const std::vector<Car>& cars,double s,float x,float night,int vx,int vy,int w,int h,bool split,float yaw,bool cabin,float side) {
    const bool centerGlass=side==2.f;
    if(centerGlass)side=0;
    const bool wing=side!=0,texture=wing||centerGlass;
    if(!texture&&(content.mirrorMode==2||(cabin&&(seat_<0?content.player:team_[seat_]).physicalMirror)))return;
    const auto behind=[&](const Car& c){return s-c.s>(wing?.15:1.4)&&s-c.s<(texture?69:content.mirrorRange);};
    if(!texture&&!cabin&&content.mirrorMode==0&&std::none_of(cars.begin(),cars.end(),behind))return;
    const int mw=texture?w:int(std::min(w/3,h*39/100)*content.mirrorScale),mh=texture?h:std::max(1,mw*23/100);
    if(mw<24)return;
    const int left=vx+(w-mw)/2,base=texture?vy:vy+h-mh-(split?h/19:h/8);
    int oldSeat=seat_;auto motion=motion_;bool lamps=lights_,bright=high_;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glEnable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_TEXTURE_2D);glDisable(GL_FOG);
    if(!texture){glScissor(left-3,base-3,mw+6,mh+6);auto frame=rgbColor(content.mirrorFrame);glClearColor(frame.r,frame.g,frame.b,1);glClear(GL_COLOR_BUFFER_BIT);}
    glScissor(left,base,mw,mh);glViewport(left,base,mw,mh);glDepthMask(GL_TRUE);
    glClearColor(.53f-.44f*night,.53f-.4f*night,.62f-.41f*night,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
    const GLfloat haze[]={.53f-.44f*night,.53f-.4f*night,.62f-.41f*night,1};
    glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);glFogfv(GL_FOG_COLOR,haze);
    glFogf(GL_FOG_START,14);glFogf(GL_FOG_END,64);
    const double half=wing?.063:.084,vertical=half*mh/mw;
    glFrustum(-half,half,-vertical*1.32,vertical*.68,.1,120);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glScalef(1,1,-1);
    const auto& cabinModel=seat_<0?content.player:team_[seat_];
    if(cabinModel.sizeAware()){
        const auto& mount=cabinModel.cameras[1];
        const float eye=mount.height,fore=mount.forward;
        glRotatef(float((roadHeading(s)+yaw)*180/kPi)-side*(22+cabinModel.mirrorYaw),0,1,0);
        glTranslatef(-x-side*(cabinModel.halfWidth+cabinModel.mirrorX),-eye-(wing?cabinModel.mirrorY-.18f:.1f),
                     wing?fore+.8f-cabinModel.mirrorZ:-cabinModel.halfLength);
    }else if(wing&&cabinModel.mirrors){
        const float recess=side>0?.131f:.055f;
        glRotatef(float((roadHeading(s)+yaw)*180/kPi)-side*(22+cabinModel.mirrorYaw),0,1,0);
        glTranslatef(-x-side*(.926f+cabinModel.mirrorX),-.925f-cabinModel.mirrorY,
                     .681f+recess-cabinModel.mirrorZ);
    }else{
        glRotatef(float((roadHeading(s)+yaw)*180/kPi)-side*22,0,1,0);
        glTranslatef(-x-side*.93f,wing?-.96f:-1.24f,wing?.68f:.36f);
    }
    glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    glBegin(GL_QUADS);
    const float ambient=1-.62f*night;
    for(int i=0;i<20;++i){
        float z=i*4.f,end=z+4,a=trackX(s-z,0,s),b=trackX(s-end,0,s);
        color({.21f,.23f,.27f},ambient);
        quad({a-9,0,z},{a+9,0,z},{b+9,0,end},{b-9,0,end});
        for(int lane=-2;lane<=2;++lane){
            float l=lane*kLaneWidth;
            float t=std::abs(lane)==2?1.f:.42f;
            float u=a+l,v=a+(b-a)*t+l;
            color(trim,ambient);
            if(t==1||i%2==0)quad({u,.014f,z},{u+.11f,.014f,z},{v+.11f,.014f,z+4*t},{v,.014f,z+4*t});
        }
        for(float edge:{-8.75f,8.75f}){
            color({.47f,.53f,.57f},ambient);
            quad({a+edge,.35f,z},{a+edge,.65f,z},{b+edge,.65f,end},{b+edge,.35f,end});
        }
    }
    glEnd();
    lights_=false;beginCars(night);
    for(const auto& c:cars) if(behind(c)) {
        useCar(c.seat);setMotion({},c.lampsOn,c.bright);
        draw(c,s,night,0,c.seat>=0);
    }
    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
    if(texture){
        glBindTexture(GL_TEXTURE_2D,glass_[centerGlass?2:side>0?1:0]);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,left,base,mw,mh);
    }
    glPopAttrib();useCar(oldSeat);setMotion(motion,lamps,bright);
}

void Vehicles::mountCabin(bool cameraFx) const {
    const BodyMotion motion=cameraFx?motion_:BodyMotion{};
    // The procedural interior is authored around the original coupe eye.
    // Move it with the model mount, leaving head bob and look independent.
    const auto& eye=(seat_<0?content.player:team_[seat_]).cameras[1];
    if(eye.height>0)glTranslatef(eye.right+.34f,eye.height-1.14f,-eye.forward-.14f);
    // Rotate around the seat, attenuating head movement relative to the cabin.
    glTranslatef(-.34f,1.14f+motion.lift*.42f,.14f);
    glRotatef(motion.roll*.48f,0,0,1);
    glRotatef(motion.pitch*.57f,1,0,0);
    glTranslatef(.34f,-1.14f,-.14f);
}

// Map the common blade and droplet coordinates onto the current glass plane.
const CarModel& Vehicles::mountGlass(bool cabin,bool cameraFx,Body body) const {
    const auto& model=seat_<0?content.player:team_[seat_];
    const auto& g=model.glass;
    float base=g.base,front=g.front,rise=g.rise,run=g.run,width=g.width;
    // Match cockpit() exactly, including the attenuated body motion.
    (void)cameraFx;
    if(cabin)mountCabin(true);
    else{
        const auto& sh=shapes[nativeShell(model,bodyIndex(body))];
        glScalef(model.halfWidth/.94f,1,model.halfLength/2.22f);
        glTranslatef(0,.41f+motion_.lift,0);
        glRotatef(motion_.roll,0,0,1);
        glRotatef(motion_.pitch,1,0,0);
        glTranslatef(0,-.41f,0);
        base=sh.hood+.04f;front=sh.windshieldBase;
        rise=sh.roof-.03f-base;run=sh.windshieldTop-front;width=sh.cabinWidth*.94f;
        if(model.body){
            base=model.hoodTop>0?model.hoodTop:model.beamHeight+.25f;
            rise=std::max(.28f,(model.bodyHeight>0?model.bodyHeight:sh.roof)-base);
            front=-1.09f;run=.63f;
        }
        base+=rise*.08f;front+=run*.08f;
        rise*=.84f;run*=.84f;
        if(g.exterior){base=g.base;front=g.front;rise=g.rise;run=g.run;width=g.width;}
    }
    float len=std::hypot(rise,run);
    const float matrix[]={width/.70f,0,0,0, 0,rise,run,0, 0,run/len,-rise/len,0, 0,base+.014f,front-.022f,1};
    glMultMatrixf(matrix);
    return model;
}

void Vehicles::cockpit(const Player& player, float night,const std::vector<Car>&,int passenger) const {
    const float yaw=-static_cast<float>((roadHeading(player.s)+player.yaw)*180/kPi);
    const float shade=1-.38f*night;
    glPushMatrix();
    glTranslatef(player.x,0,0);
    glRotatef(yaw,0,1,0);
    mountCabin(true);
    const auto& model=seat_<0?content.player:team_[seat_];
    const Cabin spec=model.cabin==CarModel::Cabin::Touring?Cabin::Touring:
        model.cabin==CarModel::Cabin::Rally?Cabin::Rally:
        model.cabin==CarModel::Cabin::Coupe?Cabin::Coupe:model.body?Cabin::Custom:model.style==CarModel::Style::Kestrel?Cabin::Rally:
        (model.name=="Sable GT"||model.style==CarModel::Style::Arden)?Cabin::Touring:
        model.name=="Rally RS"?Cabin::Rally:Cabin::Coupe;
    const bool touring=spec==Cabin::Touring;
    const bool race=spec==Cabin::Rally||spec==Cabin::Custom;
    const bool arden=model.style==CarModel::Style::Arden;
    const bool kestrel=model.style==CarModel::Style::Kestrel;
    const Steering steering=model.steering!=Steering::Default?model.steering:
        arden?Steering::Classic:touring?Steering::Touring:race&&!kestrel?Steering::Rally:Steering::Sport;
    const Cluster cluster=model.cluster!=Cluster::Default?model.cluster:
        kestrel?Cluster::Digital:race?Cluster::Sport:Cluster::Twin;
    const Color dash=upholstery(model.dash,arden?Color{.103f,.127f,.134f}:
        touring?Color{.17f,.133f,.109f}:race?Color{.102f,.110f,.120f}:Color{.116f,.146f,.175f},shade);
    const Color leather=upholstery(model.upholstery,arden?Color{.28f,.202f,.128f}:
        touring?Color{.178f,.104f,.067f}:kestrel?Color{.175f,.052f,.043f}:Color{.072f,.092f,.115f},shade);
    const Color grip=model.wheel<=0xffffff?upholstery(model.wheel,rubber,shade):
        race?upholstery(0x1000000,Color{.090f,.093f,.096f},shade):leather;
    const Color satin=touring?Color{.56f*shade,.47f*shade,.38f*shade}:Color{.36f*shade,.42f*shade,.48f*shade};
    const Color shadow{.026f,.036f,.046f};
    const Color paint=seat_<0&&playerPaint_>=kPaintCount&&playerPaint_-kPaintCount<int(content.palette.size())?
        rgbColor(content.palette[playerPaint_-kPaintCount].rgb):paintColors[paintIndex(playerPaint_)];
    const Color accent=model.trim<=0xffffff?rgbColor(model.trim):arden?Color{.72f,.89f,1.f}:
        kestrel?Color{1,.26f,.17f}:touring?Color{1,.78f,.47f}:spec==Cabin::Rally?Color{1,.42f,.16f}:
        spec==Cabin::Custom?Color{.36f+.62f*paint.r,.36f+.62f*paint.g,.36f+.62f*paint.b}:Color{.28f,.90f,.79f};
    const Color thread=model.stitch<=0xffffff?rgbColor(model.stitch):accent;
    const Color light=model.ambient<=0xffffff?rgbColor(model.ambient):accent;
    const Color display=backlight(model.instruments,accent);
    if(model.shell){
    // Continuous firewall, footwell, lower dash, transmission tunnel and roof.
    box(-.86f,.08f,-1.12f,.86f,.765f,-.69f,leather);
    box(-.87f,.06f,-1.09f,.87f,.18f,.69f,shadow);
    box(-.84f,.70f,-1.102f,.84f,.79f,-.634f,dash);
    box(-.84f,.788f,-1.102f,-.526f,.835f,-.634f,dash);
    box(-.154f,.788f,-1.102f,.84f,.835f,-.634f,dash);
    box(-.83f,.718f,-.64f,.83f,.765f,-.625f,leather);
    box(-.83f,.757f,-.63f,.83f,.766f,-.621f,satin);
    glBegin(GL_QUADS);
    color(satin,1.4f);vert({-.83f,.766f,-.620f});vert({.83f,.766f,-.620f});
    color(satin,.49f);vert({.83f,.757f,-.620f});vert({-.83f,.757f,-.620f});
    if(model.ambient<=0xffffff&&model.ambient!=0){
        color(leather,.91f);vert({-.83f,.733f,-.623f});vert({.83f,.733f,-.623f});
        color(light,.18f+.17f*night);vert({.83f,.750f,-.623f});vert({-.83f,.750f,-.623f});
    }
    color(light,touring?.52f:.72f);
    quad({-.83f,.750f,-.620f},{.83f,.750f,-.620f},{.83f,.753f,-.620f},{-.83f,.753f,-.620f});
    // Upholstery piping and contrasting topstitch under the instrument brow.
    for(int i=0;i<92;++i){
        float x=-.828f+i*.018f;
        color(thread,.44f*shade);
        quad({x,.729f,-.623f},{x+.011f,.729f,-.623f},{x+.011f,.731f,-.623f},{x,.731f,-.623f});
    }
    glEnd();
    box(-.15f,.16f,-.84f,.19f,.71f,-.52f,aero);
    box(-.14f,.16f,-.65f,.18f,.45f,.65f,leather);
    box(-.77f,1.357f,-.202f,.77f,1.41f,.73f,leather);
    box(-.74f,1.316f,-.239f,.74f,1.37f,-.14f,dash);
    // Stop the cowl at the instrument housing. A single full-width surface
    // here crosses the dials in front of their glass, masking the lower scale.
    glBegin(GL_QUADS);
    auto shelf=[&](float left,float right){
        color(dash,1.13f);vert({left,.834f,-.69f});vert({right,.834f,-.69f});
        color(dash,.83f);vert({right,.854f,-1.09f});vert({left,.854f,-1.09f});
    };
    shelf(-.81f,-.526f);
    shelf(-.154f,.81f);
    glEnd();
    for(float x:{-.55f,-.15f,.25f})for(int j=0;j<3;++j)
        box(x,.851f,-1.018f+j*.016f,x+.28f,.855f,-1.009f+j*.016f,shadow);
    }
    for(float side:{-1.f,1.f}) {
        glPushMatrix();
        glScalef(side,1,1);
        // Door trim meets the cowl. Extend behind the eye even on ultrawide monitors.
        box(.797f,.10f,-1.10f,.89f,.85f,.77f,leather);
        box(.766f,.795f,-1.08f,.88f,.863f,.75f,dash);
        box(.764f,.749f,-.81f,.80f,.758f,.66f,satin);
        box(.763f,.739f,-.81f,.80f,.743f,.66f,light);
        box(touring?.682f:.711f,.521f,-.56f,.80f,.60f,.45f,touring?leather:dash);
        if(race)box(.735f,.582f,-.425f,.765f,.672f,-.398f,accent);
        if(touring)box(.748f,.704f,-.76f,.80f,.736f,.66f,leather);
        box(.754f,.652f,-.52f,.80f,.697f,-.32f,shadow);
        box(.741f,.669f,-.50f,.76f,.690f,-.344f,satin);
        box(.654f,1.297f,-.267f,.77f,1.37f,.69f,dash);
        glBegin(GL_QUADS);
        if(model.pillarsVisible){
        // Matching boxed A-pillars. A shallow return along the inner edge
        // keeps the passenger pillar solid even when seen almost edge-on.
        const V a{.711f,.823f,-1.088f},b{.807f,.823f,-1.058f};
        const V c{.724f,1.346f,-.212f},d{.655f,1.346f,-.235f};
        const V aa{.715f,.827f,-1.014f},bb{.797f,.828f,-.983f};
        const V cc{.728f,1.342f,-.148f},dd{.66f,1.345f,-.172f};
        color(shadow);quad(a,b,c,d);quad(b,bb,cc,c);
        color(dash,1.28f);vert(aa);
        color(dash,.83f);vert(bb);vert(cc);
        color(dash,1.28f);vert(dd);
        color(dash,.84f);quad(a,aa,dd,d);
        color(rubber);quad(a,d,{.647f,1.345f,-.235f},{.703f,.823f,-1.088f});
        color(satin,.50f);quad(aa,blend(aa,bb,.034f),blend(dd,cc,.034f),dd);
        color(leather);quad({.676f,.82f,-1.067f},{.805f,.83f,-1.06f},
                           {.80f,.87f,-.64f},{.707f,.86f,-.97f});
        }
        // Padded brow and recessed dark seal across the top of the glass.
        color(dash,.89f);quad({0,1.316f,-.257f},{.671f,1.307f,-.251f},
                              {.693f,1.35f,-.14f},{0,1.35f,-.14f});
        color(shadow);quad({0,1.306f,-.265f},{.671f,1.297f,-.26f},
                           {.671f,1.308f,-.25f},{0,1.317f,-.256f});
        if(model.hoodVisible){
        color(paint,shade*.91f);
        quad({0,.78f,-1.f},{.848f,.78f,-1.f},{.8f,.671f,-2.18f},{0,.671f,-2.18f});
        color(paint,1.23f*shade);
        quad({.25f,.79f,-1.f},{.283f,.79f,-1.f},{.39f,.7f,-1.96f},{.361f,.7f,-1.96f});
        }
        glEnd();
        if(!model.wingVisible){glPopMatrix();continue;}
        // Painted mirror housing and inset glass with a horizon reflection.
        glTranslatef(0,0,side>0?-.131f:-.055f);
        if(model.mirrors)cockpitMod::mirrorMount(model);
        else if(touring||race){
            glTranslatef(.91f,.925f,-.715f);
            glScalef(touring?1.08f:.96f,touring?1.10f:.92f,1);
            glTranslatef(-.91f,-.925f,.715f);
        }
        if(!model.mirrors)box(.756f,.835f,-.773f,.928f,.885f,-.701f,rubber);
        box(.84f,.887f,-.755f,1.006f,.964f,-.725f,paint);
        mirror(side,glass_[side>0?1:0],night,model.mirrors);
        glPopMatrix();
    }
    if(model.clusterVisible){
    // Brow, two backlit instruments, digital speed, gear and tachometer band.
    box(-.544f,.77f,-1.105f,-.136f,.918f,-.753f,leather);
    box(-.531f,.80f,-.759f,-.149f,.923f,-.747f,shadow);
    box(-.542f,.919f,-.96f,-.138f,.94f,-.706f,dash);
    instruments(player,cluster,display,satin);
    }
    dashAccessory(model.accessory,player,display,paint);
    const unsigned partTrim=model.trim<=0xffffff?model.trim:0x99a8b5;
    for(const auto& item:model.dashItems){
        // Anchor to the sloping shelf and fill the gap below a raised mount.
        glPushMatrix();
        glTranslatef(item.x,.834f+(-.69f-item.z)*.05f,item.z);
        glRotatef(item.angle,0,1,0);
        glScalef(item.scale,1,item.scale);
        const float half=item.kind==CarModel::DashItem::Kind::Gauge?.034f:.055f;
        const float depth=item.kind==CarModel::DashItem::Kind::Sticker?.014f:.033f;
        box(-half,-.006f,-depth,half,item.y+.006f,depth,rubber);
        glTranslatef(0,item.y+.006f,0);glScalef(1,item.scale,1);
        switch(item.kind){
            case CarModel::DashItem::Kind::Prop:cabinPart(item.mesh,item.color,partTrim,shade);break;
            case CarModel::DashItem::Kind::Gauge:cockpitMod::pod(item,player);break;
            case CarModel::DashItem::Kind::Sticker:cockpitMod::plaque(item,shade);break;
        }
        glPopMatrix();
    }
    if(model.consoleVisible){
    glBegin(GL_QUADS);
    color(satin,.72f);vert({-.535f,.940f,-.705f});vert({-.145f,.940f,-.705f});
    color(dash);vert({-.145f,.935f,-.705f});vert({-.535f,.935f,-.705f});
    glEnd();
    // Recessed horizontal vents, console with a hazard switch and climate knobs.
    for(float x:{-.72f,-.112f,.029f,.59f}) {
        box(x,.769f,-.646f,x+.129f,.828f,-.618f,satin);
        box(x+.004f,.773f,-.621f,x+.125f,.824f,-.614f,shadow);
        for(int n=0;n<4;++n) {
            const float y=.78f+.011f*n;
            box(x+.008f,y,-.615f,x+.12f,y+.004f,-.607f,dash);
        }
        box(x+.047f,.798f,-.611f,x+.081f,.807f,-.603f,satin);
    }
    box(-.129f,.50f,-.638f,.17f,.742f,-.506f,leather);
    box(-.108f,.598f,-.515f,.149f,.718f,-.50f,shadow);
    for(int i=0;i<7;++i) {
        float x=-.097f+i*.034f;
        box(x,.644f,-.504f,x+.028f,.664f,-.496f,i==3?Color{.82f,.21f,.15f}:dash);
        box(x,.693f,-.504f,x+.023f,.696f,-.496f,i<4?accent:satin);
    }
    for(float x:{-.064f,.02f,.104f}) {
        glBegin(GL_QUAD_STRIP);
        for(int n=0;n<=24;++n) {
            const float t=static_cast<float>(n*kPi/12);
            const float dx=std::sin(t),dy=std::cos(t);
            color(satin,1+.4f*dy); vert({x+dx*.033f,.559f+dy*.033f,-.494f});
            color(shadow); vert({x+dx*.026f,.559f+dy*.026f,-.482f});
        }
        glEnd();
        box(x-.002f,.57f,-.508f,x+.002f,.585f,-.48f,accent);
    }
    box(-.391f,.626f,-.79f,-.289f,.805f,-.415f,leather);
    }
    if(model.shifter&&!model.hideLever)cockpitMod::gearLever(model,player,leather,satin,thread);
    cockpitMod::pedals(model,player,satin,[&](const Mesh& part){cabinPart(part,0xaaaaaa,partTrim,shade);});
    if(passenger){
        glPushMatrix();glTranslatef(.37f,.37f,-.19f);
        if(model.passengerMesh)cabinPart(model.passengerMesh,0x678fa1,partTrim,shade);
        else cockpitMod::passenger(passenger==2,leather);
        glPopMatrix();
    }
    if(model.wheelVisible&&model.steeringMesh){
        glPushMatrix();
        steeringAxis(player.steer);
        cockpitMod::shaft(-.081f,-.014f,.056f,rubber);
        cockpitMod::shaft(-.022f,.005f,.036f,satin);
        const unsigned wheelColor=model.wheel<=0xffffff?model.wheel:0x222a32;
        cabinPart(model.steeringMesh,wheelColor,partTrim,shade);
        glPopMatrix();
    }else if(model.wheelVisible)wheelRim(player.steer,steering,thread,grip,shade);
    for(const auto& o:model.cabinObjects){
        glPushMatrix();glTranslatef(o.x,o.y,o.z);
        glRotatef(o.yaw,0,1,0);glRotatef(o.pitch,1,0,0);glRotatef(o.roll,0,0,1);
        if(o.motion==1)glRotatef(-32*player.handTravel,1,0,0);
        if(o.motion==2){
            int slot=std::clamp(player.gear,1,6)-1;
            glRotatef(slot%2?6.f:-6.f,1,0,0);
            glRotatef((1-slot/2)*5.f,0,0,1);
        }
        glScalef(o.scale,o.scale,o.scale);cabinPart(o.mesh,o.tint,partTrim,shade);glPopMatrix();
    }
    for(const auto& panel:model.panels){
        glPushMatrix();glTranslatef(panel.x,panel.y,panel.z);glRotatef(panel.yaw,0,1,0);
        glScalef(panel.scale,panel.scale,panel.scale);
        box(-.116f,-.043f,-.01f,.116f,.043f,0,rubber);
        box(-.11f,-.037f,0,.11f,.037f,.002f,shadow);
        auto text=panel.source;
        if(text=="@SERVICE")text=servicePanel(model.liveryKey);
        else if(text=="SPEED")text=std::to_string(int(std::abs(player.speed)*3.6f+.5f))+" KMH";
        else if(text=="RPM")text=std::to_string(int(player.rpm))+" RPM";
        else if(text=="GEAR")text=player.gear<0?"R":player.gear?std::to_string(player.gear):"N";
        else if(text=="LOAD")text="LOAD "+std::to_string(int(player.load*100));
        cockpitMod::label(text,.19f,.044f,.003f,rgbColor(panel.ink));
        glPopMatrix();
    }
    if(model.physicalMirror&&glass_[2]){
        box(-.14f,1.19f,-.51f,.14f,1.274f,-.48f,rubber);
        box(-.012f,1.27f,-.51f,.012f,1.33f,-.49f,rubber);
        glPushAttrib(GL_ENABLE_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,glass_[2]);glColor3f(1,1,1);
        glBegin(GL_QUADS);
        glTexCoord2f(0,.24f);vert({-.133f,1.197f,-.479f});
        glTexCoord2f(1,.24f);vert({.133f,1.197f,-.479f});
        glTexCoord2f(1,.76f);vert({.133f,1.267f,-.479f});
        glTexCoord2f(0,.76f);vert({-.133f,1.267f,-.479f});
        glEnd();glPopAttrib();
    }
    if(model.tintAlpha>0)cockpitMod::tint(model);
    glPopMatrix();
}

} // namespace median
