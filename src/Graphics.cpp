#include "World.h"
#include <sstream>
#include <locale>
#include <iomanip>
#include "Vehicles.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace median {
namespace {
#include "GraphicsShaders.inl"

#define GRAPHICS_API(F) \
 F(CREATESHADER,CreateShader) F(SHADERSOURCE,ShaderSource) F(COMPILESHADER,CompileShader) \
 F(GETSHADERIV,GetShaderiv) F(GETSHADERINFOLOG,GetShaderInfoLog) F(DELETESHADER,DeleteShader) \
 F(CREATEPROGRAM,CreateProgram) F(ATTACHSHADER,AttachShader) F(LINKPROGRAM,LinkProgram) \
 F(GETPROGRAMIV,GetProgramiv) F(GETPROGRAMINFOLOG,GetProgramInfoLog) F(DELETEPROGRAM,DeleteProgram) \
 F(USEPROGRAM,UseProgram) F(GETUNIFORMLOCATION,GetUniformLocation) F(UNIFORM4F,Uniform4f) \
 F(UNIFORM1I,Uniform1i) F(UNIFORM4FV,Uniform4fv) F(ACTIVETEXTURE,ActiveTexture) \
 F(GENFRAMEBUFFERS,GenFramebuffers) F(BINDFRAMEBUFFER,BindFramebuffer) \
 F(FRAMEBUFFERTEXTURE2D,FramebufferTexture2D) F(CHECKFRAMEBUFFERSTATUS,CheckFramebufferStatus) \
 F(DELETEFRAMEBUFFERS,DeleteFramebuffers) F(BLITFRAMEBUFFER,BlitFramebuffer)

struct Api {
#define FIELD(type,name) PFNGL##type##PROC name{};
    GRAPHICS_API(FIELD)
#undef FIELD
    bool load(){
        if(std::getenv("REVLINE_LEGACY_GL"))return false;
        int version=0;
        const auto* v=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if(v)version=std::atoi(v);
        if(version<3&&!SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object"))return false;
#define LOAD(type,name) name=reinterpret_cast<PFNGL##type##PROC>(SDL_GL_GetProcAddress("gl" #name));if(!name)return false;
        GRAPHICS_API(LOAD)
#undef LOAD
#undef GRAPHICS_API
        GLint units=0;
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
        return units>=5;
    }
    GLuint shader(GLenum type,const char* src){
        GLuint id=CreateShader(type);
        if(!id)return 0;
        const char* parts[]={common,src};
        if(type==GL_FRAGMENT_SHADER)ShaderSource(id,2,parts,nullptr);
        else ShaderSource(id,1,&src,nullptr);
        CompileShader(id);
        GLint ok=0; GetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(ok)return id;
        char log[1024]{};GetShaderInfoLog(id,sizeof(log),nullptr,log);
        SDL_Log("Graphics shader: %s",log);
        DeleteShader(id);
        return 0;
    }
    void texture(int unit,GLuint id){
        ActiveTexture(GL_TEXTURE0+unit);
        glBindTexture(GL_TEXTURE_2D,id);
    }
};

struct Program {
    GLuint id{};
    GLint texel=-1,weather=-1,flags=-1,sun=-1,lamps=-1;
    bool load(Api& gl,const char* frag,const char* vert=screenVertex){
        const GLuint vs=gl.shader(GL_VERTEX_SHADER,vert),fs=gl.shader(GL_FRAGMENT_SHADER,frag);
        if(vs&&fs)id=gl.CreateProgram();
        if(id){
            gl.AttachShader(id,vs);gl.AttachShader(id,fs);gl.LinkProgram(id);
        }
        if(vs)gl.DeleteShader(vs);
        if(fs)gl.DeleteShader(fs);
        if(!id)return false;
        GLint ok=0;gl.GetProgramiv(id,GL_LINK_STATUS,&ok);
        if(!ok){
            char log[1024]{};gl.GetProgramInfoLog(id,sizeof(log),nullptr,log);
            SDL_Log("Graphics link: %s",log);
            gl.DeleteProgram(id);id=0;return false;
        }
        gl.UseProgram(id);
        int i=0;
        for(const char* name:{"image","second","third","fogMap","zMap"})
            gl.Uniform1i(gl.GetUniformLocation(id,name),i++);
        texel=gl.GetUniformLocation(id,"texel");
        weather=gl.GetUniformLocation(id,"weather");
        flags=gl.GetUniformLocation(id,"flags");
        sun=gl.GetUniformLocation(id,"sun");
        lamps=gl.GetUniformLocation(id,"lamps[0]");
        gl.UseProgram(0);
        return true;
    }
};
struct Target {
    GLuint fbo{},rgb{},depth{};
    int w{},h{};
    void clear(Api& gl){
        if(fbo)gl.DeleteFramebuffers(1,&fbo);
        if(rgb)glDeleteTextures(1,&rgb);
        if(depth)glDeleteTextures(1,&depth);
        *this={};
    }
    bool alloc(Api& gl,int width,int height,bool withDepth=false,bool packed=false,bool hdr=false){
        if(fbo)return true;
        w=width;h=height;
        gl.GenFramebuffers(1,&fbo);
        if(!fbo)return false;
        gl.BindFramebuffer(GL_FRAMEBUFFER,fbo);
        auto attach=[&](GLuint& tex,GLenum attachment,GLint internal,GLenum format,GLenum type,GLint filter){
            glGenTextures(1,&tex);
            glBindTexture(GL_TEXTURE_2D,tex);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,internal,w,h,0,format,type,nullptr);
            gl.FramebufferTexture2D(GL_FRAMEBUFFER,attachment,GL_TEXTURE_2D,tex,0);
        };
        attach(rgb,GL_COLOR_ATTACHMENT0,hdr?GL_RGBA16F:GL_RGBA8,GL_RGBA,GL_UNSIGNED_BYTE,GL_LINEAR);
        if(withDepth){
            if(packed)attach(depth,GL_DEPTH_STENCIL_ATTACHMENT,GL_DEPTH24_STENCIL8,GL_DEPTH_STENCIL,GL_UNSIGNED_INT_24_8,GL_NEAREST);
            else attach(depth,GL_DEPTH_ATTACHMENT,GL_DEPTH_COMPONENT24,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,GL_NEAREST);
        }
        const bool ok=gl.CheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        gl.BindFramebuffer(GL_FRAMEBUFFER,0);
        if(!ok)clear(gl);
        return ok;
    }
};
struct Buffers{
    Target scene,mirror,bright,small,temp,wide,mist;
    int width{},height{};
    unsigned stamp{};
    void clear(Api& gl){
        for(auto t:{&scene,&mirror,&bright,&small,&temp,&wide,&mist})t->clear(gl);
        *this={};
    }
};

// The game's compatibility renderer draws to the back buffer. Restore the
// viewport, scissor, depth write mask and texture units, including on failure.
struct Guard {
    Api& gl;
    explicit Guard(Api& g):gl(g){
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glDisable(GL_SCISSOR_TEST);
        gl.ActiveTexture(GL_TEXTURE0);
    }
    ~Guard(){
        gl.UseProgram(0);
        gl.BindFramebuffer(GL_FRAMEBUFFER,0);
        gl.ActiveTexture(GL_TEXTURE0);
        glPopAttrib();
    }
};
void quad(){
    glBegin(GL_QUADS);
    glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);
    glEnd();
}
}

// Emit only engine-owned expressions. Package text never reaches a driver.
static std::string gradeShader(const RenderMod& fx){
    std::string source=composite;
    auto begin=source.find("// RV_BEGIN_GRADE"),end=source.find("// RV_END_GRADE");
    if(begin==source.npos||end==source.npos||begin>end)return {};
    std::ostringstream code;
    code.imbue(std::locale::classic());
    code<<std::fixed<<std::setprecision(6);
    for(auto& op:fx.grade){
        if(op.name=="exposure")code<<"c*="<<op.value<<";";
        if(op.name=="contrast")code<<"c=(c-vec3(.18))*"<<op.value<<"+vec3(.18);";
        if(op.name=="saturation")code<<"c=mix(vec3(dot(c,vec3(.2126,.7152,.0722))),c,"<<op.value<<");";
        if(op.name=="warmth")code<<"c*=vec3(1.,1.,1.)+vec3(1.,0.,-1.)*"<<op.value<<";";
        if(op.name=="night")code<<"c*=1.+weather.x*"<<op.value<<";";
        if(op.name=="rain")code<<"c*=1.+weather.y*"<<op.value<<";";
        code<<"c=clamp(c,0.,1.);\n";
    }
    source.replace(fx.replace?begin:end,fx.replace?end-begin:0,code.str());
    return source;
}

struct Graphics::Backend {
    Api gl;
    Program highlights,filter,volume,combine,road;
    bool enabled{},packed{},depthOK{},copyDepth{};
    unsigned stamp{};
    Buffers* active{};
    std::array<Buffers,4> pool;
    Backend(){
        if(!gl.load())return;
        GLint depth=0,stencil=0;
        glGetIntegerv(GL_DEPTH_BITS,&depth);glGetIntegerv(GL_STENCIL_BITS,&stencil);
        GLint samples=0;glGetIntegerv(GL_SAMPLES,&samples);
        SDL_Log("Graphics framebuffer depth %d stencil %d samples %d",depth,stencil,samples);
        depthOK=depth==24||(samples<=1&&depth>=16);
        copyDepth=depth!=24;
        packed=stencil==8&&depth==24;
        const auto& fx=content.render;
        if(!fx.warning.empty())SDL_Log("%s",fx.warning.c_str());
        if(!fx.grade.empty()){
            const auto shader=gradeShader(fx);
            enabled=!shader.empty()&&combine.load(gl,shader.c_str());
            SDL_Log("Grade hook %s: %s",fx.owner.c_str(),enabled?"active":"compile failed, using stock shader");
        }
        if(!enabled)enabled=combine.load(gl,composite);
        highlights.load(gl,extract);filter.load(gl,blur);
        if(depthOK)volume.load(gl,scatter);
        road.load(gl,roadFrag,roadVertex);
    }
    void release(){
        for(auto& b:pool)b.clear(gl);
        for(auto p:{&highlights,&filter,&volume,&combine,&road})if(p->id)gl.DeleteProgram(p->id);
    }
    int seats{};
    unsigned layout{};
    void choose(int w,int h,int count,unsigned mode){
        // Three players can have different sized tiles in the same frame.
        // Keep those targets warm, but discard them on layout or quality changes.
        if(seats!=count||layout!=mode){
            for(auto& b:pool)b.clear(gl);
            seats=count;layout=mode;
        }
        // Odd-sized split layouts may alternate between four tile dimensions.
        // Discard targets on real resolution changes instead of caching multiple 4K frames.
        Buffers* slot=&pool.front();
        for(auto& b:pool){
            if(b.width==w&&b.height==h){slot=&b;break;}
            if(seats!=3&&b.width&&(std::abs(b.width-w)>1||std::abs(b.height-h)>1))b.clear(gl);
            if(b.stamp<slot->stamp)slot=&b;
        }
        if(slot->width!=w||slot->height!=h){
            slot->clear(gl);slot->width=w;slot->height=h;
        }
        slot->stamp=++stamp;active=slot;
    }
};
Graphics::Graphics()=default;
Graphics::~Graphics()=default;
void Graphics::release(){
    if(gpu)gpu->release();
    gpu.reset();stats={};
}
void Graphics::begin(const RoadView& v,int w,int h){
    stats={};stats.w=w;stats.h=h;
    if(!(v.effect(0)||v.effect(1)||v.effect(2)||v.effect(3))){
        if(gpu)release();
        return;
    }
    if(!gpu)gpu=std::make_unique<Backend>();
    if(!gpu->enabled)return;
    // Bound optional render-target memory on unusually large custom modes.
    if(w<16||h<16||static_cast<long long>(w)*h>1024*1024*10){gpu->active=nullptr;return;}
    gpu->choose(w,h,v.seats,(unsigned(v.quality)<<6)|v.disabledEffects);
}

void WorldRenderer::reflect(const RoadView& v,const std::vector<Car>& cars,Vehicles& vehicles,int viewerSeat){
    auto* g=graphics.gpu.get();
    const bool studio=v.garage&&content.studioMesh&&content.floorMirror>0;
    if(!v.effect(3)||(!studio&&rain_<.11f)||!g||!g->active||!g->road.id)return;
    auto& gl=g->gl;
    auto& b=*g->active;
    Guard restore(gl);
    auto& t=b.mirror;
    int divisor=v.seats>=3?3:2;
    while(b.width/divisor>1280||b.height/divisor>720)++divisor;
    if(!t.alloc(gl,b.width/divisor,b.height/divisor,true))return;
    gl.BindFramebuffer(GL_FRAMEBUFFER,t.fbo);
    glViewport(0,0,t.w,t.h);
    if(studio)glClearColor(0,0,0,0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glScalef(1,-1,1);
    if(!studio){
        glPushMatrix();
        glTranslatef(eyeOffsetX(),-eyeY_,eyeOffsetZ());
        drawSky(v);
        glPopMatrix();
        glEnable(GL_FOG);
    }else glDisable(GL_FOG);
    // Reflect the world, clipping everything at/below the pavement, including
    // projected shadows. Positive height in the original world is visible here.
    const GLdouble plane[]={0,1,0,-.035};
    glClipPlane(GL_CLIP_PLANE0,plane);
    glEnable(GL_CLIP_PLANE0);
    glFogf(GL_FOG_START,38.f);
    glFogf(GL_FOG_END,182.f);
    if(!studio){
        drawLandmarks(v.s,v.s,188,v.quality);
        drawLightPools(v.s,v.s,164,2);
    }
    // Reuse the frame's interpolated sample. A cheaper geometry path avoids
    // recursively shading wet receivers inside the reflection texture.
    vehicles.beginCars(night_);
    for(const auto& c:cars){
        if(c.s<v.s-4||c.s>v.s+147||(viewerSeat>=0&&c.seat==viewerSeat))continue;
        if(!studio&&!visible(c.s,c.x,-1.f,c.halfLength+1.6f))continue;
        if(c.seat>=0)vehicles.useCar(c.seat);
        vehicles.draw(c,v.s,night_,0,studio||c.seat>=0);
        ++graphics.stats.reflectedCars;
    }
    if(viewerSeat>=0)vehicles.useCar(viewerSeat);
    glDisable(GL_CLIP_PLANE0);
    glPopMatrix();
    gl.BindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(v.viewportX,v.viewportY,b.width,b.height);
    glDisable(GL_FOG);
    glDepthMask(GL_FALSE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    gl.texture(1,ultra.noise?ultra.noise:asphalt_);
    gl.texture(0,t.rgb);
    gl.UseProgram(g->road.id);
    gl.Uniform4f(g->road.texel,float(v.viewportX),float(v.viewportY),1.f/b.width,1.f/b.height);
    if(studio){
        gl.Uniform4f(g->road.weather,content.floorBlur,-1.f,eyeY_,content.floorMirror);
        // Deposit the mirrored vehicle only on the declared Y=0 receiver.
        glBegin(GL_TRIANGLE_FAN);
        glTexCoord2f(0,0);glVertex3f(v.lateral,.003f,0);
        for(int i=0;i<=64;++i){
            float angle=float(i*kPi/32),x=std::cos(angle),z=std::sin(angle);
            glTexCoord2f(x,z);glVertex3f(v.lateral+content.floorRadius*x,.003f,content.floorRadius*z);
        }
        glEnd();
        graphics.stats.planar=true;
        return;
    }
    gl.Uniform4f(g->road.weather,night_,rain_,eyeY_,content.render.reflection);
    // Depth-test the ribbon against lane paint and scenery, never against
    // another seat. Carry local UVs with a periodic origin for long drives.
    const double start=std::floor(v.s/8.)*8.-16.;
    const double base=std::floor(v.s/1000.)*1000.;
    glBegin(GL_TRIANGLE_STRIP);
    for(double s=start;s<start+184.;s+=2.){
        glColor4f(rainExposure(s),1,1,1);
        for(float x:{-8.72f,8.72f}){
            glTexCoord2f(x,float(s-base));
            glVertex3f(trackX(s,x,v.s),.001f,trackZ(s,v.s));
        }
    }
    glEnd();
    graphics.stats.planar=true;
}

void WorldRenderer::atmosphere(const RoadView& v){
    auto* g=graphics.gpu.get();
    if(!g||!g->active||!g->enabled)return;
    auto& gl=g->gl;
    auto& stats=graphics.stats;
    auto& b=*g->active;
    const int w=b.width,h=b.height,x=v.viewportX,y=v.viewportY;
    bool bloom=v.effect(0)&&g->highlights.id&&g->filter.id;
    bool volume=v.effect(1)&&g->volume.id&&g->depthOK;
    bool grade=v.effect(2);
    if(!bloom&&!volume&&!grade)return;
    Guard restore(gl);
    if(!b.scene.alloc(gl,w,h,volume,g->packed))return;
    // Equal-sized blit works for both the startup MSAA buffer and the
    // single-sample desktop. Depth is never filtered on resolve.
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER,b.scene.fbo);
    gl.BlitFramebuffer(x,y,x+w,y+h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    if(volume){
        if(g->copyDepth){
            // Single-sample desktop visuals may have a different depth format
            // than the resolve target. Texture copy allows format conversion.
            gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
            gl.texture(0,b.scene.depth);
            glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,x,y,w,h);
        }else gl.BlitFramebuffer(x,y,x+w,y+h,0,0,w,h,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER,0);
    glDisable(GL_BLEND);glDisable(GL_FOG);glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);
    auto pass=[&](Program& p,const Target& to,GLuint from,float dx,float dy){
        gl.BindFramebuffer(GL_FRAMEBUFFER,to.fbo);
        glViewport(0,0,to.w,to.h);
        gl.texture(0,from);
        gl.UseProgram(p.id);
        gl.Uniform4f(p.texel,dx,dy,tangentX_,tangentY_);
        gl.Uniform4f(p.weather,night_,rain_,0,0);
        quad();
    };
    const int div=v.quality==3&&v.seats<=2?2:3;
    const int bw=w/div,bh=h/div;
    if(bloom){
        bloom=b.bright.alloc(gl,bw,bh)&&b.small.alloc(gl,bw,bh)&&
              b.temp.alloc(gl,bw/2,bh/2)&&b.wide.alloc(gl,bw/2,bh/2);
        if(bloom){
            pass(g->highlights,b.bright,b.scene.rgb,1.f/w,1.f/h);
            pass(g->filter,b.small,b.bright.rgb,1.f/bw,0);
            pass(g->filter,b.bright,b.small.rgb,0,1.f/bh);
            pass(g->filter,b.temp,b.bright.rgb,3.2f/bw,0);
            pass(g->filter,b.wide,b.temp.rgb,0,3.2f/bh);
        }
    }
    if(volume){
        const int scale=v.seats>1?4:3;
        volume=b.mist.alloc(gl,w/scale,h/scale,false,false,true);
        if(volume){
            GLfloat m[16];glGetFloatv(GL_MODELVIEW_MATRIX,m);
            auto eye=[&](float px,float py,float pz,bool position){
                std::array<float,4> p{};
                for(int j=0;j<3;++j)p[j]=m[j]*px+m[4+j]*py+m[8+j]*pz+(position?m[12+j]:0);
                return p;
            };
            auto lampData=atmosphereLights(v.s);
            for(auto& l:lampData) if(l[3]!=0){
                auto point=eye(l[0],l[1],l[2],true);
                point[3]=l[3];
                lampData[stats.lights++]=point;
            }
            auto sun=eye(-245,126-62*night_,-1018,false);
            const float sx=.5f+.5f*sun[0]/(tangentX_*std::max(1.f,-sun[2]));
            const float sy=.5f+.5f*sun[1]/(tangentY_*std::max(1.f,-sun[2]));
            float energy=std::clamp((.8f-night_)/.44f,0.f,1.f)*(1-rain_)*rainExposure(v.s);
            if(sun[2]>=0)energy=0;
            energy*=std::clamp(8.f*std::min({sx,sy,1-sx,1-sy}),0.f,1.f);
            gl.texture(0,b.scene.rgb);
            gl.texture(4,b.scene.depth);
            gl.UseProgram(g->volume.id);
            gl.Uniform4f(g->volume.sun,sx,sy,energy*content.render.sun,content.render.lamps);
            gl.Uniform4fv(g->volume.lamps,6,lampData.front().data());
            gl.Uniform4f(g->volume.weather,night_,rain_,content.render.fog,float(stats.lights));
            gl.Uniform4f(g->volume.texel,0,0,tangentX_,tangentY_);
            gl.BindFramebuffer(GL_FRAMEBUFFER,b.mist.fbo);
            glViewport(0,0,b.mist.w,b.mist.h);
            quad();
        }
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(x,y,w,h);
    gl.texture(3,volume?b.mist.rgb:0);
    gl.texture(2,bloom?b.wide.rgb:0);
    gl.texture(1,bloom?b.bright.rgb:0);
    gl.texture(0,b.scene.rgb);
    gl.UseProgram(g->combine.id);
    gl.Uniform4f(g->combine.flags,float(bloom),float(volume),float(grade),0);
    gl.Uniform4f(g->combine.weather,night_,rain_,content.render.bloom,content.render.fog);
    quad();
    stats.bloom=bloom;stats.volume=volume;stats.grade=grade;
}
} // namespace median
