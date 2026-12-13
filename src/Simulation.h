#pragma once

#include "GameTypes.h"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <vector>

namespace median {

class Sim {
public:
    Player player;
    std::vector<Car> cars;
    ScoreEvent event;
    Mode mode = Mode::Flow;
    std::uint32_t seed = 1;
    int score = 0;
    int combo = 0;
    int bestCombo = 0;
    int passes = 0;
    int closePasses = 0;
    int razorPasses = 0;
    int impacts = 0;
    float comboTime = 0;
    float elapsed = 0;
    float difficulty = 0;
    float density = 0;
    bool finished = false;
    bool crashed = false;

    static constexpr float comboWindow = 5.2f;
    static constexpr float rushLength = 90.0f;

    void start(Mode selectedMode, std::uint32_t selectedSeed);
    void step(const DriveInput& input);
    void handling(bool classic,bool weather);
    bool classic() const { return classic_; }
    float multiplier() const;
    float remaining() const;
    static bool verify(std::ostream& report);

private:
    friend class Team;
    friend class Snapshot;
    struct Pass {
        float clearance = 100;
        bool approached = false;
        bool invalidPass = false;
        bool contacted = false;
        bool touching = false;
        bool passed = false;
    };
    struct Driver {
        int lane = 0;
        int targetLane = 0;
        float cruise = 0;
        float thinkTime = 0;
        float signalTime = 0;
        float mergeTime = 0;
        float mergeLength = 1;
        // These records move with the traffic car when the pool compacts.
        std::array<Pass,4> pass{};
    };
    struct Racers {
        std::array<const Sim*,4> active{};
        int count = 0;
    };

    std::vector<Driver> drivers_;
    std::uint64_t ticks_ = 0;
    std::uint32_t rng_ = 1;
    std::uint32_t nextCar_ = 1;
    bool classic_=false, weather_=true;
    float transfer_=0, lateralLoad_=0, yawRate_=0, drive_=0, brakes_=0;
    float laneVelocity_ = 0;
    float shiftTime_ = 0;
    float impactLock_ = 0;
    float spawnTime_ = 0;
    float rearSpawnTime_ = 0;

    float halfWidth_ = .92f, halfLength_ = 2.22f;
    static constexpr std::size_t trafficPerSeat = 44;
    std::size_t trafficLimit_ = trafficPerSeat;

    void reset(Mode mode,std::uint32_t seed);
    void advanceClock();
    float random();
    bool occupies(const Driver& driver, int lane) const;
    bool laneClear(std::size_t self, int lane, const Racers& racers) const;
    bool spawn(double s, int lane);
    void updatePlayer(const DriveInput& input);
    void classicPlayer(const DriveInput& input);
    void sportPlayer(const DriveInput& input);
    void updateTraffic(const Racers& racers);
    void updatePopulation();
    bool resolveTraffic(Sim& world,int seat,bool project=false);
    void scorePasses(const Player& before,Sim& world,int seat,bool contact);
    void hit(float force);
};

// One shared fixed-step world. Only racers[0] owns any traffic or AI state.
// Other seats hold just the driving model, timers and individual results.
class Team {
public:
    std::array<Sim,4> racers;
    int count = 0;
    bool finished = false;
    float elapsed = 0;
    std::array<float,4> repair{};
    std::array<int,4> lives{};

    void retire(int seat);
    void start(int n,Mode mode,std::uint32_t seed,bool collisions,const std::array<CarModel,4>& models);
    void step(const std::array<DriveInput,4>& inputs);
    void handling(bool classic,bool weather);
    static bool verify(std::ostream& report);

private:
    bool collisions_ = false;
    std::array<int,4> repairTicks_{};
    std::array<std::array<bool,4>,4> touching_{};
    bool active(int seat) const {return !repairTicks_[seat] && !racers[seat].finished;}
    void populate();
    bool separate(int a,int b);
    bool rejoin(int seat);
};
} // namespace median
