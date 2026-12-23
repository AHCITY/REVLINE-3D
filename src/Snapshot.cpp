#include "Snapshot.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace median {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;

// Explicit scalar fields, never raw classes, pointers or compiler padding.
// Supported Windows x64 clients share little-endian IEEE-754 scalars.
constexpr std::size_t budget=1240, carBytes=16;
constexpr u32 format=0x01534e52;
bool newer(u32 a,u32 b) {return a!=b && a-b<0x80000000u;}

struct Writer {
    std::string out;
    template<class T> void put(T v) {
        out.append(reinterpret_cast<const char*>(&v),sizeof v);
    }
};

struct Reader {
    const std::string& data;
    std::size_t offset{};
    bool good=true;
    template<class T> T get(T low,T high) {
        T v{};
        if(!good || data.size()-offset<sizeof v) {good=false;return {};}
        std::memcpy(&v,data.data()+offset,sizeof v);
        offset+=sizeof v;
        if(!(v>=low&&v<=high)) {good=false;return {};} // Includes NaN.
        return v;
    }
    float number(float lo,float hi) { return get<float>(lo,hi); }
    int count() {return get<int>(0,500000000);}
    u32 id() {return get<u32>(0,0xffffffffu);}
};

void stamp(Car& c) {
    c.previousX=c.x;c.previousS=c.s;c.previousYaw=c.yaw;
}

void moveCar(Car& c,double dt) {
    c.s+=c.speed*dt;
    const float dx=std::clamp(std::tan(c.yaw)*c.speed,-4.f,4.f);
    c.x=std::clamp(c.x+dx*static_cast<float>(dt),-6.f,6.f);
    c.signalTime+=static_cast<float>(dt);
}

bool validSeat(const Team& team,int seat) {
    return team.count>=2 && team.count<=4 && seat>=0 && seat<team.count;
}

double interest(const std::array<Sim,4>& racers,int count,int seat) {
    if(racers[seat].finished) for(int j=1;j<count;++j) {
        const auto& next=racers[(seat+j)%count];
        if(!next.crashed&&!next.finished) return next.player.s;
    }
    return racers[seat].player.s;
}
} // namespace

void Snapshot::reset() { *this=Snapshot{}; }

std::string Snapshot::encode(const Team& team,int recipient,u32 tick,u32 ack,bool constrained) const {
    if(!validSeat(team,recipient)) return {};
    Writer w;
    w.out.reserve(budget);
    w.put(format);w.put(tick);w.put(ack);
    w.put<u8>(team.count);w.put<u8>(recipient);w.put<u8>(team.finished);
    w.put(team.elapsed);
    for(int i=0;i<team.count;++i) {
        const auto& r=team.racers[i];
        const auto& p=r.player;
        w.put(p.s);w.put(p.x);w.put(p.speed);w.put(p.yaw);w.put(p.steer);w.put(p.rpm);
        w.put(p.load);w.put(p.slip);w.put(p.impact);w.put(p.integrity);
        w.put(p.lateralG);w.put(p.longitudinalG);w.put(r.laneVelocity_);
        w.put<u8>(p.gear);
        w.put<u8>(p.offRoad|p.dynamic<<1|r.crashed<<2|r.finished<<3);
        w.put(r.score);w.put(r.combo);w.put(r.bestCombo);w.put(r.passes);
        w.put(r.closePasses);w.put(r.razorPasses);w.put(r.impacts);
        w.put(r.comboTime);w.put(r.event.id);w.put<u16>(r.event.points);
        w.put(static_cast<u8>(r.event.grade));w.put(r.event.clearance);

        w.put<u8>(std::lround(r.density*255));w.put<u8>(std::lround(r.difficulty*255));
    }
    // Only the receiving driver's drivetrain needs to replay pending inputs.
    const auto& own=team.racers[recipient];
    w.put(own.transfer_);w.put(own.lateralLoad_);w.put(own.yawRate_);
    w.put(own.drive_);w.put(own.brakes_);w.put(own.shiftTime_);w.put(own.impactLock_);
    // Centre interest on the same seat a retired driver spectates.
    const double origin=interest(team.racers,team.count,recipient);
    std::array<const Car*,4*Sim::trafficPerSeat> candidates{};
    std::size_t n=0;
    for(const auto& c:team.racers[0].cars)
        if(c.s>=origin-150 && c.s<=origin+1050 && n<candidates.size()) candidates[n++]=&c;
    const std::size_t limit=std::min<std::size_t>(maxCars,((constrained?860:budget)-w.out.size()-1)/carBytes);
    if(n>limit) {
        std::partial_sort(candidates.begin(),candidates.begin()+limit,candidates.begin()+n,
            [origin](const Car* a,const Car* b){return std::abs(a->s-origin)<std::abs(b->s-origin);});
        n=limit;
    }
    w.put<u8>(n);
    for(std::size_t i=0;i<n;++i) {
        const auto& c=*candidates[i];
        w.put(c.id);
        w.put<u16>(std::lround((c.s-origin+150.)*50));
        w.put<std::int16_t>(std::lround(c.x*1000));
        w.put<u16>(std::lround(c.speed*100));
        w.put<std::int16_t>(std::lround(c.yaw*10000));
        w.put(static_cast<u8>(c.body));w.put<u8>(c.paint|c.braking<<3|(c.signal+1)<<4);
        w.put<u8>(std::lround(c.halfWidth*100));w.put<u8>(std::lround(c.halfLength*50));
    }
    return std::move(w.out);
}

bool Snapshot::apply(Team& team,int recipient,const std::string& packet) {
    if(!validSeat(team,recipient)||packet.size()>budget) return false;
    Reader b{packet};
    if(b.id()!=format) return false;
    const auto tick=b.id(),ack=b.id();
    if(ready_&&!newer(tick,tick_)) return false;
    if(b.get<u8>(2,4)!=team.count||b.get<u8>(0,3)!=recipient) return false;
    const bool finished=b.get<u8>(0,1)!=0;
    const float elapsed=b.number(0,36000000);
    std::array<Sim,4> incoming{};

    for(int i=0;i<team.count;++i) {
        auto& r=incoming[i];
        auto& p=r.player;
        p.s=b.get<double>(-5000.,100000000.);p.x=b.number(-9,9);
        p.speed=b.number(0,90);p.yaw=b.number(-1,1);p.steer=b.number(-1,1);
        p.rpm=b.number(0,10000);p.load=b.number(0,1.01f);p.slip=b.number(0,1.01f);
        p.impact=b.number(0,1);p.integrity=b.number(0,1);
        p.lateralG=b.number(-3,3);p.longitudinalG=b.number(-5,5);
        r.laneVelocity_=b.number(-60,60);p.gear=b.get<u8>(1,6);
        const int flags=b.get<u8>(0,15);
        p.offRoad=flags&1;p.dynamic=flags&2;r.crashed=flags&4;r.finished=flags&8;
        r.score=b.count();r.combo=b.count();r.bestCombo=b.count();r.passes=b.count();
        r.closePasses=b.count();r.razorPasses=b.count();r.impacts=b.count();
        r.comboTime=b.number(0,Sim::comboWindow);r.event.id=b.id();
        r.event.points=b.get<u16>(0,4000);r.event.grade=static_cast<PassGrade>(b.get<u8>(0,2));
        r.event.clearance=b.number(0,4);

        r.density=b.get<u8>(0,255)/255.f;r.difficulty=b.get<u8>(0,255)/255.f;
        if(!b.good) return false;
        const auto& old=team.racers[i];
        r.elapsed=elapsed;r.seed=old.seed;r.mode=old.mode;r.ticks_=tick;
        r.halfWidth_=old.halfWidth_;r.halfLength_=old.halfLength_;
        r.noseInset_=old.noseInset_;r.tailInset_=old.tailInset_;r.traffic=old.traffic;
        r.classic_=old.classic_;r.weather_=old.weather_;
    }
    auto& own=incoming[recipient];
    own.transfer_=b.number(-.25f,.25f);own.lateralLoad_=b.number(0,1.01f);
    own.yawRate_=b.number(-15,15);own.drive_=b.number(0,1.01f);
    own.brakes_=b.number(0,1.01f);own.shiftTime_=b.number(0,.3f);
    own.impactLock_=b.number(0,1.1f);
    const int n=b.get<u8>(0,maxCars);
    if(!b.good||b.offset+n*carBytes!=packet.size()) return false;
    const double origin=interest(incoming,team.count,recipient);
    std::array<Car,maxCars> cars{};
    for(int i=0;i<n;++i) {
        auto& c=cars[i];
        c.id=b.get<u32>(1,0xffffffffu);
        for(int j=0;j<i;++j) if(cars[j].id==c.id) return false;
        c.s=origin+b.get<u16>(0,60000)*.02-150.;
        c.x=b.get<std::int16_t>(-6000,6000)*.001f;
        c.speed=b.get<u16>(0,9000)*.01f;
        c.yaw=b.get<std::int16_t>(-16000,16000)*.0001f;
        c.body=static_cast<Body>(b.get<u8>(0,5));
        const int bits=b.get<u8>(0,47);
        c.paint=bits&7;c.braking=bits&8;c.signal=(bits>>4)-1;
        c.signalTime=elapsed;
        c.halfWidth=b.get<u8>(50,150)*.01f;c.halfLength=b.get<u8>(60,250)*.02f;
        if(!b.good) return false;
    }

    // Commit only after validating every record. Replay a bounded history of
    // unacknowledged local controls. No client awards points or predicts damage.
    const bool continuous=ready_&&age_<.55&&!finished;
    if(!continuous||own.crashed||own.finished||team.racers[recipient].crashed) pending_=0;
    prediction_=own;
    prediction_.mode=Mode::Practice;
    int kept=0;
    for(int j=0;j<pending_;++j) if(newer(history_[j].seq,ack)) {
        prediction_.updatePlayer(history_[j].input);
        history_[kept++]=history_[j];
    }
    pending_=kept;
    // A lost input datagram can change the ack by several ticks. Track a
    // smoothed presentation horizon instead of adding that jitter to speed.
    if(!continuous||own.finished||own.crashed) fraction_=0;
    const double pendingTime=pending_*kStep+fraction_;
    const double playhead=lead_+age_-static_cast<double>(tick-tick_)*kStep;
    lead_=continuous?std::clamp(playhead+.12*(pendingTime-playhead),0.,.25):0.;
    const double lead=lead_;
    if(!own.finished&&!own.crashed) prediction_.player.s+=prediction_.player.speed*(lead-pendingTime);

    // Interpolate corrections, not the input. Peers and traffic move to
    // the same presentation time as the predicted driver before blending.
    auto blend=[&](auto& p,const auto& old,Correction& error,bool smooth) {
        error={};
        if(!smooth||std::abs(p.s-old.s)>8||std::abs(p.x-old.x)>1.2f) return;
        error={old.s-p.s,old.x-p.x,old.yaw-p.yaw};
        p.s=old.s;p.x=old.x;p.yaw=old.yaw;
    };
    auto& world=team.racers[0].cars;
    for(int i=0;i<n;++i) {
        auto& c=cars[i];
        moveCar(c,lead);
        traffic_[i]={};
        if(continuous) for(const auto& old:world) if(old.id==c.id) {
            blend(c,old,traffic_[i],true);
            break;
        }
        stamp(c);
    }
    for(int i=0;i<team.count;++i) {
        auto& r=incoming[i];
        auto& old=team.racers[i];
        auto& p=r.player;
        lateral_[i]=r.laneVelocity_;
        if(i==recipient) p=present();
        else if(!r.crashed&&!r.finished) {
            p.s+=p.speed*lead;
            const float wall=kShoulderEdge-r.halfWidth_;
            p.x=std::clamp(p.x+lateral_[i]*static_cast<float>(lead),-wall,wall);
        }
        blend(p,old.player,peers_[i],continuous&&!old.crashed&&!r.crashed&&
              !r.finished&&old.impacts==r.impacts);
        if(i==0) r.cars.swap(world);
        old=std::move(r);
    }
    world.assign(cars.begin(),cars.begin()+n);
    team.finished=finished;team.elapsed=elapsed;
    ready_=true;tick_=tick;age_=0;
    return true;
}

// Project the remainder without mutating the fixed-step predictor. Traffic,
 // the driver's eye and other cars must all use the same presentation time.
Player Snapshot::present() const {
    auto p=prediction_.player;
    if(!prediction_.crashed&&!prediction_.finished){
        p.s+=p.speed*fraction_;
        p.x+=prediction_.laneVelocity_*float(fraction_);
        p.yaw+=prediction_.yawRate_*float(fraction_);
    }
    return p;
}

void Snapshot::advance(Team& team,int recipient,const DriveInput& input,u32 seq,double dt) {
    if(!ready_||team.finished||!validSeat(team,recipient)||!(dt>0)||age_>=.65) return;
    // Bridge short outages, then coast all vehicles to a stop together.
    dt=std::min(dt,.65-age_);
    age_+=dt;
    const double fade=std::clamp((age_-.35)/.30,0.,1.);
    dt*=1.-fade*fade*(3.-2.*fade);
    const float t=static_cast<float>(dt);
    const float retain=std::exp(-t*15.f);
    auto decay=[&](auto& p,Correction& e) {
        p.s+=e.s*(retain-1);p.x+=e.x*(retain-1);p.yaw+=e.yaw*(retain-1);
        e.s*=retain;e.x*=retain;e.yaw*=retain;
    };
    for(int i=0;i<team.count;++i) {
        auto& r=team.racers[i];
        if(r.crashed||r.finished) continue;
        auto& p=r.player;
        auto& e=peers_[i];
        if(i==recipient) {
            fraction_+=dt;
            while(fraction_>=kStep) {
                fraction_-=kStep;
                if(pending_==static_cast<int>(history_.size())) {
                    std::move(history_.begin()+1,history_.end(),history_.begin());
                    --pending_;
                }
                history_[pending_++]={input,seq};
                prediction_.updatePlayer(input);
            }
            p=present();p.s+=e.s;p.x+=e.x;p.yaw+=e.yaw;
        } else {
            p.s+=p.speed*dt;
            p.x+=lateral_[i]*t;
        }
        decay(p,e);
        const float wall=kShoulderEdge-r.halfWidth_;
        p.x=std::clamp(p.x,-wall,wall);
    }
    auto& cars=team.racers[0].cars;
    for(std::size_t i=0;i<cars.size()&&i<traffic_.size();++i) {
        auto& c=cars[i];
        moveCar(c,dt);
        decay(c,traffic_[i]);
        stamp(c);
    }
}
} // namespace median

