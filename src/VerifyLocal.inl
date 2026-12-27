bool Game::verifyTeam(const std::filesystem::path& folder,std::ostream& report) {
    bool ok=true;
    const auto check=[&](bool result,const char* name){
        report<<(result?"PASS ":"FAIL ")<<name<<'\n';
        ok&=result;
    };
    auto button=[&](int key) {Buttons b;b.pressed[key]=true;update(b,1./60);};
    auto shot=[&](int w,int h,const char* name){
        desktop_.display(false,w,h);
        for(int i=0;i<(smoke_?2:16);++i) render(1.f/60);
        return desktop_.width==w&&desktop_.height==h&&desktop_.capture(folder/(std::string(name)+".bmp"));
    };
    bool layouts=true;
    for(auto size:{std::pair{640,360},std::pair{1023,767},std::pair{1600,900},std::pair{1921,1081},
            std::pair{2560,1080},std::pair{3840,2160},std::pair{5120,1440}}) {
        for(int count=2;count<=4;++count) for(int layout=0;layout<3;++layout) {
            const auto tiles=splitTiles(size.first,size.second,count,layout);
            int area=0;
            for(int i=0;i<count;++i) {
                auto a=tiles[i];
                area+=a.w*a.h;
                layouts&=a.x>=0&&a.y>=0&&a.x+a.w<=size.first&&a.y+a.h<=size.second&&a.h>0&&a.w>0;
                for(int j=0;j<i;++j) {
                    auto b=tiles[j];
                    layouts&=a.x+a.w<=b.x||b.x+b.w<=a.x||a.y+a.h<=b.y||b.y+b.h<=a.y;
                }
            }
            layouts&=area==size.first*size.second;
        }
    }
    check(layouts,"63 layouts including odd and ultrawide sizes cover each pixel once");
    haveRun_=false;go(Screen::Home);
    crew_=Crew{};crew_.load(folder/"defaults.test",0,0);
    profile_.settings.quality=1;
    for(int i=0;i<3;++i) button(VK_DOWN);
    button(VK_RETURN);
    check(screen_==Screen::Lobby&&shot(1280,720,"30-lobby"),"split-screen entry through title menu");
    button(VK_DOWN);button(VK_RIGHT);button(VK_RIGHT);
    button(VK_DOWN);button(VK_RIGHT);button(VK_DOWN);button(VK_RIGHT);
    check(crew_.count==4&&crew_.collisions&&crew_.mode==Mode::Rush,"four drivers, Rush and contact selectable");
    button(VK_DOWN);button(VK_DOWN);button(VK_RIGHT);
    check(profile_.settings.traffic==2,"Select dense traffic in split screen");
    button(VK_LEFT);button(VK_DOWN);button(VK_RETURN);
    button(VK_RETURN);
    Buttons text;text.typed="Rafi";update(text,1./60);button(VK_RETURN);
    button(VK_DOWN);button(VK_RIGHT);button(VK_DOWN);button(VK_RIGHT);
    check(crew_.seats[0].name=="Rafi"&&crew_.choice(0)==1&&crew_.seats[0].paint==1&&
        shot(1280,720,"31-driver"),"name, body and paint update in driver preview");
    button(VK_DOWN);button(VK_DOWN);button(VK_DOWN);button(VK_RETURN);
    for(int i=0;i<7;++i) button(VK_DOWN);
    button(VK_RETURN);button(VK_UP);
    check(capture_&&crew_.seats[0].input.binds[6]=='E',"cannot take another driver's control");
    button('Q');
    check(!capture_&&crew_.seats[0].input.binds[6]=='Q'&&shot(1280,720,"32-controls"),"new horn binding captured");
    for(int i=0;i<3;++i) button(VK_DOWN);
    button(VK_RETURN);button(VK_UP);button(VK_RIGHT);
    check(testing_&&focus_==10&&crew_.seats[0].input.device==0,"live chord testing does not navigate or remap");
    button(VK_ESCAPE);button(VK_ESCAPE);button(VK_ESCAPE);
    Crew read;read.load(crewPath_,0,0);
    check(read.count==4&&read.seats[0].name=="Rafi"&&read.seats[0].input.binds[6]=='Q'&&read.choice(0)==1,
        "driver settings persist");
    crew_.seats[0].input=defaults(0);
    crew_.seats[0].car="-";crew_.seats[0].paint=0;
    crew_.seats[1].name="Leon";crew_.seats[2].name="Jamie";crew_.seats[3].name="Mina";
    check(shot(1600,900,"33-grid"),"four-driver lobby");
    for(int i=0;i<6;++i) button(VK_UP);
    button(VK_RETURN);
    check(coop_&&team_.count==4&&screen_==Screen::Driving&&shot(1280,720,"34-start"),"start and shared countdown");
    for(int i=0;i<181;++i)update(Buttons{},1./60);
    Buttons all;
    for(int i=0;i<4;++i) all.held[crew_.seats[i].input.binds[0]]=true;
    all.held['A']=all.held['E']=all.held[VK_RIGHT]=true;
    for(int i=0;i<8;++i)update(all,1./60);
    check(state_[0].horn>0&&team_.racers[0].player.steer<0&&team_.racers[1].player.steer>0&&
          team_.racers[2].player.steer==0&&team_.racers[3].player.speed>28.5f,"steering while holding E and four simultaneous throttles");
    all.held['A']=all.held['E']=all.held[VK_RIGHT]=false;
    for(int i=0;i<94;++i) update(all,1./60);
    check(shot(1920,1080,"35-four"),"four chase cameras at 1080p");
    button(VK_DELETE);button('N');button('N');button(VK_NUMPAD1);button(VK_NUMPAD1);button(VK_NUMPAD1);
    check(state_[0].camera==0&&state_[1].camera==1&&state_[2].camera==2&&state_[3].camera==3&&
          shot(1920,1080,"36-cameras")&&shot(1023,767,"37-odd")&&shot(3840,2160,"38-4K"),
          "four simultaneous camera modes with independent transitions");
    const auto time=team_.elapsed;
    button(VK_ESCAPE);update(all,.05);
    check(screen_==Screen::Pause&&time==team_.elapsed&&shot(1280,720,"39-pause"),"shared pause freezes all clocks");
    button(VK_UP);button(VK_RETURN);button(VK_DOWN);button(VK_RETURN);
    check(screen_==Screen::Controls&&seat_==1&&team_.elapsed==time,"split pause opens second driver's controls");
    button(VK_ESCAPE);button(VK_ESCAPE);button(VK_DOWN);button(VK_RETURN);
    const int old=profile_.best(Mode::Rush);
    for(int i=0;i<5401&&screen_==Screen::Driving;++i) update(all,1./60);
    check(screen_==Screen::TeamResults&&team_.finished&&team_.elapsed<=90&&profile_.best(Mode::Rush)==old&&
          crew_.totalBest()==teamScore()&&teamScore()>0&&shot(1280,720,"40-results"),"synchronized finish and separate team score");
    const auto seed=team_.racers[0].seed;
    button(VK_RETURN);
    check(team_.elapsed==0&&teamScore()==0&&team_.racers[0].seed==seed,"retry resets every driver on the same seed");
    crew_.count=2;crew_.mode=Mode::Practice;
    beginTeam();startTime_=0;
    check(shot(1600,900,"41-two")&&shot(2560,1080,"42-ultra"),"two-seat adaptive layout");
    crew_.layout=2;
    check(shot(1280,720,"43-side"),"two-seat side-by-side override");
    crew_.count=3;crew_.layout=0;
    beginTeam();startTime_=0;
    check(shot(1280,720,"44-three")&&shot(2560,1080,"45-columns")&&shot(640,360,"46-small"),"three-seat stacked and column layouts");
    crew_.seats[0].input=defaults(0,2);
    update(Buttons{},1./60);
    check(screen_==Screen::Pause&&!warning_.empty(),"auto-pause on controller disconnect");
    crew_.seats[0].input=defaults(0);
    desktop_.display(false,1920,1080);
    for(int n=2;n<=4;++n) {
        crew_.count=n;
        beginTeam();startTime_=0;
        // Same rain and traffic for every seat. Drive two fixed steps per frame.
        auto& cars=team_.racers[0].cars;
        for(auto& c:cars) {c.s+=5740;c.previousS=c.s;}
        for(int i=0;i<n;++i) {
            auto& p=team_.racers[i].player;
            p.s=5740;state_[i].previous=p;
        }
        if(!std::getenv("REVLINE_LEGACY_GL")){
            profile_.settings.quality=3;
            check(shot(1281,721,("ultra-wet-"+std::to_string(n)).c_str())&&glGetError()==GL_NO_ERROR,
                  "Ultra effects in independent odd-sized tiles");
            profile_.settings.quality=1;
            desktop_.display(false,1920,1080);
        }
        auto frame=[&] {updateTeam(all,1./60);render(1.f/60);};
        for(int i=0;i<45;++i) { if(smoke_&&i<43) updateTeam(all,1./60); else frame(); }
        std::string title=std::to_string(n)+"-seat simulated drive";
        if(smoke_) for(int i=0;i<960;++i) updateTeam(all,1./60);
        else profileRender(report,desktop_.width,desktop_.height,1,frame,title.c_str());
        check(team_.elapsed==16.75f&&team_.racers[n-1].elapsed==team_.elapsed,"match clock stays in sync during benchmark");
        if(n==4) check(shot(1920,1080,"47-night"),"wet-night shared drive");
    }
    crew_.collisions=false;beginTeam();startTime_=0;
    auto& one=team_.racers[0].player;
    auto& two=team_.racers[1].player;
    auto& three=team_.racers[2].player;
    one.s=two.s=three.s=5890;one.x=two.x=-1.75f;three.x=1.75f;three.s-=13;
    team_.racers[3].player.s=5901;
    team_.racers[3].player.x=1.75f;
    team_.racers[0].cars.clear();
    for(int i=0;i<4;++i) {
        state_[i].previous=team_.racers[i].player;
        state_[i].lights=i!=0;
        state_[i].indicator={i%2?1:-1,.21f,.82f};
    }
    check(blink(0)==0&&blink(.2f)==1&&blink(.035f)>0&&blink(.035f)<1&&blink(.6f)==0&&
          shot(1920,1080,"48-shared-lights"),"smooth blink, overlap and rear approach render in four views");
    for(int i=0;i<4;++i) {state_[i].lights=0;state_[i].indicator={};}
    check(shot(1920,1080,"49-unlit"),"same world with peer lamps off");
    toLobby();back();
    return ok;
}
