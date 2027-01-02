#include "Ultra.h"
#include "Content.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include "Mipmaps.h"
#include "PBRShaders.h"
#include <cmath>
#include <cstdlib>
#include <vector>

namespace median {
namespace {
#include "PBRMaps.inl"
// SDL delivers context-specific entry points, including on Windows.
#define GL_API(X) \
    X(CREATESHADER,CreateShader) X(SHADERSOURCE,ShaderSource) X(COMPILESHADER,CompileShader) \
    X(GETSHADERIV,GetShaderiv) X(GETSHADERINFOLOG,GetShaderInfoLog) X(DELETESHADER,DeleteShader) \
    X(CREATEPROGRAM,CreateProgram) X(ATTACHSHADER,AttachShader) X(LINKPROGRAM,LinkProgram) \
    X(GETPROGRAMIV,GetProgramiv) X(GETPROGRAMINFOLOG,GetProgramInfoLog) X(DELETEPROGRAM,DeleteProgram) \
    X(USEPROGRAM,UseProgram) X(GETUNIFORMLOCATION,GetUniformLocation) X(UNIFORM4F,Uniform4f) X(UNIFORMMATRIX4FV,UniformMatrix4fv) \
    X(ACTIVETEXTURE,ActiveTexture) X(UNIFORM1I,Uniform1i) X(UNIFORM1F,Uniform1f)
#define DECLARE(type,name) PFNGL##type##PROC name{};
GL_API(DECLARE)
#undef DECLARE
bool resolve() {
#define LOAD(type,name) name=reinterpret_cast<PFNGL##type##PROC>(SDL_GL_GetProcAddress("gl" #name)); if(!name)return false;
    GL_API(LOAD)
#undef LOAD
    return true;
}
#undef GL_API

const char* vertexSource=R"glsl(
#version 120
varying vec3 position, normal, eye, viewer;
varying vec3 partNormal;
varying vec4 albedo;
varying vec2 uv;
varying float studioGlow;
void main() {
    position=gl_Vertex.xyz;
    partNormal=gl_Normal;
    normal=gl_NormalMatrix*gl_Normal;
    vec4 cameraPoint=gl_ModelViewMatrix*gl_Vertex;
    gl_ClipVertex=cameraPoint;
    eye=cameraPoint.xyz;
    viewer=gl_ModelViewMatrixInverse[3].xyz;
    albedo=gl_Color;
    uv=gl_MultiTexCoord0.xy;
    studioGlow=gl_MultiTexCoord0.z;
    gl_Position=ftransform();
}
)glsl";
const char* header=R"glsl(
#version 120
uniform mat4 view;
uniform vec4 frame, light, paint, trim, params, extra, tint;
uniform sampler2D grain;
varying vec3 position, normal, eye, viewer;
varying vec3 partNormal;
varying vec4 albedo;
varying vec2 uv;
varying float studioGlow;
float sat(float a){return clamp(a,0.0,1.0);}
float pow5(float a){float b=a*a;return b*b*a;}
float haze(){return sat((-eye.z-gl_Fog.start)*gl_Fog.scale);}
vec3 fogged(vec3 c){return mix(c,gl_Fog.color.rgb,haze());}
float noiseAt(vec2 uv){return texture2D(grain,uv).r;}
float pooling(vec2 p){
    return smoothstep(.31,.69,.65*noiseAt(p*.007)+.35*noiseAt(p*vec2(.063,.026)));
}
)glsl";
#include "UltraShaders.inl"
#include "StudioLighting.inl"

unsigned compile(GLenum type,const char* source) {
    GLuint s=CreateShader(type);
    if(!s)return 0;
    const char* parts[]={header,pbrSource,studioLibrary,source};
    if(type==GL_VERTEX_SHADER) ShaderSource(s,1,&source,nullptr);
    else ShaderSource(s,4,parts,nullptr);
    CompileShader(s);
    GLint ok=0;GetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(ok)return s;
    char log[1024]{};GetShaderInfoLog(s,sizeof(log),nullptr,log);
    SDL_Log("Ultra shader: %s",log);
    DeleteShader(s);return 0;
}
void samplers(GLuint id){
    const auto& a=content.render.material;
    Uniform4f(GetUniformLocation(id,"rvMaterial"),a[0],a[1],a[2],a[3]);
    Uniform1i(GetUniformLocation(id,"pbrNormal"),1);
    Uniform1i(GetUniformLocation(id,"pbrORM"),2);
}
// Call inside the renderer's GL_TEXTURE_BIT attribute scope. Unit zero is
// always left active for the existing asphalt/vehicle bindings.
void bindMaps(const std::array<unsigned,2>& maps){
    ActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,maps[0]);
    ActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,maps[1]);
    ActiveTexture(GL_TEXTURE0);
}
}
bool Ultra::Program::load(const char* source) {
    unsigned vs=compile(GL_VERTEX_SHADER,vertexSource),fs=compile(GL_FRAGMENT_SHADER,source);
    if(vs&&fs)id=CreateProgram();
    if(id){ AttachShader(id,vs);AttachShader(id,fs);LinkProgram(id); }
    if(vs)DeleteShader(vs);
    if(fs)DeleteShader(fs);
    if(!id)return false;
    GLint ok=0;GetProgramiv(id,GL_LINK_STATUS,&ok);
    if(!ok){
        char log[1024]{};GetProgramInfoLog(id,sizeof(log),nullptr,log);
        SDL_Log("Ultra link: %s",log);return false;
    }
    frame=GetUniformLocation(id,"frame");view=GetUniformLocation(id,"view");
    light=GetUniformLocation(id,"light");paint=GetUniformLocation(id,"paint");
    trim=GetUniformLocation(id,"trim");params=GetUniformLocation(id,"params");
    extra=GetUniformLocation(id,"extra");tint=GetUniformLocation(id,"tint");
    mapped=GetUniformLocation(id,"pbrEnabled");
    UseProgram(id);samplers(id);UseProgram(0);
    return true;
}
void Ultra::Program::release(){
    if(id)DeleteProgram(id);
    if(maps[0]||maps[1])glDeleteTextures(2,maps.data());
    *this={};
}
void Ultra::Program::use()const{
    UseProgram(id);
    if(textured)bindMaps(maps);
}
void Ultra::end(){UseProgram(0);}
void Ultra::set(int loc,float a,float b,float c,float d){if(loc>=0)Uniform4f(loc,a,b,c,d);}
bool Ultra::enable(bool requested) {
    if(!requested){if(ready) release();return false;}
    if(ready){prepareMaps();return true;}
    if(failed)return false;
    GLint units=0,varyings=0;
    if(!std::getenv("REVLINE_LEGACY_GL")&&SDL_GL_GetProcAddress("glCreateShader")){
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
        glGetIntegerv(GL_MAX_VARYING_FLOATS,&varyings);
    }
    if(units>=3&&varyings>=24&&resolve()&&finish.load(bodyShader)&&
       receiver.load(groundShader)){
        GLint old;glGetIntegerv(GL_TEXTURE_BINDING_2D,&old);
        glGenTextures(1,&noise);
        glBindTexture(GL_TEXTURE_2D,noise);
        std::vector<unsigned char> data(128*128);
        unsigned state=38017;
        for(auto& v:data){state=1664525*state+1013904223;v=state>>24;}
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        ready=noise&&uploadMipmaps(GL_LUMINANCE8,128,128,GL_LUMINANCE,data)&&glGetError()==GL_NO_ERROR;
        glBindTexture(GL_TEXTURE_2D,old);
    }
    if(!ready){
        release();failed=true;
        SDL_Log("Ultra: optional materials unavailable, retaining the compatibility path");
    }
    if(ready)prepareMaps();
    return ready;
}
void Ultra::prepareMaps() {
    if(pbrRequested&&!scenery.id&&!pbrFailed){
        glPushAttrib(GL_TEXTURE_BIT);
        // Reuse generated bytes during quality switches. No per-run cache
        // gets allocated on machines that never request these materials.
        static const pbr::Tile paint(256,true),stone(512,false);
        if(!scenery.load(sceneryShader)||!pbr::upload(paint,finish.maps)||
           !pbr::upload(stone,scenery.maps)){
            scenery.release();
            glDeleteTextures(2,finish.maps.data());finish.maps={};
            pbrFailed=true;
            SDL_Log("PBR texture upload or shader unavailable, using standard Ultra materials");
        }
        glPopAttrib();
    }
    pbrReady=pbrRequested&&scenery.id&&!pbrFailed;
    finish.textured=scenery.textured=pbrReady;
}
void Ultra::lights(float lateral,float heading,bool active){
    if(!ready)return;
    const int count=active?int(content.emitters.size()):0;
    if(count&&!studio.id&&!studioFailed&&!studio.load(studioShader)){
        studio.release();studioFailed=true;
    }
    GLfloat m[16];glGetFloatv(GL_MODELVIEW_MATRIX,m);
    const float cs=std::cos(heading),sn=std::sin(heading);
    auto eye=[&](Vertex v,bool point){
        float x=cs*v.x-sn*v.z+(point?lateral:0),z=sn*v.x+cs*v.z;
        auto row=[&](int i){return m[i]*x+m[i+4]*v.y+m[i+8]*z+(point?m[i+12]:0.f);};
        return Vertex{row(0),row(1),row(2)};
    };
    for(auto* p:{&finish,&studio}){
        if(!p->id)continue;
        UseProgram(p->id);
        Uniform1f(GetUniformLocation(p->id,"rvCount"),float(count));
        for(int i=0;i<count;++i){
            const auto& e=content.emitters[i];
            auto pos=eye(e.pos,true),dir=eye(e.aim,false);
            auto loc=[&](std::string s){return GetUniformLocation(p->id,(s+"["+std::to_string(i)+"]").c_str());};
            set(loc("rvPos"),pos.x,pos.y,pos.z,e.kind=="directional"?0:e.kind=="spot"?2:e.kind=="area"?3:1);
            set(loc("rvDir"),dir.x,dir.y,dir.z,e.kind=="spot"?std::cos(e.spread*.017453293f):e.spread);
            set(loc("rvEnergy"),(e.rgb>>16)/255.f,((e.rgb>>8)&255)/255.f,(e.rgb&255)/255.f,e.strength);
        }
    }
    end();
}
void Ultra::frame(float dark,float rain,float city){
    night=dark;wet=rain;
    if(!ready)return;
    GLfloat camera[16];glGetFloatv(GL_MODELVIEW_MATRIX,camera);
    for(const auto* p:{&finish,&receiver,&scenery}){
        if(!p->id)continue;
        UseProgram(p->id);
        if(p->view>=0)UniformMatrix4fv(p->view,1,GL_FALSE,camera);
        if(p->mapped>=0)Uniform1i(p->mapped,pbrReady);
        set(p->frame,dark,rain,city,0);
    }
    end();
}
void Ultra::beginScenery(){
    if(!pbrReady)return;
    glPushAttrib(GL_TEXTURE_BIT);
    scenery.use();
}
void Ultra::endScenery(){
    if(!pbrReady)return;
    end();glPopAttrib();
}
void Ultra::bindProps(unsigned id){
    if(!pbrReady)return;
    // This pass is shared by all instance batches. Refresh after relinks,
    // including when an instancing toggle reuses the previous program name.
    propMapped=GetUniformLocation(id,"pbrEnabled");
    samplers(id);
    glPushAttrib(GL_TEXTURE_BIT);
    bindMaps(scenery.maps);
    Uniform1i(propMapped,1);
    Uniform1f(GetUniformLocation(id,"pbrNight"),night);
    Uniform1f(GetUniformLocation(id,"pbrRain"),wet);
    propBound=true;
}
void Ultra::unbindProps(){
    if(!propBound)return;
    Uniform1i(propMapped,0);
    glPopAttrib();
    propBound=false;
}
void Ultra::release(){
    finish.release();receiver.release();scenery.release();studio.release();studioFailed=false;
    pbrReady=pbrFailed=propBound=false;
    for(auto& g:geometry){if(g.list)glDeleteLists(g.list,1);g={};}
    if(noise)glDeleteTextures(1,&noise);
    // A recreated desktop context may offer a different feature set.
    noise=0;ready=failed=false;
}
}
