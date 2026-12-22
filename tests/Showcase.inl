// Deterministic stills from the native renderer. All actions use a new throwaway
// profile. The only scene setup is the starting district, paint and vehicle.
bool Game::showcase(const std::filesystem::path& path) {
    constexpr int w=2560,h=1440;
    desktop_.display(false,w,h);
    auto& settings=profile_.settings;
    settings.quality=2;
    settings.weather=true;
    bool ok=desktop_.width==w&&desktop_.height==h&&crew_.roster.size()>=5;
    auto capture=[&](std::string name) {
        for(int i=0;i<5;++i)render(1.f/60);
        ok&=desktop_.capture(path/(name+".bmp"))&&glGetError()==GL_NO_ERROR;
    };
    if(!ok){shutdown();return false;}
    go(Screen::Home);capture("Title");
    go(Screen::Settings);capture("Settings");
    go(Screen::Vehicle);capture("Vehicle");
    go(Screen::Network);focus_=1;capture("Multiplayer");
    activate();capture("Online");
    netPage_=0;
    struct Take {const char* name;int car,paint,offset,frames,camera,turn;};
    const Take takes[]={
        {"Coast",0,0,0,305,0,0}, {"Freight",4,4,1730,182,0,-1},
        {"Alpine",2,6,3290,215,0,1}, {"Channel",1,1,5130,258,0,0},
        {"Harbor",3,6,6350,299,0,0}, {"Bridge",4,7,8190,145,0,-1},
        {"Driver",0,0,0,305,1,0}, {"City",1,1,6750,186,1,-1},
        {"Storm",3,2,5610,221,2,0}, {"Ridge",2,1,3920,187,0,-1},
        {"Lights",3,0,7060,184,0,1}, {"Shore",1,5,495,180,0,-1}
    };
    for(auto t:takes) {
        settings.model=crew_.roster[t.car].id;
        settings.paint=t.paint;
        settings.camera=t.camera;
        haveRun_=false;
        go(Screen::Garage);
        if(t.car==3&&!t.camera&&t.paint==6)capture("Garage");
        start(Mode::Flow,verificationSeed);
        sim_.player.s+=t.offset;previous_=sim_.player;
        for(auto& car:sim_.cars){car.s+=t.offset;car.previousS+=t.offset;}
        Buttons drive;drive.held['W']=true;
        for(int i=0;i<t.frames;++i) {
            if(t.turn)drive.held[t.turn<0?'A':'D']=i>=t.frames-24;
            update(drive,1./60);
            if(i>=t.frames-42)render(1.f/60);
        }
        ok&=screen_==Screen::Driving&&sim_.player.speed>0;
        capture(t.name);
        if(!t.camera) {
            showroom_=true;
            capture(std::string(t.name)+"-clean");
            RoadView garage;
            garage.menu=garage.garage=garage.showroom=true;
            garage.s=sim_.player.s;garage.quality=2;garage.lateral=laneX(2);
            world_.resetCamera();frame(garage);
            ok&=desktop_.capture(path/(std::string(t.name)+"-detail.bmp"));
            showroom_=false;
        }
    }
    // Exercise the actual local seats, bindings, countdown and shared traffic.
    const char* names[]={"Rafi","Leon","Jamie","Mina"};
    for(int i=0;i<4;++i){
        crew_.seats[i].name=names[i];crew_.seats[i].paint=i==3?5:i;
        crew_.seats[i].car=crew_.roster[(i+3)%5].id;
    }
    crew_.mode=Mode::Rush;
    for(int count:{4,2}) {
        haveRun_=coop_=false;crew_.count=count;
        go(Screen::Lobby);
        if(count==4)capture("Roster");
        beginTeam(false);
        Buttons all;
        for(int i=0;i<count;++i)all.held[crew_.seats[i].input.binds[0]]=true;
        for(int i=0;i<315;++i)update(all,1./60);
        ok&=coop_&&team_.count==count&&screen_==Screen::Driving;
        capture(count==4?"Four":"Duo");
    }
    shutdown();
    return ok;
}
