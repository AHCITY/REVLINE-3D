#pragma once

#include "Desktop.h"
#include <iosfwd>
#include <string>

namespace median {

// Devices: 0 keyboard, 1 keyboard + mouse, 2..5 mapped gamepad, 6..9 unmapped joystick.
// Actions: throttle, brake, left, right, handbrake, camera, horn, lights, flash.
struct Controls {
    int device{};
    std::array<int,9> binds{};
};
struct Commands {
    DriveInput drive;
    bool horn{}, flash{}, lights{}, camera{};
};

Controls defaults(int slot, int device=0);
Commands sample(const Controls& controls,const Buttons& buttons,bool solo=false);
bool actionHeld(const Controls& controls,int index,const Buttons& buttons);
bool actionPressed(const Controls& controls,int index,const Buttons& buttons);
int captureBinding(int device,const Buttons& buttons);
std::string bindingName(int device,int code);
const char* deviceName(int device);
const char* actionName(int index);
bool conflict(const Controls& a,const Controls& b);
bool valid(const Controls& controls);
bool connected(int device,const Buttons& buttons);
bool verifyControls(std::ostream& report);

} // namespace median
