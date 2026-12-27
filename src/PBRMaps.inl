// Included privately by Ultra.cpp. Build repeatable, seamless linear-data
// textures once per desktop context, without affecting simulation randomness.
namespace pbr {
using Bytes=std::vector<unsigned char>;
unsigned char byte(float a){
    return static_cast<unsigned char>(std::clamp(a,0.f,1.f)*255.f+.5f);
}
struct Tile {
    int size;
    Bytes relief, orm;
    Tile(int n,bool paint):size(n),relief(4*n*n),orm(4*n*n){
        std::vector<float> h(n*n),grit(n*n);
        unsigned state=paint?7987:10391;
        auto noise=[&]{
            state=state*1664525u+1013904223u;
            return float(state>>8)*(1.f/16777216.f);
        };
        // Correlated noise across grain scales, with wrap at every octave.
        // Paint uses fine pigment flecks over broader clearcoat undulations.
        // Stone uses a cluster field broken up by smaller angular chips.
        for(auto& x:grit)x=noise();
        for(int period=2;period<=64;period*=2){
            int pitch=n/period;
            float weight=period<=4?.31f:period<=16?.12f:.07f;
            std::vector<float> field(pitch*pitch);
            for(auto& x:field)x=noise();
            auto phase=[period](int a){
                float t=float(a%period)/period;
                return t*t*(3-2*t);
            };
            for(int y=0;y<n;++y){
                auto top=&field[y/period*pitch],bot=&field[((y/period+1)%pitch)*pitch];
                float v=phase(y);
                for(int x=0;x<n;++x){
                    int i=x/period,j=(i+1)%pitch;
                    float u=phase(x);
                    float a=top[i]+u*(top[j]-top[i]),b=bot[i]+u*(bot[j]-bot[i]);
                    h[y*n+x]+=(a+v*(b-a))*weight;
                }
            }
        }
        for(int k=0;k<n*n;++k) {
            float grain=grit[k]-.5f;
            h[k]=paint?h[k]+grain*.11f:
                std::clamp(.5f+1.4f*(h[k]-.5f)+grain*.36f,.02f,.98f);
        }
        auto height=[&](int x,int y){return h[(x&(n-1))+n*(y&(n-1))];};
        for(int y=0;y<n;++y)for(int x=0;x<n;++x){
            int k=x+n*y,i=4*k;
            float dx=height(x-1,y)-height(x+1,y),dy=height(x,y-1)-height(x,y+1);
            float inv=1/std::sqrt(1+dx*dx+dy*dy);
            float cavity=0;
            for(int r:{1,3,8}){
                float ring=height(x+r,y)+height(x-r,y)+height(x,y+r)+height(x,y-r);
                cavity+=std::max(0.f,.25f*ring-h[k])/(r+1);
            }
            // Normal.xyz and modulation of linear base pigment in alpha.
            relief[i]=byte(.5f+.5f*dx*inv);
            relief[i+1]=byte(.5f+.5f*dy*inv);
            relief[i+2]=byte(.5f+.5f*inv);
            relief[i+3]=byte(paint?.36f*h[k]+.64f*grit[k]:h[k]);
            // ORM channels use glTF order. B modulates the surface's metal
            // factor, so bare aggregate and nonmetal paint stay dielectric.
            orm[i]=byte(1.f-cavity*(paint?.35f:1.3f));
            orm[i+1]=byte((paint?.57f:.79f)+(.5f-h[k])*.34f+(.5f-grit[k])*.13f);
            orm[i+2]=byte((paint?.74f:.92f)+(grit[k]-.5f)*(paint?.56f:.13f)-.21f*cavity);
            orm[i+3]=byte(h[k]);
        }
    }
};

bool upload(const Tile& tile,std::array<unsigned,2>& maps){
    constexpr GLenum anisotropy=0x84fe,maxAnisotropy=0x84ff;
    GLfloat maximum=1;
    if(SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic"))
        glGetFloatv(maxAnisotropy,&maximum);
    glGenTextures(2,maps.data());
    for(unsigned i=0;i<2;++i){
        if(!maps[i])return false;
        glBindTexture(GL_TEXTURE_2D,maps[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        if(maximum>1)glTexParameterf(GL_TEXTURE_2D,anisotropy,std::min(4.f,maximum));
        if(!uploadMipmaps(GL_RGBA8,tile.size,tile.size,GL_RGBA,i?tile.orm:tile.relief))
            return false;
    }
    return true;
}
}
