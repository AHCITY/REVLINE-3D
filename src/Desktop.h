#pragma once

#include "GameTypes.h"
#include <windows.h>
#include <xinput.h>
#include <array>
#include <atomic>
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

class Desktop {
public:
    ~Desktop();
    bool open(HINSTANCE instance,bool hidden,int width,int height);
    void display(bool fullscreen,int width,int height);
    bool applyDisplay(const DisplayConfig& config);
    bool exclusiveSupported() const;
    std::vector<Resolution> resolutions(DisplayMode mode) const;
    Resolution desktopResolution() const;
    void poll();
    void present() const;
    bool capture(const std::filesystem::path& path) const;
    bool swapInterval(int interval) const;

    HWND window{};
    HDC dc{};
    int width{},height{};
    bool alive{true},active{},visible{},hidden{};
    Buttons keys;

private:
    static LRESULT CALLBACK receive(HWND window,UINT message,WPARAM wp,LPARAM lp);
    LRESULT event(UINT msg,WPARAM wp,LPARAM lp);
    HGLRC gl_{};
    HMODULE input_{};
    using GetPad=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
    GetPad getPad_{};
    // Empty driver slots can block for milliseconds. Probe them off the frame thread.
    std::atomic<unsigned> presentPads_{0};
    HANDLE stopProbe_{},probe_{};
    ULONGLONG nextProbe_{};
    static DWORD WINAPI probeThread(void* context);
    void probeMissing();
    void pollPads();
    void releaseMouse();
    using SwapInterval=BOOL(WINAPI*)(int);
    SwapInterval swap_{};
    std::wstring exclusiveDevice_;
    DEVMODEW desktopMode_{},gameMode_{};
    bool exclusiveApplied_{};
    void resumeExclusive();
    void restoreDesktop();
};

std::filesystem::path localProfile();

} // namespace median
