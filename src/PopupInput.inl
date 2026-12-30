// Inside Game::update. Only physical input may initiate an action. Bindings,
// labels, target ranges and persistence are owned by the game.
{
    auto& state=ui_.popupState;
    const auto& items=content.elements;
    const bool opening=!ui_.popup&&b.hit(VK_F10);
    const bool escape=ui_.popup&&b.hit(VK_ESCAPE)&&screen_==Screen::Driving;
    if(profile_.settings.hideHud||screen_!=Screen::Driving||items.empty()||escape)ui_.popup=false;
    else if(b.hit(VK_F10)&&std::any_of(items.begin(),items.end(),[](auto& e){return e.popup;}))
        ui_.popup=!ui_.popup;
    if(ui_.popup){
        auto& s=profile_.settings;
        const bool split=coop_&&!networkDrive_;
        const auto bound=[&](int key){
            const auto used=[key](const Controls& c){
                return c.device<2&&std::find(c.binds.begin(),c.binds.end(),key)!=c.binds.end();
            };
            if(!split)return used(crew_.solo);
            for(int j=0;j<crew_.count;++j)if(used(crew_.seats[j].input))return true;
            return false;
        };
        const auto hit=[&](int key){return !opening&&b.hit(key)&&!bound(key);};
        const int count=int(items.size());
        auto focusNext=[&](int direction){
            for(int j=0;j<count;++j){
                state.focus=(state.focus+direction+count)%count;
                if(items[state.focus].interactive())return;
            }
            state.focus=-1;
        };
        if(opening||state.focus<0||state.focus>=count) {state.focus=-1;focusNext(1);}
        else if(hit(VK_TAB)||hit(VK_DOWN))focusNext(b.down(VK_SHIFT)?-1:1);
        else if(hit(VK_UP))focusNext(-1);

        int click=-1;
        if(state.drag>=count||opening||bound(VK_LBUTTON))state.drag=-1;
        if(!opening&&!bound(VK_LBUTTON)&&(b.click||(b.mouseMoved&&state.drag<0))){
            const int W=desktop_.width,H=desktop_.height;
            Tiles tiles=split?splitTiles(W,H,team_.count,crew_.layout):Tiles{};
            if(!split)tiles[0]={0,0,W,H};
            const int px=b.click?b.clickX:b.mouseX,py=b.click?b.clickY:b.mouseY;
            for(int seat=0;seat<(split?team_.count:1);++seat){
                const auto& tile=tiles[seat];
                if(px<tile.x||py<tile.y||px>=tile.x+tile.w||py>=tile.y+tile.h)continue;
                // Controls render above decoration. Topmost matching control wins.
                for(int i=count-1;i>=0;--i){
                    if(!items[i].interactive())continue;
                    auto area=items[i].bounds(tile.w,tile.h);
                    area.x+=tile.x;area.y+=tile.y;
                    if(px<area.x||py<area.y||px>=area.x+area.w||py>=area.y+area.h)continue;
                    state.focus=i;
                    if(b.click){
                        click=i;
                        if(items[i].kind=="slider"){
                            state.drag=i;state.dragX=area.x+.05f*area.w;state.dragWidth=.9f*area.w;
                        }
                    }
                    break;
                }
            }
        }
        bool consumed=false;
        for(int i=0;i<count;++i){
            const auto& e=items[i];
            if(!e.interactive())continue;
            auto& row=state.items[i];
            const auto& f=e.field;
            const bool focused=i==state.focus;
            bool activate=click==i||(focused&&hit(VK_RETURN));
            const bool custom=e.fieldSlot==i;
            std::string name=custom?"HUD / "+f.substr(6):"";
            std::replace(name.begin(),name.end(),'_',' ');
            row.locked=false;
            if(e.kind=="button"){
                if(f=="close"){
                    row.label="Close";
                    if(activate&&!consumed){ui_.popup=false;break;}
                }else if(f=="host.caution"){
                    row.locked=!networkDrive_||!net_.host||net_.stage!=Room::Drive||net_.caution();
                    row.label=net_.caution()?"Caution active":row.locked?"Caution / Host only":"Signal caution (5s)";
                    if(activate&&!consumed&&!row.locked)consumed=net_.requestCaution();
                }else if(f.rfind("player.",0)==0){
                    const int j=f.back()-'1';
                    row.locked=true;
                    row.label="P"+std::to_string(j+1)+"   ";
                    if(j<0||j>=4)continue;
                    if(networkDrive_&&j<net_.count){
                        const auto& pilot=net_.players[j];
                        row.label+=pilot.id.name+(pilot.gone?"  /  Left":"  /  "+std::to_string(team_.racers[j].score)+" pts");
                    }else if(split&&j<team_.count)
                        row.label+=crew_.seats[j].name+"  /  "+std::to_string(team_.racers[j].score)+" pts";
                    else if(!coop_&&j==0)row.label+=content.player.name;
                    else row.label+="Empty";
                }else if(f=="practice.next"||f=="practice.previous"){
                    row.locked=coop_||networkDrive_||net_.stage!=Room::Idle||sim_.mode!=Mode::Practice||
                               crew_.roster.size()<2||!connected(crew_.solo.device,b);
                    row.label=row.locked?"Solo practice only":f=="practice.next"?"Next car / Restart":"Previous car / Restart";
                    if(activate&&!consumed&&!row.locked){
                        garageIndex_=cycle(garageIndex_,f=="practice.next"?1:-1,int(crew_.roster.size()));
                        const auto& car=crew_.roster[garageIndex_];
                        s.model=car.id;content.player=car.model;
                        vehicles_.selectPlayer();
                        ui_.popup=false;state.focus=state.drag=-1;
                        persist();start(Mode::Practice,sim_.seed);
                        return;
                    }
                }
            }else if(e.kind=="slider"){
                int *v=nullptr,lo=0,hi=100;
                if(custom)v=&row.local;
                else if(f=="master"){name="Master";v=&s.volume;}
                else if(f=="engine"){name="Engine";v=&s.engine;}
                else if(f=="cockpit_fov"){name="Cockpit FOV";v=&s.firstPersonFov;lo=50;hi=95;}
                else if(f=="music"){name="Music";v=&s.music;}
                else if(f=="traffic_volume"){name="Traffic";v=&s.trafficVolume;}
                else if(f=="weather_volume"){name="Weather";v=&s.weatherVolume;}
                else if(f=="effects"){name="Effects";v=&s.effects;}
                else if(f=="chase_fov"){name="Chase FOV";v=&s.chaseFov;lo=45;hi=80;}
                if(!v)continue;
                int target=*v;
                if(state.drag==i&&(b.down(VK_LBUTTON)||click==i||b.mouseMoved)){
                    const int px=click==i?b.clickX:b.mouseX;
                    target=lo+int(.5f+(hi-lo)*std::clamp((px-state.dragX)/state.dragWidth,0.f,1.f));
                }else if(focused&&state.drag<0){
                    if(hit(VK_LEFT)||hit(VK_OEM_MINUS)||hit(VK_SUBTRACT))target-=hi==100?5:1;
                    if(hit(VK_RIGHT)||hit(VK_OEM_PLUS)||hit(VK_ADD))target+=hi==100?5:1;
                    if(hit(VK_HOME))target=lo;
                    if(hit(VK_END))target=hi;
                }
                target=std::clamp(target,lo,hi);
                if(target!=*v&&!consumed){*v=target;consumed=true;state.dirty|=!custom;}
                row.fraction=float(*v-lo)/(hi-lo);
                row.label=name+"   "+std::to_string(*v)+(hi==100?"%":" deg");
            }else{
                bool* setting[]={&s.weather,&s.fps,&s.cameraFx,&s.classicHud};
                const char* title[]={"Weather","FPS","Camera FX","Classic HUD"};
                const int id=f=="weather"?0:f=="fps"?1:f=="camera_fx"?2:f=="layout"?3:-1;
                if(id<0&&!custom)continue;
                row.locked=(id==0&&(networkDrive_||net_.stage!=Room::Idle))||(id==3&&content.fullHud);
                if(!custom){
                    name=title[id];
                    if(!bound(VK_F6+id)){
                        name="F"+std::to_string(6+id)+"   "+name;
                        activate|=hit(VK_F6+id);
                    }
                }
                if(activate&&!consumed&&!row.locked&&state.drag<0){
                    if(custom)row.local=!row.local;
                    else{
                        *setting[id]=!*setting[id];state.dirty=true;
                        if(id==0){sim_.handling(s.classicHandling,s.weather,s.difficulty);if(coop_)team_.handling(s.classicHandling,s.weather,s.difficulty);}
                    }
                    ++uiEvent_;consumed=true;
                }
                bool on=custom?bool(row.local):*setting[id];
                row.fraction=on?1.f:0.f;
                row.label=name+"   "+(row.locked?(id==0?"Host controlled":"Custom"):on?"On":"Off");
            }
        }
    }
    if(!ui_.popup){state.focus=-1;state.drag=-1;}
    if(!b.down(VK_LBUTTON))state.drag=-1;
    if(state.dirty&&state.drag<0){persist();state.dirty=false;}
    if(escape)return;
}
