// Image data is loaded once per world and shared by all split-screen views.
void WorldRenderer::loadSky(){
    if(skyChecked_||content.skyImage.empty())return;
    skyChecked_=true;
    auto bytes=(const unsigned char*)content.skyImage.data();
    int n=int(content.skyImage.size()),w=0,h=0,channels=0;
    if(!stbi_info_from_memory(bytes,n,&w,&h,&channels)||w>8192||h<2||h>4096||
       (w!=2*h&&w!=6*h)||w*h>16777216){SDL_Log("Invalid sky image. Using default sky.");return;}
    GLint maxWidth=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxWidth);
    if(w>maxWidth){SDL_Log("Sky image exceeds GPU texture limit");return;}
    auto data=stbi_load_from_memory(bytes,n,&w,&h,&channels,4);
    if(!data){SDL_Log("Unreadable panorama. Using default sky.");return;}
    glGenTextures(1,&skyTexture_);
    glBindTexture(GL_TEXTURE_2D,skyTexture_);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
    stbi_image_free(data);
    skyFace_=w==6*h?h:0;
    GLint allocated=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&allocated);
    if(!allocated){glDeleteTextures(1,&skyTexture_);skyTexture_=0;SDL_Log("Sky texture allocation failed");}
}
void WorldRenderer::customSky()const{
    if(skyTexture_){
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,skyTexture_);
        glColor4f(1,1,1,1);
        if(skyFace_){
            // Horizontal strip in front, right, back, left, top, bottom order.
            glBegin(GL_QUADS);
            for(int face=0;face<6;++face)for(int corner=0;corner<4;++corner){
                float x=corner==1||corner==2?1:-1,y=corner>=2?1:-1;
                float margin=.5f/skyFace_;
                glTexCoord2f((face+(x>0?1-margin:margin))/6,y>0?margin:1-margin);
                constexpr float d=900;
                if(face==0)point(d*x,d*y,-d);
                if(face==1)point(d,d*y,d*x);
                if(face==2)point(-d*x,d*y,d);
                if(face==3)point(-d,d*y,-d*x);
                if(face==4)point(d*x,d,d*y);
                if(face==5)point(d*x,-d,-d*y);
            }
            glEnd();
        }else for(int j=0;j<32;++j){
            glBegin(GL_QUAD_STRIP);
            for(int i=0;i<=96;++i)for(int k=0;k<2;++k){
                float u=i/96.f,v=(j+k)/32.f,a=(u-.5f)*2*pi,b=(.5f-v)*pi;
                float r=1300*std::cos(b);
                glTexCoord2f(u,v);point(r*std::sin(a),1300*std::sin(b),-r*std::cos(a));
            }
            glEnd();
        }
        glDisable(GL_TEXTURE_2D);
    }
    if(content.skyMesh){
        glBegin(GL_TRIANGLES);
        for(auto& t:*content.skyMesh){
            color(hexRgb(t.rgb&0xffffff));
            for(auto p:t.v)point(p.x*12,p.y*12,p.z*12);
        }
        glEnd();
    }
}