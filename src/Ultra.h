#pragma once
#include "Content.h"
#include <array>

namespace median {
// One owner per desktop GL context. Programs and neutral lists are reused by all seats.
struct Ultra {
    struct Program {
        unsigned id{};
        int frame=-1, light=-1, view=-1, paint=-1, trim=-1, params=-1, extra=-1, tint=-1;
        int mapped=-1;
        std::array<unsigned,2> maps{};
        bool textured{};
        bool load(const char* fragment);
        void use() const;
        void release();
    } finish, receiver, scenery, studio;
    bool studioFailed=false;
    void lights(float lateral,float heading,bool active);
    struct Geometry { unsigned list{}; Mesh source; };
    std::array<Geometry,48> geometry{};
    bool ready{}, failed{};
    bool pbrRequested=true,pbrReady{},pbrFailed{};
    unsigned noise{};
    float wet{}, night{};
    bool enable(bool requested);
    void release();
    void frame(float dark,float rain,float city);
    void beginScenery();
    void endScenery();
    void bindProps(unsigned programId);
    void unbindProps();
    static void set(int location,float x,float y,float z,float w);
    static void end();
private:
    bool propBound{};
    int propMapped=-1;
    void prepareMaps();
};
}
