#include "Room.h"
#include <fstream>
#include <cstdlib>
#include <rtc/rtc.hpp>
#include <nlohmann/json.hpp>
#include <chrono>
#include <iostream>
#include <thread>
#include <map>
#include <mutex>

namespace {
using namespace median;
using namespace std::chrono_literals;
using Time=std::chrono::steady_clock;
using Json=nlohmann::json;
using Socket=std::shared_ptr<rtc::WebSocket>;

// The fixture handles PeerServer rendezvous only. Negotiation, DTLS, SCTP,
// ICE, Room packets, host physics and client snapshots are the actual game paths.
struct Fixture {
    struct State {
        std::mutex mutex;
        std::vector<Socket> pending;
    };
    std::shared_ptr<State> state=std::make_shared<State>();
    std::map<std::string,Socket> clients;
    rtc::WebSocketServer server;
    static rtc::WebSocketServerConfiguration config(){
        rtc::WebSocketServerConfiguration cfg;
        cfg.bindAddress="127.0.0.1";cfg.maxMessageSize=32768;return cfg;
    }
    Fixture():server(config()){
        server.onClient([s=state](Socket ws){
            std::lock_guard<std::mutex> lock(s->mutex);
            s->pending.push_back(ws);
        });
    }
    void poll(){
        std::lock_guard<std::mutex> lock(state->mutex);
        for(auto it=state->pending.begin();it!=state->pending.end();){
            auto ws=*it;
            if(!ws->isOpen()){++it;continue;}
            auto path=ws->path().value();
            auto i=path.find("&id=")+4;
            auto id=path.substr(i,path.find('&',i)-i);
            it=state->pending.erase(it);
            clients[id]=ws;
            ws->send(std::string(R"({"type":"OPEN"})"));
            ws->send(std::string("{bad json"));
            ws->send(std::string(R"({"type":"OFFER","src":0,"payload":{}})"));
        }
        for(auto& item:clients){
            auto& ws=item.second;
            while(auto message=ws->receive()){
                auto msg=Json::parse(std::get<std::string>(*message));
                if(!msg.contains("dst"))continue;
                if(msg.at("type")=="ANSWER"){
                    const auto& reply=msg.at("payload");
                    if(reply.contains("label")||reply.contains("serialization")||reply.contains("reliable")||
                       reply.at("sdp").at("type")!="answer"||reply.at("connectionId").empty())
                        throw std::runtime_error("Invalid PeerJS answer payload");
                }
                auto target=clients.find(msg.at("dst").get<std::string>());
                if(target==clients.end()||!target->second->isOpen()){
                    ws->send(Json{{"src",msg["dst"]},{"type","EXPIRE"}}.dump());
                    continue;
                }
                msg["src"]=item.first;
                target->second->send(msg.dump());
            }
        }
    }
};

int run(std::string role,const std::string& code,const std::string& ip){
    const bool modded=role=="loop-mods",loop=role=="loop"||modded||role=="public-loop",host=loop||role=="host"||role=="host-lan";
    const bool guest=loop||role=="guest"||role=="guest-lan",lan=role.find("-lan")!=role.npos;
    if(!host&&!guest)return 2;
    Content guestProfile;
    if(modded) {
        namespace fs=std::filesystem;
        const auto root=fs::temp_directory_path()/("revline-rtc-"+std::to_string(Time::now().time_since_epoch().count()));
        if(!fs::create_directory(root)) return 1;
        for(auto id:{"sprint.gt","amber.dials","lightweight"})
            fs::copy(fs::path("mods")/id,root/id,fs::copy_options::recursive);
        fs::create_directory(root/"touring");
        std::ofstream(root/"touring"/"mod.ini")<<"api=2\nid=touring\nversion=1.0.0\ncapabilities=physics\nrequires=sprint.gt\noverrides=sprint.gt\npower=1.1\n";
        auto load=[&](const char* selection) {
            std::ofstream(root/"set.txt")<<selection;
            return mountContent(root,"set.txt",std::cout)&&content.sharedMods.size()==2;
        };
        bool guestOK=load("amber.dials\ntouring\nsprint.gt\n");
        guestProfile=content;
        bool hostOK=load("sprint.gt\nlightweight\ntouring\n");
        fs::remove_all(root);
        if(!guestOK||!hostOK) return 1;
    }
    std::unique_ptr<Fixture> signal;
    if(loop&&role!="public-loop")signal=std::make_unique<Fixture>();
    const uint16_t port=signal?signal->server.port():0;
    Room h,g;
    Team world,view;
    auto begin=Time::now(),last=begin,started=begin;
    bool ready=false,joined=false,playing=false,sawControls=false,sawLights=false;
    bool hostDone=false,guestDone=false;
    int changes=0;
    auto previous=0.;
    auto deadline=begin+(loop?30s:host?120s:40s);
    if(host)h.open(!lan,true,code,{"Host",2,3},3,0,port);
    auto elapsed=[&]{return std::chrono::duration_cast<std::chrono::milliseconds>(Time::now()-begin).count();};
    std::string lastStatus;
    while(Time::now()<deadline){
        auto now=Time::now();
        double dt=std::chrono::duration<double>(now-last).count();last=now;
        if(signal)signal->poll();
        if(host){
            h.poll(world);
            if(!ready&&h.status().empty()){ready=true;std::cout<<"READY "<<elapsed()<<" ms"<<std::endl;}
            if(h.stage==Room::Lobby&&h.count==2&&h.players[1].ready){
                h.start();
                if(h.stage==Room::Drive){
                    started=now;
                    h.countdown=0;
                    world.start(2,h.mode,h.seed,false,{});
                    std::cout<<"Host started "<<elapsed()<<" ms"<<std::endl;
                }
            }
            if(h.stage==Room::Drive){
                auto& p=h.players[1];
                if(p.id.car==1&&p.id.paint==6&&p.input.throttle>.7f&&p.horn&&p.input.manual&&p.input.clutch&&p.input.shift==1)sawControls=true;
                h.players[0].lights=1;h.players[0].lamp.side=-1;
                std::array<DriveInput,4> inputs{};
                inputs[0].throttle=1;inputs[1]=p.input;
                while(h.tick<720&&h.tick*kStep<std::chrono::duration<double>(now-started).count()){
                    world.step(inputs);inputs[1].shift=p.input.shift=0;++h.tick;
                }
                if(h.tick>=720){
                    world.racers[1].score=345;world.finished=true;h.finish();
                    std::cout<<"Host ping "<<p.ping<<" ms, controls "<<sawControls<<std::endl;
                }
            }
            h.publish(world);
            hostDone=h.stage==Room::Results&&h.players[1].finalAck&&sawControls;
        }
        if(guest&&(!loop||ready)){
            if(!joined){
                if(modded) content=guestProfile;
                g.open(!lan,false,code,{"Guest",1,6},3,lan?lanAddress(ip):0,port);
                joined=true;
            }
            g.poll(view);
            if(g.stage==Room::Lobby)g.players[g.me].ready=true;
            if(g.inGame()){
                if(!playing){
                    view.start(2,g.mode,g.seed,false,{});
                    std::cout<<"Guest started "<<elapsed()<<" ms"<<std::endl;
                    playing=true;
                }
                auto& p=g.players[g.me];
                p.horn=true;p.input.throttle=.83f;
                p.input.manual=p.input.clutch=true;p.shiftEvent=1;p.shiftDirection=1;
                g.predict(view,dt);
                if(g.players[0].lights==1&&g.players[0].lamp.side==-1&&g.players[0].id.paint==3)sawLights=true;
                double s=view.racers[0].player.s;
                if(s>previous)++changes;
                previous=s;
                if(g.stage==Room::Results&&view.finished&&view.racers[1].score==345&&!guestDone){
                    std::cout<<"Guest ping "<<p.ping<<" ms, snapshots "<<g.stateHz<<" Hz, movement frames "
                             <<changes<<", lights "<<sawLights<<std::endl;
                    guestDone=sawLights&&changes>35;
                    if(!guestDone)return 1;
                    // Repeat the result acknowledgement, just like the actual results screen.
                    if(!loop)deadline=std::min(deadline,now+900ms);
                }
            }
            g.publish(view);
        }
        if((!host||hostDone)&&(!guest||guestDone)&&(!guest||host||Time::now()+10ms>=deadline))break;
        // A remote host closes immediately upon receiving the verified final
        // acknowledgement. The guest may still be repeating it for packet loss.
        if(!host&&guestDone&&g.stage==Room::Results&&g.players[g.me].finalAck&&
           g.error=="The host closed the room.")break;
        if(!h.error.empty()||!g.error.empty()){
            std::cerr<<h.error<<" "<<g.error<<std::endl;return 1;
        }
        auto status=h.status()+" "+g.status();
        if(status!=lastStatus){std::cout<<status<<std::endl;lastStatus=status;}
        std::this_thread::sleep_for(5ms);
    }
    auto ok=(!host||hostDone)&&(!guest||guestDone);
    std::cout<<"Closing guest"<<std::endl;
    g.close();
    std::cout<<"Closing host"<<std::endl;
    h.close();
    std::cout<<(ok?"Drive finished":"Drive failed")<<" "<<role<<" in "<<elapsed()<<" ms"<<std::endl;
    return ok?0:1;
}
}
int main(int argc,char** argv){
    if(argc<2)return 2;
    try{
        if(std::getenv("REVLINE_TRACE_RTC"))rtc::InitLogger(rtc::LogLevel::Warning);
        int result=run(argv[1],argc>2?argv[2]:"TESTROOM",argc>3?argv[3]:"127.0.0.1");
        median::shutdownInternet();
        if(!result)std::cout<<"PASS "<<argv[1]<<" including online shutdown"<<std::endl;
        return result;
    }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
