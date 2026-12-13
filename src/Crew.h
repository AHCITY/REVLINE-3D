#pragma once
#include "Controls.h"
#include <array>
#include <vector>

namespace median {

constexpr std::array<unsigned,4> seatTint{0x76f4d5ff,0xffae78ff,0x8ecaffff,0xebafffff};
struct Tile { int x{},y{},w{},h{}; };
using Tiles=std::array<Tile,4>;
Tiles splitTiles(int width,int height,int count,int layout);

struct DriverSetup {
    std::string name;
    std::string car;
    int paint{},camera{};
    Controls input;
};

struct VehicleChoice {
    CarModel model;
    Body body;
    std::string id;
};
struct Crew {
    std::array<DriverSetup,4> seats;
    Controls solo;
    int count{2},layout{};
    Mode mode{Mode::Flow};
    bool collisions{};
    int best[3][2]{};
    int totalBest() const {return mode==Mode::Practice?0:best[count-2][static_cast<int>(mode)];}
    std::vector<VehicleChoice> roster;
    void load(const std::filesystem::path& file,int paint,int camera);
    bool save(const std::filesystem::path& file) const;
    int choice(int slot) const;
    const VehicleChoice& vehicle(int slot) const {return roster[choice(slot)];}
    std::string issue(const Buttons& b) const;
    bool clashes(int slot,const Controls& proposed) const;
};
} // namespace median
