#pragma once
#include "Simulation.h"
#include <string>

namespace median {
// One per connection. Only the host steps Team. The client Team is a view
// with authoritative scores and a locally predicted driver, never an AI world.
class Snapshot {
public:
    std::string encode(const Team&,int recipient,std::uint32_t tick,std::uint32_t ack,bool constrained=false) const;
    bool apply(Team&,int recipient,const std::string&);
    void advance(Team&,int recipient,const DriveInput&,std::uint32_t seq,double dt);
    void reset();

private:
    Player present() const;
    struct Correction {double s{}; float x{},yaw{};};
    struct Sample {DriveInput input; std::uint32_t seq{};};
    static constexpr int maxCars=64;
    std::array<Sample,30> history_{};
    std::array<Correction,maxCars> traffic_{};
    std::array<Correction,4> peers_{};
    std::array<float,4> lateral_{};
    Sim prediction_;
    int pending_{};
    std::uint32_t tick_{};
    bool ready_{};
    double fraction_{},age_{},lead_{};
};
} // namespace median
