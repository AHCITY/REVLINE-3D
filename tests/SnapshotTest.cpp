#include "Snapshot.h"
#include <cassert>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <set>
#include <random>
using namespace median;
using namespace std;
using Seq=std::uint32_t;

void start(Team& t, int count=4,Mode m=Mode::Rush,bool classic=false) {
    t.handling(classic,true);t.start(count,m,233123,true,{});
}
void validate() {
    Team h,c;
    start(h);start(c);
    Snapshot net;
    auto& r=h.racers[2];
    r.player.speed=45;r.event={174,330,PassGrade::Close,.66f};
    r.score=1337;
    h.racers[0].cars[2].braking=true;
    h.racers[0].cars[2].signal=1;
    auto p=net.encode(h,2,17,0);
    assert(!net.apply(c,1,p));assert(!net.apply(c,-1,p));assert(!net.apply(c,5,p));
    for(size_t i=0;i<p.size();++i)assert(!net.apply(c,2,p.substr(0,i)));
    assert(!net.apply(c,2,p+"x"));
    assert(!net.apply(c,2,string(2000,0)));
    auto bad=p;
    bad[15]=bad[16]=bad[17]=bad[18]=char(255);
    assert(!net.apply(c,2,bad)); // nonfinite time
    bad=p;
    bad[19+8+12*4]=char(7);
    assert(!net.apply(c,2,bad)); // gear
    bad=p;
    auto traffic=bad.size()-12*16;
    memcpy(bad.data()+traffic+16,bad.data()+traffic,4);
    assert(!net.apply(c,2,bad)); // duplicate
    assert(c.racers[2].score==0&&c.racers[2].player.speed==28.5);
    assert(net.apply(c,2,p));
    assert(!net.apply(c,2,p)&&!net.apply(c,2,net.encode(h,2,16,1)));
    assert(c.racers[2].score==1337&&c.racers[2].event.points==330&&c.racers[2].player.speed==45);
    assert(c.racers[0].cars[2].signal==1&&c.racers[0].cars[2].braking);
    const auto point=c.racers[0].cars[2].s;
    std::swap(h.racers[0].cars[2],h.racers[0].cars[10]);
    assert(net.apply(c,2,net.encode(h,2,18,1)));
    assert(c.racers[0].cars[10].s==point);
    h.racers[2].finished=h.racers[2].crashed=true;
    h.racers[2].player.s=5000;
    assert(net.apply(c,2,net.encode(h,2,19,1)));
    assert(c.racers[0].cars.size()==12);
    net.reset();
    assert(net.apply(c,2,p));
    for(int n=2;n<=4;++n) {
        start(h,n);start(c,n);net.reset();
        auto& traffic=h.racers[0].cars;
        traffic.clear();
        for(int i=0;i<176;i++){Car v;v.id=i+1;v.s=900-5*i;traffic.push_back(v);}
        p=net.encode(h,n-1,1,0);
        assert(p.size()<=1240&&net.apply(c,n-1,p));
        assert(c.racers[0].cars.size()>=44);
        assert(c.racers[0].cars.front().s<32);
        cout<<n<<" seats max "<<p.size()<<" bytes, traffic "<<c.racers[0].cars.size()<<endl;
    }
    cout<<"PASS malformed, stale, atomicity, spectator, traffic compaction, score & packet limits"<<endl;
}

struct Up {int due;Seq seq;DriveInput input;};
struct Down {int due; string data;};
void loss(int n,int delay,int loss,bool classic) {
    mt19937 rng(103);
    Team h,c;
    Snapshot net;
    start(h,n,Mode::Practice,classic);start(c,n,Mode::Practice,classic);
    int who=n-1;
    vector<Up> up;
    vector<Down> down;
    array<DriveInput,4> inputs{};
    Seq seq=0,ack=0;
    int corrected=0,reordered=0,samples=0,retired=0;
    double bytes=0,mean=0,meanx=0,prev=0;
    vector<double> errors;
    for(int i=0;i<10800;++i) {
        DriveInput d;d.throttle=1;d.steer=.76f*sin(.018f*i);
        if(i%3==0) {
            ++seq;
            if(int(rng()%100)>=loss)up.push_back({i+delay+int(rng()%(delay+1)),seq,d});
        }
        for(auto it=up.begin();it!=up.end();) {
            if(it->due>i){++it;continue;}
            if(it->seq>ack){ack=it->seq;inputs[who]=it->input;}
            it=up.erase(it);
        }
        inputs[0].throttle=.92;inputs[0].steer=-d.steer;
        h.step(inputs);
        if(i%6==0) {
            auto p=net.encode(h,who,i+1,ack);
            bytes+=p.size();
            if(int(rng()%100)>=loss)down.push_back({i+delay+int(rng()%(delay+1)),p});
        }
        for(auto it=down.begin();it!=down.end();) {
            if(it->due>i){++it;continue;}
            if(net.apply(c,who,it->data)) {
                corrected++;
                if(c.racers[who].finished)retired++;
            }else reordered++;
            it=down.erase(it);
        }
        net.advance(c,who,d,seq,kStep);
        auto& p=c.racers[who].player;
        auto& q=h.racers[who].player;
        assert(isfinite(p.s)&&isfinite(p.x)&&abs(p.x)<9&&isfinite(p.yaw));
        assert(c.elapsed<=h.elapsed);
        if(!c.racers[who].crashed&&!h.racers[who].crashed&&i>120) {
            mean+=abs(p.s-q.s);meanx+=abs(p.x-q.x);samples++;
            errors.push_back(abs(p.s-prev-p.speed*kStep));
        }
        prev=p.s;
    }
    h.finished=true;
    auto p=net.encode(h,who,10801,ack);
    assert(net.apply(c,who,p));
    assert(c.finished&&c.elapsed==90);
    for(int i=0;i<n;++i) {
        assert(c.racers[i].score==h.racers[i].score&&c.racers[i].passes==h.racers[i].passes&&
               c.racers[i].player.s==h.racers[i].player.s&&c.racers[i].bestCombo==h.racers[i].bestCombo);
    }
    sort(errors.begin(),errors.end());
    cout<<"PASS "<<n<<" seats simulated RTT "<<delay*25<<" ms, "<<loss<<"% drop, "<<bytes/90/1024<<" KiB/s, "<<corrected<<" snapshots, "<<reordered<<" stale, "<<retired<<" retired. Mean longitudinal/lateral discrepancy "<<mean/samples<<" / "<<meanx/samples<<" m. P99 longitudinal discontinuity "<<errors[errors.size()*99/100]<<" m"<<endl;
}
int main() {
    validate();
    loss(2,0,0,false);
    loss(3,3,5,false);
    loss(4,6,15,false);
    loss(4,10,25,true);
}
