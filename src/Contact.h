#pragma once
#include "GameTypes.h"
#include <array>

namespace median {
// The road-space rectangle remains a cheap rejection test. At its corners
// check the actual heading and taper in world metres before reporting a hit.
struct Footprint {
    double s;
    float x,yaw,width,length; // collision half width and nominal half length
    float nose=0,tail=0; // inward offsets from the original front and rear
    float front()const {return length-nose;}
    float rear()const {return length-tail;}
    float spanTo(const Footprint& other)const {
        return s<other.s?front()+other.rear():rear()+other.front();
    }
};
// Network snapshots and meshes retain their visual dimensions. Traffic body
// assignments are verified at room entry, so no per-car wire fields are needed.
inline Footprint trafficContact(const Car& car) {
    const auto& model=content.traffic[static_cast<unsigned>(car.body)];
    return {car.s,car.x,car.yaw,car.halfWidth-model.sideInset,car.halfLength,
            model.frontInset,model.rearInset};
}
inline bool bumperContact(const Footprint& a,const Footprint& b) {
    struct Point {float x,z;};
    using Outline=std::array<Point,8>;
    auto outline=[](const Footprint& car,float x,float z) {
        const float heading=roadHeading(car.s)+car.yaw;
        const float sn=std::sin(heading),cs=std::cos(heading);
        auto corner=[&](float across,float forward) {
            float u=across*car.width,v=forward*(forward>0?car.front():car.rear());
            return Point{x+cs*u+sn*v,z+cs*v-sn*u};
        };
        // Front fascia 0.78 m wide per side, shoulders at 1.95 m,
        // rear deck at 2.18 m on the reference 4.44 m coupe.
        return Outline{{corner(-.83f,1),corner(.83f,1),corner(1,.878f),corner(1,-.88f),
                        corner(.87f,-.983f),corner(-.87f,-.983f),corner(-1,-.88f),corner(-1,.878f)}};
    };
    auto first=outline(a,0,0);
    auto second=outline(b,trackX(b.s,b.x,a.s)-a.x,float(b.s-a.s));
    // Clockwise convex polygons. A single separating edge rules out contact.
    auto outside=[](const Outline& edges,const Outline& other) {
        Point prev=edges.back();
        for(auto p:edges) {
            bool separated=true;
            for(auto q:other) {
                if((p.x-prev.x)*(q.z-prev.z)<(p.z-prev.z)*(q.x-prev.x)){
                    separated=false;
                    break;
                }
            }
            if(separated)return true;
            prev=p;
        }
        return false;
    };
    return !outside(first,second)&&!outside(second,first);
}
} // namespace median
