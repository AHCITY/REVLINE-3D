// Member functions of Loader. Reuse the bounded local OBJ reader, cache,
// package budgets and network digest for every cockpit attachment.
static void wheelSilhouette(const Mesh& data,const std::string& file) {
    // Bounded front projection at 8 mm spacing. Count *distinct* coverage so
    // thousands of coincident, microscopic or edge-on triangles cannot pass.
    constexpr int n=52;
    std::array<unsigned char,n*n> mask{};
    auto edge=[](Vertex a,Vertex b,float x,float y){
        return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);
    };
    auto cell=[](float a){return std::clamp(int(a*125.f+26),0,51);};
    for(const auto& t:*data) {
        auto a=t.v[0],b=t.v[1],c=t.v[2];
        float area=edge(a,b,c.x,c.y);
        if(std::abs(area)<1e-9f)continue;
        if(area<0)std::swap(a,b);
        int first=cell(std::min({a.x,b.x,c.x})),last=cell(std::max({a.x,b.x,c.x}));
        int low=cell(std::min({a.y,b.y,c.y})),high=cell(std::max({a.y,b.y,c.y}));
        for(int j=low;j<=high;++j)for(int i=first;i<=last;++i){
            float x=(i-25.5f)*.008f,y=(j-25.5f)*.008f;
            if(edge(a,b,x,y)>=0&&edge(b,c,x,y)>=0&&edge(c,a,x,y)>=0)
                mask[j*n+i]=1;
        }
    }
    int open=0;
    for(int y=34;y<44;++y)for(int x=16;x<36;++x)open+=!mask[y*n+x];
    require(open>=96,file+" blocks the instrument sight line");
    std::array<int,n*n> queue{};
    int head=0,tail=0;
    auto visit=[&](int x,int y){
        if(x<0||y<0||x>=n||y>=n||!mask[y*n+x])return;
        mask[y*n+x]=0;
        queue[tail++]=y*n+x;
    };
    for(int y=24;y<28;++y)for(int x=24;x<28;++x)visit(x,y);
    require(tail>=4,file+" needs a steering hub at the origin");
    int left=0,right=0,top=n,bottom=0;
    while(head<tail){
        int p=queue[head++],x=p%n,y=p/n;
        left+=x<12;right+=x>=40;
        top=std::min(y,top);bottom=std::max(y,bottom);
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)visit(x+i,y+j);
    }
    require(tail>=185&&left>=24&&right>=24&&bottom-top>=13,
            file+" needs visible left and right grips joined to the steering hub");
}

Mesh cockpitMesh(const std::string& file,bool steering) {
    auto data=mesh(file);
    require(data->size()<=(steering?4096u:512u),
            file+" exceeds the "+(steering?"4096 wheel":"512 dashboard")+" triangle limit");
    float base=1;
    for(const auto& tri:*data){
        require((tri.rgb&0xff000000u)!=0x02000000u,"Cockpit geometry cannot be emissive.");
        for(auto v:tri.v){
            if(steering){
                // A cylinder around the steering axis still fits at full lock.
                require(v.x*v.x+v.y*v.y<=.207f*.207f&&std::abs(v.z)<=.045f,
                        file+" must fit a 207 mm radius and +/-45 mm depth around the hub");
            }else{
                require(std::abs(v.x)<=.06f&&std::abs(v.z)<=.06f&&v.x*v.x+v.z*v.z<=.066f*.066f&&
                        v.y>=0&&v.y<=.12f,file+" prop needs a 120 mm box, radius <=66 mm and base at y=0");
                base=std::min(base,v.y);
            }
        }
    }
    if(steering)wheelSilhouette(data,file);
    else require(base<=.001f,file+" needs a base at y=0");
    return data;
}

bool mountCockpit(CarModel& car,const std::string& k,const std::string& v){
    if(k=="finish.passenger"){
        car.passengerMesh=mesh(v);
        require(car.passengerMesh->size()<=8192,"Passenger exceeds 8192 triangles");
        return true;
    }
    if(k=="finish.clutch"||k=="finish.brake"||k=="finish.accelerator"){
        auto& part=car.footwell[k=="finish.clutch"?0:k=="finish.brake"?1:2];
        auto a=split(v,',');
        require(a.size()==1||a.size()==5,"Expected pedal source[,dx,dy,dz,scale]");
        part.hidden=a[0]=="off";
        if(!part.hidden&&a[0]!="stock"){
            part.mesh=mesh(a[0]);require(part.mesh->size()<=1024,"Pedal exceeds 1024 triangles");
        }
        if(a.size()==5){
            part.x=value(a[1],-.04,.04);part.y=value(a[2],-.04,.04);
            part.z=value(a[3],-.06,.06);part.scale=value(a[4],.6,1.35);
        }
        return true;
    }
    if(k=="finish.panel"){
        auto a=split(v,',');
        require(a.size()==7&&car.panels.size()<4,"Use up to four panels with source,x,y,z,scale,yaw,RRGGBB");
        require(a[0]=="@SERVICE"||(!a[0].empty()&&a[0].size()<=16&&a[0].find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ")==std::string::npos),
            "Panel requires SPEED, RPM, GEAR, LOAD or uppercase text");
        car.panels.push_back({a[0],value(a[1],-1.5,1.5),value(a[2],0,2),value(a[3],-2,-.2),
            value(a[4],.25,2),value(a[5],-75,75),color(a[6])});
        return true;
    }
    if(k=="finish.interior"){
        for(const auto& token:split(v,',')){
            if(token=="no_shell")car.shell=false;
            else if(token=="no_cluster")car.clusterVisible=false;
            else if(token=="no_wheel")car.wheelVisible=false;
            else if(token=="no_wings")car.wingVisible=false;
            else if(token=="no_console")car.consoleVisible=false;
            else if(token=="no_pillars")car.pillarsVisible=false;
            else if(token=="no_hood")car.hoodVisible=false;
            else if(token=="mirror")car.physicalMirror=true;
            else throw std::runtime_error("Unknown cabin option: "+token);
        }
        return true;
    }
    if(k=="finish.wheel_offset"){
        auto a=split(v,',');
        require(a.size()==12,"Expected four outward,up,rearward wheel offsets in metres");
        for(int i=0;i<4;++i)car.wheelOffset[i]={value(a[3*i],-.25,.25),value(a[3*i+1],-.15,.15),value(a[3*i+2],-.35,.35)};
        return true;
    }
    auto& g=car.glass;
    if(k=="finish.glass_plane"){
        auto a=split(v,',');
        require(a.size()==6,"Expected lower Y,Z,rise,run,half width,exterior flag");
        g.base=value(a[0],.25,3);g.front=value(a[1],-4,0);
        g.rise=value(a[2],.1,2);g.run=value(a[3],0,2);g.width=value(a[4],.25,1.8);
        g.exterior=integer(a[5],0,1)!=0;
        return true;
    }
    if(k=="finish.blades"){
        auto a=split(v,',');
        require(a.size()==6,"Expected left pivot,right pivot,length,park,sweep,speed");
        g.left=value(a[0],-.7,.7);g.right=value(a[1],-.7,.7);g.length=value(a[2],.1,.85);
        g.rest=value(a[3],0,.5);g.sweep=value(a[4],.1,2.5);g.speed=value(a[5],.1,4);
        return true;
    }
    if(k=="finish.glass_fx"){
        auto a=split(v,',');
        require(a.size()==4||a.size()==8,"Expected density,streak,dust,fog and optional wash,dirt RGB,haze RGB,blade RGB");
        if(a.size()==8){
            g.wash=value(a[4],0,1);
            g.dirtColor=color(a[5]);g.hazeColor=color(a[6]);g.bladeColor=color(a[7]);
        }
        g.drops=value(a[0],0,3);g.streak=value(a[1],.25,6);
        g.dust=value(a[2],0,1);g.fog=value(a[3],0,1);
        return true;
    }
    if(k=="finish.wipers"){
        g.disabled=v=="off";
        if(g.disabled)return true;
        car.beamWiper=v=="beam";
        if(v!="frame"&&!car.beamWiper){
            car.wiperMesh=mesh(v);
            require(car.wiperMesh->size()<=512,"Maximum 512 triangles per wiper");
            for(auto& t:*car.wiperMesh)for(auto& point:t.v)
                require(point.x>=-.025f&&point.x<=.61f&&std::abs(point.y)<=.04f&&std::abs(point.z)<=.04f,"Wiper outside the blade envelope");
        }
        return true;
    }
    if(k=="finish.object"||k=="finish.console"||k=="finish.lever"||k=="finish.handbrake"){
        if(k=="finish.console")car.consoleVisible=false;
        if(k=="finish.lever")car.hideLever=true;
        if(k!="finish.object"&&v=="off")return true;
        auto a=split(v,',');
        require(a.size()==9&&car.cabinObjects.size()<16,"Expected up to 16 cabin objects with 9 fields each");
        auto shape=mesh(a[0]);
        require(shape&&shape->size()<=8192,"Cabin object exceeds 8192 triangles");
        car.cabinObjects.push_back({shape,value(a[1],-3,3),value(a[2],-1,5),value(a[3],-6,6),
            value(a[4],.01,5),value(a[5],-180,180),value(a[6],-180,180),value(a[7],-180,180),color(a[8]),k=="finish.handbrake"?1:k=="finish.lever"?2:0});
        return true;
    }
    if(k=="finish.steering_obj"){
        car.steeringMesh=cockpitMesh(v,true);
        return true;
    }
    if(k!="finish.dash_item"&&k!="finish.shifter"&&k!="finish.pedals"&&
       k!="finish.mirrors"&&k!="finish.glass_tint")return false;
    const auto a=split(v,',');
    if(k=="finish.dash_item"){
        require(a.size()==8,"finish.dash_item expects type,source,x,y,z,scale,yaw,RRGGBB");
        CarModel::DashItem item;
        using Kind=CarModel::DashItem::Kind;
        if(a[0]=="prop"){
            item.kind=Kind::Prop;
            item.mesh=cockpitMesh(a[1],false);
        }else if(a[0]=="sticker"){
            item.kind=Kind::Sticker;
            require(a[1].size()<=12&&a[1].find_first_not_of(' ')!=std::string::npos&&
                a[1].find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ")==std::string::npos,
                "Sticker text must use 1-12 uppercase letters, digits or spaces.");
            item.label=a[1];
        }else if(a[0]=="gauge"){
            item.kind=Kind::Gauge;
            require(a[1]=="RPM"||a[1]=="SPEED"||a[1]=="LOAD","Gauge must read RPM, SPEED or LOAD.");
            item.label=a[1];
        }else throw std::runtime_error("Unknown dash mount. Use prop, sticker or gauge.");
        item.x=value(a[2],-.68,.55);
        require(item.x<=-.61f||item.x>=-.05f,"Keep dashboard items outside the instrument cluster.");
        item.y=value(a[3],0,.025);
        item.z=value(a[4],-.95,-.72);
        item.scale=value(a[5],.6,1.2);
        item.angle=value(a[6],-45,45);
        item.color=color(a[7]);
        for(auto& prior:car.dashItems){
            float x=prior.x-item.x,z=prior.z-item.z;
            float spacing=.066f*(prior.scale+item.scale);
            require(x*x+z*z>=spacing*spacing,"Separate dashboard mounts to avoid overlap.");
        }
        car.dashItems.push_back(std::move(item));
    }else if(k=="finish.shifter"){
        require(a.size()==3,"finish.shifter expects dx,dy,dz");
        car.shifter=true;
        car.shifterX=value(a[0],-.08,.10);
        car.shifterY=value(a[1],-.03,.05);
        car.shifterZ=value(a[2],-.10,.11);
    }else if(k=="finish.pedals"){
        require(a.size()==4,"finish.pedals expects dx,dy,dz,scale");
        car.pedals=true;
        car.pedalX=value(a[0],-.05,.045);
        car.pedalY=value(a[1],-.04,.08);
        car.pedalZ=value(a[2],-.06,.10);
        car.pedalScale=value(a[3],.7,1.2);
    }else if(k=="finish.mirrors"){
        require(a.size()==5,"finish.mirrors expects outward,dy,dz,scale,yaw");
        car.mirrors=true;
        car.mirrorX=value(a[0],-.05,.08);
        car.mirrorY=value(a[1],-.035,.075);
        car.mirrorZ=value(a[2],-.09,.08);
        car.mirrorScale=value(a[3],.85,1.2);
        car.mirrorYaw=value(a[4],-12,12);
    }else{
        require(a.size()==2,"finish.glass_tint expects RRGGBB,opacity");
        car.glassTint=color(a[0]);
        car.tintAlpha=value(a[1],0,.22);
    }
    return true;
}
