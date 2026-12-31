#pragma once

#include "GameTypes.h"

#include <iosfwd>
#include <memory>
#include <array>

namespace median {

enum class Voice { Coupe, Sable, Rally, Sprint };
struct RoadSource {
    unsigned id{};
    Body body{};
    float gap{}, side{}, closing{}, speed{};
};
struct SoundState {
    Voice voice{},peerVoice[4]{};
    int engineClip=-1;
    float peerPan[4]{},peerGain[4]{},peerPitch[4]{};
    bool peerHorn[4]{},localHorn{},classic{};
    float shelter{},rain{},indicator{-1},lateral{};
    std::array<RoadSource,4> nearby{};
    void observe(const Player& listener,const Car& car);
    float rpm{1200};
    float peerRpm[4]{},peerLoad[4]{};
    float load{};
    float speed{};                // m/s
    float slip{};
    float impact{};
    float music=1,trafficVolume=1,weatherVolume=1,effects=1;
    float master{1};
    float engine{1};
    int gear{1};
    Camera camera{Camera::Chase};
    bool driving{}, horn{};
    bool paused{};
    bool mute{};
    bool offRoad{};
    unsigned scoreEvent{};
    PassGrade grade{PassGrade::Clean};
    float trafficDistance{100};   // Signed longitudinal gap in metres
    float trafficPan{};           // -1 left, +1 right
    float trafficClosing{};       // m/s
    unsigned uiEvent{};
};

// Publish all local listeners in one transaction. Network peers still use one listener.
struct SoundScene {
    std::array<SoundState,4> seats{};
    std::array<float,4> pan{};
    int count=1;
};

class Sound {
public:
    Sound();
    ~Sound();
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    bool init();
    void update(const SoundState& state);
    void updateScene(const SoundScene& scene);
    void shutdown();

    struct Stats {
        unsigned blocks{},writeErrors{};
        int deviceHz{},periodFrames{};
    };
    Stats stats() const;

private:
    struct Output;
    std::unique_ptr<Output> output_;
};

bool verifySound(std::ostream& report);

} // namespace median
