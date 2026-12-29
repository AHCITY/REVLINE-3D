#include "Simulation.h"
#include "Contact.h"

#include <algorithm>
#include <cmath>
#include <ostream>

namespace median {

void Team::start(int n,Mode mode,std::uint32_t seed,bool collisions,const std::array<CarModel,4>& models) {
    count=std::clamp(n,2,4);
    finished=false;
    elapsed=0;
    collisions_=collisions;
    touching_={};
    auto& world=racers[0];
    world.start(mode,seed);
    world.trafficLimit_=count*Sim::trafficPerSeat;
    world.cars.reserve(world.trafficLimit_);
    world.drivers_.reserve(world.trafficLimit_);
    constexpr int grid[]={1,2,0,3};
    for(int i=0;i<count;++i) {
        Sim& r=racers[i];
        if(i) r.reset(mode,seed);
        r.tuning_=models[i].tuning.resolve(content.tune);
        r.fit(models[i]);
        r.traffic=world.traffic;
        r.player.x=laneX(grid[i]);
        // Avoid a spawn burst from identical timers across the grid.
        r.spawnTime_+=.12f*i;
        r.rearSpawnTime_+=.64f*i;
    }
}

void Team::handling(bool classic,bool weather,int difficulty) {
    for(auto& r:racers) r.handling(classic,weather,difficulty);
}

// Aggregate the union of each driver's streaming window. Swapping the paired
// driver record keeps all four pass histories attached to the same entity.
void Team::populate() {
    Sim& world=racers[0];
    std::array<int,4> ahead{},behind{};
    for(std::size_t k=0;k<world.cars.size();) {
        bool keep=false;
        for(int i=0;i<count;++i) {
            if(racers[i].finished) continue;
            const double delta=world.cars[k].s-racers[i].player.s;
            if(delta < -140 || delta>1050) continue;
            keep=true;
            if(delta<0) ++behind[i];
            else if(delta<760) ++ahead[i];
        }
        if(keep) {++k;continue;}
        world.cars[k]=world.cars.back();
        world.drivers_[k]=world.drivers_.back();
        world.cars.pop_back();
        world.drivers_.pop_back();
    }
    auto insert=[&](double s) {
        for(int j=0;j<count;++j) {
            if(racers[j].finished) continue;
            const double d=s-racers[j].player.s;
            if(d>-110 && d<615) return;
        }
        const int first=static_cast<int>(world.random()*kLaneCount);
        for(int lane=0;lane<kLaneCount;++lane) {
            if(!world.spawn(s,(first+lane)%kLaneCount)) continue;
            for(int j=0;j<count;++j) {
                const double d=s-racers[j].player.s;
                if(d>=0&&d<760) ++ahead[j];
                if(d<0&&d>=-140) ++behind[j];
            }
            break;
        }
    };
    for(int i=0;i<count;++i) {
        if(!active(i)) continue;
        Sim& r=racers[i];
        r.spawnTime_-=static_cast<float>(kStep);
        r.rearSpawnTime_-=static_cast<float>(kStep);
        if(r.spawnTime_<=0 && ahead[i]<r.populationTarget()) {
            insert(r.player.s+620.+77.*world.random());
            r.spawnTime_=r.spawnDelay(world.random());
        }
        if(r.rearSpawnTime_<=0 && behind[i]<4 && r.player.speed<32) {
            insert(r.player.s-114.-13.*world.random());
            r.rearSpawnTime_=2.8f+3.3f*world.random();
        }
    }
}

// Resolve in road coordinates with the same model bounds used by traffic.
// Hysteresis keeps a sustained bump from repeatedly taking away integrity.
bool Team::separate(int a,int b,bool projecting) {
    auto& left=racers[a];
    auto& right=racers[b];
    auto& p=left.player;
    auto& q=right.player;
    const float dx=p.x-q.x;
    const double ds=p.s-q.s;
    const float width=left.halfWidth_+right.halfWidth_;
    const Footprint first{p.s,p.x,p.yaw,left.halfWidth_,left.halfLength_,left.noseInset_,left.tailInset_};
    const Footprint second{q.s,q.x,q.yaw,right.halfWidth_,right.halfLength_,right.noseInset_,right.tailInset_};
    const float length=first.spanTo(second);
    bool& touching=touching_[a][b];
    if(std::abs(dx)>width+.32f || std::abs(ds)>length+.85) touching=false;
    if(std::abs(dx)>=width || std::abs(ds)>=length) return false;
    if(!projecting&&!bumperContact(first,second))return false;
    const bool rear=std::abs(ds)/length>std::abs(dx)/width;
    if(!touching) {
        const float speed=rear?std::abs(p.speed-q.speed):std::abs(left.laneVelocity_-right.laneVelocity_);
        const float damage=std::clamp(.08f+speed*(rear?.011f:.018f),.08f,.48f);
        left.hit(damage);
        right.hit(damage);
        touching=true;
    } else {
        left.combo=right.combo=0;
        left.comboTime=right.comboTime=0;
    }
    if(rear) {
        Player& lead=ds>0?p:q;
        Player& tail=ds>0?q:p;
        const double penetration=length+.025-std::abs(ds);
        lead.s+=penetration*.5;
        tail.s-=penetration*.5;
        const float closing=std::max(0.f,tail.speed-lead.speed);
        lead.speed=std::min(87.f,lead.speed+.34f*closing);
        tail.speed=std::max(0.f,tail.speed-.75f*closing);
    } else {
        Sim& lo=dx>0?right:left;
        Sim& hi=dx>0?left:right;
        const float gap=width+.015f;
        const float center=.5f*(p.x+q.x);
        lo.player.x=std::clamp(center-.5f*gap,-kShoulderEdge+lo.halfWidth_,kShoulderEdge-hi.halfWidth_-gap);
        hi.player.x=lo.player.x+gap;
        const float closing=std::max(0.f,lo.laneVelocity_-hi.laneVelocity_);
        lo.laneVelocity_-=.63f*closing;
        hi.laneVelocity_+=.63f*closing;
    }
    return true;
}

void Team::retire(int i) {
    racers[i].finished=true;
    racers[i].crashed=false;
    racers[i].player.speed=0;
}

void Team::step(const std::array<DriveInput,4>& inputs) {
    if(finished || !count) return;
    Sim& world=racers[0];
    std::array<Player,4> before{};
    for(int i=0;i<count;++i) {
        auto& r=racers[i];
        r.advanceClock();
        before[i]=r.player;
        if(active(i)) r.updatePlayer(inputs[i]);
    }
    elapsed=world.elapsed;

    Sim::Racers live;
    for(int i=0;i<count;++i) if(active(i)) live.active[live.count++]=&racers[i];
    world.updateTraffic(live);

    // Traffic can push one racer into another during the same tick. Resolve
    // that chain before scoring, without applying the same braking impulse twice.
    std::array<bool,4> contact{};
    std::array<std::array<bool,4>,4> projected{};
    for(int iteration=0;iteration<5;++iteration) {
        for(int i=0;i<count;++i) if(active(i))
            contact[i]|=racers[i].resolveTraffic(world,i,iteration>0);
        if(!collisions_) break;
        bool moved=false;
        for(int i=0;i<count;++i) for(int j=i+1;j<count;++j) {
            if(!active(i)||!active(j)) continue;
            if(separate(i,j,projected[i][j])) projected[i][j]=contact[i]=contact[j]=moved=true;
        }
        if(!moved) break;
    }
    bool any=false;
    for(int i=0;i<count;++i) {
        Sim& r=racers[i];
        if(active(i)) r.scorePasses(before[i],world,i,contact[i]);
        if(r.crashed) r.player.speed=r.player.impact=r.player.steer=0;
        any|=!r.finished;
    }
    populate();
    finished=!any || (world.mode==Mode::Rush && world.ticks_>=content.timed.seconds*120);
    if(world.mode==Mode::Rush&&content.timed.goal)
        for(int i=0;i<count;++i)if(racers[i].score>=content.timed.goal)finished=true;
}

bool Team::verify(std::ostream& report) {
    bool all=true;
    const auto check=[&](bool ok,const char* label) {
        all&=ok;
        report<<(ok?"PASS ":"FAIL ")<<label<<'\n';
    };
    Team team;
    std::array<CarModel,4> models{};
    std::array<DriveInput,4> inputs{};
    models[1].halfWidth=1.12f;
    models[1].halfLength=2.52f;
    for(int n=2;n<=4;++n) {
        team.start(n,Mode::Practice,7093,true,models);
        bool valid=true;
        for(int i=0;i<n;++i) {
            valid&=team.racers[i].cars.size()==(i==0?12u:0u);
            for(int j=i+1;j<n;++j)
                valid&=std::abs(team.racers[i].player.x-team.racers[j].player.x)>=kLaneWidth;
        }
        const Car first=team.racers[0].cars.front();
        team.step(inputs);
        const Car current=team.racers[0].cars.front();
        valid&=current.previousS==first.s && current.s==first.s+current.speed*kStep;
        for(int i=0;i<n;++i) valid&=team.racers[i].elapsed==team.elapsed;
        check(valid,n==2?"two seats share one clock, traffic step and separate starting lanes":
                    n==3?"three seats share one clock, traffic step and separate starting lanes":
                         "four seats share one clock, traffic step and separate starting lanes");
    }

    auto& a=team.racers[0];
    auto& b=team.racers[1];
    auto& c=team.racers[2];
    team.start(3,Mode::Flow,218,true,models);
    a.cars.clear();
    a.drivers_.clear();
    a.spawn(9.,2);
    a.cars[0].x=0;
    a.cars[0].halfWidth=.88f;
    a.cars[0].halfLength=2;
    a.cars[0].speed=a.drivers_[0].cruise=23;
    a.drivers_[0].thinkTime=30;
    a.player.x=-2.22f;
    b.player.x=2.26f;
    c.player.x=0;
    a.player.speed=b.player.speed=c.player.speed=55;
    for(int step=0;step<85;++step) team.step(inputs);
    check(a.passes==1 && b.passes==1 && !a.impacts && !b.impacts &&
          c.impacts==1 && !c.score && a.score>0 && b.score>0,
          "two seats score on one car while a third collides");

    team.start(2,Mode::Flow,403,true,models);
    {
        auto trimmed=models;
        trimmed[0].frontInset=.1f;
        trimmed[1].rearInset=.08f;
        team.start(2,Mode::Flow,403,true,trimmed);
        a.player.s=0;b.player.s=4.60;
        a.player.x=b.player.x=0;
        check(!team.separate(0,1,false)&&!team.separate(1,0,false),"Custom bumper margins clear in both orders");
        b.player.s=4.39;
        check(team.separate(0,1,false),"Custom margins still detect bumper impacts");
        team.start(2,Mode::Flow,403,true,models);
    }
    a.player.s=0;b.player.s=4.66;
    a.player.x=0;b.player.x=1.98f;
    check(!team.separate(0,1,false)&&!team.separate(1,0,false)&&!a.impacts&&!b.impacts,
          "Player bumper corners clear in either player order");
    for(bool enabled:{false,true}) {
        team.start(2,Mode::Flow,403,enabled,models);
        // This contact only exists with seat two's custom half length.
        a.player.x=b.player.x=0;
        a.player.speed=51;
        b.player.s=4.70;
        team.step(inputs);
        check(enabled?(a.impacts==1&&b.impacts==1&&b.player.s-a.player.s>=4.74&&a.player.speed<35):
                      (!a.impacts&&!b.impacts&&b.player.s-a.player.s<4.70&&a.player.speed>50),
              enabled?"custom vehicle bounds and two-way collision response":"pass-through keeps speed and integrity");
    }
    team.start(2,Mode::Flow,123,true,models);
    a.player.x=6.9f;
    b.player.x=7.45f;
    team.step(inputs);
    check(b.player.x<=kShoulderEdge-b.halfWidth_+.001f && b.player.x-a.player.x>=a.halfWidth_+b.halfWidth_,
          "side contact separates without pushing a car through the rail");
    team.start(2,Mode::Practice,719,true,models);
    a.cars[0].s=4.18;
    a.cars[0].halfLength=2.3f;
    a.cars[0].x=a.player.x=b.player.x=0;
    b.player.s=-4.78;
    team.step(inputs);
    check(a.player.s-b.player.s>=4.739 && a.cars[0].s-a.player.s>=4.509 && b.impacts==1,
          "traffic displacement propagates to the next car in a pileup");
    team.start(2,Mode::Flow,311,true,models);
    a.score=800;
    a.hit(1);
    team.step(inputs);
    const double wreck=a.player.s;
    for(int tick=0;tick<480;++tick)team.step(inputs);
    check(a.crashed&&a.finished&&a.player.integrity==0&&a.player.s==wreck&&a.score==800,
          "Wrecked seat stays out without repair, relocation or bonus points");
    bool solo=a.finished&&!team.finished;
    double at=b.player.s;
    for(int tick=0;tick<100;++tick) team.step(inputs);
    solo&=b.player.s>at;
    b.impactLock_=0;
    b.hit(1);
    team.step(inputs);
    check(solo&&team.finished,"Endless continues until the last seat retires");

    team.start(4,Mode::Rush,5432,true,models);
    Team repeat;
    repeat.start(4,Mode::Rush,5432,true,models);
    bool match=true;
    std::size_t peak=0;
    const auto* pool=a.cars.data();
    for(int tick=0;tick<10800;++tick) {
        for(int i=0;i<4;++i) {
            inputs[i].throttle=i==0?0.f:1.f;
            inputs[i].brake=i==0?1.f:0.f;
            inputs[i].steer=i==0?0.f:static_cast<float>((tick/90+i)%3-1)*.52f;
        }
        team.step(inputs);
        repeat.step(inputs);
        peak=std::max(peak,a.cars.size());
        const auto& traffic=repeat.racers[0].cars;
        match&=a.cars.data()==pool && a.cars.size()==traffic.size() && team.finished==(tick==10799);
        for(int i=0;i<4;++i) {
            const Sim& p=team.racers[i];
            const Sim& q=repeat.racers[i];
            match&=p.player.s==q.player.s&&p.player.x==q.player.x&&p.score==q.score&&
                   p.elapsed==team.elapsed&&std::isfinite(p.player.speed);
        }
        if(tick%120==0&&match) for(std::size_t k=0;k<traffic.size();++k)
            match&=a.cars[k].id==traffic[k].id&&a.cars[k].s==traffic[k].s&&a.cars[k].x==traffic[k].x;
    }
    check(match&&team.elapsed==90&&a.remaining()==0&&peak<=Sim::trafficPerSeat*4,
          "four-seat Rush replays deterministically for 10,800 ticks without reallocating traffic");
    report<<"Peak traffic with four drivers "<<peak<<'\n';

    team.start(4,Mode::Practice,123,false,models);
    team.handling(true,true);
    inputs={};
    for(int i=0;i<4;++i) team.racers[i].player.s=2000.*i;
    for(int tick=0;tick<120*14;++tick) team.step(inputs);
    bool allServed=true;
    for(const auto& seat:team.racers) {
        allServed&=seat.classic()&&std::any_of(a.cars.begin(),a.cars.end(),[&](const Car& other) {
            const double gap=other.s-seat.player.s;
            return gap>0&&gap<900;
        });
    }
    check(allServed,"traffic remains available to four widely separated drivers in Classic");
    return all;
}

} // namespace median
