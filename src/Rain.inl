float WorldRenderer::rainExposure(double s)const {return exposureAt(s);}

// Camera-relative rain volume. Depth-test against vehicles, overhead spans
// and the ground, then draw the solid cabin in front of the glass.
void WorldRenderer::precipitation(const RoadView& v,const std::vector<Car>& traffic,const Vehicles* vehicles,Body body) const {
    const bool leaves=content.precipitation==1;
    const auto& surface=(v.car?*v.car:content.player).glass;
    const bool dirty=cameraIndex_==1&&(surface.dust>0||surface.fog>0);
    const bool parked=vehicles&&cameraIndex_==1&&!surface.disabled;
    if(v.menu||!v.weather||(!parked&&!dirty&&!leaves&&rain_<.02f&&glassWet_<.02f&&wiperPhase_==0))return;
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    const int q=std::clamp(v.quality,0,3);
    const bool cabin=cameraIndex_==1;
    const float wind=content.wind*(1.4f+1.1f*std::sin(time_*.46f));
    const float pace=std::clamp(v.speed,0.f,95.f);
    const float eyeX=float(eyeX_-cameraOriginX_),eyeZ=trackZ(eyeS_,v.s);
    const auto& fx=content.weatherFx;
    const int count=int(fx.density*(q==0?310:q==1?450:q==2?590:840)*std::clamp(tangentX_*.87f,.65f,1.55f));
    auto wrap=[](double x){return float(x-std::floor(x));};
    // Each ribbon has a trailing end farther away along the car's travel.
    // Wrapping the depth interval keeps memory fixed, even in split screen.
    glBegin(GL_QUADS);
    if(leaves)for(int i=0;i<count/3;++i){
        unsigned seed=unsigned(i)*73;
        float d=2+28*wrap(random(seed)-eyeS_/28.);
        float side=(2*wrap(random(seed+1)+time_*.03*content.wind)-1)*d*tangentX_;
        float depth=d*cosYaw_-side*sinYaw_;
        if(depth<1.3f||exposureAt(eyeS_+depth)<.5f)continue;
        float x=eyeX+sinYaw_*d+side*cosYaw_,z=eyeZ-depth;
        float y=8*wrap(random(seed+2)-weatherTime_*.18*fx.fall);
        float r=.047f*fx.width*std::sin(time_*5+i);
        glColor4f(.67f,.21f+.33f*random(seed+3),.075f,.84f);
        point(x-r,y,z);point(x,y+.036f,z);point(x+r,y,z);point(x,y-.03f,z+.02f);
    }
    for(int i=0;rain_>.02f&&i<count;++i){
        unsigned seed=unsigned(i)*83+191;
        const float u=wrap(random(seed+2)-eyeS_/23.);
        const float d=1.65f+23*u;
        const float side=(2*wrap(random(seed+3)+rainTravel_*.042)-1)*d*tangentX_*1.07f;
        const float depth=d*cosYaw_-side*sinYaw_;
        if(depth<1.22f)continue;
        float y=eyeY_+(wrap(random(seed+4)-rainTravel_*fx.fall*(.64+.39*random(seed+5)))*2-1)*d*tangentY_;
        if(y<0||y>13)continue;
        float open=exposureAt(eyeS_+depth);
        if(open<=0)continue;
        const float x=eyeX+sinYaw_*d+side*cosYaw_,z=eyeZ-depth;
        const float duration=.010f+.009f*random(seed+7);
        const float dy=duration*fx.fall*(11+7*random(seed+8)),dz=duration*pace;
        const float dx=dz*sinYaw_-wind*duration;
        const float r=fx.width*.00116f*d*tangentY_;
        float opacity=rain_*open*(.22f+.34f*random(seed+6))*smooth(0,.08f,u)*(1-smooth(.87f,1,u));
        glColor4f((fx.tint>>16)/255.f,((fx.tint>>8)&255)/255.f,(fx.tint&255)/255.f,opacity);
        point(x-r,y,z);point(x+r,y,z);
        glColor4f(.56f,.7f,.83f,0);
        point(x+dx+r*.34f,y+dy,z+dz);point(x+dx-r*.34f,y+dy,z+dz);
    }
    glEnd();
    // Short, translucent wakes anchored to the rear tires.
    if(q&&rain_>.08f&&glow_){
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,glow_);
        glBegin(GL_QUADS);
        auto spray=[&](double at,float lateral,float speed,float width,float length){
            if(speed<11||at<v.s-2||at>v.s+76)return;
            const float x=trackX(at,lateral,v.s),z=trackZ(at,v.s)+length;
            if(q==3&&!ultra.ready&&at>v.s+3){
                for(float side:{-1.f,1.f}){
                    float mid=x+side*width*.66f;
                    glColor4f(.94f,.085f,.035f,.43f*rain_);
                    texPoint(mid-.38f,.016f,z,0,0);texPoint(mid+.38f,.016f,z,1,0);
                    texPoint(mid+.55f,.016f,z+4,1,1);texPoint(mid-.55f,.016f,z+4,0,1);
                }
            }
            for(float side:{-1.f,1.f})for(int j=0;j<3;++j){
                float f=wrap(rainTravel_*3.2+j/3.+side*.16);
                float w=.47f+f*.72f;
                glColor4f(.65f,.74f,.82f,rain_*.21f*smooth(11,38,speed)*(1-f)*smooth(0,.17f,f));
                softQuad(x+side*(width-.09f+f*.24f),.14f+f*.31f,z+f*2.7f,w,w*.67f);
            }
        };
        for(const auto& c:traffic)spray(c.s,c.x,c.speed,c.halfWidth,c.halfLength);

        glEnd();glDisable(GL_TEXTURE_2D);
    }
    if(vehicles&&(cabin||cameraIndex_==0)&&(parked||dirty||glassWet_>.02f||wiperPhase_>0)){
        glPushMatrix();
        glTranslatef(v.lateral,0,0);
        glRotatef(-float((roadHeading(v.s)+v.yaw)*180/kPi),0,1,0);
        const auto& car=vehicles->mountGlass(cabin,v.cameraFx,body);
        auto glass=[](float x,float t){point(x,t,0);};
        const auto& g=car.glass;
        const float scale=g.length/.60f;
        const float angle=g.rest+g.sweep*(.5f-.5f*std::cos(float(wiperPhase_)*2*pi));
        auto blade=[&](float pivot,float distance,float offset){
            distance*=scale;
            glass(pivot+distance*std::cos(angle)-offset*std::sin(angle),
                  distance*std::sin(angle)+offset*std::cos(angle));
        };
        auto tint=[](unsigned rgb,float gain,float alpha){
            glColor4f(((rgb>>16)&255)*gain,((rgb>>8)&255)*gain,(rgb&255)*gain,alpha);
        };
        auto swept=[&](float x,float t,float arc){
            if(g.disabled||arc<=0)return false;
            for(float pivot:{g.left,g.right}){
                const float u=x-pivot,d2=u*u+t*t;
                if(d2>g.length*g.length||d2<.071f*g.length*g.length)continue;
                const float a=std::atan2(t,u);
                if(a>=g.rest&&a<=g.rest+arc*g.sweep)return true;
            }
            return false;
        };
        glBegin(GL_QUADS);
        for(int i=0;cabin&&glassWet_>.001f&&i<int((65+q*48)*g.drops);++i){
            unsigned seed=23+i*131;
            float age=wrap(random(seed)+rainTravel_*(.32+.38*random(seed+1)));
            float t=.019f+.83f*random(seed+2)-age*age*(.045f-.0014f*pace);
            float x=(random(seed+3)*2-1)*(.66f-.09f*t);
            if(t<.012f)continue;
            float alpha=glassWet_*.66f*smooth(0,.15f,age)*(1-age);
            if(!g.disabled)for(float pivot:{g.left,g.right}){
                float u=x-pivot;
                if(u*u+t*t>g.length*g.length||u*u+t*t<.071f*g.length*g.length)continue;
                float a=std::atan2(t,u);
                if(a<g.rest||a>g.rest+g.sweep)continue;
                // Time since either blade last passed this location.
                float phase=std::acos(std::clamp(1-2*(a-g.rest)/g.sweep,-1.f,1.f))/(2*pi);
                float since=std::min(wrap(wiperPhase_-phase),wrap(wiperPhase_+phase));
                alpha*=smooth(.025f,.55f,since);
            }
            const float r=.0013f+.0028f*random(seed+4);
            glColor4f(.08f,.17f,.21f,alpha);
            glass(x-r,t);glass(x,t-r*1.6f*g.streak);glass(x+r,t);glass(x,t+r);
            glColor4f(.82f,.94f,1,alpha*1.72f);
            glass(x-r,t);glass(x+r*.43f,t+.3f*r);glass(x+r*.5f,t+.74f*r);glass(x,t+r);
        }
        if(cabin&&g.fog>0){
            tint(g.hazeColor,1.f/255,.48f*g.fog);
            glass(-.69f,0);glass(.69f,0);glass(.61f,1);glass(-.61f,1);
        }
        for(int i=0;cabin&&i<int(380*g.dust);++i){
            float t=random(i+711),x=(random(i+151)*2-1)*(.68f-.08f*t),r=.001f+.006f*random(i+512);
            const float residue=g.wash>0&&swept(x,t,washedArc_)?1-g.wash:1;
            tint(g.dirtColor,1.f/255,.35f*g.dust*residue);
            glass(x-r,t);glass(x,t-r);glass(x+r,t);glass(x,t+r);
        }
        glEnd();

        if(!g.disabled)for(float pivot:{g.left,g.right}){
            if(car.wiperMesh){
                glBegin(GL_TRIANGLES);
                for(const auto& tri:*car.wiperMesh){
                    auto c=tri.rgb<=0xffffff?tri.rgb:0x20252b;
                    glColor4ub((c>>16)&255,(c>>8)&255,c&255,255);
                    for(auto p:tri.v){
                        p.x*=scale;
                        float t=p.x*std::sin(angle)+p.y*std::cos(angle);
                        point(pivot+p.x*std::cos(angle)-p.y*std::sin(angle),t,p.z);
                    }
                }
                glEnd();continue;
            }
            glBegin(GL_QUADS);
            auto strip=[&](float a,float b,float y,float z,float w,float h,float tone){
                tint(g.bladeColor,tone/206.f,1);
                blade(pivot,a,y-w);blade(pivot,b,z-h);blade(pivot,b,z+h);blade(pivot,a,y+w);
            };
            strip(0,.29f,0,.035f,.012f,.006f,.052f);
            strip(.29f,.39f,.035f,0,.006f,.005f,.08f);
            strip(.02f,.28f,.009f,.04f,.0015f,.001f,.29f);
            strip(.16f,.60f,0,0,.006f,.005f,.023f);
            if(car.beamWiper){
                strip(.16f,.38f,.004f,.009f,.002f,.006f,.12f);
                strip(.38f,.60f,.009f,.004f,.006f,.002f,.12f);
            }else for(float s:{-1.f,1.f}){
                strip(.38f,.38f+s*.12f,.018f,.01f,.004f,.003f,.14f);
                strip(.38f+s*.12f,.38f+s*.18f,.01f,.004f,.003f,.002f,.085f);
            }
            strip(.363f,.401f,.008f,.008f,.014f,.014f,.065f);
            strip(-.012f,.018f,0,0,.017f,.017f,.09f);
            glEnd();
        }
        glPopMatrix();
    }
    glPopAttrib();
}
