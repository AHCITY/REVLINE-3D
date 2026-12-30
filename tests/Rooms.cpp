#include "Room.h"
#include <chrono>
#include <thread>
#include <filesystem>
#include <fstream>
#include <sstream>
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
    host.classic=true;host.rulesChanged();
    check(wait([&]{return guest.classic&&other.classic;}),"Classic handling reaches clients");
    check(ready(),"Ready after Classic");
    host.traffic=2;host.difficulty=2;host.collisions=true;host.weather=false;host.classic=false;host.rulesChanged();
    check(wait([&]{return guest.traffic==2&&other.traffic==2&&guest.collisions&&other.collisions&&
        guest.difficulty==2&&other.difficulty==2&&!guest.classic&&!other.classic&&!guest.weather&&!other.weather&&
        !guest.players[guest.me].ready&&!other.players[other.me].ready;}),"Host traffic, handling, weather and collisions reset readiness");
    check(ready(),"Ready after settings change");
    host.start();
    std::array<CarModel,4> models{};
    game.start(3,host.mode,host.seed,true,models);
    check(wait([&]{return guest.inGame()&&other.inGame();}),"Start co-op");
    replica.start(3,host.mode,host.seed,true,models);
    check(!guest.requestCaution()&&host.requestCaution()&&!host.requestCaution(),"Caution is host-only and rate limited");
    check(wait([&]{host.countdown=std::max(0.f,host.countdown-.006f);guest.predict(replica,.01);return guest.caution();}),"Host caution delivered to player");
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

    // Two real UDP endpoints in one process. Each room freezes the mounted
    // profile, allowing the next mount to represent an independent machine.
    namespace fs=std::filesystem;
    const auto dir=fs::temp_directory_path()/("revline-room-"+Room::generate());
    check(fs::create_directory(dir),"Isolated mod library");
    auto manifest=[&](const std::string& name,const std::string& version,const std::string& keys,bool api2=false){
        fs::create_directories(dir/name);
        std::ofstream file(dir/name/"mod.ini");
        file<<"id="<<name<<"\nversion="<<version<<"\napi="<<(api2?"2":"1")<<"\n"<<keys<<"\n";
    };
    auto profile=[&](const std::string& list) {
        std::ofstream(dir/"selection.txt")<<list;
        std::ostringstream report;
        if(!mountContent(dir,"selection.txt",report)){
            std::cerr<<report.str();check(false,"Mount multiplayer content");
        }
        return content;
    };
    manifest("engine","1.0.0","capabilities=physics\npower=1.1",true);
    manifest("rubber","1.0","grip=1.05");
    manifest("panel","1.0","dial_scale=1.1");
    const auto shared=profile("engine\nrubber\n");
    const auto reversed=profile("rubber\npanel\nengine\n");
    const auto hud=profile("panel\n");
    const auto partial=profile("rubber\n");
    manifest("engine","1.0.1","capabilities=physics\npower=1.1",true);
    const auto updated=profile("engine\nrubber\n");
    manifest("engine","1.0.0","capabilities=physics\npower=1.2",true);
    const auto changed=profile("engine\nrubber\n");
    auto connect=[&](const Content& a,const Content& b,const std::string& detail,const char* label,int car=1){
        content=a;
        host.open(false,true,"",{"River",0,0},3);
        content=b;
        guest.open(false,false,"",{"Ash",car,1},car>2?car+1:3,lanAddress("127.0.0.1"));
        const bool reply=wait([&]{return guest.connected()||!guest.error.empty();});
        const bool accepted=guest.connected()&&host.count==2&&guest.error.empty();
        const bool rejected=!guest.connected()&&host.count==1&&guest.error.find(detail)!=std::string::npos;
        if(!reply||!(detail.empty()?accepted:rejected))std::cerr<<"Host "<<host.error<<" Guest "<<guest.error<<'\n';
        check(reply&&(detail.empty()?accepted:rejected),label);
        auto issues=guest.modIssues;
        host.close();guest.close();
        return issues;
    };
    fs::create_directory(dir/"sprint.mode");
    auto modePackage=[&](const char* version){
        std::ofstream(dir/"sprint.mode"/"mod.ini")<<"api=3\nid=sprint.mode\nversion="<<version
            <<"\ncapabilities=mode\nmode.timed=Sprint,45,2500,50,175,300,110,1.1\n";
        return profile("sprint.mode\n");
    };
    auto sprint=modePackage("1.0.0"),changedMode=modePackage("1.0.1");
    connect(sprint,sprint,"","Matching custom mode");
    connect(sprint,Content{},"Missing mod    /    sprint.mode","Missing mode diagnosed");
    connect(sprint,changedMode,"Different version    /    sprint.mode","Mode version mismatch diagnosed");
    connect(shared,reversed,"","Mixed API load order and guest HUD do not block play");
    connect(Content{},hud,"","A stock host accepts a local-only HUD");
    connect(shared,partial,"Missing mod    /    engine","First missing synchronized package identified");
    connect(partial,shared,"Extra mod    /    engine","Extra synchronized package identified");
    connect(shared,updated,"Different version    /    engine","Version diagnosed separately from edits");
    connect(shared,changed,"Modified content    /    engine","Changed gameplay file detected at same version");
    // Identical content declarations, different override graph and actual winner.
    manifest("first","1.0.0","capabilities=physics\npower=1.2",true);
    manifest("second","1.0.0","capabilities=physics\npower=0.9\nrequires=first\noverrides=first",true);
    const auto lower=profile("first\nsecond\n");
    manifest("first","1.0.0","capabilities=physics\npower=1.2\nrequires=second\noverrides=second",true);
    manifest("second","1.0.0","capabilities=physics\npower=0.9",true);
    const auto higher=profile("first\nsecond\n");
    check(lower.tune.drive<higher.tune.drive,"Changing the override graph changes the effective tune");
    connect(lower,higher,"Different gameplay","Effective settings checked even when all package hints agree");
    fs::copy(fs::path("mods")/"sprint.gt",dir/"sprint.gt",fs::copy_options::recursive);
    const auto car=profile("sprint.gt\n");
    connect(Content{},car,"Extra mod    /    sprint.gt","Guest-only car diagnosed before checking its model slot",3);
    fs::remove_all(dir);

    Content many;
    for(int i=0;i<128;++i){
        ModIdentity mod{"item"+std::to_string(100+i),"1.0.0",{}};
        mod.digest[0]=uint8_t(i+1);many.sharedMods.push_back(mod);
    }
    connect(many,many,"","Maximum synchronized set fits one datagram");
    auto last=many;
    last.sharedMods.back().digest[0]^=1;
    last.fingerprint[0]^=1;
    connect(many,last,"Modified content    /    item227","Last synchronized package diagnosed");
    auto mixed=many;
    mixed.sharedMods.erase(mixed.sharedMods.begin());
    mixed.sharedMods.front().version="2.0.0";
    mixed.sharedMods.front().digest[0]^=1;
    mixed.sharedMods.back().digest[0]^=1;
    mixed.sharedMods.push_back({"zaddon","1.0.0",{}});
    mixed.fingerprint[0]^=1;
    const auto issues=connect(many,mixed,"Missing mod    /    item100","Large mismatch report over multiple packets");
    check(issues.size()==4&&issues[0].id=="item100"&&issues[0].problem=="Missing"&&
          issues[1].id=="item101"&&issues[1].problem=="Version"&&issues[1].action.find("1.0.0")!=std::string::npos&&
          issues[2].id=="item227"&&issues[2].problem=="Modified"&&issues[3].id=="zaddon"&&issues[3].problem=="Extra",
          "List every mismatch without treating shifted package indices as changes");
    content={};
    host.open(false,true,"",{"River",0,0},3);
    auto raw=lan(false);
    auto loop=lanAddress("127.0.0.1");
    // Valid envelope and revision with a truncated or oversized digest list.
    std::string packet="RV17";
    packet+=char(2);packet.append(8,'x');packet+=char(0);packet+=char(2);packet.append(32,'\0');
    for(int count:{1,129,255})raw->send(loop,packet+char(count));
    wait([]{return false;},100);
    check(host.count==1&&host.error.empty(),"Malformed join tables do not allocate a driver");
    host.close();
}
