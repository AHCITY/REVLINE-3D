#pragma once

#include "Content.h"
#include <cmath>
#include <cstdint>

namespace median {

// Preset zero keeps the original Sport tuning and lobby bits.
inline const char* handlingName(bool classic,int preset){
    return classic?"Classic 1.2":preset==1?"Easy":preset==2?"Hard":preset==3?"Custom":"Medium";
}
inline void cycleHandling(bool& classic,int& preset,int direction){
    // Easy, Medium, Hard, Custom, Classic
    constexpr int order[]={1,0,2,3,4};
    int i=0;
    while(i<4&&order[i]!=(classic?4:preset))++i;
    const int next=order[(i+(direction>0?1:4))%5];
    classic=next==4;
    preset=classic?0:next;
}

constexpr double kPi = 3.14159265358979323846;
constexpr float kLaneWidth = 3.5f;
constexpr int kLaneCount = 4;
constexpr float kRoadEdge = kLaneWidth * 2;
constexpr float kShoulderEdge = 8.75f;
constexpr double kStep = 1.0 / 120.0;
constexpr int kPaintCount = 8;

inline constexpr float laneX(int lane) { return (lane - 1.5f) * kLaneWidth; }

inline double roadCenter(double s) {
    if(!content.knots.empty()) return content.route(s,false);
    return 47.0 * std::sin(s / 320.0) + 110.0 * std::sin(s / 710.0)
         - 24.0 * std::sin(s / 140.0);
}

inline double roadSlope(double s) {
    if(!content.knots.empty()) return content.route(s,true);
    return (47.0 / 320.0) * std::cos(s / 320.0)
         + (110.0 / 710.0) * std::cos(s / 710.0)
         - (24.0 / 140.0) * std::cos(s / 140.0);
}

inline float roadHeading(double s) { return static_cast<float>(std::atan(roadSlope(s))); }
inline float trackX(double s, float lateral, double origin) {
    return static_cast<float>(roadCenter(s) - roadCenter(origin)) + lateral;
}
inline float trackZ(double s, double origin) { return static_cast<float>(origin - s); }

enum class Mode : int { Flow, Rush, Practice };
enum class Camera : int { Chase, Cockpit, Hood, Bumper, Orbit };
enum class Quality : int { Low, Standard, High };
enum class DisplayMode : int { Windowed, Borderless, Exclusive };
struct DisplayConfig {
    DisplayMode mode{DisplayMode::Windowed};
    int width{1280}, height{720};
};
enum class Body : int { Coupe, Sedan, Hatch, SUV, Van, BoxTruck };
inline constexpr std::array<float, 6> vehicleWidths{0.88f, 0.91f, 0.88f, 0.99f, 1.01f, 1.15f};
inline constexpr std::array<float, 6> vehicleLengths{2.16f, 2.34f, 1.98f, 2.43f, 2.75f, 4.40f};
enum class PassGrade : int { Clean, Close, Razor };

struct DriveInput {
    float throttle{}, brake{}, steer{};
    bool handbrake{};
    float response{1};
    bool analog{};
    bool manual{},clutch{};
    int shift{};
};

struct Player {
    double s{};
    float x{}, speed{}, yaw{}, steer{}, rpm{1200}, load{}, slip{}, impact{}, integrity{1};
    int gear{1};
    bool offRoad{};
    float lateralG{},longitudinalG{};
    bool dynamic{};
    float handTravel{},clutchPedal{},brakePedal{},gasPedal{};
};

// One lamp phase per vehicle. Smooth warm-up and decay replace the binary flash.
constexpr float blinkPeriod=.66f;
inline float blink(float seconds) {
    const float phase=std::fmod(seconds,blinkPeriod);
    float x=std::fmax(0.f,std::fmin(1.f,std::fmin(phase/.105f,(.445f-phase)/.165f)));
    return x*x*(3.f-2.f*x);
}
struct Indicator {
    int side{};
    float age{},hold{};
    bool manual{}, waitForCenter{};
    void select(int direction) {
        if(direction!=1 && direction!=-1 && direction!=2 && direction!=0) return;
        const int next=(manual && side==direction)?0:direction;
        if(next!=side) age=0;
        side=next;
        hold=0;
        manual=side!=0;
        // Cancelling mid-turn must not immediately re-arm the automatic lamp.
        waitForCenter=!manual;
    }
    void tick(float steer,bool automatic=true) {
        if(manual) {
            age=std::fmod(age+static_cast<float>(kStep),blinkPeriod);
            return;
        }
        if(std::abs(steer)<.16f) waitForCenter=false;
        if(!automatic) {
            side=0;age=hold=0;
            return;
        }
        if(!waitForCenter && std::abs(steer)>.24f) {
            const int next=steer>0?1:-1;
            if(side!=next) {side=next;age=0;}
            hold=1.22f;
        }
        if(side) {
            hold-=static_cast<float>(kStep);
            age+=static_cast<float>(kStep);
            if(hold<=0 && blink(age)<.01f) side=0;
        }
    }
};
struct Car {
    double s{};
    float x{}, speed{}, yaw{}, halfWidth{0.91f}, halfLength{2.17f};
    Body body{Body::Sedan};
    int paint{}, signal{};
    bool braking{};
    std::uint32_t id{};
    double previousS{};
    float previousX{}, previousYaw{};
    float signalTime{};
    int seat{-1};
    bool lampsOn{},bright{};
};

struct ScoreEvent {
    std::uint32_t id{};
    int points{};
    PassGrade grade{PassGrade::Clean};
    float clearance{};
};

} // namespace median
