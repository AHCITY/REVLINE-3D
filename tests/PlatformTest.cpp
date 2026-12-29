#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include "Controls.h"
#include "AppIcon.h"
#include "Sound.h"

#include <SDL3/SDL_opengl.h>
#include <iostream>

namespace {
using namespace median;

bool check(bool pass,const char* label) {
    std::cout<<(pass?"PASS ":"FAIL ")<<label;
    if(!pass) std::cout<<" ("<<SDL_GetError()<<")";
    std::cout<<std::endl;
    return pass;
}

void sendKey(SDL_Scancode code,bool down) {
    SDL_Event event{};
    event.type=down?SDL_EVENT_KEY_DOWN:SDL_EVENT_KEY_UP;
    event.key.down=down;
    event.key.scancode=code;
    SDL_PushEvent(&event);
}

bool testInput() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    if(!check(SDL_InitSubSystem(SDL_INIT_GAMEPAD),"SDL gamepad subsystem")) return false;
    Desktop d;
    if(!check(d.open(true,1280,720),"hidden OpenGL window")) return false;
    std::cout<<SDL_GetCurrentVideoDriver()<<" / "<<glGetString(GL_VERSION)<<std::endl;
    bool pass=check(d.width==1280&&d.height==720&&!d.exclusiveSupported(),"hidden mode stays off physical monitor");
    d.display(false,1440,810);
    d.poll();
    glClearColor(1,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    unsigned char pixel[4]{};
    glReadPixels(1439,809,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
    std::cout<<"resized to "<<d.width<<" x "<<d.height<<", corner "<<int(pixel[0])<<std::endl;
    pass&=check(d.width==1440&&d.height==810&&pixel[0]==255&&pixel[1]==0&&glGetError()==GL_NO_ERROR,
                "resized framebuffer covers last pixel");
    d.active=true;
    sendKey(SDL_SCANCODE_A,true);
    sendKey(SDL_SCANCODE_E,true);
    sendKey(SDL_SCANCODE_KP_8,true);
    sendKey(SDL_SCANCODE_LSHIFT,true);
    sendKey(SDL_SCANCODE_RSHIFT,true);
    sendKey(SDL_SCANCODE_LSHIFT,false);
    d.injectMouse(13,80,true);
    d.injectMouse(271,303);
    d.poll();
    const Commands drive=sample(defaults(0),d.keys);
    pass&=check(drive.drive.steer==-1&&drive.horn&&d.keys.hit(VK_NUMPAD8)&&!d.keys.hit(VK_UP)&&d.keys.down(VK_SHIFT),
                "SDL steering and horn, distinct keypad, both shift keys");
    pass&=check(d.keys.click&&d.keys.clickX==13&&d.keys.clickY==80&&d.keys.mouseX==271&&d.keys.mouseY==303,
                "click preserved across subsequent mouse motion");
    d.poll();
    pass&=check(!d.keys.hit(VK_NUMPAD8)&&d.keys.down(VK_NUMPAD8)&&!d.keys.click,"edge input is emitted once per press");
    SDL_Event loss{};
    loss.type=SDL_EVENT_WINDOW_FOCUS_LOST;
    SDL_PushEvent(&loss);
    d.poll();
    pass&=check(!d.active&&!d.keys.down('A')&&!d.keys.down(VK_SHIFT)&&!d.keys.down(VK_LBUTTON),
                "focus loss releases held inputs");

    d.active=true;
    // Assign the first available mapped slot without assuming a physical pad is absent.
    int slot=0;
    while(slot<4&&d.keys.pads[slot].connected) ++slot;
    if(slot==4) {
        std::cout<<"SKIP virtual controller, all four slots in use\n";
        return pass;
    }
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.name="Revline test pad";
    const auto id=SDL_AttachVirtualJoystick(&desc);
    d.poll();
    SDL_Joystick* stick=SDL_GetJoystickFromID(id);
    pass&=check(id&&stick&&d.keys.pads[slot].connected,"attach SDL virtual gamepad");
    if(stick) {
        SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTX,32767);
        SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);
        SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,true);
        d.poll();
        const auto controls=sample(defaults(0,2+slot),d.keys);
        pass&=check(controls.drive.throttle==1&&controls.drive.steer==1&&controls.horn&&d.keys.pad(XINPUT_GAMEPAD_A),
                    "physical gamepad mapping via SDL virtual device");
    }
    if(id) SDL_DetachVirtualJoystick(id);
    d.poll();
    pass&=check(!d.keys.pads[slot].connected&&!sample(defaults(0,2+slot),d.keys).horn,
                "disconnect clears device slot and controls");
    return pass;
}

bool testAudio(bool defaultDevice) {
    if(!defaultDevice) SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,"dummy",SDL_HINT_OVERRIDE);
    Sound audio;
    SoundState state;
    state.driving=true;
    state.mute=defaultDevice;
    for(int run=0;run<2;++run) {
        if(!check(audio.init(),"SDL default playback stream")) return false;
        const auto start=SDL_GetTicks();
        do {
            state.rpm=1100+float((SDL_GetTicks()-start)%600)*10;
            audio.update(state);
            SDL_Delay(1);
        } while(SDL_GetTicks()-start<650);
        const auto stats=audio.stats();
        std::cout<<SDL_GetCurrentAudioDriver()<<" / "<<stats.deviceHz<<" Hz, device period "<<stats.periodFrames
                 <<" frames, "<<stats.blocks<<" mixer blocks in "<<SDL_GetTicks()-start<<" ms, "
                 <<stats.writeErrors<<" writes failed"<<std::endl;
        audio.shutdown();
        if(!check(stats.blocks>0&&stats.deviceHz>0&&stats.periodFrames>0&&stats.writeErrors==0,
                  "callback progress and clean stream shutdown")) return false;
    }
    return true;
}
} // namespace

int main(int argc,char** argv) {
    SDL_SetMainReady();
#ifdef __linux__
    if(argc==2&&SDL_strncmp(argv[1],"--icon-",7)==0) {
        const bool manager=SDL_strcmp(argv[1],"--icon-manager")==0;
        revicon::identify(manager);
        if(!SDL_Init(SDL_INIT_VIDEO))return 1;
        auto w=SDL_CreateWindow("Revline icon probe",320,200,0);
        if(!w)return 1;
        revicon::apply(w,manager);
        SDL_SyncWindow(w);
        auto id=SDL_GetNumberProperty(SDL_GetWindowProperties(w),SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0);
        std::cout<<"WINDOW="<<id<<std::endl;
        for(int i=0;i<100;++i){SDL_PumpEvents();SDL_Delay(20);}
        SDL_DestroyWindow(w);
        SDL_Quit();
        return 0;
    }
#endif
    bool pass=median::verifyControls(std::cout);
    pass&=median::verifySound(std::cout);
    pass&=testInput();
    pass&=testAudio(argc==2&&SDL_strcmp(argv[1],"--muted-device")==0);
    SDL_Quit();
    return pass?0:1;
}
