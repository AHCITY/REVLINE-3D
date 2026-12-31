#include "Link.h"
#include <rtc/rtc.hpp>
#include <mbedtls/entropy.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>
#include <cstdio>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

namespace median {
namespace {
using Json=nlohmann::json;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
using Packet=std::pair<uint64_t,std::string>;
using Channel=std::shared_ptr<rtc::DataChannel>;

std::string token(){
    mbedtls_entropy_context pool;
    mbedtls_entropy_init(&pool);
    unsigned char bytes[16]{};
    int error=mbedtls_entropy_func(&pool,bytes,sizeof bytes);
    mbedtls_entropy_free(&pool);
    if(error)throw std::runtime_error("No secure entropy");
    const char* hex="0123456789abcdef";
    std::string s;
    for(auto b:bytes){s+=hex[b>>4];s+=hex[b&15];}
    return s;
}

// The mbedTLS WebSocket backend needs explicit trust anchors. Use system roots,
// never a disabled certificate check or a certificate shipped by a mod.
std::string trustRoots(){
#ifdef _WIN32
    std::string pem;
    auto store=CertOpenSystemStoreW(0,L"ROOT");
    if(store){
        PCCERT_CONTEXT c=nullptr;
        while((c=CertEnumCertificatesInStore(store,c))){
            DWORD size=0;
            if(!CryptBinaryToStringA(c->pbCertEncoded,c->cbCertEncoded,CRYPT_STRING_BASE64HEADER,nullptr,&size))continue;
            std::string part(size,0);
            if(CryptBinaryToStringA(c->pbCertEncoded,c->cbCertEncoded,CRYPT_STRING_BASE64HEADER,part.data(),&size))
                pem.append(part.c_str());
        }
        CertCloseStore(store,0);
    }
    if(!pem.empty())return pem;
#else
    for(auto path:{"/etc/ssl/certs/ca-certificates.crt","/etc/pki/tls/certs/ca-bundle.crt","/etc/ssl/cert.pem"})
        if(std::filesystem::is_regular_file(path))return path;
#endif
    throw std::runtime_error("Missing certificate store");
}

struct Peer {
    uint64_t address{};
    std::string connection;
    std::shared_ptr<rtc::PeerConnection> pc;
    Channel channel;
    Clock::time_point seen=Clock::now(),stamp=seen;
    double budget=180;
    bool announced=false,opened=false;
    size_t sent=0,received=0;
    ~Peer(){
        // PeerConnection destruction stops SCTP and schedules channel shutdown.
        // Do not concurrently request a stream reset on a closing association.
        if(pc)pc->resetCallbacks();
        pc.reset();
        std::atomic_store(&channel,Channel{});
    }
};

// The worker owns the socket, the ICE sessions and their lifecycle. The game only
// drains short bounded queues. An incoming channel never captures its owner strongly.
class Online final : public Link {
    const bool host;
    const std::string room;
    const uint16_t fixture;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<Packet> inbox,outbox;
    std::string progress="Contacting online service";
    bool done=false;
    std::thread worker;
    std::map<std::string,std::shared_ptr<Peer>> peers;
    std::shared_ptr<rtc::WebSocket> socket;
    std::string endpoint,session;
    uint64_t next=2;
    Clock::time_point opening{},redial{},heartbeat{},retry{},offline=Clock::now();
    bool registered=false,fatal=false;

    void trace(const char* event) const {
        if(std::getenv("REVLINE_TRACE_RTC"))std::fprintf(stderr,"%s %s\n",host?"host":"guest",event);
    }
    void state(std::string s){
        std::lock_guard<std::mutex> lock(mutex);
        if(!fatal)progress=std::move(s);
        fatal=!progress.empty()&&progress.front()=='!';
    }
    void connect(){
        rtc::WebSocketConfiguration cfg;
        cfg.maxMessageSize=32768;
        cfg.connectionTimeout=6s;
        if(!fixture)cfg.caCertificatePemFile=trustRoots();
        socket=std::make_shared<rtc::WebSocket>(cfg);
        if(std::getenv("REVLINE_TRACE_RTC"))socket->onError([](std::string reason){
            std::fprintf(stderr,"Signaling WebSocket error: %.120s\n",reason.c_str());
        });
        const auto server=fixture?"ws://127.0.0.1:"+std::to_string(fixture):"wss://0.peerjs.com";
        opening=Clock::now();
        socket->open(server+"/peerjs?key=peerjs&id="+endpoint+"&token="+session+"&version=1.5.5");
    }
    void create(const std::string& id,const std::string& connection){
        rtc::Configuration cfg;
        cfg.maxMessageSize=1400;
        if(!fixture){
            cfg.iceServers.emplace_back("stun:stun.l.google.com:19302");
            cfg.iceServers.emplace_back("stun:stun.cloudflare.com:3478");
        }
        auto p=std::make_shared<Peer>();
        p->pc=std::make_shared<rtc::PeerConnection>(cfg);
        p->connection=connection;
        p->address=host?next++:1;
        if(host){
            p->pc->onDataChannel([weak=std::weak_ptr<Peer>(p)](Channel ch){
                if(auto peer=weak.lock()){
                    Channel empty;
                    if(ch->label()==peer->connection&&std::atomic_compare_exchange_strong(&peer->channel,&empty,ch))return;
                }
                ch->close();
            });
        }else{
            rtc::DataChannelInit init;
            init.reliability.unordered=true;
            init.reliability.maxRetransmits=0;
            p->channel=p->pc->createDataChannel(connection,init);
        }
        peers[id]=p;
    }
    void handle(const Json& data){
        auto type=data.at("type").get<std::string>();
        if(type=="OPEN"||type=="OFFER"||type=="ANSWER"||type=="CANDIDATE"||type=="EXPIRE"||type=="LEAVE")trace(type.c_str());
        if(type=="OPEN"){
            registered=true;
            if(host)state("");
            heartbeat=Clock::now()+4s;
            return;
        }
        if(type=="ID-TAKEN"){state("!Room code in use");return;}
        if(type=="ERROR"||type=="INVALID-KEY"){state("!Online service unavailable");return;}
        auto id=data.at("src").get<std::string>();
        if(!registered)return;
        if(host){
            if((id.size()!=42&&id.size()!=34)||id.compare(0,10,"rv-client-")||id.find_first_not_of("0123456789abcdef",10)!=id.npos)return;
        }else if(id!=room)return;
        auto it=peers.find(id);
        if(type=="EXPIRE"&&!host){
            if(it!=peers.end()&&!it->second->pc->remoteDescription()){
                peers.erase(it);
                state("Finding room");
                redial=Clock::now()+1400ms;
            }
            return;
        }
        const auto& payload=data.at("payload");
        auto connection=payload.at("connectionId").get<std::string>();
        if(connection.empty()||connection.size()>64||payload.at("type")!="data")return;
        if(type=="OFFER"&&host){
            if(peers.size()>=8||payload.at("serialization")!="raw")return;
            if(it!=peers.end()){
                auto ch=std::atomic_load(&it->second->channel);
                if((ch&&ch->isOpen()&&Clock::now()-it->second->seen<1s)||it->second->connection==connection)return;
            }
            create(id,connection);
            it=peers.find(id);
        }
        if(it==peers.end()||it->second->connection!=connection)return;
        auto p=it->second;
        if((type=="OFFER"&&host)||(type=="ANSWER"&&!host)){
            if(p->pc->remoteDescription())return;
            auto sdp=payload.at("sdp").at("sdp").get<std::string>();
            if(sdp.size()>16384||sdp.find("m=application ")==sdp.npos)return;
            p->pc->setRemoteDescription(rtc::Description(sdp,host?"offer":"answer"));
        }else if(type=="CANDIDATE"&&p->pc->remoteDescription()&&p->received<48){
            auto& c=payload.at("candidate");
            auto name=c.at("candidate").get<std::string>(),mid=c.at("sdpMid").get<std::string>();
            if(name.size()>512||mid.size()>64)return;
            ++p->received;
            p->pc->addRemoteCandidate(rtc::Candidate(name,mid));
        }
    }
    void signal(const std::string& dst,Peer& p){
        if(!registered||p.pc->state()==rtc::PeerConnection::State::Connected)return;
        auto desc=p.pc->localDescription();
        if(!desc)return;
        // Include gathered addresses in the first SDP too. A dropped trickle
        // message must not cost an entire connection attempt.
        if(!fixture&&!p.announced&&p.pc->gatheringState()!=rtc::PeerConnection::GatheringState::Complete
           &&Clock::now()-p.seen<750ms)return;
        auto fullSdp=std::string(*desc);
        auto candidates=desc->extractCandidates();
        auto sendJson=[&](const char* type,Json body){
            body["type"]="data";
            body["connectionId"]=p.connection;
            socket->send(Json{{"dst",dst},{"type",type},{"payload",std::move(body)}}.dump());
        };
        if(!p.announced){
            // Only the initiator declares data-channel options. An ANSWER
            // acknowledges the existing connection, without creating another.
            Json body={{"sdp",{{"type",host?"answer":"offer"},{"sdp",fullSdp}}},{"browser","Revline"}};
            if(!host){
                body["label"]=p.connection;
                body["serialization"]="raw";
                body["reliable"]=false;
            }
            sendJson(host?"ANSWER":"OFFER",std::move(body));
            trace(candidates.empty()?"SDP sent, no candidates":"SDP sent with candidates");
            p.sent=candidates.size();
            p.announced=true;
        }
        for(;p.sent<candidates.size();++p.sent){
            auto& c=candidates[p.sent];
            sendJson("CANDIDATE",{{"candidate",{{"candidate",c.candidate()},{"sdpMid",c.mid()},{"sdpMLineIndex",0}}}});
        }
    }
    void signaling(){
        auto now=Clock::now();
        if(!socket){
            if(now<retry)return;
            connect();
        }
        if(socket->isClosed()||(!registered&&now-opening>8s)){
            trace(socket->isClosed()?"WebSocket closed":"Registration timeout");
            if(registered)offline=now;
            registered=false;
            socket.reset();
            retry=now+1400ms;
            if(now-offline>18s&&peers.empty())state("!Online service unreachable");
            else if(host)state("Reconnecting to service");
            return;
        }
        for(int i=0;i<48;++i){
            auto msg=socket->receive();
            if(!msg)break;
            if(auto text=std::get_if<std::string>(&*msg)){
                // Bound depth before allocating nested signaling structures.
                if(text->size()>32768||std::count(text->begin(),text->end(),'{')+std::count(text->begin(),text->end(),'[')>64)continue;
                try{handle(Json::parse(*text));}catch(const std::exception&){trace("Invalid signaling message");}
            }
        }
        if(!registered)return;
        if(now>=heartbeat){
            socket->send(std::string(R"({"type":"HEARTBEAT"})"));
            heartbeat=now+4s;
        }
        if(!host&&peers.empty()&&now>=redial){
            state("Connecting to driver");
            create(room,"dc_"+token());
        }
    }
    void tick(){
        auto now=Clock::now();
        for(auto iter=peers.begin();iter!=peers.end();){
            auto& p=*iter->second;
            auto ch=std::atomic_load(&p.channel);
            const bool open=ch&&ch->isOpen();
            if(open&&!p.opened){p.opened=true;p.seen=now;}
            const auto phase=p.pc->state();
            if((ch&&ch->isClosed())||phase==rtc::PeerConnection::State::Failed||
               phase==rtc::PeerConnection::State::Closed||now-p.seen>(open?6s:9s)){
                trace(p.pc->remoteDescription()?"Peer expired after remote SDP":"Peer expired without remote SDP");
                // A stale signaling route cannot be fixed by replacing ICE alone.
                // Retry once with a fresh, compact guest endpoint. Keep the
                // original first attempt for older hosts that require 42 bytes.
                if(!host&&!p.opened&&!p.pc->remoteDescription()&&endpoint.size()==42){
                    endpoint="rv-client-"+token().substr(0,24);
                    session=token();
                    socket.reset();registered=false;retry=now+500ms;offline=now;
                    trace("Refreshing unanswered guest route");
                }
                iter=peers.erase(iter);
                if(!host){state("Reconnecting to room");redial=now+500ms;}
                continue;
            }
            if(!open){
                try{signal(iter->first,p);}catch(const std::exception&){}
                ++iter;continue;
            }
            if(!host)state("");
            p.budget=std::min(180.,p.budget+std::chrono::duration<double>(now-p.stamp).count()*120.);
            p.stamp=now;
            for(int n=0;n<96;++n){
                auto msg=ch->receive();
                if(!msg)break;
                auto data=std::get_if<rtc::binary>(&*msg);
                if(!data||data->empty()||data->size()>1400||p.budget<1)continue;
                p.budget-=1;
                p.seen=now;
                std::lock_guard<std::mutex> lock(mutex);
                if(inbox.size()>=96)inbox.pop_front();
                inbox.emplace_back(p.address,std::string(reinterpret_cast<const char*>(data->data()),data->size()));
            }
            ++iter;
        }
    }
    void run(){
        try{
            endpoint=host?room:"rv-client-"+token();
            session=token();
            for(;;){
                try{signaling();}catch(const std::exception&){
                    trace("Signaling error before or during WebSocket exchange");
                    socket.reset();registered=false;retry=Clock::now()+2s;
                    if(peers.empty()&&Clock::now()-offline>18s)state("!Cannot reach online service");
                }
                if(fatal)break;
                tick();
                std::deque<Packet> batch;
                bool stop;
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    wake.wait_for(lock,4ms,[&]{return done||!outbox.empty();});
                    batch.swap(outbox);stop=done;
                }
                for(auto& packet:batch)for(auto& entry:peers){
                    auto& p=*entry.second;
                    if(p.address!=packet.first)continue;
                    auto ch=std::atomic_load(&p.channel);
                    if(ch&&ch->isOpen()&&ch->bufferedAmount()<16384)
                        try{ch->sendBuffer(packet.second);}catch(const std::exception&){}
                }
                if(stop)break;
            }
        }catch(const std::exception&){state("!Online connection failed");}
        // Keep channels and their owners alive while SCTP drains the final
        // room packets. Destruction alone forces remoteClose immediately.
        // One deadline for all peers, including a disconnected remote.
        try{
            for(auto& entry:peers){
                auto& pc=entry.second->pc;
                pc->resetCallbacks();
                pc->close();
            }
            if(socket)socket->close();
            const auto deadline=Clock::now()+250ms;
            while(Clock::now()<deadline){
                const bool waiting=std::any_of(peers.begin(),peers.end(),[](const auto& entry){
                    return entry.second->pc->state()!=rtc::PeerConnection::State::Closed;
                });
                if(!waiting&&(!socket||socket->isClosed()))break;
                std::this_thread::sleep_for(2ms);
            }
        }catch(const std::exception&){
            // The peer destructors still release a failed transport.
        }
        peers.clear();
        socket.reset();
    }
public:
    Online(bool server,const std::string& code,uint16_t port):host(server),room("revline20-"+code),fixture(port){
        worker=std::thread([this]{run();});
    }
    ~Online()override{
        {std::lock_guard<std::mutex> lock(mutex);done=true;}
        wake.notify_one();
        worker.join();
    }
    std::string status()const override{std::lock_guard<std::mutex> lock(mutex);return progress;}
    bool send(uint64_t addr,const std::string& data)override{
        if(!addr||data.empty()||data.size()>1400)return false;
        std::lock_guard<std::mutex> lock(mutex);
        if(outbox.size()>=32)outbox.pop_front();
        outbox.emplace_back(addr,data);
        wake.notify_one();
        return true;
    }
    bool receive(uint64_t& addr,std::string& data)override{
        std::lock_guard<std::mutex> lock(mutex);
        if(inbox.empty())return false;
        addr=inbox.front().first;data=std::move(inbox.front().second);inbox.pop_front();
        return true;
    }
};
}
void shutdownInternet(){
    // libdatachannel closes SCTP and poll workers asynchronously. Keep the
    // runtime alive until those workers finish, even after leaving a room.
    rtc::Cleanup().get();
}
std::unique_ptr<Link> internet(bool host,const std::string& code,uint16_t fixturePort){
    if(code.empty()||code.size()>12||code.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=code.npos)return {};
    return std::make_unique<Online>(host,code,fixturePort);
}
}
