#pragma once
#include "Content.h"
#include "VehicleShapes.h"
#include "Paths.h"
#include <SDL3/SDL_opengl.h>
#include <stb_image.h>
#include <fstream>
#include <sstream>
#include <locale>
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace median::wrap {
namespace fs=std::filesystem;
constexpr size_t maxFile=16u<<20,maxPixels=8u<<20;
inline void check(bool ok){if(!ok)throw std::runtime_error("Invalid livery, wrong car or image limit exceeded.");}
inline std::string key(const CarModel& m){
    return m.liveryKey.empty()?"stock-"+std::to_string(int(m.style)):m.liveryKey;
}
inline fs::path path(const std::string& id){static const auto root=dataRoot()/"Liveries";return root/(id+".rvlivery");}
struct Artwork {
    std::string png;
    int w=0,h=0;
    GLuint texture=0;
    ~Artwork(){if(texture)glDeleteTextures(1,&texture);}
    std::vector<unsigned char> coverage;
    void upload(bool picking=false){
        if(texture)return;
        int n;
        std::unique_ptr<unsigned char,decltype(&stbi_image_free)> rgba(
            stbi_load_from_memory((const unsigned char*)png.data(),int(png.size()),&w,&h,&n,4),stbi_image_free);
        if(!rgba)throw std::runtime_error("Cannot decode this PNG. Re-export it as an RGBA PNG.");
        if(picking){
            coverage.resize((w*h+7)/8);
            for(int i=0;i<w*h;i++)if(rgba.get()[i*4+3])coverage[i/8]|=1u<<(i%8);
        }
        GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812D);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.get());
        GLint allocated=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&allocated);
        glBindTexture(GL_TEXTURE_2D,previous);
        if(!texture||allocated!=w){
            glDeleteTextures(1,&texture);texture=0;
            throw std::runtime_error("Texture allocation failed. Try a smaller PNG.");
        }
    }
};
struct Layer {
    int side=0;
    float x=0,y=.55f,width=1,angle=0;
    std::shared_ptr<Artwork> art;
    float opacity=1;
    bool mirror=false,hidden=false,locked=false; // Editing lock is session-local.
};
using Layers=std::vector<Layer>;
inline void add(Layers& layers,Layer layer,std::string png){
    size_t bytes=png.size(),pixels=0;
    for(auto& l:layers){bytes+=l.art->png.size();pixels+=l.art->w*l.art->h;}
    check(layers.size()<10&&bytes<=maxFile-4096&&png.size()>=33&&png.compare(0,8,"\x89PNG\r\n\x1a\n")==0);
    auto a=std::make_shared<Artwork>();
    int n;
    check(stbi_info_from_memory((const unsigned char*)png.data(),int(png.size()),&a->w,&a->h,&n)
        &&a->w>0&&a->h>0&&a->w<=2048&&a->h<=2048&&pixels+a->w*a->h<=maxPixels);
    a->png=std::move(png);
    layer.art=a;
    layers.push_back(layer);
}
inline std::string pack(const std::string& id,const Layers& layers){
    std::ostringstream out;out.imbue(std::locale::classic());out.precision(9);
    bool extended=std::any_of(layers.begin(),layers.end(),[](const Layer& l){return l.opacity!=1||l.mirror||l.hidden;});
    out<<(extended?"RVL3.1 ":"RVL3 ")<<id<<" "<<layers.size()<<"\n";
    for(auto& l:layers){
        out<<l.side<<" "<<l.x<<" "<<l.y<<" "<<l.width<<" "<<l.angle<<" ";
        if(extended)out<<l.opacity<<" "<<int(l.mirror)<<" "<<int(l.hidden)<<" ";
        out<<l.art->png.size()<<"\n"<<l.art->png;
    }
    check(out.tellp()<=std::streamoff(maxFile));
    return out.str();
}
inline Layers unpack(const std::string& id,const std::string& bytes){
    check(bytes.size()<=maxFile);
    std::istringstream in(bytes);in.imbue(std::locale::classic());
    std::string magic,target;int count;
    check((in>>magic>>target>>count)&&(magic=="RVL3"||magic=="RVL3.1")&&count>=0&&count<=10&&in.get()=='\n');
    if(target!=id)throw std::runtime_error("This design belongs to another model or OBJ revision. Select the matching car first.");
    Layers result;
    for(int i=0;i<count;i++){
        Layer l;size_t n;
        check(bool(in>>l.side>>l.x>>l.y>>l.width>>l.angle));
        if(magic=="RVL3.1")check((in>>l.opacity>>l.mirror>>l.hidden)&&l.opacity>=0&&l.opacity<=1);
        check((in>>n)&&n<=bytes.size()&&in.get()=='\n'
            &&l.side>=0&&l.side<5&&std::abs(l.x)<=6&&std::abs(l.y)<=6&&l.width>=.05f&&l.width<=12&&std::abs(l.angle)<=180);
        std::string png(n,0);check(bool(in.read(png.data(),n)));
        add(result,l,std::move(png));
    }
    check(in.peek()==EOF);
    return result;
}
// Each painted triangle belongs to one projector. OBJ winding varies by author.
inline int panel(const Triangle& t){
    const auto a=t.v[0],b=t.v[1],c=t.v[2];
    Vertex u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
    float x=std::abs(u.y*v.z-u.z*v.y),y=std::abs(u.z*v.x-u.x*v.z),z=std::abs(u.x*v.y-u.y*v.x);
    if(y>=x&&y>=z)return a.y+b.y+c.y<1.f?-1:2;
    if(x>=z)return a.x+b.x+c.x<0?0:1;
    return a.z+b.z+c.z<0?3:4;
}
inline Vertex project(Vertex p,int side){
    switch(side){
    case 0:return {p.z,p.y,-p.x};
    case 1:return {-p.z,p.y,p.x};
    case 2:return {p.x,-p.z,p.y};
    case 3:return {-p.x,p.y,-p.z};
    default:return {p.x,p.y,p.z};
    }
}
inline void surface(const std::vector<Triangle>& mesh,const Layer& l){
    float r=l.angle*.01745329252f,c=std::cos(r),s=std::sin(r),h=l.width*l.art->h/l.art->w;
    glBegin(GL_TRIANGLES);
    for(auto& t:mesh)if(t.rgb==0x1000000&&panel(t)==l.side){
        for(auto v:t.v){
            auto q=project(v,l.side);
            float x=q.x-l.x,y=q.y-l.y;
            glTexCoord2f(.5f+(l.mirror?-1:1)*(c*x+s*y)/l.width,.5f+(s*x-c*y)/h);
            glVertex3f(v.x,v.y,v.z);
        }
    }
    glEnd();
}
// The editor reuses projected vertices while the artwork changes. The game
// bakes its finished designs once, so it needs no extra projection lists.
inline unsigned compilePanels(const std::vector<Triangle>& mesh){
    unsigned base=glGenLists(5);
    if(base)for(int side=0;side<5;side++){
        glNewList(base+side,GL_COMPILE);glBegin(GL_TRIANGLES);
        for(auto& t:mesh)if(t.rgb==0x1000000&&panel(t)==side)for(auto p:t.v){
            auto q=project(p,side);
            glTexCoord2f(q.x,q.y);glVertex3f(p.x,p.y,p.z);
        }
        glEnd();glEndList();
    }
    return base;
}
inline void overlay(const Layers& layers,const std::vector<Triangle>& mesh,unsigned panels=0){
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    GLfloat previous[16];
    if(panels){glMatrixMode(GL_TEXTURE);glGetFloatv(GL_TEXTURE_MATRIX,previous);}
    glDisable(GL_LIGHTING);glDisable(GL_TEXTURE_GEN_S);glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);glDepthFunc(GL_LEQUAL);glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1,-1);glColor4f(1,1,1,1);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    for(auto& l:layers){
        if(l.hidden||l.opacity<=0)continue;
        glColor4f(1,1,1,l.opacity);
        glBindTexture(GL_TEXTURE_2D,l.art->texture);
        if(!panels){surface(mesh,l);continue;}
        glLoadIdentity();
        glTranslatef(.5f,.5f,0);
        glScalef((l.mirror?-1.f:1.f)/l.width,-float(l.art->w)/(l.width*l.art->h),1);
        glRotatef(-l.angle,0,0,1);glTranslatef(-l.x,-l.y,0);
        glCallList(panels+l.side);
    }
    if(panels)glLoadMatrixf(previous);
    glPopAttrib();
}
#include "StockPaint.inl"
inline Mesh geometry(const CarModel& model){return model.body?model.body:stockPaint(int(model.style));}
}
