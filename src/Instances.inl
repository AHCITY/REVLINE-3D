// Included in World.cpp after the renderer's common color helpers.
namespace inst {
enum Shape { Solid, PanePair, Needles, Count };
struct Vertex {
    float x,y,z,shade,nx,ny,nz,plane;
};
// A unit solid, a front/side pair and a crown ring serve the whole route.
// Near and distant LODs share them. No per-camera or per-frame streaming.
struct Mesh {
    std::vector<Vertex> vertices;
    int first[Count]{}, count[Count]{};
    Mesh() {
        const auto quad=[&](Vertex a,Vertex b,Vertex c,Vertex d){
            vertices.insert(vertices.end(),{a,b,c,a,c,d});
        };
        for(int side:{1,-1}){
            float k=.5f*side;
            const auto front=[&](float x,float y){
                return Vertex{x,y,k,side>0?1.f:.72f,0,0,float(side),0};
            };
            const auto wall=[&](float z,float y){
                return Vertex{k,y,z,side>0?.58f:.72f,float(side),0,0,0};
            };
            const auto cap=[&](float x,float z){
                return Vertex{x,.5f+k,z,side>0?1.19f:.46f,0,float(side),0,0};
            };
            quad(front(-k,0),front(k,0),front(k,1),front(-k,1));
            quad(wall(k,0),wall(-k,0),wall(-k,1),wall(k,1));
            quad(cap(-k,.5f),cap(k,.5f),cap(k,-.5f),cap(-k,-.5f));
        }
        first[PanePair]=count[Solid]=int(vertices.size());
        for(int face:{1,2}){
            const auto corner=[&](float u,float v){
                return Vertex{u,v,0,face==1?1.f:.86f,0,0,1,float(face)};
            };
            quad(corner(0,0),corner(1,0),corner(1,1),corner(0,1));
        }
        first[Needles]=int(vertices.size());
        count[PanePair]=first[Needles]-first[PanePair];
        for(int side:{1,-1}){
            float s=float(side);
            const auto leaf=[&](float x,float y,float z,float nx,float nz){
                return Vertex{x,y,z,nx>0||nz<0?.67f:1.f,nx,.5f,nz,0};
            };
            vertices.push_back(leaf(-s,0,s,0,s));
            vertices.push_back(leaf(s,0,s,0,s));
            vertices.push_back(leaf(0,1,0,0,s));
            vertices.push_back(leaf(s,0,s,s,0));
            vertices.push_back(leaf(s,0,-s,s,0));
            vertices.push_back(leaf(0,1,0,s,0));
        }
        count[Needles]=int(vertices.size())-first[Needles];
    }
};

struct Item {
    float x,y,z,inner, w,h,d,sideZ;
    unsigned char tint[4];
};
static_assert(sizeof(Item)==36);
struct Batch {
    int shape{},start{},length{};
    float cx{},cy{},cz{},rx{},ry{},rz{};
};
struct Slot {
    GLuint buffer{};
    std::size_t bytes{};
    std::array<Batch,Count*2> batches{};
    int used{};
};
struct Capture {
    std::vector<Item> items[Count], packed;
    bool coarse{};
    static unsigned char channel(float c) {
        return static_cast<unsigned char>(std::clamp(c*127.5f+.5f,0.f,255.f));
    }
    void add(Shape shape,float x,float y,float z,float w,float h,float d,Rgb c,
             float inner=0,float sideZ=0) {
        items[shape].push_back({x,y,z,inner,w,h,d,sideZ,{channel(c.r),channel(c.g),channel(c.b),
            static_cast<unsigned char>(shape==Needles?0:shape==PanePair?2:1)}});
    }
    void pack(Slot& slot) {
        packed.clear();
        slot.used=0;
        for(int k=0;k<Count;++k){
            auto& list=items[k];
            // Split dense street fronts into two cullable blocks. Small sets
            // share one draw to avoid paying for more state transitions.
            auto split=list.size()>96 ? std::partition(list.begin(),list.end(),[](const Item& a){return a.x<0;}) : list.end();
            auto begin=list.begin();
            for(auto end:{split,list.end()}){
                if(begin==end)continue;
                Batch& b=slot.batches[slot.used++];
                b.shape=k;
                b.start=int(packed.size());
                b.length=int(end-begin);
                float x0=1e20f,y0=x0,z0=x0,x1=-x0,y1=x1,z1=x1;
                for(auto it=begin;it!=end;++it){
                    auto& a=*it;
                    const float w=a.w*(k==Solid?.5f:1.f),d=a.d*(k==Solid?.5f:1.f);
                    if(k==PanePair){
                        x0=std::min({x0,a.x,a.x+w,a.inner});x1=std::max({x1,a.x,a.x+w,a.inner});
                        z0=std::min({z0,a.z,a.sideZ,a.sideZ+d});z1=std::max({z1,a.z,a.sideZ,a.sideZ+d});
                    }else{
                        x0=std::min(x0,a.x-w);x1=std::max(x1,a.x+w);
                        z0=std::min(z0,a.z-d);z1=std::max(z1,a.z+d);
                    }
                    y0=std::min(y0,a.y);y1=std::max(y1,a.y+a.h);
                }
                b.cx=(x0+x1)*.5f;b.cy=(y0+y1)*.5f;b.cz=(z0+z1)*.5f;
                b.rx=(x1-x0)*.5f+.01f;b.ry=(y1-y0)*.5f+.01f;b.rz=(z1-z0)*.5f+.01f;
                packed.insert(packed.end(),begin,end);
                begin=end;
            }
        }
    }
};
// Only held during CPU expansion of a sector. No GL calls while glBegin is active.
thread_local Capture* recording=nullptr;

const char* vertex=R"glsl(
#version 120
attribute vec4 corner, face, anchor, extent, tint;
varying vec3 pigment, surface, world, viewPos;
varying float depth, kind;
void main(){
    vec3 p=anchor.xyz+corner.xyz*extent.xyz;
    surface=face.xyz;
    if(face.w==1.0){
        p.z=anchor.z;
    }else if(face.w==2.0){
        p.x=anchor.w;
        p.z=extent.w+corner.x*extent.z;
        surface=vec3(sign(extent.x),0.,0.);
    }
    world=p;
    viewPos=gl_ModelViewMatrixInverse[3].xyz;
    vec4 eye=gl_ModelViewMatrix*vec4(p,1.);
    gl_ClipVertex=eye;
    gl_Position=gl_ProjectionMatrix*eye;
    depth=-eye.z;
    pigment=tint.rgb*(2.*corner.w);
    kind=tint.a*255.;
}
)glsl";
const char* fragment=R"glsl(
varying vec3 pigment, surface, world, viewPos;
varying float depth, kind;
void main(){
    vec3 c=pigment;
#ifdef RV_MATERIALS
    if(pbrEnabled && kind>.5 && depth<145. && max(c.r,max(c.g,c.b))<.69){
        vec3 shaded=pbrProp(c,world,surface,viewPos,kind>1.5?.26:.085,pbrNight,pbrRain);
        c=mix(shaded,c,smoothstep(100.,145.,depth));
    }
#endif
    gl_FragColor=vec4(mix(c,gl_Fog.color.rgb,clamp((depth-gl_Fog.start)*gl_Fog.scale,0.,1.)),1.);
}
)glsl";

struct Frustum {
    struct Plane {float a,b,c,d;};
    Plane planes[6];
    Frustum(float tx,float ty,float distance){
        // Use the actual pass transform, including reflected views.
        GLfloat m[16];glGetFloatv(GL_MODELVIEW_MATRIX,m);
        auto make=[&](int row,float k,float z,float bias) {
            return Plane{k*m[row]+z*m[2],k*m[row+4]+z*m[6],k*m[row+8]+z*m[10],
                         k*m[row+12]+z*m[14]+bias};
        };
        planes[0]=make(0, 1,-tx,0);planes[1]=make(0,-1,-tx,0);
        planes[2]=make(1, 1,-ty,0);planes[3]=make(1,-1,-ty,0);
        planes[4]=make(2, 0,-1,-.085f);planes[5]=make(2,0,1,distance);
    }
    bool visible(const Batch& b,float x,float z)const{
        for(const auto& p:planes){
            const float projected=std::abs(p.a)*b.rx+std::abs(p.b)*b.ry+std::abs(p.c)*b.rz;
            if((x+b.cx)*p.a+b.cy*p.b+(z+b.cz)*p.c+p.d < -projected)return false;
        }
        return true;
    }
};
}
// Per-context entry points and handles. Never reuse SDL driver pointers across
// context recreation. Even compatibility GL drivers advertising entry points
// need to expose the corresponding core version or extension.
#define RV_INST_FUNCTIONS(X) \
    X(CREATESHADER,CreateShader) X(SHADERSOURCE,ShaderSource) X(COMPILESHADER,CompileShader) \
    X(GETSHADERIV,GetShaderiv) X(GETSHADERINFOLOG,GetShaderInfoLog) X(DELETESHADER,DeleteShader) \
    X(CREATEPROGRAM,CreateProgram) X(ATTACHSHADER,AttachShader) X(LINKPROGRAM,LinkProgram) \
    X(GETPROGRAMIV,GetProgramiv) X(GETPROGRAMINFOLOG,GetProgramInfoLog) X(DELETEPROGRAM,DeleteProgram) \
    X(USEPROGRAM,UseProgram) X(BINDATTRIBLOCATION,BindAttribLocation) \
    X(GENVERTEXARRAYS,GenVertexArrays) X(BINDVERTEXARRAY,BindVertexArray) X(DELETEVERTEXARRAYS,DeleteVertexArrays) \
    X(GENBUFFERS,GenBuffers) X(BINDBUFFER,BindBuffer) X(BUFFERDATA,BufferData) X(DELETEBUFFERS,DeleteBuffers) \
    X(VERTEXATTRIBPOINTER,VertexAttribPointer) X(ENABLEVERTEXATTRIBARRAY,EnableVertexAttribArray)
struct Instances::Backend {
#define RV_DECLARE(type,name) PFNGL##type##PROC name{};
    RV_INST_FUNCTIONS(RV_DECLARE)
    RV_DECLARE(DRAWARRAYSINSTANCED,DrawArraysInstanced)
    RV_DECLARE(VERTEXATTRIBDIVISOR,VertexAttribDivisor)
#undef RV_DECLARE
    GLuint program{},base{},vao{};
    bool materials{},failed{};
    std::size_t bytes{};
    inst::Mesh mesh;
    inst::Capture scratch;
    std::array<inst::Slot,64> slots{};
    struct Entry {std::size_t slot;float x,z;};
    std::vector<Entry> entries;

    bool resolve(){
        int major=0,minor=0;
        const auto* v=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if(!v||std::sscanf(v,"%d.%d",&major,&minor)!=2)return false;
        int code=major*10+minor;
        if(code<30&&!SDL_GL_ExtensionSupported("GL_ARB_vertex_array_object"))return false;
        if(code<31&&!SDL_GL_ExtensionSupported("GL_ARB_draw_instanced"))return false;
        if(code<33&&!SDL_GL_ExtensionSupported("GL_ARB_instanced_arrays"))return false;
#define RV_LOAD(type,name) name=reinterpret_cast<PFNGL##type##PROC>(SDL_GL_GetProcAddress("gl" #name)); if(!name)return false;
        RV_INST_FUNCTIONS(RV_LOAD)
#undef RV_LOAD
        DrawArraysInstanced=reinterpret_cast<PFNGLDRAWARRAYSINSTANCEDPROC>(SDL_GL_GetProcAddress(
            code>=31?"glDrawArraysInstanced":"glDrawArraysInstancedARB"));
        VertexAttribDivisor=reinterpret_cast<PFNGLVERTEXATTRIBDIVISORPROC>(SDL_GL_GetProcAddress(
            code>=33?"glVertexAttribDivisor":"glVertexAttribDivisorARB"));
        return DrawArraysInstanced&&VertexAttribDivisor;
    }
    GLuint compile(GLenum type,bool pbr){
        GLuint shader=CreateShader(type);
        if(!shader)return 0;
        const char* pieces[]={"#version 120\n",pbr?"#define RV_MATERIALS\n":"",pbr?pbrSource:"",inst::fragment};
        if(type==GL_VERTEX_SHADER)ShaderSource(shader,1,&inst::vertex,nullptr);
        else ShaderSource(shader,4,pieces,nullptr);
        CompileShader(shader);
        GLint ok{};GetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        if(ok)return shader;
        char buf[1024]{};GetShaderInfoLog(shader,sizeof(buf),nullptr,buf);
        SDL_Log("Instance shader: %s",buf);DeleteShader(shader);return 0;
    }
    bool link(bool pbr){
        GLuint vs=compile(GL_VERTEX_SHADER,false),fs=compile(GL_FRAGMENT_SHADER,pbr);
        if(vs&&fs)program=CreateProgram();
        if(program){
            AttachShader(program,vs);AttachShader(program,fs);
            const char* names[]={"corner","face","anchor","extent","tint"};
            for(unsigned i=0;i<5;++i)BindAttribLocation(program,i,names[i]);
            LinkProgram(program);
        }
        if(vs)DeleteShader(vs);
        if(fs)DeleteShader(fs);
        if(!program)return false;
        GLint ok{};GetProgramiv(program,GL_LINK_STATUS,&ok);
        if(ok){materials=pbr;return true;}
        char buf[1024]{};GetProgramInfoLog(program,sizeof(buf),nullptr,buf);
        SDL_Log("Instance link: %s",buf);DeleteProgram(program);program=0;return false;
    }
    bool initialize(){
        if(!resolve()||(!link(true)&&!link(false)))return false;
        GenBuffers(1,&base);GenVertexArrays(1,&vao);
        if(!base||!vao)return false;
        GLint prev{},prevArray{};
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&prev);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&prevArray);
        BindVertexArray(vao);
        BindBuffer(GL_ARRAY_BUFFER,base);
        bytes=mesh.vertices.size()*sizeof(inst::Vertex);
        BufferData(GL_ARRAY_BUFFER,bytes,mesh.vertices.data(),GL_STATIC_DRAW);
        VertexAttribPointer(0,4,GL_FLOAT,GL_FALSE,sizeof(inst::Vertex),nullptr);
        VertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(inst::Vertex),
                            reinterpret_cast<const void*>(offsetof(inst::Vertex,nx)));
        for(unsigned i=0;i<5;++i){
            EnableVertexAttribArray(i);
            if(i>=2)VertexAttribDivisor(i,1);
        }
        BindVertexArray(prev);
        BindBuffer(GL_ARRAY_BUFFER,prevArray);
        entries.reserve(slots.size());
        return glGetError()==GL_NO_ERROR;
    }
    void destroy(){
        if(vao)DeleteVertexArrays(1,&vao);
        if(base)DeleteBuffers(1,&base);
        if(program)DeleteProgram(program);
        for(auto& slot:slots)if(slot.buffer)DeleteBuffers(1,&slot.buffer);
    }
};
#undef RV_INST_FUNCTIONS

Instances::Instances()=default;
Instances::~Instances()=default;
void Instances::release(){
    if(gpu)gpu->destroy();
    gpu.reset();
    stats={};
}
void Instances::beginFrame(bool enable){
    stats={};
    if(!enable||std::getenv("REVLINE_LEGACY_GL")){
        if(gpu)release();
        return;
    }
    if(!gpu){
        gpu=std::make_unique<Backend>();
        if(!gpu->initialize()){
            gpu->failed=true;
            SDL_Log("Instance arrays unavailable, using the original sector renderer");
        }
    }
    stats.active=!gpu->failed;
    stats.residentBytes=gpu->bytes;
}
void Instances::capture(std::size_t slot,bool coarse){
    if(!stats.active||slot>=gpu->slots.size())return;
    auto& scratch=gpu->scratch;
    for(auto& list:scratch.items)list.clear();
    scratch.coarse=coarse;
    inst::recording=&scratch;
}
bool Instances::upload(std::size_t index){
    inst::recording=nullptr;
    auto& g=*gpu;
    auto& slot=g.slots[index];
    g.scratch.pack(slot);
    if(!slot.buffer)g.GenBuffers(1,&slot.buffer);
    GLint previous{};glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&previous);
    const auto bytes=g.scratch.packed.size()*sizeof(inst::Item);
    if(slot.buffer){
        g.BindBuffer(GL_ARRAY_BUFFER,slot.buffer);
        g.BufferData(GL_ARRAY_BUFFER,bytes,g.scratch.packed.data(),GL_STATIC_DRAW);
        g.BindBuffer(GL_ARRAY_BUFFER,previous);
    }
    if(!slot.buffer||glGetError()!=GL_NO_ERROR){
        // Already queued slots stay alive to finish this pass. The caller
        // recompiles this slot immediately with the complete fixed path.
        g.failed=true;stats.active=false;
        SDL_Log("Instance buffer unavailable, restoring full sector lists");
        return false;
    }
    g.bytes=g.bytes-slot.bytes+bytes;
    slot.bytes=bytes;stats.residentBytes=g.bytes;++stats.uploads;
    return true;
}
bool Instances::resident(std::size_t slot)const{
    return gpu&&slot<gpu->slots.size()&&gpu->slots[slot].buffer;
}
void Instances::beginPass(){if(gpu)gpu->entries.clear();}
void Instances::queue(std::size_t slot,float x,float z){gpu->entries.push_back({slot,x,z});}
void Instances::draw(Ultra& ultra,float tanX,float tanY,float distance){
    if(!gpu||gpu->entries.empty())return;
    auto& g=*gpu;
    const inst::Frustum frustum(tanX,tanY,distance);
    GLint prev{},prevArray{},prevProgram{};
    glGetIntegerv(GL_CURRENT_PROGRAM,&prevProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&prev);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&prevArray);
    g.UseProgram(g.program);
    if(g.materials)ultra.bindProps(g.program);
    g.BindVertexArray(g.vao);
    for(const auto& entry:g.entries){
        auto& slot=g.slots[entry.slot];
        bool bound=false;
        for(int i=0;i<slot.used;++i){
            auto& b=slot.batches[i];
            if(!frustum.visible(b,entry.x,entry.z)){
                stats.culled+=b.length;
                continue;
            }
            if(!bound){
                glPushMatrix();glTranslatef(entry.x,0,entry.z);
                g.BindBuffer(GL_ARRAY_BUFFER,slot.buffer);
                bound=true;
            }
            constexpr auto size=sizeof(inst::Item);
            const auto offset=[&](std::size_t pos){return reinterpret_cast<const void*>(b.start*size+pos);};
            g.VertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,size,offset(0));
            g.VertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,size,offset(offsetof(inst::Item,w)));
            g.VertexAttribPointer(4,4,GL_UNSIGNED_BYTE,GL_TRUE,size,offset(offsetof(inst::Item,tint)));
            g.DrawArraysInstanced(GL_TRIANGLES,g.mesh.first[b.shape],g.mesh.count[b.shape],b.length);
            ++stats.draws;stats.submitted+=b.length;
            stats.triangles+=g.mesh.count[b.shape]*b.length/3;
        }
        if(bound)glPopMatrix();
    }
    g.BindVertexArray(prev);
    g.BindBuffer(GL_ARRAY_BUFFER,prevArray);
    if(g.materials)ultra.unbindProps();
    g.UseProgram(prevProgram);
}
