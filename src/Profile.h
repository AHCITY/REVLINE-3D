#pragma once

#include "GameTypes.h"
#include <array>
#include <filesystem>

namespace median {

struct Settings {
    int quality{1}, camera{0}, paint{0}, vehiclePack{0};
    int volume{80}, engine{90}, sensitivity{50};
    int firstPersonFov{72}, chaseFov{58};
    bool weather{true}, fps{false}, classicHandling{false}, classicHud{false};
    bool autoBlinkers{true},cameraFx{true},classicAudio{};
    std::string model="-";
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
    std::array<std::array<Record,5>,2> records{};

    explicit Profile(std::filesystem::path path) : path_(std::move(path)) {}
    bool load();
    bool save() const;
    int best(Mode mode) const;
    bool add(Mode mode, Record record);

private:
    std::filesystem::path path_;
};

} // namespace median
