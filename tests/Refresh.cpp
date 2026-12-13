#include "Snapshot.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <iostream>

// Same-speed guest and host on a clean 30 Hz snapshot stream. The render
// cadence must not turn a constant relative gap into a sawtooth.
int main() {
    using namespace median;
    bool ok=true;
    for(int hz:{60,75,120,144,165,240}) {
        Team host,client;
        Snapshot codec;
        host.start(2,Mode::Practice,1,false,{});
        client.start(2,Mode::Practice,1,false,{});
        host.racers[0].player.speed=host.racers[1].player.speed=65;
        host.racers[0].cars.clear();
        std::array<DriveInput,4> in{};
        double dt=1./hz,prev=0,peak=0,acc=0;
        int stutters=0;
        uint32_t tick=0,lastTick=0;
        for(int frame=0;frame<hz*3;++frame) {
            acc+=dt;
            while(acc>=kStep){acc-=kStep;host.step(in);++tick;}
            if(tick-lastTick>=4||!frame) {
                if(!codec.apply(client,1,codec.encode(host,1,tick,tick)))return 2;
                lastTick=tick;
            }
            codec.advance(client,1,in[1],tick+1,dt);
            double gap=client.racers[0].player.s-client.racers[1].player.s;
            if(frame>=hz) {
                double dx=std::abs(gap-prev);
                peak=std::max(peak,dx);
                stutters+=dx>.2;
            }
            prev=gap;
        }
        ok&=peak<.05;
        std::cout<<hz<<" Hz, peak relative jump "<<peak<<" m, frames over 20 cm "<<stutters<<" of "<<hz*2<<std::endl;
    }
    return ok?0:1;
}
