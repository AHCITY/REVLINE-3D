// The network screens use the same input routing and row geometry as solo.
constexpr int issuesPerPage=7;
void Game::networkMenu(MenuView& v) const {
    auto add=[&](std::string label,std::string value="",bool adjust=false){
        v.rows.push_back({label,value,"",adjust});
    };
    v.notice=warning_.empty()?net_.status():warning_;
    if(!modIssues_.empty()){
        const int first=modPage_*issuesPerPage;
        const int count=std::min(issuesPerPage,int(modIssues_.size())-first);
        v.heading="Mod differences";
        for(int i=0;i<count;++i){
            const auto& issue=modIssues_[first+i];
            add(issue.id.size()>20?issue.id.substr(0,18)+"...":issue.id,issue.problem);
        }
        if(int(modIssues_.size())>issuesPerPage)
            add("Page",std::to_string(modPage_+1)+" / "+std::to_string((modIssues_.size()+issuesPerPage-1)/issuesPerPage),true);
        add("Back");
        if(focus_>=0&&focus_<count){
            const auto& issue=modIssues_[first+focus_];
            v.tip=issue.id;v.notice=issue.action;
        }else v.notice="Match the host's mods in Manager, then relaunch.";
        return;
    }
    if(net_.connected()){
        const bool results=net_.stage==Room::Results;
        v.heading=results?"Results":net_.online?"Online room":"LAN room";
        if(results&&!team_.finished){
            add("Finalizing scores...");add("Leave room");return;
        }
        v.drivers=true;v.count=net_.count;v.results=results;
        v.subtitle=(net_.competitive?"Competitive    /    ":"Co-op    /    ")+std::string(modeTitle(net_.mode));
        std::array<int,4> order{0,1,2,3};
        if(results&&net_.competitive)std::stable_sort(order.begin(),order.begin()+net_.count,[&](int a,int b){
            if(net_.players[a].retired!=net_.players[b].retired)return !net_.players[a].retired;
            return team_.racers[a].score>team_.racers[b].score;
        });
        for(int j=0;j<net_.count;++j){
            int i=order[j];auto& p=net_.players[i];auto& line=v.seats[j];
            line.number=i+1;line.name=p.id.name;line.tint=seatTint[i];line.online=!p.gone&&p.ping!=65535;
            line.device=i==0?"Host":!line.online?"Offline":std::to_string(p.ping)+" ms";
            line.model=crew_.roster[p.id.car].model.name;line.paint=paintName(p.id.paint);
            line.keys=i==net_.me?"YOU    /    ":"";line.keys+=p.ready?"Ready":"Waiting";
            if(results){
                auto& r=team_.racers[i];line.score=r.score;line.combo=r.bestCombo;line.passes=r.passes;line.distance=r.player.s;
                if(p.gone)line.name+="  (left)";
            }
        }
        if(results){
            if(net_.host)add("Return to lobby");else add("Waiting for host");
            add("Leave room");
            if(net_.competitive){
                const bool tie=!net_.players[order[1]].retired&&v.seats[0].score==v.seats[1].score;
                v.tip=tie?"Draw":"Winner    /    "+v.seats[0].name;
            }else v.tip="Team score    /    "+std::to_string(teamScore());
        }else{
            if(net_.host){
                bool ready=net_.count>=2;
                for(int i=1;i<net_.count;++i)ready&=net_.players[i].ready;
                add("Start drive",ready?"":net_.count<2?"Waiting for drivers":"Waiting for drivers");
            }
            else add("Ready",yesNo(net_.players[net_.me].ready),true);
            add("Format",net_.competitive?"Competitive":"Co-op",net_.host);
            add("Mode",modeTitle(net_.mode),net_.host);
            add("Player collisions",yesNo(net_.collisions),net_.host);
            add("Traffic density",trafficName(net_.traffic),net_.host);
            add("Handling",handlingName(net_.classic,net_.difficulty),net_.host);
            add("Weather",yesNo(net_.weather),net_.host);
            add("Leave room");
            v.tip=net_.host&&net_.online&&!net_.status().empty()&&net_.count==1?"Opening room...":net_.privateRoom?"Private    /    Code   "+net_.code:net_.online?"Public    /    Channel   "+net_.code:"Public    /    Local network";
        }
        return;
    }
    if(net_.stage==Room::Joining){v.heading=web_?"Joining online":"Joining LAN";add("Cancel");return;}
    if(net_.stage==Room::Search){
        v.heading="Join LAN";
        add("Private code",netEdit_==2?typed_+"_":"");
        add("Join by IP",netEdit_==3?typed_+"_":"");
        for(auto& l:net_.found)add(l.name,std::to_string(l.count)+" / 4");
        add("Back");return;
    }
    if(netPage_==0){
        v.heading="Multiplayer";
        add("Local network","LAN");add("Online","Internet");
        add("Driver",netEdit_==1?typed_+"_":driver_.name);
        add("Car",crew_.roster[driver_.car].model.name,true);
        add("Paint",paintName(driver_.paint),true);
        add("Back");
        v.tip="One driver per PC. Use Split screen to share a PC.";
    }else {
        v.heading=web_?"Online":"Local network";
        add("Host room");add("Join room");
        add("Privacy",private_?"Private":"Public",true);
        if(web_&&!private_)add("Channel",std::to_string(channel_),true);
        if(web_&&private_)add("Room code",netEdit_==2?typed_+"_":invite_);
        add("Back");
        v.tip=web_?(private_?"Hosts receive a code. Enter a friend's code to join.":"Choose the same public channel, 1 to 99."):
            "Join room searches the local network automatically.";
    }
    // Reuse the two existing menu lines to keep long package IDs and the
    // recommended action separate. The peer cannot supply formatted text.
    const auto split=v.notice.find('\n');
    if(split!=std::string::npos){
        v.tip=v.notice.substr(0,split);
        v.notice.erase(0,split+1);
    }
}
void Game::connectRoom(bool host,uint64_t address,std::string code){
    net_.open(web_,host,code,driver_,int(crew_.roster.size()),address);
    if(host){net_.traffic=profile_.settings.traffic;net_.classic=profile_.settings.classicHandling;net_.difficulty=profile_.settings.difficulty;net_.weather=profile_.settings.weather;}
    go(Screen::Network);
}
void Game::networkAction(int change){
    warning_.clear();
    if(!modIssues_.empty()){
        const int count=std::min(issuesPerPage,int(modIssues_.size())-modPage_*issuesPerPage);
        const int pages=(int(modIssues_.size())+issuesPerPage-1)/issuesPerPage;
        if(focus_==count&&pages>1){
            modPage_=cycle(modPage_,change,pages);
            focus_=std::min(issuesPerPage,int(modIssues_.size())-modPage_*issuesPerPage);
        }else if(focus_>=count)networkBack();
        return;
    }
    auto edit=[&](int type){netEdit_=type;typed_.clear();};
    if(net_.stage==Room::Joining){networkBack();return;}
    if(net_.stage==Room::Search){
        if(focus_<2)edit(focus_+2);
        else if(focus_-2<int(net_.found.size()))connectRoom(false,net_.found[focus_-2].endpoint,"");
        else networkBack();
    }else if(net_.stage==Room::Lobby){
        auto& p=net_.players[net_.me];
        if(focus_==7)networkBack();
        else if(!focus_){
            if(net_.host){
                net_.start();

            }else p.ready=!p.ready;
        }else if(net_.host){
            net_.rulesChanged();
            if(focus_==1)net_.competitive=!net_.competitive;
            if(focus_==2)net_.mode=Mode(cycle(int(net_.mode),change,3));
            if(focus_==3)net_.collisions=!net_.collisions;
            if(focus_==4)net_.traffic=cycle(net_.traffic,change,3);
            if(focus_==5)cycleHandling(net_.classic,net_.difficulty,change);
            if(focus_==6)net_.weather=!net_.weather;
            if(net_.competitive&&net_.mode==Mode::Practice)net_.mode=change<0?Mode::Rush:Mode::Flow;
        }
    }else if(net_.stage==Room::Results){
        if(focus_==1)networkBack();
        else if(net_.host){net_.rematch();if(net_.stage==Room::Lobby)endNetworkDrive();}
    }else if(!netPage_){
        if(focus_<2){web_=focus_==1;private_=false;invite_.clear();netPage_=1;focus_=0;}
        else if(focus_==2)edit(1);
        else if(focus_==3)driver_.car=cycle(driver_.car,change,int(crew_.roster.size()));
        else if(focus_==4)driver_.paint=cycle(driver_.paint,change,kPaintCount);
        else networkBack();
    }else {
        if(focus_==0)connectRoom(true,0,private_?Room::generate():web_?std::to_string(channel_):"");
        else if(focus_==1){
            if(!web_){net_.discover();focus_=0;}
            else if(private_&&invite_.empty()){focus_=3;edit(2);}
            else connectRoom(false,0,private_?invite_:std::to_string(channel_));
        }else if(focus_==2)private_=!private_;
        else if(web_&&focus_==3){
            if(private_)edit(2);else channel_=1+cycle(channel_-1,change,99);
        }else networkBack();
    }
}
void Game::networkText(const Buttons& b){
    if(b.hit(VK_ESCAPE)){netEdit_=0;return;}
    if(b.hit(VK_BACK)&&!typed_.empty())typed_.pop_back();
    for(char c:b.typed){
        if(typed_.size()>=size_t(netEdit_==1?12:netEdit_==2?8:15))continue;
        if(c>='0'&&c<='9')typed_+=c;
        else if(netEdit_==3){if(c=='.')typed_+=c;}
        else if((c>='a'&&c<='z')||(c>='A'&&c<='Z'))typed_+=netEdit_==2?char(std::toupper(c)):c;
        else if(netEdit_==1&&(c=='_'||c=='-'||(c==' '&&!typed_.empty())))typed_+=c;
    }
    if(!b.hit(VK_RETURN)&&!b.click)return;
    int kind=netEdit_;netEdit_=0;
    if(typed_.empty())return;
    if(kind==1)driver_.name=typed_;
    if(kind==2){
        if(typed_.size()!=8){warning_="Enter the eight-character room code.";return;}
        invite_=typed_;connectRoom(false,0,invite_);
    }
    if(kind==3){
        auto addr=lanAddress(typed_);
        if(addr)connectRoom(false,addr,"");else warning_="Enter a local IPv4 address.";
    }
}
void Game::endNetworkDrive(){
    if(networkDrive_){
        savedCrew_.solo=crew_.solo;
        crew_=std::move(savedCrew_);
        networkDrive_=coop_=haveRun_=false;
        world_.useView(0);world_.resetCamera();vehicles_.useCar(-1);vehicles_.prepareTeam({},0);
    }
    go(Screen::Network);
}
void Game::networkBack(){
    netEdit_=0;
    if(!modIssues_.empty()){modIssues_.clear();modPage_=focus_=0;warning_.clear();return;}
    if(net_.stage!=Room::Idle){net_.close();endNetworkDrive();}
    else if(netPage_){netPage_=0;go(Screen::Network);}
    else {go(Screen::Home);focus_=4;}
}
void Game::setupNetworkDrive(){
    if(networkDrive_)endNetworkDrive();
    savedCrew_=crew_;networkDrive_=coop_=haveRun_=true;
    crew_.count=net_.count;crew_.mode=net_.mode;
    for(int i=0;i<net_.count;++i){
        auto& id=net_.players[i].id;
        auto& seat=crew_.seats[i];seat.name=id.name;seat.paint=id.paint;seat.car=crew_.roster[id.car].id;
    }
    prepVehicles();
    team_.handling(net_.classic,net_.weather,net_.difficulty);
    team_.racers[0].traffic=net_.traffic;
    team_.start(net_.count,net_.mode,net_.seed,net_.collisions,models_);
    state_={};accumulator_=0;startTime_=net_.countdown;
    for(int i=0;i<team_.count;++i){
        state_[i].previous=team_.racers[i].player;
        state_[i].camera=profile_.settings.camera;
        world_.useView(i+1);world_.resetCamera();
    }
    world_.useView(0);driveRound_=net_.round;
    go(Screen::Driving);
}
void Game::signalInput(const Buttons& b,Indicator& l) const {
    for(auto [key,side]:{std::pair{'Z',-1},std::pair{'X',1},std::pair{'C',2}}){
        auto used=[&](const Controls& c){return c.device<2&&std::find(c.binds.begin(),c.binds.end(),key)!=c.binds.end();};
        if(coop_&&!networkDrive_){
            bool reserved=false;
            for(int i=0;i<crew_.count;++i)reserved|=used(crew_.seats[i].input);
            if(reserved)continue;
        }else if(used(crew_.solo))continue;
        if(b.hit(key))l.select(side);
    }
}
void Game::networkTick(const Buttons& b,double dt){
    net_.poll(team_);
    if(!net_.error.empty()){
        auto message=net_.error;
        diagnose("network.disconnect",message);
        auto issues=std::move(net_.modIssues);
        networkBack();modIssues_=std::move(issues);modPage_=0;warning_=message;return;
    }
    if(net_.connected()&&net_.stage==Room::Lobby&&networkDrive_)endNetworkDrive();
    if(net_.inGame()&&(!networkDrive_||driveRound_!=net_.round))setupNetworkDrive();
    if(net_.inGame()){
        int me=net_.me;
        auto& self=net_.players[me];auto& local=state_[me];
        float delta=float(dt);
        bool driving=screen_==Screen::Driving&&net_.stage==Room::Drive&&connected(crew_.solo.device,b);
        auto cmd=sample(crew_.solo,driving?b:Buttons{},true);
        if(!driving){cmd={};cmd.drive.brake=.55f;}
        cmd.drive.response=.61f+.0078f*profile_.settings.sensitivity;
        if(net_.classic)cmd.drive.steer=std::clamp(cmd.drive.steer*cmd.drive.response,-1.f,1.f);
        gearbox(cmd.drive,driving?b:Buttons{});
        if(!net_.host&&cmd.drive.shift){
            ++self.shiftEvent;self.shiftDirection=cmd.drive.shift;pendingShift_=0;
        }
        self.input=cmd.drive;self.automatic=profile_.settings.autoBlinkers;
        if(driving){
            Indicator manual;manual.side=self.manual;manual.manual=self.manual!=0;signalInput(b,manual);
            self.manual=manual.side;
            if(cmd.lights)self.lights=!(self.lights<0?content.condition(team_.racers[me].player.s,false)>.32f:self.lights!=0);
            if(cmd.camera){local.camera=cycle(local.camera,1,4);local.cameraAge=0;}
        }
        local.horn=cmd.horn?.13f:std::max(0.f,local.horn-delta);
        local.flash=cmd.flash?.19f:std::max(0.f,local.flash-delta);
        self.horn=local.horn>0;self.flash=local.flash>0;
        auto before=team_.racers[me].event.id;
        for(int i=0;i<net_.count;++i)state_[i].previous=team_.racers[i].player;
        const float wait=std::max(0.f,net_.countdown-.42f);
        net_.countdown=std::max(0.f,net_.countdown-delta);startTime_=net_.countdown;
        if(net_.host&&net_.stage==Room::Drive){
            net_.signals();
            if(wait>0)for(auto& p:net_.players)if(p.lamp.manual)
                p.lamp.age=std::fmod(p.lamp.age+std::min(wait,delta),blinkPeriod);
            std::array<DriveInput,4> inputs{};
            for(int i=0;i<net_.count;++i)inputs[i]=net_.players[i].input;
            accumulator_+=std::max(0.,dt-wait);
            while(accumulator_>=kStep){
                team_.step(inputs);pendingShift_=0;
                for(int j=0;j<net_.count;++j)inputs[j].shift=net_.players[j].input.shift=0;
                ++net_.tick;accumulator_-=kStep;
                for(int i=0;i<net_.count;++i){
                    auto& p=net_.players[i];auto& r=team_.racers[i];
                    p.lamp.tick(r.player.steer,p.automatic);
                    state_[i].motion.step(state_[i].previous,r.player);
                    state_[i].previous=r.player;
                }
                if(team_.finished){net_.finish();break;}
            }
        }else if(!net_.host)net_.predict(team_,dt);
        int visualSteps=0;
        if(!net_.host){
            accumulator_+=dt;
            visualSteps=int(accumulator_/kStep);
            accumulator_-=visualSteps*kStep;
        }
        for(int i=0;i<net_.count;++i){
            auto& d=state_[i];auto& r=team_.racers[i];auto& p=net_.players[i];
            d.indicator=p.lamp;d.lights=p.lights;d.braking=p.input.brake>.1f||p.input.handbrake;
            d.cameraAge+=delta;d.eventAge+=delta;
            if(i!=me){d.horn=p.horn?.1f:0;d.flash=p.flash?.1f:0;}
            if(r.crashed){d.horn=0;d.flash=0;}
            if(!net_.host){
                Player a=d.previous;
                for(int step=1;step<=visualSteps;++step){
                    Player next=r.player;
                    float t=float(step)/visualSteps;
                    next.s=d.previous.s+(next.s-d.previous.s)*t;
                    next.speed=mix(d.previous.speed,next.speed,t);
                    next.yaw=mix(d.previous.yaw,next.yaw,t);
                    d.motion.step(a,next);a=next;
                }
            }
            if(std::abs(r.player.s-d.previous.s)>12){
                d.motion={};world_.useView(i+1);world_.resetCamera();world_.useView(0);
            }
        }
        if(team_.racers[me].event.id!=before){local.eventAge=0;teamGrade_=team_.racers[me].event.grade;++audioEvent_;}
        if(net_.stage==Room::Results&&screen_!=Screen::Network){
            if(screen_==Screen::Controls)back();
            go(Screen::Network);
        }
    }
    net_.publish(team_);
}
