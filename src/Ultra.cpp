#include "Ultra.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include "Mipmaps.h"
#include <cstdlib>
#include <vector>

namespace median {
namespace {
// SDL delivers context-specific entry points, including on Windows.
#define GL_API(X) \
    X(CREATESHADER,CreateShader) X(SHADERSOURCE,ShaderSource) X(COMPILESHADER,CompileShader) \
    X(GETSHADERIV,GetShaderiv) X(GETSHADERINFOLOG,GetShaderInfoLog) X(DELETESHADER,DeleteShader) \
    X(CREATEPROGRAM,CreateProgram) X(ATTACHSHADER,AttachShader) X(LINKPROGRAM,LinkProgram) \
    X(GETPROGRAMIV,GetProgramiv) X(GETPROGRAMINFOLOG,GetProgramInfoLog) X(DELETEPROGRAM,DeleteProgram) \
    X(USEPROGRAM,UseProgram) X(GETUNIFORMLOCATION,GetUniformLocation) X(UNIFORM4F,Uniform4f) X(UNIFORMMATRIX4FV,UniformMatrix4fv)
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
varying vec4 albedo;
varying vec2 uv;
void main() {
    position=gl_Vertex.xyz;
    normal=gl_NormalMatrix*gl_Normal;
    eye=(gl_ModelViewMatrix*gl_Vertex).xyz;
    viewer=gl_ModelViewMatrixInverse[3].xyz;
    albedo=gl_Color;
    uv=gl_MultiTexCoord0.xy;
    gl_Position=ftransform();
}
)glsl";
const char* header=R"glsl(
#version 120
uniform mat4 view;
uniform vec4 frame, light, paint, trim, params, extra, tint;
uniform sampler2D grain;
varying vec3 position, normal, eye, viewer;
varying vec4 albedo;
varying vec2 uv;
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

unsigned compile(GLenum type,const char* source) {
    GLuint s=CreateShader(type);
    if(!s)return 0;
    const char* parts[]={header,source};
    if(type==GL_VERTEX_SHADER) ShaderSource(s,1,&source,nullptr);
    else ShaderSource(s,2,parts,nullptr);
    CompileShader(s);
    GLint ok=0;GetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(ok)return s;
    char log[1024]{};GetShaderInfoLog(s,sizeof(log),nullptr,log);
    SDL_Log("Ultra shader: %s",log);
    DeleteShader(s);return 0;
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
    return true;
}
void Ultra::Program::release(){if(id)DeleteProgram(id);id=0;}
void Ultra::Program::use()const{UseProgram(id);}
void Ultra::end(){UseProgram(0);}
void Ultra::set(int loc,float a,float b,float c,float d){if(loc>=0)Uniform4f(loc,a,b,c,d);}
bool Ultra::enable(bool requested) {
    if(!requested){if(ready) release();return false;}
    if(ready||failed)return ready;
    GLint units=0,varyings=0;
    if(!std::getenv("REVLINE_LEGACY_GL")&&SDL_GL_GetProcAddress("glCreateShader")){
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
        glGetIntegerv(GL_MAX_VARYING_FLOATS,&varyings);
    }
    if(units>=1&&varyings>=24&&resolve()&&finish.load(bodyShader)&&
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
    return ready;
}
void Ultra::frame(float dark,float rain,float city){
    night=dark;wet=rain;
    if(!ready)return;
    GLfloat camera[16];glGetFloatv(GL_MODELVIEW_MATRIX,camera);
    for(const auto* p:{&finish,&receiver}){
        p->use();
        if(p->view>=0)UniformMatrix4fv(p->view,1,GL_FALSE,camera);
        set(p->frame,dark,rain,city,0);
    }
    end();
}
void Ultra::release(){
    finish.release();receiver.release();
    for(auto& g:geometry){if(g.list)glDeleteLists(g.list,1);g={};}
    if(noise)glDeleteTextures(1,&noise);
    noise=0;ready=false;
}
}
