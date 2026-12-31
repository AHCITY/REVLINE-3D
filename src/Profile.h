#pragma once

#include "GameTypes.h"
#include <array>
#include <filesystem>

namespace median {

struct Settings {
    bool manual=false;
    int passenger=0;
    std::array<int,3> gears{{'K','J','Q'}};
    int cameraX=0,cameraY=0;
    bool orbitCenter=true;
    int traffic=1,difficulty=0;
    int quality{1}, camera{0}, paint{0}, vehiclePack{0};
    int music=100,trafficVolume=100,weatherVolume=100,effects=100;
    int volume{80}, engine{90}, sensitivity{50};
    int firstPersonFov{72}, chaseFov{58};
    bool weather{true}, fps{false}, classicHandling{false}, classicHud{false},hideHud{false};
    bool autoBlinkers{true},cameraFx{true},classicAudio{};
    std::string model="-";
    // Opt-outs follow the player across presets. Bits 0..5 are stable on disk.
    unsigned disabledEffects{};
    DisplayConfig display;
};

struct Record {
    int score{}, chain{}, close{}, seconds{};
    double distance{};
    unsigned seed{};
};

class Profile {
public:
    Settings settings;
    unsigned achievements{};
    std::array<std::array<Record,5>,2> records{};

    explicit Profile(std::filesystem::path path) : path_(std::move(path)) {}
    bool load();
    // Return a player-facing warning if damaged data required recovery.
    std::string loadOrRecover();
    bool save() const;
    int best(Mode mode) const;
    bool add(Mode mode, Record record);

private:
    std::filesystem::path path_;
    bool readOnly_{};
};

} // namespace median
