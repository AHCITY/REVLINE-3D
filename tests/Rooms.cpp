#include "Room.h"
#include <chrono>
#include <thread>
using namespace std::chrono_literals;
#include <iostream>
using namespace median;
int main(){
    Room host,guest,other,browser;
    Team game,replica;
    auto wait=[&](auto test,int ms=2500){
        auto now=std::chrono::steady_clock::now();
        do {
            host.poll(game);guest.poll(replica);other.poll(replica);browser.poll(replica);
            host.publish(game);guest.publish(replica);other.publish(replica);
            if(test())return true;
            std::this_thread::sleep_for(6ms);
        }while(std::chrono::steady_clock::now()-now<std::chrono::milliseconds(ms));
        return false;
    };
    auto check=[](bool ok,const char* msg){std::cout<<(ok?"PASS ":"FAIL ")<<msg<<std::endl;if(!ok)std::exit(1);};
    auto code=Room::generate();
    host.open(false,true,code,{"River",2,1},3);
    browser.discover();
    guest.open(false,false,"12345678",{"Kai",0,0},3);
    wait([]{return false;},600);
    check(browser.found.empty()&&host.count==1&&guest.stage==Room::Joining,"Private room hidden and wrong code excluded");
    guest.open(false,false,code,{"Kai",1,3},3);
    other.open(false,false,code,{"Ash",0,2},3);
    check(wait([&]{return host.count==3&&guest.count==3&&other.count==3;}),"Simultaneous private joins");
    auto ready=[&]{guest.players[guest.me].ready=true;other.players[other.me].ready=true;
        return wait([&]{return host.players[1].ready&&host.players[2].ready;});};
    check(ready(),"Ready");
    host.collisions=true;host.rulesChanged();
    check(wait([&]{return guest.collisions&&other.collisions&&!guest.players[guest.me].ready&&!other.players[other.me].ready;}),"Rules reset readiness");
    check(ready(),"Ready after settings change");
    host.start();
    std::array<CarModel,4> models{};
    game.start(3,host.mode,host.seed,true,models);
    check(wait([&]{return guest.inGame()&&other.inGame();}),"Start co-op");
    replica.start(3,host.mode,host.seed,true,models);
    auto gone=other.me;
    other.close();
    check(wait([&]{return host.players[gone].gone&&guest.players[gone].gone&&game.racers[gone].finished;}),"Departure retires car");
    int i=guest.me;
    guest.players[i].manual=-1;guest.players[i].automatic=false;
    check(wait([&]{return host.players[i].manual==-1&&!host.players[i].automatic;}),"Manual signal and automatic preference delivered");
    host.signals();host.players[i].lamp.tick(.7f,false);
    check(host.players[i].lamp.side==-1,"Manual overrides automatic");
    auto t=std::chrono::steady_clock::now();
    host.players[i].input.throttle=1;
    while(std::chrono::steady_clock::now()-t<410ms){host.poll(game);std::this_thread::sleep_for(10ms);}
    check(host.players[i].input.throttle==0&&host.players[i].input.brake>0,"Missing input releases throttle");
    game.finished=true;game.racers[i].score=345;host.finish();
    host.rematch();check(host.stage==Room::Results,"Premature rematch prevented");
    check(wait([&]{guest.predict(replica,.01);return guest.stage==Room::Results&&replica.finished&&host.players[i].finalAck;}),"Result delivered and acknowledged");
    check(replica.racers[i].score==345,"Final score exact");
    host.rematch();
    check(wait([&]{return guest.stage==Room::Lobby&&guest.count==2&&guest.me==1;}),"Rematch with compacted seats");
    host.close();
    check(wait([&]{return !guest.error.empty();}),"Host disconnect message");
    guest.close();browser.close();
    host.open(false,true,"",{"River",0,0},3);
    guest.open(false,false,"",{"Ash",1,1},3,lanAddress("127.0.0.1"));
    content.fingerprint++;
    guest.poll(replica);
    content.fingerprint--;
    check(wait([&]{return !guest.error.empty();})&&host.count==1,"Mismatched mods rejected");
    host.close();guest.close();
}
