// Custom parts are model-space decorations only. None of the functions below
// mutate controls, mesh storage, the transmission, or the camera.
namespace cockpitMod {
using Item=CarModel::DashItem;

void shaft(float z0,float z1,float r,Color c){
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=24;++i){
        const float a=float(i*kPi/12),x=std::cos(a),y=std::sin(a);
        color(c,.74f+.26f*y);
        vert({r*x,r*y,z0});vert({r*x,r*y,z1});
    }
    glEnd();
    glBegin(GL_TRIANGLE_FAN);
    color(c);vert({0,0,z1});
    for(int i=0;i<=24;++i){
        const float a=float(i*kPi/12);
        vert({r*std::cos(a),r*std::sin(a),z1});
    }
    glEnd();
}

// A compact 5x7 face. The parser limits labels to A-Z, digits and spaces.
// Merge each horizontal run into a single quad.
void label(const std::string& word,float maxWidth,float maxHeight,float z,Color ink){
    constexpr unsigned char letters[][7]={
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
        {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
        {15,16,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
        {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}};
    if(word.empty())return;
    const float count=float(word.size())*6-1;
    const float cell=std::min(maxWidth/count,maxHeight/7);
    float x=-count*.5f*cell;
    glBegin(GL_QUADS);color(ink);
    for(char c:word){
        const int id=c>='A'&&c<='Z'?c-'A':c>='0'&&c<='9'?26+c-'0':-1;
        if(id>=0)for(int row=0;row<7;++row){
            const int mask=letters[id][row];
            for(int j=0;j<5;){
                if(!(mask&(16>>j))){++j;continue;}
                const float left=x+j*cell,y=(2.5f-row)*cell;
                while(j<5&&(mask&(16>>j)))++j;
                const float right=x+j*cell;
                quad({left,y,z},{right,y,z},{right,y+cell,z},{left,y+cell,z});
            }
        }
        x+=cell*6;
    }
    glEnd();
}

void plaque(const Item& item,float shade){
    // A vinyl decal on an angled face bonded to the shelf, clear of glass.
    glPushMatrix();glTranslatef(0,.014f,0);glRotatef(-24,1,0,0);
    box(-.055f,-.016f,-.007f,.055f,.016f,.002f,rubber);
    const Color base=rgbColor(item.color);
    color(base,shade);
    glBegin(GL_QUADS);
    quad({-.053f,-.014f,.0024f},{.053f,-.014f,.0024f},{.053f,.014f,.0024f},{-.053f,.014f,.0024f});
    glEnd();
    const float luma=(base.r*.21f+base.g*.72f+base.b*.07f)*shade;
    label(item.label,.099f,.021f,.0029f,luma>.48f?rubber:Color{.90f,.94f,.95f});
    glPopMatrix();
}

void pod(const Item& item,const Player& p){
    const float reading=item.label=="SPEED"?p.speed/87.f:item.label=="LOAD"?p.load:p.rpm/7750.f;
    const Color accent=backlight(item.color,trim);
    box(-.014f,-.001f,-.014f,.014f,.033f,.014f,rubber);
    glPushMatrix();glTranslatef(0,.055f,0);glRotatef(-10,1,0,0);
    shaft(-.024f,.018f,.043f,aero);
    glPushMatrix();glTranslatef(0,0,.762f);glScalef(.71f,.71f,1);
    dial(0,0,reading,accent);
    glPopMatrix();
    glTranslatef(0,-.016f,0);
    label(item.label,.038f,.008f,.025f,accent);
    glPopMatrix();
}

void gearLever(const CarModel& m,const Player& p,Color leather,Color satin,Color seam){
    glPushMatrix();
    glTranslatef(.015f+m.shifterX,.45f,-.30f+m.shifterZ);
    box(-.063f,-.005f,-.068f,.063f,.007f,.068f,satin);
    box(-.059f,.007f,-.064f,.059f,.013f,.064f,rubber);
    const float lift=.067f+m.shifterY;
    const int gear=std::clamp(p.gear,1,6)-1;
    // Short manual gate. Keep the gaiter's lower ring fixed as the top moves.
    const float dx=(gear/2-1)*.012f,dz=gear%2?.012f:-.012f;
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=24;++i){
        const float a=float(i*kPi/12),x=std::sin(a),z=std::cos(a);
        color(leather,.76f+.15f*x);vert({x*.052f,.013f,z*.057f});
        color(leather,1.35f+.34f*z);vert({dx+x*.014f,lift,dz+z*.014f});
    }
    glEnd();
    glTranslatef(dx,lift,dz);
    glRotatef(float(gear%2?7:-7),1,0,0);
    glRotatef(float((1-gear/2)*6),0,0,1);
    glPushMatrix();glRotatef(-90,1,0,0);
    shaft(-.004f,.099f,.013f,satin);
    shaft(.089f,.115f,.022f,rubber);
    shaft(.111f,.116f,.027f,seam);
    shaft(.116f,.155f,.031f,leather);
    shaft(.155f,.16f,.024f,satin);
    glPopMatrix();
    glTranslatef(0,.143f,.022f);
    glRotatef(-28,1,0,0);
    box(-.016f,-.018f,-.008f,.016f,.018f,.010f,rubber);
    glTranslatef(-.006f,-.012f,.743f);glScalef(.68f,.68f,1);
    dashboardNumber(0,0,gear+1,seam,1);
    glPopMatrix();
}

template<class Draw>
void pedals(const CarModel& m,const Player& p,Color satin,Draw draw){
    glPushMatrix();
    glTranslatef(-.397f+m.pedalX,.548f+m.pedalY,-.571f+m.pedalZ);
    glScalef(m.pedalScale,m.pedalScale,m.pedalScale);
    float travel[]={p.clutchPedal,p.brakePedal,p.gasPedal};
    for(int i=0;i<3;++i){
        const auto& part=m.footwell[i];if(part.hidden)continue;
        const float x=i==0?-.127f:i==1?-.006f:.111f;
        const float w=i==0?.04f:i==1?.047f:.026f,h=i==2?.075f:.046f;
        glPushMatrix();glTranslatef(x+part.x,part.y,part.z+(i==2?-.023f:0));
        box(-.016f,-.013f,-.135f,.016f,.015f,.013f,aero);
        glRotatef(-16+travel[i]*(i==0?25:18),1,0,0);
        box(-.009f,-.204f,-.009f,.009f,0,.009f,rubber);
        glTranslatef(0,i==2?-.223f:-.197f,.01f);
        glScalef(part.scale,part.scale,part.scale);
        if(part.mesh)draw(part.mesh);
        else{
            box(-w,-h,-.008f,w,h,.009f,satin);
            for(int j=-2;j<=2;++j){
                float y=j*h*.36f;
                box(-w*.82f,y-.0035f,.009f,w*.82f,y+.0035f,.012f,rubber);
            }
        }
        glPopMatrix();
    }
    glPopMatrix();
}

void passenger(bool pet,Color leather){
    const Color coat=pet?Color{.66f,.38f,.18f}:Color{.12f,.23f,.37f};
    Color face=pet?coat:Color{.72f,.50f,.36f};
    box(-.18f,0,-.17f,.18f,.09f,.18f,leather);
    box(-.18f,.07f,.17f,.18f,.70f,.23f,leather);
    if(pet)glScalef(.72f,.72f,.72f);
    box(-.143f,.09f,-.09f,.143f,.5f,.15f,coat);
    box(-.103f,.49f,-.07f,.103f,.705f,.115f,face);
    box(-.108f,.68f,-.075f,.108f,.732f,.12f,pet?coat:rubber);
    for(float s:{-1.f,1.f}){
        float x=s*.05f;
        box(x-.01f,.61f,-.077f,x+.01f,.629f,-.07f,rubber);
        if(pet)box(x*2-.03f,.565f,-.054f,x*2+.03f,.705f,.05f,leather);
        box(x*3-.031f,.14f,-.12f,x*3+.031f,.46f,.02f,coat);
        box(x*1.5f-.06f,.09f,-.32f,x*1.5f+.06f,.19f,-.04f,pet?coat:rubber);
    }
    if(pet)box(-.05f,.508f,-.14f,.05f,.57f,-.07f,leather);
}

void tint(const CarModel& model){
    // Depth-tested cabin glass, never the roadway framebuffer or HUD.
    glPushAttrib(GL_ENABLE_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT);
    glDisable(GL_FOG);glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
    color(rgbColor(model.glassTint),1,std::clamp(model.tintAlpha,0.f,.22f));
    glBegin(GL_QUADS);
    quad({-.753f,.801f,-1.05f},{.753f,.801f,-1.05f},{.684f,1.33f,-.249f},{-.684f,1.33f,-.249f});
    for(float side:{-1.f,1.f}){
        quad({side*.799f,.836f,-1.059f},{side*.799f,.836f,.75f},
             {side*.739f,1.34f,.75f},{side*.739f,1.34f,-.198f});
    }
    glEnd();
    glPopAttrib();
}
void mirrorMount(const CarModel& m){
    // A fixed base and a tapered stem joining the new housing pivot. Both
    // doors use the same geometry after the caller reflects the X axis.
    const float x=.912f+m.mirrorX,y=.918f+m.mirrorY,z=-.742f+m.mirrorZ;
    box(.751f,.832f,-.777f,.813f,.868f,-.704f,rubber);
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=12;++i){
        const float a=float(i*kPi/6),s=std::sin(a),c=std::cos(a);
        color(rubber,1.45f+.38f*s);
        vert({.78f,.848f+s*.017f,-.740f+c*.029f});
        vert({x,y+s*.014f,z+c*.012f});
    }
    glEnd();
    glTranslatef(x,y,z);glRotatef(m.mirrorYaw,0,1,0);
    glScalef(m.mirrorScale,m.mirrorScale,m.mirrorScale);
    glTranslatef(-.912f,-.918f,.742f);
}

void attachment(const Mesh& source,unsigned paint,unsigned trimColor){
    glBegin(GL_TRIANGLES);
    for(const auto& t:*source){
        unsigned c=t.rgb==0x1000000?paint:t.rgb==0x3000000?trimColor:t.rgb;
        color(rgbColor(c),t.shade);
        for(auto v:t.v)glVertex3f(v.x,v.y,v.z);
    }
    glEnd();
}
} // namespace cockpitMod
