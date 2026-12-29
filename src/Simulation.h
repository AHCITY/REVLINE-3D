#pragma once

#include "GameTypes.h"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <vector>

namespace median {

class Sim {
public:
    int traffic=1;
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
    void handling(bool classic,bool weather,int difficulty=0);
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
        std::uint64_t contactTick = 0;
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
    float challenge_=0;
    bool classic_=false, weather_=true;
    float transfer_=0, lateralLoad_=0, yawRate_=0, drive_=0, brakes_=0;
    float laneVelocity_ = 0;
    float shiftTime_ = 0;
    float impactLock_ = 0;
    float spawnTime_ = 0;
    float rearSpawnTime_ = 0;

    Tuning tuning_;
    float halfWidth_ = .92f, halfLength_ = 2.22f;
    float noseInset_{},tailInset_{};
    void fit(const CarModel& model){
        halfWidth_=model.halfWidth-model.sideInset;
        halfLength_=model.halfLength;
        noseInset_=model.frontInset;
        tailInset_=model.rearInset;
    }
    int populationTarget()const {
        const int base=9+int(density*24);
        // Reserve seven slots for passing cars and rear traffic even at peak density.
        return traffic==0?(base*2+1)/3:traffic==2?std::min(37,22+int(density*18)):base;
    }
    float spawnDelay(float jitter)const {
        // At 250 km/h the player catches two or more cars per second in Dense.
        // Replenish ahead of the visible road without shortening safe lane gaps.
        const float delay=traffic==2?.20f+jitter*(.26f-.12f*difficulty):.34f+jitter*(.44f-.22f*difficulty);
        return mode==Mode::Rush?delay/content.timed.spawnRate:delay;
    }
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
    void retire(int seat);
    void start(int n,Mode mode,std::uint32_t seed,bool collisions,const std::array<CarModel,4>& models);
    void step(const std::array<DriveInput,4>& inputs);
    void handling(bool classic,bool weather,int difficulty=0);
    static bool verify(std::ostream& report);

private:
    bool collisions_ = false;
    std::array<std::array<bool,4>,4> touching_{};
    bool active(int seat) const {return !racers[seat].finished;}
    void populate();
    bool separate(int a,int b,bool projecting);
};
} // namespace median
