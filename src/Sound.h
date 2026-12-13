#pragma once

#include "GameTypes.h"

#include <iosfwd>
#include <memory>

namespace median {

struct SoundState {
    float rpm{1200};
    float peerRpm[4]{},peerLoad[4]{};
    float load{};
    float speed{};                // m/s
    float slip{};
    float impact{};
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

class Sound {
public:
    Sound();
    ~Sound();
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    bool init();
    void update(const SoundState& state);
    void shutdown();

private:
    struct Output;
    std::unique_ptr<Output> output_;
};

bool verifySound(std::ostream& report);

} // namespace median
