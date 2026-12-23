#pragma once

#include "GameTypes.h"
#include "KeyCodes.h"
#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace median {

// 1..32 buttons, 33..36 POV, 37..40 left stick, 41..42 triggers, 43..46 right stick.
struct PadState {
    bool connected{};
    std::array<float,47> value{};
    std::array<bool,47> pressed{},latched{};
};
struct Buttons {
    std::array<bool,256> held{}, pressed{};
    unsigned padHeld{}, padPressed{};
    float stick{}, throttle{}, brake{};
    bool controller{}, click{}, mouseMoved{};
    int mouseX{},mouseY{},clickX{},clickY{};
    std::string typed;
    float mouseSteer{};
    std::array<PadState,8> pads{};

    bool down(int key) const { return held[static_cast<std::size_t>(key)]; }
    bool hit(int key) const { return pressed[static_cast<std::size_t>(key)]; }
    bool pad(unsigned button) const { return (padPressed&button)!=0; }
};

struct Resolution {
    int width{},height{};
};

struct WindowPlacement {
    int x{},y{},w{},h{};
    bool maximized{};
};

class Desktop {
public:
    Desktop()=default;
    Desktop(const Desktop&)=delete;
    Desktop& operator=(const Desktop&)=delete;
    ~Desktop();
    bool msaa{};
    bool open(bool hidden,int width,int height,bool ultra=false);
    void display(bool fullscreen,int width,int height);
    bool applyDisplay(const DisplayConfig& config);
    bool exclusiveSupported() const;
    std::vector<Resolution> resolutions(DisplayMode mode) const;
    Resolution desktopResolution() const;
    void poll();
    void present() const;
    bool capture(const std::filesystem::path& path) const;
    bool swapInterval(int interval) const;

    WindowPlacement placement() const;
    void restorePlacement(const WindowPlacement&);
    bool cursor(int& x,int& y) const;
    void injectMouse(int x,int y,bool click=false);

    SDL_Window* window{};
    int width{},height{};
    bool alive{true},active{},visible{},hidden{};
    Buttons keys;

private:
    struct Device {
        SDL_JoystickID id{};
        SDL_Gamepad* pad{};
        SDL_Joystick* joystick{};
    };
    SDL_GLContext gl_{};
    bool video_{},gamepads_{};
    std::array<Device,8> devices_{};
    std::array<int,SDL_SCANCODE_COUNT> keyMap_{};
    void openPad(SDL_JoystickID id);
    void closePad(unsigned slot);
    void pollPads();
    void handle(const SDL_Event&);
};

} // namespace median
