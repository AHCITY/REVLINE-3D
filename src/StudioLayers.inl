// Geometry is shared by all instances of a source mesh. Positions and
// texture scale stay outside the display list so each instance can animate.
void WorldRenderer::drawLayers(const RoadView& view){
    glPushAttrib(GL_ENABLE_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    const double heading=roadHeading(view.s);
    for(int pass=0;pass<2;++pass)for(const auto& layer:content.layers){
        if((layer.opacity<1)!=bool(pass)||layer.opacity==0)continue;
        float y=layer.y+layer.bob*float(std::sin(2*pi*weatherTime_/layer.period));
        double s=view.s-layer.z*std::cos(heading)-layer.x*std::sin(heading);
        float x=view.lateral+float(roadCenter(view.s)-roadCenter(s)+layer.x*std::cos(heading)-layer.z*std::sin(heading));
        if(!visible(s,x,y,layer.radius))continue;
        glPushMatrix();glTranslatef(layer.x,y,layer.z);
        glRotatef(float(std::fmod(weatherTime_*layer.spin,360.)),0,1,0);
        if(pass){glEnable(GL_BLEND);glDepthMask(GL_FALSE);}
        else {glDisable(GL_BLEND);glDepthMask(GL_TRUE);}
        unsigned texture=0;
        if(layer.image!="none"){
            auto [it,fresh]=layerTextures_.try_emplace(layer.image,0);
            if(fresh){
                const auto& png=content.art.at(layer.image);
                int w,h,n;
                auto data=stbi_load_from_memory((const unsigned char*)png.data(),int(png.size()),&w,&h,&n,4);
                if(data){
                    glGenTextures(1,&it->second);glBindTexture(GL_TEXTURE_2D,it->second);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
                    stbi_image_free(data);
                }else SDL_Log("Cannot decode layer texture %s",layer.image.c_str());
            }
            texture=it->second;
        }
        if(texture){
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            glMatrixMode(GL_TEXTURE);glPushMatrix();glScalef(1/layer.tile,1/layer.tile,1);glMatrixMode(GL_MODELVIEW);
        }else glDisable(GL_TEXTURE_2D);
        if(ultra.ready&&ultra.studio.id&&!content.emitters.empty())
            Ultra::set(ultra.studio.params,content.studioRough,content.studioMetal,content.studioAmbient,texture?layer.tile:0.f);
        // Translucent instances retain their own per-instance alpha.
        auto& list=layerLists_[layer.mesh];
        auto emit=[&]{
            glBegin(GL_TRIANGLES);
            for(const auto& t:*layer.mesh){
                auto c=shade(hexRgb(t.rgb==0x1000000?0xffffff:t.rgb&0xffffff),(t.rgb&0x2000000)?1.f:t.shade);
                glColor4f(c.r,c.g,c.b,layer.opacity);
                auto a=t.v[0],b=t.v[1],d=t.v[2];
                float nx=std::abs((b.y-a.y)*(d.z-a.z)-(b.z-a.z)*(d.y-a.y));
                float ny=std::abs((b.z-a.z)*(d.x-a.x)-(b.x-a.x)*(d.z-a.z));
                float nz=std::abs((b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x));
                for(auto p:t.v){
                    glTexCoord3f(nx>ny&&nx>nz?p.z:p.x,ny>=nx&&ny>nz?p.z:-p.y,(t.rgb&0x2000000)?1.f:0.f);
                    point(p.x,p.y,p.z);
                }
            }
            glEnd();
        };
        if(!pass&&!list){
            list=glGenLists(1);
            if(list){glNewList(list,GL_COMPILE);emit();glEndList();}
        }
        if(!pass&&list)glCallList(list);else emit();
        if(texture){glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);}
        glPopMatrix();
    }
    glPopAttrib();
}
