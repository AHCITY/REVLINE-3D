#include "Room.h"
#include "Manifest.h"
#include <mbedtls/entropy.h>
#include <mbedtls/sha256.h>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <chrono>

namespace median {
namespace {
uint32_t milliseconds(){
    using namespace std::chrono;
    return uint32_t(duration_cast<std::chrono::milliseconds>(steady_clock::now().time_since_epoch()).count());
}
// Retain fractional frame slack. Never flood a slow peer with catch-up bursts.
uint32_t pace(uint32_t prior,uint32_t now,uint32_t period){
    return !prior||now-prior>=2*period?now:prior+period;
}
uint64_t nonce() {
    uint64_t n{};
    mbedtls_entropy_context entropy;
    mbedtls_entropy_init(&entropy);
    const int err=mbedtls_entropy_func(&entropy,reinterpret_cast<unsigned char*>(&n),sizeof n);
    mbedtls_entropy_free(&entropy);
    if(err) return 0;
    return n;
}
// Private discovery proves knowledge of the invitation without broadcasting
// the invitation or the subsequent unicast driver's session key.
uint64_t proof(const std::string& code,uint64_t challenge) {
    const auto data=code+std::to_string(challenge);
    unsigned char digest[32]{};
    if(mbedtls_sha256(reinterpret_cast<const unsigned char*>(data.data()),data.size(),digest,0)) return 0;
    uint64_t result{};
    std::memcpy(&result,digest,sizeof result);
    return result;
}
// Keep the RV17 discovery and driving frames. Version the join payload separately
// so a legacy FNV-only client can never be admitted to an API 2 room.
constexpr char protocol[]="RV17";
constexpr int joinRevision=4, maxShared=maxActivePackages;
// At most 128 diagnostic prefixes fit in one small message, including driver,
// code, full SHA-256 profile digest and timestamp. No package fragmentation.
static_assert(13+13+1+32+1+8*maxShared+16+4<=1200);
enum Kind { Find, ListingReply, Join, Denied, Control, Roster, State, Bye, Closed, ModQuery, GearControl };
enum Refusal { WrongBuild=1, InProgress, Full, DifferentMod, DifferentSetup, ModPage };
constexpr size_t reportBytes=1200;
struct Packet : std::string {
    template<class T> void put(T v){append(reinterpret_cast<const char*>(&v),sizeof v);}
    void byte(int v){push_back(static_cast<char>(v));}
    void str(const std::string& v){byte(int(v.size()));append(v);}
    Packet(Kind type,uint64_t id):std::string(protocol){byte(type);put(id);}
};
struct Reader {
    const std::string& bytes;
    size_t pos=4;
    bool ok=true;
    template<class T> T get(){
        T v{};
        if(sizeof(T)>bytes.size()-pos) ok=false;
        else {std::memcpy(&v,bytes.data()+pos,sizeof v);pos+=sizeof v;}
        return v;
    }
    int byte(int maximum=255) {
        int x=get<uint8_t>();
        if(x>maximum) ok=false;
        return x;
    }
    std::string str(int max,bool package=false){
        int n=byte(max);
        if(!ok || size_t(n)>bytes.size()-pos){ok=false;return {};}
        auto out=bytes.substr(pos,n);pos+=n;
        const char* allowed=package?"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.+":
                                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_. ";
        if(out.find_first_not_of(allowed)!=out.npos) ok=false;
        return out;
    }
    bool done()const{return ok&&pos==bytes.size();}
};
// Prefixes identify the first differing package for feedback only. Admission
// always requires a matching full digest of the resolved gameplay configuration.
uint64_t hint(const ModIdentity& mod) {
    uint64_t result;
    std::memcpy(&result,mod.digest.data(),sizeof result);
    return result;
}
std::string modNotice(const std::vector<ModIdentity>& local,size_t index,
                      const std::string& required,const std::string& version) {
    if(index<local.size()&&(required.empty()||local[index].id<required))
        return "Extra mod    /    "+local[index].id+"\nDisable this mod in Manager and relaunch.";
    if(index==local.size()||local[index].id!=required)
        return "Missing mod    /    "+required+"\nInstall and enable version "+version+".";
    if(local[index].version!=version)
        return "Different version    /    "+required+"\nSwitch to version "+version+" in Manager.";
    return "Modified content    /    "+required+"\nReinstall the host's copy and match its settings.";
}
void identify(Packet& b,const Identity& id) {b.str(id.name);b.put(uint16_t(id.car));b.byte(id.paint);}
Identity readId(Reader& r,int models) {
    Identity id{r.str(12),r.get<uint16_t>(),r.byte(kPaintCount-1)};
    if(id.name.empty()||id.car>=models)r.ok=false;
    return id;
}
bool newer(uint32_t a,uint32_t b){return int32_t(a-b)>0;}
uint32_t ping(uint32_t old,uint32_t ms){return ms>5000?old:old?(3*old+ms)/4:ms;}
}
std::string Room::generate(){
    uint64_t n=nonce();
    std::string s;
    for(int i=0;i<8;++i){s+="ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[n&31];n>>=5;}
    return s;
}
void Room::discover() {
    close();stage=Search;link=lan(false);key=nonce();
}
void Room::open(bool web,bool server,std::string channel,const Identity& self,int choices,uint64_t address,uint16_t fixturePort){
    close();
    online=web;host=server;code=channel;serverAddr=web?1:address;
    models=choices;identity=self;
    now=lastHost=milliseconds();
    room=server?nonce():0;key=nonce();
    stage=host?Lobby:Joining;
    privateRoom=web?code.size()>3:!code.empty();
    if(!key||(host&&!room)){error="Cannot create a secure session.";return;}
    if(choices<1||choices>65536||self.car<0||self.car>=choices||channel.size()>12||
       self.name.empty()||self.name.size()>12||self.paint<0||self.paint>=kPaintCount){
        error="Check your driver and car selection.";return;
    }
    if(content.sharedMods.size()>maxShared){error="Too many synchronized mods.";return;}
    for(size_t i=0;i<content.sharedMods.size();++i) {
        const auto& m=content.sharedMods[i];
        if(m.id.empty()||m.version.empty()||m.id.size()>64||m.version.size()>64||
           (i&&content.sharedMods[i-1].id>=m.id)){
            error="Invalid mod list. Check your profile in Manager.";return;
        }
    }
    fingerprint=content.fingerprint;
    sharedMods=content.sharedMods;
    if(host){count=1;players[0].id=self;players[0].ready=true;}
    link=web?internet(host,code,fixturePort):lan(host);
    if(!link)error="Transport unavailable.";
}
void Room::send(uint64_t to,const std::string& data){
    if(link&&data.size()<=1400)link->send(to,data);
}
void Room::close(){
    if(link&&connected())for(int retry=0;retry<3;++retry){
        if(host){for(int i=1;i<count;++i)send(players[i].endpoint,Packet(Closed,players[i].key));}
        else send(serverAddr,Packet(Bye,key));
    }
    *this=Room{};
}
std::string Room::status()const{
    if(!error.empty())return error;
    if(!link)return {};
    auto msg=link->status();
    if(!msg.empty())return msg;
    if(stage==Joining)return "Connecting...";
    if(stage==Search&&found.empty())return "Looking for nearby rooms...";
    if(connected()&&!host&&(now-lastHost>1300||(stage==Drive&&countdown<.42f&&now-lastValid>1300)))return "Connection lost. Reconnecting...";
    for(int i=1;i<count;++i)if(!players[i].gone&&(host?now-players[i].last>1500:players[i].ping==65535))
        return players[i].id.name+" is reconnecting...";
    return notice;
}
void Room::rulesChanged(){
    ++round;lastSend=0;
    for(int i=1;i<count;++i)players[i].ready=false;
}
bool Room::requestCaution(){
    // No inbound client packet reaches this command.
    if(!host||stage!=Drive||caution())return false;
    cautionAt=now;cautionActive=true;
    return true;
}
void Room::start(){
    if(!host||stage!=Lobby||count<2)return;
    for(int i=1;i<count;++i)if(!players[i].ready||now-players[i].last>1500)return;
    cautionActive=false;
    stage=Drive;++round;tick=0;seed=uint32_t(nonce())|1;
    countdown=3.42f;lastState=lastSend=0;
    startAt=now;
    for(auto& p:players){p.gearSequence=p.shiftEvent=0;p.shiftDirection=0;p.input={};p.finalAck=false;p.horn=p.flash=false;p.manual=0;p.lamp={};p.lights=-1;}
}
void Room::finish(){
    if(host&&stage==Drive){stage=Results;resultTime=now;++tick;lastSend=lastState=0;}
}
void Room::rematch(){
    if(!host||stage!=Results)return;
    if(now-resultTime<5500)for(int i=1;i<count;++i)
        if(!players[i].gone&&!players[i].finalAck){notice="Waiting for final scores...";noteTime=now;return;}
    notice.clear();
    stage=Lobby;++round;
    int n=1;
    for(int i=1;i<count;++i)if(!players[i].gone){players[i].ready=false;players[n++]=players[i];}
    count=n;lastSend=0;
}
void Room::drop(int i,Team& world){
    notice=players[i].id.name+" left the room.";noteTime=now;
    if(stage==Lobby){for(int j=i+1;j<count;++j)players[j-1]=players[j];--count;}
    else {
        players[i].gone=true;players[i].horn=players[i].flash=false;players[i].input={};
        if(stage==Drive){players[i].retired=true;world.retire(i);}
    }
    lastSend=0;
}
void Room::parse(uint64_t from,const std::string& data,Team& world) {
    if(!from||data.size()<13||data.size()>1400||data.compare(0,4,protocol))return;
    Reader r{data};
    int type=r.byte(GearControl);uint64_t token=r.get<uint64_t>();
    if(!token||!r.ok)return;
    if(host){
        if(type==Join||type==Find||type==ModQuery){
            // Leave driving packets unaffected even during busy LAN discovery.
            if(now-inviteWindow>=1000){inviteWindow=now;invites=0;}
            if(invites>=48)return;
            ++invites;
        }
        // Optional diagnostics after a refused join. Require the invitation
        // and a full-sized request so a reply can never amplify LAN traffic.
        if(type==ModQuery){
            if(data.size()!=reportBytes||r.str(12)!=code)return;
            const size_t first=r.byte(maxShared-1);
            if(!r.ok||first>sharedMods.size())return;
            Packet page(Denied,token);
            page.byte(ModPage);page.byte(int(first));page.byte(int(sharedMods.size()));
            for(size_t j=first;j<sharedMods.size();++j){
                const auto& m=sharedMods[j];
                if(page.size()+10+m.id.size()+m.version.size()>reportBytes)break;
                page.str(m.id);page.str(m.version);page.put(hint(m));
            }
            send(from,page);return;
        }
        if(type==Find&&!online&&stage==Lobby){
            if(privateRoom){
                auto digest=r.get<uint64_t>();
                if(!r.done()||!digest||digest!=proof(code,token))return;
            }else if(!r.done())return;
            Packet b(ListingReply,token);b.put(room);b.str(identity.name);b.byte(count);send(from,b);return;
        }
        int i=1;
        while(i<count&&players[i].key!=token)++i;
        if(type==Join){
            auto name=r.str(12);
            if(!r.ok||name!=code)return;
            auto deny=[&](int reason){Packet b(Denied,token);b.byte(reason);send(from,b);};
            if(data.size()-r.pos<=28){
                // A legacy Join has a 64-bit hash, driver and timestamp.
                r.get<uint64_t>();readId(r,65536);r.get<uint32_t>();
                if(r.done())deny(WrongBuild);
                return;
            }
            if(r.byte()!=joinRevision){deny(WrongBuild);return;}
            const auto hash=r.get<Digest>();
            const size_t n=r.byte(maxShared);
            if(!r.ok)return;
            size_t diff=std::min(n,sharedMods.size());
            for(size_t j=0;j<n;++j) {
                const auto remote=r.get<uint64_t>();
                if(!r.ok)return;
                if(j<diff&&hint(sharedMods[j])!=remote)diff=j;
            }
            // An extra vehicle must result in mod feedback, not a dropped
            // packet because its index is outside the host's garage.
            auto id=readId(r,65536);
            auto stamp=r.get<uint32_t>();
            if(!r.done())return;
            if(diff<n||diff<sharedMods.size()){
                Packet b(Denied,token);b.byte(DifferentMod);b.byte(int(diff));
                if(diff<sharedMods.size()){
                    b.str(sharedMods[diff].id);b.str(sharedMods[diff].version);
                }else{b.byte(0);b.byte(0);}
                send(from,b);
                return;
            }
            if(hash!=fingerprint||id.car>=models){deny(DifferentSetup);return;}
            if(i<count){
                if(players[i].gone)return;
                if(players[i].endpoint!=from&&now-players[i].last>1000)players[i].endpoint=from;
                return;
            }
            for(int j=1;j<count;++j)if(players[j].endpoint==from)return;
            if(stage!=Lobby){deny(InProgress);return;}
            if(count==4){deny(Full);return;}
            auto& p=players[count++];p={};p.key=token;p.id=id;p.endpoint=from;p.last=now;p.echo=stamp;
            lastSend=0;
            return;
        }
        if(i>=count||players[i].endpoint!=from||players[i].gone)return;
        if(type==Bye&&r.done()){drop(i,world);return;}
        // Separate optional controls keep legacy automatic packets byte-identical.
        if(type==GearControl){
            if(stage!=Drive||r.get<uint64_t>()!=room||r.get<uint32_t>()!=round)return;
            auto seq=r.get<uint32_t>(),event=r.get<uint32_t>();
            int direction=r.byte(2)-1,mode=r.byte(2);
            auto& p=players[i];
            if(!r.done()||!newer(seq,p.gearSequence))return;
            p.gearSequence=seq;
            p.input.manual=mode!=0;p.input.clutch=mode==2;
            if(event!=p.shiftEvent){
                p.shiftEvent=event;
                p.input.shift=p.input.clutch?direction:0;
            }
            if(!p.input.clutch)p.input.shift=0;
            return;
        }
        if(type!=Control||r.get<uint64_t>()!=room)return;
        auto& p=players[i];auto seq=r.get<uint32_t>();r.get<uint32_t>();auto echoed=r.get<uint32_t>();
        auto epoch=r.get<uint32_t>();auto flags=r.byte(127);
        int side=r.byte(3)-1,light=r.byte(2)-1;
        DriveInput d;
        d.throttle=r.byte()/255.f;d.brake=r.byte()/255.f;d.steer=(r.byte(254)-127)/127.f;
        d.handbrake=flags&1;d.analog=flags&2;d.response=.61f+.0078f*r.byte(100);
        if(!r.done()||!newer(seq,p.seq))return;
        if(echoed&&echoed!=p.echo)p.ping=ping(p.ping,now-echoed);
        p.echo=echoed;p.last=now;p.seq=seq;
        if(epoch!=round)return;
        p.ready=flags&4;p.finalAck=flags&64;p.horn=flags&8;p.flash=flags&16;p.automatic=flags&32;
        p.manual=side;p.lights=light;d.manual=p.input.manual;d.clutch=p.input.clutch;d.shift=p.input.shift;p.input=d;
        return;
    }
    if(!online&&stage==Joining&&!serverAddr&&type==ListingReply&&token==room){
        auto id=r.get<uint64_t>();r.str(12);r.byte(4);
        if(r.done()&&id){serverAddr=from;room=id;startAt=0;}
        return;
    }
    if(token!=key)return;
    if(stage==Search&&type==ListingReply){
        Listing item{from,r.get<uint64_t>(),now,r.str(12),r.byte(4)};
        if(!r.done()||!item.room||item.name.empty()||!item.count)return;
        for(auto& one:found)if(one.room==item.room){one=item;return;}
        if(found.size()<6)found.push_back(item);
        return;
    }
    if(stage==Search||(serverAddr&&from!=serverAddr))return;
    if(type==Denied&&stage==Joining){
        int why=r.byte(ModPage);
        if(why==DifferentMod) {
            const size_t index=r.byte(maxShared-1);
            auto required=r.str(64,true),version=r.str(64,true);
            if(!r.done()||index>sharedMods.size()||required.empty()!=version.empty()||
               (required.empty()&&index==sharedMods.size()))return;
            if(firstMismatch.empty()){
                firstMismatch=modNotice(sharedMods,index,required,version);
                reportSince=now;reportSent=now-400;
            }
            return;
        }
        if(why==ModPage&&!firstMismatch.empty()){
            const size_t first=r.byte(maxShared-1);
            const int total=r.byte(maxShared);
            if(!r.ok||first!=requiredMods.size()||int(first)>total||
               (reportTotal>=0&&total!=reportTotal))return;
            // Parse an entire ordered page before committing it. Only the
            // package fields are remote. Every displayed action is local.
            std::vector<ModIdentity> page;
            while(r.ok&&!r.done()&&int(first+page.size())<total){
                ModIdentity m{r.str(64,true),r.str(64,true),{}};
                const auto digest=r.get<uint64_t>();
                if(!r.ok||m.id.empty()||m.version.empty()||
                   (!page.empty()?m.id<=page.back().id:first&&m.id<=requiredMods.back().id))return;
                std::memcpy(m.digest.data(),&digest,sizeof digest);
                page.push_back(std::move(m));
            }
            if(!r.done()||(page.empty()&&int(first)!=total))return;
            requiredMods.insert(requiredMods.end(),page.begin(),page.end());
            reportTotal=total;reportSent=now-400;reportSince=now;
            if(int(requiredMods.size())!=total)return;
            auto own=sharedMods.begin();
            auto extra=[&](){modIssues.push_back({own->id,"Extra","Disable this mod in Manager."});++own;};
            for(const auto& m:requiredMods){
                while(own!=sharedMods.end()&&own->id<m.id)extra();
                if(own==sharedMods.end()||own->id!=m.id){
                    modIssues.push_back({m.id,"Missing","Install and enable version "+m.version+"."});
                    continue;
                }
                if(own->version!=m.version)modIssues.push_back({m.id,"Version","Switch to version "+m.version+"."});
                else if(hint(*own)!=hint(m))modIssues.push_back({m.id,"Modified","Reinstall the host's copy and match its settings."});
                ++own;
            }
            while(own!=sharedMods.end())extra();
            error=firstMismatch;
            return;
        }
        if(!r.done())return;
        if(why==WrongBuild)error="Different multiplayer versions. Update both games.";
        if(why==InProgress)error="Drive already in progress.";
        if(why==Full)error="Room full.";
        if(why==DifferentSetup)error="Different gameplay settings.\nUse the host's mod profile and relaunch.";
        return;
    }
    if(type==Closed&&r.done()&&connected()){error="The host closed the room.";return;}
    if(type!=Roster&&type!=State)return;
    auto id=r.get<uint64_t>();auto sn=r.get<uint32_t>();auto epoch=r.get<uint32_t>();
    if(!id||(room&&id!=room))return;
    if(type==Roster){
        if(!newer(sn,lastSerial))return;
        int phase=r.byte(Results),n=r.byte(4),slot=r.byte(3);
        int options=r.byte(239),rule=r.byte(2);
        if(((options>>4)&3)>2||((options&4)&&(options>>6)))return;
        auto sent=r.get<uint32_t>();auto rng=r.get<uint32_t>();float wait=r.get<uint16_t>()*.001f;
        auto next=players;
        if(n<2||slot<1||slot>=n||phase<Lobby||wait>3.5f||!r.ok||epoch<round)return;
        for(int j=0;j<n;++j){
            auto& p=next[j];p.id=readId(r,models);p.ping=r.get<uint16_t>();
            int flag=r.byte(7);p.ready=flag&1;p.gone=flag&2;p.retired=flag&4;
        }
        if(!r.done()||next[slot].gone)return;
        if(inGame()&&epoch==round){
            if(n!=count||slot!=me||phase<stage||rng!=seed||rule!=int(mode)||
               options!=collisions+2*competitive+4*classic+8*weather+16*traffic+64*difficulty)return;
            for(int j=0;j<n;++j){
                auto& a=next[j].id;auto& b=players[j].id;
                if(a.name!=b.name||a.paint!=b.paint||a.car!=b.car)return;
                if(next[j].gone&&!players[j].gone){notice=a.name+" left the room.";noteTime=now;}
            }
        }
        if(epoch!=round||stage==Joining){
            lastValid=sampleStart=now;pendingSerial=stateCount=stateHz=0;
            for(auto& p:next)p.finalAck=false;
            cautionActive=pendingCaution=false;
            codec.reset();pending.clear();lastState=0;
            for(auto& p:next){p.lamp={};p.horn=p.flash=false;p.manual=0;p.lights=-1;}
        }
        if(connected()&&epoch==round&&stage==Lobby)next[slot].ready=players[me].ready;
        players=next;count=n;me=slot;room=id;serverAddr=from;lastSerial=sn;
        mode=Mode(rule);collisions=options&1;competitive=options&2;classic=options&4;weather=options&8;traffic=(options>>4)&3;difficulty=options>>6;
        if(phase==Lobby)lastSend=0;
        echo=sent;seed=rng;round=epoch;stage=Stage(phase);lastHost=now;
        countdown=std::max(0.f,wait-std::min(400u,players[me].ping)*.0005f);
        if(countdown>.42f)lastValid=now;
        return;
    }
    if(!inGame()||epoch!=round||!newer(sn,lastState)||(!pending.empty()&&!newer(sn,pendingSerial)))return;
    auto stamp=r.get<uint32_t>();
    auto next=players;
    bool cautionFlag=false;
    for(int j=0;j<count;++j){
        int flags=r.byte(j==0?127:63);
        if(j==0)cautionFlag=(flags&64)!=0;
        if(((flags>>2)&3)==3)return;
        auto& p=next[j];p.lamp.side=(flags&3)-1;p.lights=((flags>>2)&3)-1;
        p.horn=flags&16;p.flash=flags&32;p.lamp.age=blinkPeriod*r.byte()/255;
        p.input.brake=r.byte(1);
    }
    if(!r.ok||r.pos>=data.size())return;
    next[me].input=players[me].input;
    next[me].lights=players[me].lights;next[me].horn=players[me].horn;next[me].flash=players[me].flash;
    pendingCaution=cautionFlag;
    pending=data.substr(r.pos);pendingLights=next;pendingSerial=sn;pendingStamp=stamp;
}

void Room::poll(Team& world){
    if(!link||!error.empty())return;
    now=milliseconds();
    const auto st=link->status();
    if(!st.empty()&&st[0]=='!'){error=st.substr(1);return;}
    if(now-noteTime>4500)notice.clear();
    uint64_t from=0;std::string packet;
    for(int i=0;i<96&&link->receive(from,packet);++i){
        parse(from,packet,world);
        if(!error.empty())return;
    }
    if(stage==Search){
        found.erase(std::remove_if(found.begin(),found.end(),[&](const Listing& l){return now-l.last>3000;}),found.end());
        if(now-lastSend>=700){send(0,Packet(Find,key));lastSend=now;}
        return;
    }
    if(!host){
        // Successful joins are unchanged. Old hosts ignore the optional
        // query, so fall back to the original single diagnostic on timeout.
        if(stage==Joining&&!firstMismatch.empty()){
            if(now-reportSince>1250||now-lastHost>10000){error=firstMismatch;return;}
            if(now-reportSent>=400){
                Packet query(ModQuery,key);query.str(code);query.byte(int(requiredMods.size()));
                query.resize(reportBytes);send(serverAddr,query);reportSent=now;
            }
            return;
        }
        if(inGame()&&now-lastValid>12500&&!(stage==Results&&world.finished)){
            error="Drive data interrupted. Rejoin the next lobby.";return;
        }
        if(now-lastHost>(stage==Joining?22000u:14000u)){
            error=online?"Timed out. Check the code and game version or try LAN.":"No reply. Check the network, code and game version.";
            return;
        }
        if(stage==Joining||now-lastHost>1000){
            if(now-startAt>400){
                if(!online&&!serverAddr){
                    if(!room)room=nonce();
                    Packet ask(Find,room);ask.put(proof(code,room));
                    send(0,ask);startAt=now;return;
                }
                Packet b(Join,key);
                b.reserve(80+8*sharedMods.size());
                b.str(code);b.byte(joinRevision);b.put(fingerprint);
                b.byte(int(sharedMods.size()));
                for(const auto& mod:sharedMods)b.put(hint(mod));
                identify(b,identity);b.put(now);
                send(serverAddr,b);startAt=now;
            }
        }
        return;
    }
    for(int i=count-1;i>=1;--i){
        auto& p=players[i];
        if(p.gone)continue;
        const auto age=now-p.last;
        if(age>12000){drop(i,world);continue;}
        if(age>350){p.input={};p.input.brake=.45f;p.horn=p.flash=false;}
    }
}
void Room::publish(Team& world){
    if(!connected()||!link||!error.empty())return;
    if(!host){
        const unsigned interval=stage==Drive?25u:105u;
        if(now-lastSend<interval)return;
        auto& p=players[me];auto& d=p.input;
        Packet b(Control,key);b.put(room);b.put(++sequence);b.put(now);b.put(echo);b.put(round);
        b.byte(d.handbrake+2*d.analog+4*p.ready+8*p.horn+16*p.flash+32*p.automatic+64*p.finalAck);
        b.byte(p.manual+1);b.byte(p.lights+1);
        b.byte(int(std::round(d.throttle*255)));b.byte(int(std::round(d.brake*255)));
        b.byte(int(std::round(std::clamp(d.steer,-1.f,1.f)*127))+127);
        b.byte(std::clamp(int(std::round((d.response-.61f)/.0078f)),0,100));
        send(serverAddr,b);
        if(stage==Drive&&(d.manual||p.gearSequence)){
            Packet g(GearControl,key);g.put(room);g.put(round);g.put(++p.gearSequence);g.put(p.shiftEvent);
            g.byte(p.shiftDirection+1);g.byte(d.manual?1+int(d.clutch):0);send(serverAddr,g);
        }
        lastSend=pace(lastSend,now,interval);return;
    }
    if(now-lastSend>=180){
        ++serial;
        for(int i=1;i<count;++i){
            auto& q=players[i];if(q.gone)continue;
            Packet b(Roster,q.key);b.put(room);b.put(serial);b.put(round);
            b.byte(stage);b.byte(count);b.byte(i);
            b.byte(collisions+2*competitive+4*classic+8*weather+16*traffic+64*difficulty);b.byte(int(mode));
            b.put(now);b.put(seed);b.put(uint16_t(countdown*1000));
            for(int j=0;j<count;++j){
                auto& p=players[j];identify(b,p.id);
                b.put(uint16_t(j&&now-p.last>1500?65535:p.ping));b.byte(p.ready+2*p.gone+4*p.retired);
            }
            send(q.endpoint,b);
        }
        lastSend=now;
    }
    const unsigned period=stage==Drive?33u:200u;
    if(inGame()&&now-lastState>=period){
        ++serial;
        for(int i=1;i<count;++i){
            auto& q=players[i];if(q.gone)continue;
            const bool constrained=q.ping>200||now-q.last>240;
            if(constrained&&stage==Drive&&now-q.lastSnapshot<55)continue;
            q.lastSnapshot=now;
            Packet b(State,q.key);b.put(room);b.put(serial);b.put(round);b.put(now);
            for(int j=0;j<count;++j){
                const auto& p=players[j];
                b.byte(p.lamp.side+1+4*(p.lights+1)+16*p.horn+32*p.flash+64*(j==0&&caution()));
                b.byte(int(std::fmod(p.lamp.age,blinkPeriod)*255/blinkPeriod));
                b.byte(p.input.brake>.1f||p.input.handbrake);
            }
            // The grid has live lighting and horns even though physics is stationary.
            // Give its frames their own monotonic ticks before the race clock.
            const auto pregrid=uint32_t(std::clamp((3.42f-countdown)*120.f,0.f,360.f));
            b+=codec.encode(world,i,pregrid+tick,q.seq,constrained);
            send(q.endpoint,b);
        }
        lastState=pace(lastState,now,period);
    }
}
void Room::predict(Team& world,double dt){
    if(!pending.empty()){
        if(codec.apply(world,me,pending)){
            cautionActive=pendingCaution;
            if(cautionActive)cautionAt=now;
            ++stateCount;
            lastState=pendingSerial;echo=pendingStamp;lastValid=lastHost=now;
            for(int i=0;i<count;++i){
                auto& p=players[i];auto& q=pendingLights[i];
                p.lamp=q.lamp;
                if(i!=me){p.input=q.input;p.lights=q.lights;p.horn=q.horn;p.flash=q.flash;}
            }
            if(world.finished)players[me].finalAck=true;
        }
        pending.clear();
    }
    if(now-sampleStart>=1000){
        stateHz=(stateCount*1000+(now-sampleStart)/2)/(now-sampleStart);
        stateCount=0;sampleStart=now;
    }
    if(stage==Drive)for(int i=0;i<count;++i)if(players[i].lamp.side)
        players[i].lamp.age=std::fmod(players[i].lamp.age+float(dt),blinkPeriod);
    if(stage==Drive&&countdown<=.42f)codec.advance(world,me,players[me].input,sequence+1,dt);
}
void Room::signals(){
    for(int i=0;i<count;++i){
        auto& p=players[i];
        auto& l=p.lamp;
        if(p.manual&&(!l.manual||l.side!=p.manual))l.select(p.manual);
        else if(!p.manual&&l.manual)l.select(l.side);
    }
}
} // namespace median
