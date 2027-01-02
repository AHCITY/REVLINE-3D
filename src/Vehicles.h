#pragma once

#include "GameTypes.h"
#include <array>
#include <vector>

namespace median {
class WorldRenderer;

const char* paintName(int paint);

// Visual state only. Sample the simulation at its fixed tick, never feed it back.
struct BodyMotion {
    float roll{}, pitch{}, lift{};
    float rollRate{}, pitchRate{}, liftRate{};
    void step(const Player& before, const Player& now);
};

struct PaintList;
class Vehicles {
    mutable std::array<std::shared_ptr<PaintList>,5> finishes_{};
public:
    // The workshop owns the draft and submits it at the same paint pass as saved designs.
    void (*draftPaint)(const void*)=nullptr;
    const void* draftData=nullptr;
    void init(WorldRenderer& world);
    void release();
    void selectPlayer();
    bool playerReady() const;
    void prepareTeam(const std::array<CarModel,4>& models,int count);
    void useCar(int seat) { seat_=seat; }
    void setFrame(float seconds, int paint) { beamCount_=0; frameTime_=seconds; playerPaint_=paint; }
    const CarModel& mountGlass(bool cabin,bool cameraFx,Body body) const;
    void mountCabin(bool cameraFx) const;
    void setMotion(BodyMotion motion, bool lights, bool high) {
        motion_=motion; lights_=lights; high_=high;
    }
    void beginCars(float night) const;
    void draw(const Car& car, double origin, float night, int detail, bool player = false,
              float steer = 0,bool ghost=false,bool hoodOnly=false) const;
    void headlights(double s, float lateral, float yaw, float night, const std::vector<Car>* traffic);
    void wings(const std::vector<Car>& cars,double s,float x,float yaw,int vx,int vy);
    void rearView(const std::vector<Car>& cars,double s,float x,float night,int vx,int vy,int w,int h,bool split,float yaw,bool cabin,float side=0);
    void cockpit(const Player& player, float night,const std::vector<Car>& cars,int passenger=0) const;

private:
    WorldRenderer* world_{};
    unsigned compileModel(const CarModel& model);
    void compileCar(int i);
    void releaseTeam();
    struct CabinPart { Mesh mesh; unsigned paint{},trim{},list{}; };
    mutable std::array<CabinPart,32> cabinParts_{};
    mutable unsigned nextCabinPart_{};
    void cabinPart(const Mesh& source,unsigned paint,unsigned trimColor,float shade)const;
    int seat_{-1};
    std::array<CarModel,4> team_{};
    std::array<unsigned,4> teamLists_{};
    std::array<bool,4> owned_{};
    BodyMotion motion_{};
    bool lights_{}, high_{};
    mutable bool beamActive_{};
    mutable bool beamHigh_{};
    struct Beam {double s;float x,sn,cs,reach,stop,power;};
    std::array<Beam,4> beams_{};
    size_t beamCount_{};
    float beamX_{}, beamSn_{}, beamCs_{}, beamReach_{41}, beamStop_{};
    Mesh boundPlayer_;
    std::array<unsigned,7> custom_{};
    mutable std::map<unsigned,unsigned> compiledPaints_;
    // At most one extended paint is resident, irrespective of palette length.
    mutable unsigned swatchList_=0;
    mutable int swatch_=-1,swatchShell_=-1;
    mutable bool swatchHood_=false;
    mutable Mesh swatchBody_;
    unsigned glass_[3]{};
    unsigned bodies_{}, wheels_{}, shadow_{}, lightRamp_{};
    int playerPaint_{};
    float frameTime_{};
};

} // namespace median
