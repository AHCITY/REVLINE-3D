#pragma once
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <vector>

namespace median {
// CPU box filter for the game's power-of-two byte textures. Works on compatibility GL
// without GLU or an extension loader. Only used during resource creation.
inline bool uploadMipmaps(GLint internal,int w,int h,GLenum format,const std::vector<unsigned char>& bytes) {
    const int channels=format==GL_RGBA?4:1;
    if(w<1||h<1||(w&(w-1))||(h&(h-1))||bytes.size()!=size_t(w)*h*channels) return false;
    GLint alignment;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    auto src=bytes.data();
    std::vector<unsigned char> smaller;
    for(int level=0;;++level) {
        glTexImage2D(GL_TEXTURE_2D,level,internal,w,h,0,format,GL_UNSIGNED_BYTE,src);
        if(w==1&&h==1) break;
        const int nw=std::max(1,w/2),nh=std::max(1,h/2);
        if(smaller.empty()) smaller.resize(nw*nh*channels);
        const int dx=w>1?channels:0,dy=h>1?w*channels:0;
        for(int y=0;y<nh;++y) for(int x=0;x<nw;++x) for(int c=0;c<channels;++c) {
            auto p=src+2*(y*w+x)*channels+c;
            smaller[(y*nw+x)*channels+c]=(p[0]+p[dx]+p[dy]+p[dx+dy]+2)/4;
        }
        src=smaller.data();
        w=nw; h=nh;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
    return glGetError()==GL_NO_ERROR;
}
} // namespace median
