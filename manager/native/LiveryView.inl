namespace wrap=median::wrap;
struct LiveryView {
    struct Option {std::string title;fs::path folder;int style;};
    std::vector<Option> cars;
    int car=0,view=0,active=0;
    bool dirty=false,testing=false;
    std::string id;
    median::Mesh mesh;
    wrap::Layers layers;
    ImVec2 pos{},span{};
    float length=4.5f,height=1.5f,width=2;
    float initialWidth=1;
    void open(const Library& lib){
        initialWidth=1;
        for(auto& id:lib.active)if(lib.items.count(id))
            for(auto& [k,v]:lib.items.at(id).manifest.entries)
                if(k=="manager.decal_size")initialWidth=v=="small"?.35f:v=="wide"?1.75f:1.f;
        cars={{"Coupe",{},0},{"Sable GT",{},1},{"Rally RS",{},2},{"Kestrel R",{},3},{"Arden Touring",{},4}};
        for(auto& [name,p]:lib.items)if(p.problem.empty()&&p.vehiclePreview)
            cars.push_back({p.title+"  /  "+name,p.folder,-1});
        select(0);
    }
    void select(int next){
        const auto& c=cars.at(next);
        median::CarModel m;
        if(c.style<0)m=median::liveryModel(c.folder);
        else m.style=median::CarModel::Style(c.style);
        auto target=wrap::key(m);
        auto geometry=wrap::geometry(m);
        auto file=testing?fs::path{}:wrap::path(target);
        wrap::Layers saved;
        if(!testing&&plain(file)){
            saved=wrap::unpack(target,read(file,wrap::maxFile));
            for(auto& l:saved)l.art->upload();
        }
        mesh=geometry;id=target;car=next;dirty=false;
        length=width=height=0;
        for(auto& t:*mesh)for(auto v:t.v){
            width=std::max(width,std::abs(v.x)*2);
            length=std::max(length,std::abs(v.z)*2);
            height=std::max(height,v.y);
        }
        layers=std::move(saved);active=0;view=layers.empty()?0:layers.front().side;
    }
    void importFile(const fs::path& path,bool png){
        require(plain(path),"Select a regular file.");
        auto bytes=read(path,wrap::maxFile);
        auto next=layers;
        if(png){
            wrap::Layer l;l.width=initialWidth;l.side=view;l.y=view==2?0:std::min(height*.36f,.62f);
            wrap::add(next,l,std::move(bytes));
        }else next=wrap::unpack(id,bytes);
        for(auto& l:next)l.art->upload();
        layers=std::move(next);active=std::max(0,int(layers.size())-1);
        if(!layers.empty())view=layers[active].side;
        dirty=true;
    }
    void save(const fs::path& out){
        auto dir=out.parent_path();fs::create_directories(dir);
        require(plain(dir,true),"Invalid livery destination.");
        Temporary tmp(dir);
        write(tmp.dir/"design",wrap::pack(id,layers));
        require(median::replaceFile(tmp.dir/"design",out),"Could not save the livery.");
    }
    static void render(const ImDrawList*,const ImDrawCmd* cmd){
        auto& v=*static_cast<LiveryView*>(cmd->UserCallbackData);
        auto scale=ui::GetIO().DisplayFramebufferScale;
        int w=int(v.span.x*scale.x),h=int(v.span.y*scale.y);
        if(w<1||h<1||!v.mesh)return;
        int x=int(v.pos.x*scale.x),y=int((ui::GetIO().DisplaySize.y-v.pos.y)*scale.y)-h;
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glViewport(x,y,w,h);glScissor(x,y,w,h);glEnable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glClear(GL_DEPTH_BUFFER_BIT);
        glDepthFunc(GL_LEQUAL);glDisable(GL_TEXTURE_2D);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        float ratio=float(w)/h,extent=std::max((v.view<2?v.length:v.width)/ratio,v.view==2?v.length:v.height)*.58f;
        glOrtho(-extent*ratio,extent*ratio,-extent,extent,-15,15);
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        if(v.view!=2)glTranslatef(0,-v.height*.5f,0);
        if(v.view==2)glRotatef(90,1,0,0);
        else glRotatef(v.view==0?90:v.view==1?-90:v.view==3?180:0,0,1,0);
        glBegin(GL_TRIANGLES);
        for(auto& t:*v.mesh){
            float b=std::clamp(t.shade,.35f,1.3f);
            if(t.rgb==0x1000000)glColor3f(.46f*b,.60f*b,.71f*b);
            else glColor3ub((t.rgb>>16)&255,(t.rgb>>8)&255,t.rgb&255);
            for(auto p:t.v)glVertex3f(p.x,p.y,p.z);
        }
        glEnd();
        wrap::overlay(v.layers,*v.mesh);
        glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }
};
