// Local session integration. Only the session advances the clock and traffic.
void Game::tune(DriveInput& d) const {
    d.response=.61f+.0078f*profile_.settings.sensitivity;
    if(networkDrive_?net_.classic:profile_.settings.classicHandling) d.steer=std::clamp(d.steer*d.response,-1.f,1.f);
}

int Game::teamScore() const {
    int score=0;
    for(int i=0;i<team_.count;++i) score+=team_.racers[i].score;
    return score;
}

void Game::crewMenu(MenuView& view) const {
    if(screen_!=Screen::Lobby&&screen_!=Screen::Seat&&screen_!=Screen::Controls&&
       screen_!=Screen::TeamResults&&!(coop_&&screen_==Screen::Pause)) return;
    const auto add=[&](std::string name,std::string value="",bool adjustable=false){
        view.rows.push_back({std::move(name),std::move(value),"",adjustable});
    };
    view.notice=warning_;
    const auto& b=desktop_.keys;
    if(screen_==Screen::Controls) {
        const auto& input=seat_<0?crew_.solo:crew_.seats[seat_].input;
        const int dev=input.device;
        view.subtitle=seat_<0?"Solo":crew_.seats[seat_].name;
        view.subtitle+="    /    "+std::string(deviceName(dev));
        add("Input",deviceName(dev),true);
        for(int j=0;j<9;++j) {
            add(actionName(j),capture_&&focus_==j+1?"Press a control":bindingName(dev,input.binds[j]));
            view.held[j]=actionHeld(input,j,b);
        }
        add(testing_?"Testing controls":"Test inputs");add("Reset bindings");add("Done");
        if(!connected(dev,b)) view.notice="Disconnected. Plug in the controller or select another input.";
        view.tip=testing_?"Test any combination. Esc or controller Menu exits.":capture_?"Press a key, axis or button. Esc cancels.":
            dev==1?"Hold the middle mouse button to steer with the cursor.":
            dev==0&&seat_<0?"Keyboard also accepts the first connected gamepad.":
            "Select an action to change its binding.";
        return;
    }
    view.count=crew_.count;
    view.slot=seat_;
    view.best=crew_.totalBest();
    view.total=teamScore();
    view.team=coop_;
    view.subtitle=std::string(modeTitle(crew_.mode))+"    /    "+std::to_string(crew_.count)+" PLAYERS";
    for(int i=0;i<crew_.count;++i) {
        auto& line=view.seats[i];
        const auto& seat=crew_.seats[i];
        const auto& map=seat.input;
        line.name=seat.name;
        line.tint=seatTint[i];
        line.device=deviceName(map.device);
        line.online=connected(map.device,b);
        line.model=crew_.vehicle(i).model.name;
        line.paint=paintName(seat.paint);
        auto key=[&](int j){return bindingName(map.device,map.binds[j]);};
        line.keys=key(0)+" / "+key(1)+"    "+key(2)+" / "+key(3)+"    View  "+key(5)+"    Horn  "+key(6);
        if(line.keys.size()>60) line.keys=key(0)+" / "+key(1)+"    "+key(2)+" / "+key(3);
        if(coop_) {
            const auto& car=team_.racers[i];
            line.score=car.score; line.combo=car.bestCombo; line.passes=car.passes; line.distance=car.player.s;
        }
    }
    if(screen_==Screen::Lobby) {
        add("Start drive");
        add("Players",std::to_string(crew_.count),true);
        add("Mode",modeTitle(crew_.mode),true);
        add("Player collisions",yesNo(crew_.collisions),true);
        add("Layout",crew_.count==4?"Grid":crew_.layout==0?"Automatic":crew_.layout==1?
            (crew_.count==2?"Top / bottom":"Wide top"):(crew_.count==2?"Side by side":"Columns"),crew_.count<4);
        add("Traffic density",trafficName(profile_.settings.traffic),true);
        for(int i=0;i<crew_.count;++i) add("Driver "+std::to_string(i+1),crew_.seats[i].name);
        add("Back");
        view.notice=crew_.issue(b);
        view.subtitle=crew_.mode==Mode::Flow?"Last driver out ends the run.":
            crew_.mode==Mode::Rush?(content.timed.custom()?content.timed.description():"90 seconds. Wrecked drivers spectate."):"No permanent damage. No record is saved.";
        view.tip="Select a driver to edit their car, name or controls.";
    } else if(screen_==Screen::Seat) {
        auto& line=view.seats[seat_];
        const auto& seat=crew_.seats[seat_];
        add("Name",editingName_?typed_+"_":seat.name);
        add("Car",line.model,true);add("Paint",line.paint,true);
        add("Camera",cameraTitle(seat.camera),true);
        add("Input",line.device,true);add("Map controls");add("Done");
        view.tip=editingName_?"Enter saves the name. Esc cancels.":"Use left and right to change a selection.";
        if(!line.online) view.notice="This controller is disconnected.";
        else if(crew_.clashes(seat_,seat.input)) view.notice="Device or keys already assigned. Use one gamepad type.";
    } else if(screen_==Screen::TeamResults) {
        add("Retry this seed");add("Change drivers");add("Main menu");
    }
}

void Game::captureInput(const Buttons& b) {
    if(b.hit(VK_ESCAPE)||b.pad(XINPUT_GAMEPAD_START)) {capture_=editingName_=false;warning_.clear();return;}
    if(editingName_) {
        if(b.hit(VK_BACK)&&!typed_.empty()) typed_.pop_back();
        for(char c:b.typed) if(typed_.size()<12&&
            ((c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||
             c=='_'||c=='-'||c=='.'||(c==' '&&!typed_.empty()))) typed_+=c;
        if(b.hit(VK_RETURN)||b.pad(XINPUT_GAMEPAD_A)||b.click) {
            while(!typed_.empty()&&typed_.back()==' ') typed_.pop_back();
            if(!typed_.empty()) crew_.seats[seat_].name=typed_;
            editingName_=false;
        }
        return;
    }
    auto& map=mapping();
    const int key=captureBinding(map.device,b);
    if(!key) return;
    auto changed=map;
    changed.binds[controlAction_]=key;
    if(!valid(changed)) {warning_="Already assigned. Press another control or Esc.";return;}
    if(seat_>=0&&crew_.clashes(seat_,changed)) {
        for(int i=0;i<crew_.count;++i) {
            const auto& other=crew_.seats[i].input;
            if(i!=seat_&&other.device<2&&map.device<2&&
               std::find(other.binds.begin(),other.binds.end(),key)!=other.binds.end()) {
                warning_="Already assigned to "+crew_.seats[i].name+". Try a different key.";return;
            }
        }
    }
    map=changed;warning_.clear();capture_=false;++uiEvent_;
}

void Game::chooseCrew(int direction) {
    warning_.clear();
    if(screen_==Screen::Lobby) {
        if(focus_==0) beginTeam();
        else if(focus_==1) crew_.count=2+cycle(crew_.count-2,direction,3);
        else if(focus_==2) crew_.mode=static_cast<Mode>(cycle(static_cast<int>(crew_.mode),direction,3));
        else if(focus_==3) crew_.collisions=!crew_.collisions;
        else if(focus_==4) {if(crew_.count<4) crew_.layout=cycle(crew_.layout,direction,3);else focus_=6;}
        else if(focus_==5)settings(11,direction);
        else if(focus_<6+crew_.count) {
            seat_=focus_-6;prepVehicles();go(Screen::Seat);
        } else back();
    } else if(screen_==Screen::Seat) {
        auto& setup=crew_.seats[seat_];
        if(focus_==0) {typed_.clear();editingName_=true;}
        if(focus_==1) {
            setup.car=crew_.roster[cycle(crew_.choice(seat_),direction,static_cast<int>(crew_.roster.size()))].id;
            prepVehicles();
        }
        if(focus_==2) setup.paint=cycle(setup.paint,direction,kPaintCount);
        if(focus_==3) setup.camera=cycle(setup.camera,direction,seat_==0?5:4);
        if(focus_==4) setup.input=defaults(seat_,cycle(setup.input.device,direction,10));
        if(focus_==6) back();
        else if(focus_==5) go(Screen::Controls);
    } else if(screen_==Screen::Controls) {
        auto& c=mapping();
        if(focus_==0) c=defaults(std::max(0,seat_),cycle(c.device,direction,10));
        else if(focus_==10) testing_=true;
        else if(focus_==11) c=defaults(std::max(0,seat_),c.device);
        else if(focus_==12) back();
        else if(connected(c.device,desktop_.keys)) {controlAction_=focus_-1;capture_=true;}
    } else if(screen_==Screen::TeamResults) {
        if(focus_==0) beginTeam(true);
        else if(focus_==1) toLobby();
        else {toLobby();back();}
    }
}

void Game::prepVehicles() {
    for(int i=0;i<crew_.count;++i) models_[i]=crew_.vehicle(i).model;
    vehicles_.prepareTeam(models_,crew_.count);
}
void Game::toLobby() {
    go(Screen::Lobby);
    coop_=haveRun_=false;
    seat_=-1;
    world_.useView(0);world_.resetCamera();
    vehicles_.useCar(-1);
}
void Game::beginTeam(bool retry) {
    if(!(warning_=crew_.issue(desktop_.keys)).empty()) return;
    prepVehicles();saveCrew();
    const auto seed=retry?team_.racers[0].seed:crew_.mode==Mode::Rush?rushSeed:
        desktop_.hidden?verificationSeed:newSeed();
    team_.handling(profile_.settings.classicHandling,profile_.settings.weather,profile_.settings.difficulty);
    team_.racers[0].traffic=profile_.settings.traffic;
    team_.start(crew_.count,crew_.mode,seed,crew_.collisions,models_);
    state_={};
    for(int i=0;i<crew_.count;++i) {
        world_.useView(i+1);world_.resetCamera();
        state_[i].previous=team_.racers[i].player;
        state_[i].camera=crew_.seats[i].camera;
    }
    world_.useView(0);
    hornTime_=flashTime_=0;startTime_=3.42f;
    accumulator_=0;committed_=personalBest_=false;coop_=haveRun_=true;
    go(Screen::Driving);
}
void Game::finishTeam() {
    if(committed_) return;
    committed_=true;
    personalBest_=crew_.mode!=Mode::Practice&&teamScore()>crew_.totalBest();
    if(personalBest_) {
        crew_.best[crew_.count-2][static_cast<int>(crew_.mode)]=teamScore();
        saveCrew();
    }
    go(Screen::TeamResults);
}
void Game::updateTeam(const Buttons& b,double dt) {
    const float delta=static_cast<float>(dt);
    std::array<DriveInput,4> inputs{};
    for(int i=0;i<team_.count;++i) {
        auto& d=state_[i];
        const auto& map=crew_.seats[i].input;
        if(!connected(map.device,b)) {
            back();warning_=crew_.seats[i].name+" disconnected. Reconnect the controller to resume.";
            return;
        }
        if(i==0)signalInput(b,d.indicator);
        auto c=sample(map,b);
        tune(c.drive);inputs[i]=c.drive;if(i==0)gearbox(inputs[i],b);
        if(!c.horn||actionPressed(map,6,b)) d.armed=true;
        d.horn=c.horn&&d.armed?.095f:std::max(0.f,d.horn-delta);
        d.flash=c.flash?.185f:std::max(0.f,d.flash-delta);
        if(team_.racers[i].crashed) d.horn=d.flash=0;
        if(c.lights&&!team_.racers[i].crashed) d.lights=!(d.lights<0?content.condition(team_.racers[i].player.s,false)>.32f:d.lights!=0);
        d.braking=c.drive.brake>.1f||c.drive.handbrake;
        d.cameraAge+=delta;d.eventAge+=delta;
        if(c.camera) {d.camera=cycle(d.camera,1,i==0?5:4);d.cameraAge=0;}
    }
    const float wait=std::max(0.f,startTime_-.42f);
    startTime_=std::max(0.f,startTime_-delta);
    accumulator_+=std::max(0.,std::min(dt,.075)-wait);
    while(accumulator_>=kStep) {
        std::array<unsigned,4> events{};
        for(int i=0;i<team_.count;++i) {
            state_[i].previous=team_.racers[i].player;
            events[i]=team_.racers[i].event.id;
        }
        team_.step(inputs);inputs[0].shift=pendingShift_=0;
        for(int i=0;i<team_.count;++i) {
            auto& d=state_[i];
            auto& r=team_.racers[i];
            d.motion.step(d.previous,r.player);
            if(r.crashed) d.indicator={};else d.indicator.tick(r.player.steer,profile_.settings.autoBlinkers);
            if(events[i]!=r.event.id) {d.eventAge=0;teamGrade_=r.event.grade;++audioEvent_;}
        }
        accumulator_-=kStep;
        if(team_.finished) {finishTeam();break;}
    }
}

void Game::renderTeam(float dt) {
    const auto& s=profile_.settings;
    const int n=team_.count,W=desktop_.width,H=desktop_.height;
    auto tiles=splitTiles(W,H,n,crew_.layout);
    if(networkDrive_){tiles={};tiles[net_.me]={0,0,W,H};}
    if(desktop_.msaa){if(s.quality==3)glEnable(0x809D);else glDisable(0x809D);}
    const bool live=screen_==Screen::Driving;
    const float blend=live&&!networkDrive_?static_cast<float>(std::clamp(accumulator_/kStep,0.,1.)):1.f;
    // Sample all vehicles once. Mirrors, other players and the cameras see the same tick.
    visibleTraffic_.clear();
    for(auto c:team_.racers[0].cars) {
        c.s=c.previousS+(c.s-c.previousS)*blend;
        c.x=mix(c.previousX,c.x,blend);c.yaw=mix(c.previousYaw,c.yaw,blend);
        visibleTraffic_.push_back(c);
    }
    const auto cars=visibleTraffic_.size();
    for(int i=0;i<n;++i) {
        const auto& d=state_[i];
        const auto& p=team_.racers[i].player;
        peers_[i]={d.previous.s+(p.s-d.previous.s)*blend,mix(d.previous.x,p.x,blend),
            p.speed,mix(d.previous.yaw,p.yaw,blend),models_[i].halfWidth,models_[i].halfLength,
            crew_.vehicle(i).body,crew_.seats[i].paint,0,d.braking};
        auto& peer=peers_[i];
        peer.seat=i;peer.signal=d.indicator.side;peer.signalTime=d.indicator.age;
        peer.bright=d.flash>0;
        peer.lampsOn=peer.bright||(d.lights<0?content.condition(peer.s,false)>.32f:d.lights!=0);
        if(!team_.racers[i].crashed&&(!networkDrive_||!net_.players[i].gone)) visibleTraffic_.push_back(peers_[i]);
    }
    const auto lights=[&](int i) {return peers_[i].lampsOn;};
    glEnable(GL_SCISSOR_TEST);
    for(int i=0;i<n;++i) {
        const auto& tile=tiles[i];
        if(!tile.w||!tile.h) continue;
        const auto& racer=team_.racers[i];
        int k=i;
        if(racer.finished) {
            for(int j=1;j<n;++j) if(!team_.racers[(i+j)%n].crashed&&(!networkDrive_||!net_.players[(i+j)%n].gone)) {k=(i+j)%n;break;}
        }
        world_.useView(i+1);
        if(state_[i].watch!=k) {world_.resetCamera();state_[i].watch=k;}
        const auto& p=team_.racers[k].player;
        const auto& d=state_[k];
        const auto& car=peers_[k];
        RoadView v;
        v.dt=(live||networkDrive_)?dt:0;v.s=car.s;v.lateral=car.x;v.yaw=car.yaw;
        v.speed=p.speed;v.steer=p.steer;v.impact=p.impact;
        v.cameraFx=s.cameraFx;v.loadSide=p.lateralG;v.loadLong=p.longitudinalG;v.heave=d.motion.lift;
        v.camera=state_[i].camera;cameraSettings(v,i==0);v.quality=s.quality;v.setEffects(s.disabledEffects);v.weather=networkDrive_?net_.weather:s.weather;
        if(screen_==Screen::Settings&&focus_>=3&&focus_<=5)
            v.camera=focus_==4?1:focus_==5?0:s.camera;
        if(screen_==Screen::Vehicle&&settingsPage_==-1&&focus_>=3&&focus_<=6)v.camera=0;
        v.firstPersonFov=static_cast<float>(s.firstPersonFov);v.chaseFov=static_cast<float>(s.chaseFov);
        v.viewportX=tile.x;v.viewportY=H-tile.y-tile.h;v.seats=networkDrive_?1:n;v.car=&models_[k];
        glScissor(v.viewportX,v.viewportY,tile.w,tile.h);
        vehicles_.useCar(k);
        if(v.camera==1)vehicles_.wings(visibleTraffic_,v.s,v.lateral,v.yaw,v.viewportX,v.viewportY);
        world_.draw(v,tile.w,tile.h);
        const float night=world_.night();
        vehicles_.useCar(k);
        vehicles_.setFrame(team_.elapsed,car.paint);
        vehicles_.setMotion(d.motion,lights(k),d.flash>0);
        world_.reflect(v,visibleTraffic_,vehicles_,k);
        // Project the shared lamp states from their own model-space origins.
        // Draw the viewer last to restore its traffic illumination parameters.
        for(int a=1;a<=n;++a) {
            int j=(k+a)%n;
            const auto& source=peers_[j];
            if((networkDrive_&&net_.players[j].gone)||!lights(j)||team_.racers[j].crashed||source.s<v.s-88||source.s>v.s+170) continue;
            vehicles_.useCar(j);
            vehicles_.setMotion(state_[j].motion,true,source.bright);
            glPushMatrix();
            glTranslatef(trackX(source.s,0,v.s),0,trackZ(source.s,v.s));
            vehicles_.headlights(source.s,source.x,source.yaw,night,&visibleTraffic_);
            glPopMatrix();
        }
        vehicles_.useCar(k);vehicles_.setMotion(d.motion,lights(k),car.bright);
        vehicles_.beginCars(night);
        const int detail=(n>2&&tile.h<=540)?std::min(1,v.quality):v.quality;
        for(size_t j=0;j<cars;++j) {
            const auto& c=visibleTraffic_[j];
            if(c.s<v.s-70||c.s>v.s+910) continue;
            const bool ghost=world_.cameraIndex()==0&&c.s<v.s&&c.s>v.s-11&&
                std::abs(c.x-v.lateral)<car.halfWidth+c.halfWidth;
            if(world_.visible(c.s,c.x,1.1f,c.halfLength+1)) vehicles_.draw(c,v.s,night,detail,false,0,ghost);
        }
        for(int j=0;j<n;++j) {
            const auto& other=peers_[j];
            if((networkDrive_&&net_.players[j].gone)||j==k||team_.racers[j].crashed||!world_.visible(other.s,other.x,1.1f,other.halfLength+1)) continue;
            const bool ghost=std::abs(other.x-car.x)<car.halfWidth+other.halfWidth&&
                other.s<car.s+car.halfLength+other.halfLength&&other.s>car.s-11;
            vehicles_.useCar(j);
            vehicles_.setMotion(state_[j].motion,lights(j),state_[j].flash>0);
            vehicles_.draw(other,v.s,night,detail,true,team_.racers[j].player.steer,ghost);
        }
        vehicles_.useCar(k);
        vehicles_.setMotion(d.motion,lights(k),d.flash>0);
        const int camera=world_.cameraIndex();
        if(camera==0||camera==2) vehicles_.draw(car,v.s,night,v.quality,true,p.steer,false,camera==2);
        glDisable(GL_TEXTURE_2D);
        world_.atmosphere(v);
        world_.precipitation(v,visibleTraffic_,&vehicles_,car.body);
        if(camera==1) {
            auto cabin=p;cabin.s=v.s;cabin.x=v.lateral;cabin.yaw=v.yaw;
            if(!s.cameraFx)vehicles_.setMotion({},lights(k),car.bright);
            vehicles_.cockpit(cabin,night,visibleTraffic_,s.passenger);
        }
        world_.drawEffects(v,tile.w,tile.h);
        if(live) {
            if(!s.hideHud)vehicles_.rearView(visibleTraffic_,v.s,v.lateral,night,v.viewportX,v.viewportY,tile.w,tile.h,true,v.yaw,camera==1);
            RunView r;
            r.player=&racer.player;r.mode=crew_.mode;r.score=racer.score;r.combo=racer.combo;
            r.comboTime=racer.comboTime;r.multiplier=racer.multiplier();r.remaining=racer.remaining();
            r.camera=state_[i].camera;r.cameraAge=state_[i].cameraAge;r.event=racer.event;
            r.eventAge=state_[i].eventAge;r.lights=lights(i);r.high=state_[i].flash>0;r.classicHud=s.classicHud;
            r.showFps=s.fps&&i==0;r.fps=fps_;r.p95=p95_;
            SplitHud panel{i,n,teamScore(),&crew_.seats[i].name,seatTint[i],
                           startTime_,racer.finished,k!=i,crew_.seats[k].name};
            if(networkDrive_){
                if(net_.competitive){
                    int place=1;
                    for(int j=0;j<n;++j)if(!net_.players[j].gone&&team_.racers[j].score>racer.score)++place;
                    panel.rank="POS   "+std::to_string(place)+" / "+std::to_string(n);
                }
                r.showFps=s.fps;
                panel.connection=net_.status();
                if(panel.connection.empty()&&net_.caution())panel.connection="CAUTION  /  HOST";

                if(!connected(crew_.solo.device,desktop_.keys))panel.connection="Reconnect controller";
            }
            int marks=0;
            for(int j=0;j<n;++j) {
                const auto& peer=peers_[j];
                float u=0,y=0;
                if((networkDrive_&&net_.players[j].gone)||j==i||team_.racers[j].crashed||peer.s-v.s>85||peer.s<v.s-1||
                   !world_.visible(peer.s,peer.x,1.88f,0,&u,&y)) continue;
                bool overlaps=false;
                for(int m=0;m<marks;++m) if(std::abs(panel.markers[m].u-u)*tile.w<tile.h*.09f&&
                    std::abs(panel.markers[m].v-y)<.060f) overlaps=true;
                if(!overlaps) panel.markers[marks++]={u,y,j+1,seatTint[j]};
            }
            if(!s.hideHud)ui_.splitHud(tile.w,tile.h,r,panel);
        }
    }
    vehicles_.useCar(-1);
    world_.useView(0);
    glDisable(GL_SCISSOR_TEST);glViewport(0,0,W,H);
    if(!live) {
        auto m=menu();
        auto r=run();r.mode=crew_.mode;r.score=teamScore();m.run=&r;
        ui_.menu(m);
    }
}

#include "VerifyLocal.inl"
