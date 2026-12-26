#pragma once
#include "Content.h"
#include <array>

namespace median {
// One owner per desktop GL context. Programs and neutral lists are reused by all seats.
struct Ultra {
    struct Program {
        unsigned id{};
        int frame=-1, light=-1, view=-1, paint=-1, trim=-1, params=-1, extra=-1, tint=-1;
        bool load(const char* fragment);
        void use() const;
        void release();
    } finish, receiver;
    struct Geometry { unsigned list{}; Mesh source; };
    std::array<Geometry,48> geometry{};
    bool ready{}, failed{};
    unsigned noise{};
    float wet{}, night{};
    bool enable(bool requested);
    void release();
    void frame(float dark,float rain,float city);
    static void set(int location,float x,float y,float z,float w);
    static void end();
};
}
