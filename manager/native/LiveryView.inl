namespace wrap=median::wrap;
struct LiveryView {
    struct Option {std::string title;fs::path folder;int style;std::string stamp;};
    bool selected=true,registryDirty=false;
    std::vector<Option> cars;
    int car=0,view=0,active=0;
    bool dirty=false,testing=false;
    std::string id;
    median::Mesh mesh;
    wrap::Layers layers;
    ImVec2 pos{},span{};
    float length=4.5f,height=1.5f,width=2;
    float initialWidth=1;
    struct State {wrap::Layers layers;int active;unsigned revision;};
    std::deque<State> undo,redo;
    unsigned revision=0,savedRevision=0,serial=0;
    int paint=0;
    float zoom=1,panX=0,panY=0,yaw=130,pitch=13,targetYaw=130,targetPitch=13;
    bool studio=true,grid=false,dragging=false,adjusting=false;
    bool snap=false,handles=true;
    int grip=-1;
    bool pickPending=false,clickCandidate=false;
    ImVec2 pickPos{};
    void pickAt(float depth){
        selected=false;
        if(depth>=1||depth<0)return;
        float u=2*extent()/span.y;
        float x=(pickPos.x-pos.x-span.x*.5f)*u-panX;
        float y=(pos.y+span.y*.5f-pickPos.y)*u-panY;
        float z=24-48*depth,a=pitch*.01745329252f,b=yaw*.01745329252f;
        float d=z*std::cos(a)-y*std::sin(a);
        median::Vertex p{x*std::cos(b)-d*std::sin(b),height*.5f+y*std::cos(a)+z*std::sin(a),x*std::sin(b)+d*std::cos(b)};
        if(!model.body){p.x*=.94f/model.halfWidth;p.z*=2.22f/model.halfLength;}
        for(int i=int(layers.size())-1;i>=0;--i){
            auto& l=layers[i];
            if(l.hidden||l.opacity==0||(!studio&&l.side!=view))continue;
            auto q=wrap::project(p,l.side);
            if(q.z<0)continue;
            float t=l.angle*.01745329252f,dx=q.x-l.x,dy=q.y-l.y;
            float tx=.5f+(l.mirror?-1:1)*(std::cos(t)*dx+std::sin(t)*dy)/l.width;
            float ty=.5f+(std::sin(t)*dx-std::cos(t)*dy)*l.art->w/(l.width*l.art->h);
            if(tx<0||tx>=1||ty<0||ty>=1)continue;
            auto pixel=size_t(ty*l.art->h)*l.art->w+size_t(tx*l.art->w);
            if(pixel/8>=l.art->coverage.size()||!(l.art->coverage[pixel/8]&(1u<<(pixel%8))))continue;
            active=i;selected=true;view=l.side;break;
        }
    }
    ImVec2 start{};
    float startX=0,startY=0,startAngle=0,startWidth=0;
    bool nudging=false;
    median::CarModel model;
    std::unique_ptr<median::WorldRenderer> world;
    median::Vehicles engine;
    std::future<median::CarModel> loading;
    int pending=-1;
    GLuint panels=0;
    ~LiveryView(){if(panels)glDeleteLists(panels,5);if(world)engine.release();}
    // Favor a broad, outward paint face instead of the model origin (often
    // the chassis on a truck). The incenter stays inside the selected face.
    bool center(wrap::Layer& l)const{
        float best=0;
        for(auto& t:*mesh)if(t.rgb==0x1000000&&wrap::panel(t)==l.side){
            auto a=wrap::project(t.v[0],l.side),b=wrap::project(t.v[1],l.side),c=wrap::project(t.v[2],l.side);
            auto length=[](auto p,auto q){return std::hypot(p.x-q.x,p.y-q.y);};
            float u=length(b,c),v=length(c,a),w=length(a,b),p=u+v+w;
            if(p<.001f)continue;
            float score=std::abs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x))/p;
            if(score>best){best=score;l.x=(a.x*u+b.x*v+c.x*w)/p;l.y=(a.y*u+b.y*v+c.y*w)/p;}
        }
        return best>0;
    }
    void remember(){
        undo.push_back({layers,active,revision});
        redo.clear();dirty=true;revision=++serial;
        // Keep shared image buffers once across history, evicting old imports first.
        std::set<const wrap::Artwork*> seen;
        size_t pixels=0;
        for(auto& state:undo)for(auto& layer:state.layers)if(seen.insert(layer.art.get()).second)
            pixels+=layer.art->w*layer.art->h;
        if(pixels>wrap::maxPixels*2){
            auto latest=std::move(undo.back());undo.clear();undo.push_back(std::move(latest));
        }
        if(undo.size()>48)undo.pop_front();
    }
    void history(bool forward){
        auto& from=forward?redo:undo;
        if(from.empty())return;
        (forward?undo:redo).push_back({layers,active,revision});
        auto state=std::move(from.back());from.pop_back();
        layers=std::move(state.layers);active=state.active;
        selected=true;revision=state.revision;dirty=revision!=savedRevision;
        if(!layers.empty())focus(layers[active].side);
    }
    void focus(int side){
        studio=side<0;
        if(!studio)view=side;
        constexpr float angles[]={90,-90,0,180,0};
        targetYaw=studio?130:angles[side];targetPitch=studio?13:side==2?90:0;
        yaw=targetYaw+std::remainder(yaw-targetYaw,360.f);
        zoom=1;panX=panY=0;
    }
    float extent()const{
        float rad=std::abs(yaw)*.017453293f,tilt=pitch*.017453293f;
        float x=std::abs(std::cos(rad)),z=std::abs(std::sin(rad));
        float wide=width*x+length*z,tall=height*std::cos(tilt)+(length*x+width*z)*std::sin(tilt);
        return .59f*std::max(wide*span.y/std::max(1.f,span.x),tall)/zoom;
    }
    void request(int next){
        if(loading.valid())return;
        auto folder=cars.at(next).folder;
        if(folder.empty()){select(next);return;}
        pending=next;
        loading=std::async(std::launch::async,[folder]{return median::liveryModel(folder);});
    }
    void clone(bool opposite){
        auto copy=layers.at(active);copy.locked=false;
        if(opposite){copy.side=1-copy.side;copy.x=-copy.x;copy.angle=-copy.angle;copy.mirror=!copy.mirror;}
        else copy.x+=copy.x>0?-.08f:.08f;
        size_t bytes=copy.art->png.size(),pixels=copy.art->w*copy.art->h;
        for(auto& l:layers){bytes+=l.art->png.size();pixels+=l.art->w*l.art->h;}
        require(layers.size()<10&&pixels<=wrap::maxPixels&&bytes<=wrap::maxFile-4096,"Layer or image budget reached. Remove a layer or use smaller PNGs.");
        remember();layers.insert(layers.begin()+active+1,copy);++active;focus(copy.side);
    }
    void open(const Library& lib,bool retain=false){
        auto prior=retain?cars.at(car):Option{};
        registryDirty=false;
        initialWidth=1;
        for(auto& id:lib.active)if(lib.items.count(id))
            for(auto& [k,v]:lib.items.at(id).manifest.entries)
                if(k=="manager.decal_size")initialWidth=v=="small"?.35f:v=="wide"?1.75f:1.f;
        cars={{"Coupe",{},0},{"Sable GT",{},1},{"Rally RS",{},2},{"Kestrel R",{},3},{"Arden Touring",{},4}};
        for(auto& name:lib.active){
            auto it=lib.items.find(name);if(it==lib.items.end())continue;
            auto& p=it->second;
            if(p.problem.empty()&&p.vehiclePreview)
                cars.push_back({p.title+"  [MOD]  "+name+"  v"+p.version,p.folder,-1,p.sourceDigest});
        }
        if(retain)for(size_t i=0;i<cars.size();i++){
            if(cars[i].style!=prior.style||cars[i].folder!=prior.folder)continue;
            car=int(i);
            if(cars[i].stamp!=prior.stamp){select(0);request(int(i));}
            return;
        }
        select(0);
    }
    void select(int next,median::CarModel m={}){
        const auto& c=cars.at(next);
        if(c.style<0){if(!m.body)m=median::liveryModel(c.folder);}
        else {
            median::Crew stock;stock.load({},0,0);
            m=stock.roster.at(c.style).model;
        }
        auto target=wrap::key(m);
        auto geometry=wrap::geometry(m);
        auto file=testing?fs::path{}:wrap::path(target);
        wrap::Layers saved;
        if(!testing&&plain(file)){
            saved=wrap::unpack(target,read(file,wrap::maxFile));
            for(auto& l:saved)l.art->upload(true);
        }
        if(!world){
            world=std::make_unique<median::WorldRenderer>();
            engine.init(*world);
            engine.draftData=this;
            engine.draftPaint=[](const void* data){
                auto& v=*static_cast<const LiveryView*>(data);
                if(!v.layers.empty())wrap::overlay(v.layers,*v.mesh,v.panels);
            };
        }
        std::array<median::CarModel,4> team{};
        team[0]=m;engine.prepareTeam(team,1);engine.useCar(0);
        if(panels)glDeleteLists(panels,5);
        panels=wrap::compilePanels(*geometry);
        model=m;selected=true;undo.clear();redo.clear();revision=savedRevision=serial=0;
        mesh=geometry;id=target;car=next;dirty=false;
        length=width=height=0;
        for(auto& t:*mesh)for(auto v:t.v){
            width=std::max(width,std::abs(v.x)*2);
            length=std::max(length,std::abs(v.z)*2);
            height=std::max(height,v.y);
        }
        height=std::max(height,1.1f);
        layers=std::move(saved);active=0;view=layers.empty()?0:layers.front().side;
        focus(-1);yaw=targetYaw;pitch=targetPitch;
    }
    void importFile(const fs::path& path,bool png){
        require(plain(path),"Select a regular file.");
        auto bytes=read(path,png?wrap::maxFile:liveryZip::limit);
        if(!png&&bytes.compare(0,2,"PK")==0)bytes=liveryZip::design(bytes);
        auto next=layers;
        if(png){
            wrap::Layer l;l.width=initialWidth;l.side=view;
            require(center(l),"No paint faces on this panel. Try a different view or assign usemtl paint to the body in the OBJ.");
            wrap::add(next,l,std::move(bytes));
        }else next=wrap::unpack(id,bytes);
        for(auto& l:next)l.art->upload(true);
        remember();selected=true;layers=std::move(next);active=std::max(0,int(layers.size())-1);
        if(!layers.empty())focus(layers[active].side);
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
        GLfloat savedProjection[16];
        glGetFloatv(GL_PROJECTION_MATRIX,savedProjection);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();
        float e=v.extent(),a=e*w/h;
        glOrtho(-a,a,-e,e,-24,24);
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        glTranslatef(v.panX,v.panY,0);
        glRotatef(v.pitch,1,0,0);glRotatef(v.yaw,0,1,0);
        glTranslatef(0,-v.height*.5f,0);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        median::Car car;
        car.yaw=-median::roadHeading(0);car.halfWidth=v.model.halfWidth;
        car.halfLength=v.model.halfLength;car.body=median::Body::Coupe;car.paint=v.paint;
        v.engine.setFrame(0,v.paint);v.engine.beginCars(0);
        v.engine.draw(car,0,0,2,true);
        if(v.pickPending){
            v.pickPending=false;
            float depth=1;
            glReadPixels(int(v.pickPos.x*scale.x),int((ui::GetIO().DisplaySize.y-v.pickPos.y)*scale.y),1,1,GL_DEPTH_COMPONENT,GL_FLOAT,&depth);
            v.pickAt(depth);
        }
        glPopMatrix();glMatrixMode(GL_PROJECTION);glLoadMatrixf(savedProjection);glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }
};
