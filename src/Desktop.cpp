#include "AppIcon.h"
#include "Desktop.h"

#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace median {
namespace {
bool usingDriver(const char* name) {
    const auto* current=SDL_GetCurrentVideoDriver();
    return current&&SDL_strcmp(current,name)==0;
}

float density(SDL_Window* window) {
    const float scale=SDL_GetWindowPixelDensity(window);
    return scale>0 ? scale : 1.f;
}

// Retain the old binding IDs and key labels. Keypad controls always follow
// their physical key, including on systems with Num Lock turned off.
int keyId(const SDL_KeyboardEvent& k) {
    const int s=k.scancode;
    if(s>=SDL_SCANCODE_KP_1&&s<=SDL_SCANCODE_KP_9) return VK_NUMPAD1+s-SDL_SCANCODE_KP_1;
    if(s>=SDL_SCANCODE_F1&&s<=SDL_SCANCODE_F12) return VK_F1+s-SDL_SCANCODE_F1;
    if(k.key>=SDLK_A&&k.key<=SDLK_Z) return 'A'+int(k.key-SDLK_A);
    if(s>=SDL_SCANCODE_A&&s<=SDL_SCANCODE_Z) return 'A'+s-SDL_SCANCODE_A;
    if(s>=SDL_SCANCODE_1&&s<=SDL_SCANCODE_9) return '1'+s-SDL_SCANCODE_1;
    switch(s) {
    case SDL_SCANCODE_0:return '0';
    case SDL_SCANCODE_KP_0:return VK_NUMPAD0;
    case SDL_SCANCODE_KP_PERIOD:case SDL_SCANCODE_KP_COMMA:return VK_DECIMAL;
    case SDL_SCANCODE_KP_DIVIDE:return VK_DIVIDE;
    case SDL_SCANCODE_KP_MULTIPLY:return VK_MULTIPLY;
    case SDL_SCANCODE_KP_MINUS:return VK_SUBTRACT;
    case SDL_SCANCODE_KP_PLUS:return VK_ADD;
    case SDL_SCANCODE_KP_ENTER:case SDL_SCANCODE_RETURN:return VK_RETURN;
    case SDL_SCANCODE_SPACE:return VK_SPACE;
    case SDL_SCANCODE_ESCAPE:return VK_ESCAPE;
    case SDL_SCANCODE_LSHIFT:case SDL_SCANCODE_RSHIFT:return VK_SHIFT;
    case SDL_SCANCODE_LCTRL:case SDL_SCANCODE_RCTRL:return VK_CONTROL;
    case SDL_SCANCODE_TAB:return VK_TAB;
    case SDL_SCANCODE_BACKSPACE:return VK_BACK;
    case SDL_SCANCODE_LEFT:return VK_LEFT;
    case SDL_SCANCODE_RIGHT:return VK_RIGHT;
    case SDL_SCANCODE_UP:return VK_UP;
    case SDL_SCANCODE_DOWN:return VK_DOWN;
    case SDL_SCANCODE_DELETE:return VK_DELETE;
    case SDL_SCANCODE_INSERT:return VK_INSERT;
    case SDL_SCANCODE_HOME:return VK_HOME;
    case SDL_SCANCODE_END:return VK_END;
    case SDL_SCANCODE_PAGEDOWN:return VK_NEXT;
    case SDL_SCANCODE_PAGEUP:return VK_PRIOR;
    case SDL_SCANCODE_SEMICOLON:return VK_OEM_1;
    case SDL_SCANCODE_EQUALS:return VK_OEM_PLUS;
    case SDL_SCANCODE_COMMA:return VK_OEM_COMMA;
    case SDL_SCANCODE_MINUS:return VK_OEM_MINUS;
    case SDL_SCANCODE_PERIOD:return VK_OEM_PERIOD;
    case SDL_SCANCODE_SLASH:return VK_OEM_2;
    case SDL_SCANCODE_GRAVE:return VK_OEM_3;
    case SDL_SCANCODE_LEFTBRACKET:return VK_OEM_4;
    case SDL_SCANCODE_BACKSLASH:case SDL_SCANCODE_NONUSBACKSLASH:return VK_OEM_5;
    case SDL_SCANCODE_RIGHTBRACKET:return VK_OEM_6;
    case SDL_SCANCODE_APOSTROPHE:return VK_OEM_7;
    default:return 0;
    }
}
} // namespace

Desktop::~Desktop() {
    for(unsigned slot=0;slot<devices_.size();++slot) closePad(slot);
    if(gl_) SDL_GL_DestroyContext(gl_);
    if(window) SDL_DestroyWindow(window);
    if(gamepads_) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if(video_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool Desktop::open(bool hiddenWindow,int w,int h,bool ultra) {
    hidden=hiddenWindow;
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON,"1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL,"1");
    revicon::identify(false);
    video_=SDL_InitSubSystem(SDL_INIT_VIDEO);
    if(!video_) return false;

    // Fixed-function renderer, display lists, client-state arrays and GL_BACK
    // capture all need a desktop compatibility context.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE,8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE,8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,0);
    auto create=[&](int samples){
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS,samples?1:0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES,samples);
        window=SDL_CreateWindow("Revline",w,h,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN|
            (hidden?SDL_WINDOW_BORDERLESS:SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY));
        if(!window)return false;
        gl_=SDL_GL_CreateContext(window);
        if(!gl_){SDL_DestroyWindow(window);window=nullptr;return false;}
        int actual=0;
        msaa=samples&&SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES,&actual)&&actual>=2;
        return true;
    };
    if(!(ultra&&create(4))&&!create(0))return false;
    revicon::apply(window,false);
    if(!hidden) {
        SDL_SetWindowMinimumSize(window,640,360);
        if(!SDL_ShowWindow(window)) return false;
        SDL_StartTextInput(window);
        visible=true;
        active=(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)!=0;
    }
    if(!SDL_GetWindowSizeInPixels(window,&width,&height)) return false;
    // Hidden regression runs can explicitly enable virtual devices. They
    // otherwise leave physical input alone.
    if(!hidden||SDL_WasInit(SDL_INIT_GAMEPAD)) {
        gamepads_=SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        if(gamepads_) {
            int count=0;
            auto ids=SDL_GetJoysticks(&count);
            for(int i=0;i<count;++i) openPad(ids[i]);
            SDL_free(ids);
        }
    }
    return true;
}

Resolution Desktop::desktopResolution() const {
    if(const auto* mode=SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window)))
        return {mode->w,mode->h};
    return {width,height};
}

std::vector<Resolution> Desktop::resolutions(DisplayMode mode) const {
    const Resolution native=desktopResolution();
    if(mode==DisplayMode::Borderless) return {native};
    std::vector<Resolution> sizes;
    int count=0;
    auto modes=SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window),&count);
    for(int i=0;i<count;++i) {
        const int w=modes[i]->w,h=modes[i]->h;
        if(w<640||h<360) continue;
        if(mode==DisplayMode::Windowed&&(w>native.width||h>native.height)) continue;
        sizes.push_back({w,h});
    }
    SDL_free(modes);
    if(mode==DisplayMode::Windowed) {
        for(Resolution s : {Resolution{960,540},{1280,720},{1600,900},native})
            if(s.width<=native.width&&s.height<=native.height) sizes.push_back(s);
    }
    std::sort(sizes.begin(),sizes.end(),[](Resolution a,Resolution b) {
        return std::tie(a.width,a.height)<std::tie(b.width,b.height);
    });
    sizes.erase(std::unique(sizes.begin(),sizes.end(),[](Resolution a,Resolution b) {
        return a.width==b.width&&a.height==b.height;
    }),sizes.end());
    return sizes;
}

bool Desktop::exclusiveSupported() const {
    // Compositor-managed Wayland modes are emulated, not real mode changes.
    return !hidden&&(usingDriver("windows")||usingDriver("x11"))&&
        !resolutions(DisplayMode::Exclusive).empty();
}

WindowPlacement Desktop::placement() const {
    WindowPlacement old;
    SDL_GetWindowSize(window,&old.w,&old.h);
    if(!usingDriver("wayland")) SDL_GetWindowPosition(window,&old.x,&old.y);
    old.maximized=(SDL_GetWindowFlags(window)&SDL_WINDOW_MAXIMIZED)!=0;
    return old;
}

void Desktop::restorePlacement(const WindowPlacement& old) {
    if(old.w<=0||old.h<=0||hidden) return;
    if(old.maximized) SDL_MaximizeWindow(window);
    else {
        SDL_RestoreWindow(window);
        SDL_SetWindowSize(window,old.w,old.h);
        if(!usingDriver("wayland")) SDL_SetWindowPosition(window,old.x,old.y);
    }
    SDL_SyncWindow(window);
    SDL_GetWindowSizeInPixels(window,&width,&height);
}

bool Desktop::applyDisplay(const DisplayConfig& config) {
    const auto display=SDL_GetDisplayForWindow(window);
    const bool fullscreen=!hidden&&config.mode!=DisplayMode::Windowed;
    if(fullscreen) {
        SDL_DisplayMode mode{};
        const bool exclusive=config.mode==DisplayMode::Exclusive;
        if(exclusive) {
            const auto* desktop=SDL_GetDesktopDisplayMode(display);
            if(!exclusiveSupported()||!desktop||
               !SDL_GetClosestFullscreenDisplayMode(display,config.width,config.height,desktop->refresh_rate,false,&mode)
               ||mode.w!=config.width||mode.h!=config.height) return false;
        }
        if(!SDL_SetWindowFullscreenMode(window,exclusive?&mode:nullptr)||
           !SDL_SetWindowFullscreen(window,true)||!SDL_SyncWindow(window)||
           !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)) return false;
    } else {
        int w=config.width,h=config.height;
        if(w<=0||h<=0) return false;
        if(!hidden) {
            if((SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)&&
               (!SDL_SetWindowFullscreen(window,false)||!SDL_SyncWindow(window))) return false;
            if(SDL_GetWindowFlags(window)&SDL_WINDOW_MAXIMIZED) {
                if(!SDL_RestoreWindow(window)||!SDL_SyncWindow(window)) return false;
            }
            const float ratio=density(window);
            w=int(std::lround(w/ratio));
            h=int(std::lround(h/ratio));
            SDL_Rect bounds{};
            if(SDL_GetDisplayUsableBounds(display,&bounds)) {
                int t=0,l=0,b=0,r=0;
                SDL_GetWindowBordersSize(window,&t,&l,&b,&r);
                const double scale=std::clamp(std::min((bounds.w-l-r)/double(w),(bounds.h-t-b)/double(h)),.1,1.);
                w=std::max(640,int(w*scale));
                h=std::max(360,int(h*scale));
                if(!usingDriver("wayland"))
                    SDL_SetWindowPosition(window,bounds.x+(bounds.w-w+l-r)/2,bounds.y+(bounds.h-h+t-b)/2);
            }
        }
        if(hidden&&usingDriver("wayland")&&(w!=width||h!=height)) {
            // A hidden Wayland surface never gets a compositor configure.
            // Allocate its EGL drawable at the capture size and retain all
            // existing textures and display lists in the original context.
            auto fresh=SDL_CreateWindow("Revline",w,h,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN|SDL_WINDOW_BORDERLESS);
            if(!fresh) return false;
            if(!SDL_GL_MakeCurrent(fresh,gl_)) {
                SDL_DestroyWindow(fresh);
                return false;
            }
            SDL_DestroyWindow(window);
            window=fresh;
            revicon::apply(window,false);
        } else if(!SDL_SetWindowSize(window,w,h)||!SDL_SyncWindow(window)) return false;
        // GLX and EGL can retain the old drawable until the first swap. Hidden
        // captures never present frames through the normal driving loop.
        if(hidden&&usingDriver("x11")) {
            SDL_PumpEvents();
            SDL_GL_SetSwapInterval(0);
            if(!SDL_GL_SwapWindow(window)) return false;
        }
    }
    return SDL_GetWindowSizeInPixels(window,&width,&height)&&width>0&&height>0;
}

void Desktop::display(bool fullscreen,int w,int h) {
    applyDisplay({fullscreen?DisplayMode::Borderless:DisplayMode::Windowed,w,h});
}

bool Desktop::swapInterval(int interval) const { return SDL_GL_SetSwapInterval(interval); }
void Desktop::present() const { SDL_GL_SwapWindow(window); }

bool Desktop::capture(const std::filesystem::path& path) const {
    if(width<=0||height<=0) return false;
    auto* surface=SDL_CreateSurface(width,height,SDL_PIXELFORMAT_BGR24);
    if(!surface) return false;
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT,4);
    glReadPixels(0,0,width,height,GL_BGR,GL_UNSIGNED_BYTE,surface->pixels);
    const bool ok=glGetError()==GL_NO_ERROR&&SDL_FlipSurface(surface,SDL_FLIP_VERTICAL)
                  &&SDL_SaveBMP(surface,path.u8string().c_str());
    SDL_DestroySurface(surface);
    return ok;
}

bool Desktop::cursor(int& x,int& y) const {
    if(!active||hidden) return false;
    SDL_PumpEvents();
    if(SDL_GetMouseFocus()!=window) return false;
    float mx=0,my=0;
    SDL_GetMouseState(&mx,&my);
    const float scale=density(window);
    x=int(mx*scale); y=int(my*scale);
    return true;
}

void Desktop::injectMouse(int x,int y,bool click) {
    SDL_Event event{};
    const float scale=density(window);
    if(click) {
        event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.windowID=SDL_GetWindowID(window);
        event.button.button=SDL_BUTTON_LEFT;
        event.button.down=true;
        event.button.x=x/scale;event.button.y=y/scale;
    } else {
        event.type=SDL_EVENT_MOUSE_MOTION;
        event.motion.windowID=SDL_GetWindowID(window);
        event.motion.x=x/scale;event.motion.y=y/scale;
    }
    SDL_PushEvent(&event);
}

void Desktop::handle(const SDL_Event& event) {
    switch(event.type) {
    case SDL_EVENT_QUIT:case SDL_EVENT_WINDOW_CLOSE_REQUESTED:alive=false;break;
    case SDL_EVENT_WINDOW_HIDDEN:case SDL_EVENT_WINDOW_MINIMIZED:visible=false;break;
    case SDL_EVENT_WINDOW_SHOWN:case SDL_EVENT_WINDOW_RESTORED:visible=!hidden;break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        SDL_GetWindowSizeInPixels(window,&width,&height);
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:active=true;break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        active=false;
        keyMap_.fill(0);
        keys={};
        break;
    case SDL_EVENT_TEXT_INPUT:
        if(active&&event.text.text) {
            for(auto p=event.text.text;*p&&keys.typed.size()<64;++p)
                if(*p>=32&&*p<=126) keys.typed.push_back(*p);
        }
        break;
    case SDL_EVENT_KEY_DOWN:case SDL_EVENT_KEY_UP: {
        const auto& k=event.key;
        if(!active||k.repeat||unsigned(k.scancode)>=keyMap_.size()) break;
        auto& previous=keyMap_[k.scancode];
        if(event.type==SDL_EVENT_KEY_DOWN) {
            const int code=keyId(k);
            if(code&&!previous) {
                if(!keys.held[code]) keys.pressed[code]=true;
                keys.held[code]=true;
                previous=code;
            }
        } else if(previous) {
            // Keymap changes and simultaneous left/right modifiers must not
            // leave bindings stuck or release their still-held counterpart.
            const int code=previous;
            previous=0;
            keys.held[code]=std::find(keyMap_.begin(),keyMap_.end(),code)!=keyMap_.end();
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        const auto& m=event.motion;
        const float scale=density(window);
        const int x=int(m.x*scale),y=int(m.y*scale);
        if(x!=keys.mouseX||y!=keys.mouseY) keys.mouseMoved=true;
        keys.mouseX=x; keys.mouseY=y;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:case SDL_EVENT_MOUSE_BUTTON_UP: {
        const auto& b=event.button;
        constexpr int buttons[]{0,VK_LBUTTON,VK_MBUTTON,VK_RBUTTON,VK_XBUTTON1,VK_XBUTTON2};
        if(!b.button||b.button>=std::size(buttons)) break;
        const int index=buttons[b.button];
        const bool down=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN;
        if(down&&!keys.held[index]) keys.pressed[index]=true;
        keys.held[index]=down;
        const float scale=density(window);
        keys.mouseX=int(b.x*scale); keys.mouseY=int(b.y*scale);
        if(down&&index==VK_LBUTTON&&!keys.click) {
            keys.clickX=keys.mouseX;keys.clickY=keys.mouseY;keys.click=true;
        }
        break;
    }
    case SDL_EVENT_JOYSTICK_ADDED:
        if(gamepads_) openPad(event.jdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_REMOVED:
        for(unsigned i=0;i<devices_.size();++i) if(devices_[i].id==event.jdevice.which) closePad(i);
        break;
    default:break;
    }
}

void Desktop::poll() {
    keys.pressed.fill(false);
    keys.typed.clear();
    keys.click=false;
    keys.mouseMoved=false;
    SDL_Event event;
    while(SDL_PollEvent(&event)) handle(event);
    const float dx=keys.mouseX*2.f/std::max(1,width)-1;
    keys.mouseSteer=std::copysign(std::clamp((std::abs(dx)-.04f)/.67f,0.f,1.f),dx);
    if(gamepads_) pollPads();
}

namespace {
float axis(int signal,int deadZone) {
    const auto amount=std::clamp(float(std::abs(signal)-deadZone)/(32767-deadZone),0.f,1.f);
    return signal<0?-amount:amount;
}

void stickPair(PadState& p,int first,float x,float y) {
    p.value[first]=std::max(0.f,-x);
    p.value[first+1]=std::max(0.f,x);
    p.value[first+2]=std::max(0.f,-y);
    p.value[first+3]=std::max(0.f,y);
}
constexpr unsigned padCodes[]={0,XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_B,XINPUT_GAMEPAD_X,
    XINPUT_GAMEPAD_Y,XINPUT_GAMEPAD_LEFT_SHOULDER,XINPUT_GAMEPAD_RIGHT_SHOULDER,
    XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_START,XINPUT_GAMEPAD_LEFT_THUMB,XINPUT_GAMEPAD_RIGHT_THUMB};
constexpr unsigned arrows[]={XINPUT_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_DOWN,
                             XINPUT_GAMEPAD_DPAD_LEFT,XINPUT_GAMEPAD_DPAD_RIGHT};
void readPad(PadState& p,SDL_Gamepad* pad) {
    constexpr SDL_GamepadButton buttons[]{
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT
    };
    for(int i=0;i<14;++i) p.value[i<10?i+1:i+23]=SDL_GetGamepadButton(pad,buttons[i]);
    auto get=[&](SDL_GamepadAxis a,int deadZone){return axis(SDL_GetGamepadAxis(pad,a),deadZone);};
    stickPair(p,37,get(SDL_GAMEPAD_AXIS_LEFTX,3800),get(SDL_GAMEPAD_AXIS_LEFTY,3800));
    stickPair(p,43,get(SDL_GAMEPAD_AXIS_RIGHTX,5200),get(SDL_GAMEPAD_AXIS_RIGHTY,5200));
    p.value[41]=get(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,2313);
    p.value[42]=get(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,2313);
}

void readJoystick(PadState& p,SDL_Joystick* joystick) {
    const int count=std::min(32,SDL_GetNumJoystickButtons(joystick));
    for(int i=0;i<count;++i) p.value[i+1]=SDL_GetJoystickButton(joystick,i);
    if(SDL_GetNumJoystickHats(joystick)>0) {
        const auto hat=SDL_GetJoystickHat(joystick,0);
        constexpr int dirs[]{SDL_HAT_UP,SDL_HAT_DOWN,SDL_HAT_LEFT,SDL_HAT_RIGHT};
        for(int i=0;i<4;++i) p.value[33+i]=bool(hat&dirs[i]);
    }
    const int axes=SDL_GetNumJoystickAxes(joystick);
    stickPair(p,37,axes?axis(SDL_GetJoystickAxis(joystick,0),4600):0,
              axes>1?axis(SDL_GetJoystickAxis(joystick,1),4600):0);
}
} // namespace

void Desktop::openPad(SDL_JoystickID id) {
    for(const auto& d:devices_) if(d.id==id) return;
    const bool mapped=SDL_IsGamepad(id);
    const int first=mapped?0:4;
    for(int i=first;i<first+4;++i) {
        auto& device=devices_[i];
        if(device.id) continue;
        if(mapped) device.pad=SDL_OpenGamepad(id);
        else device.joystick=SDL_OpenJoystick(id);
        if(device.pad||device.joystick) device.id=id;
        break;
    }
}

void Desktop::closePad(unsigned slot) {
    auto& device=devices_[slot];
    if(device.pad) SDL_CloseGamepad(device.pad);
    if(device.joystick) SDL_CloseJoystick(device.joystick);
    device={};keys.pads[slot]={};
}

void Desktop::pollPads() {
    keys.padHeld=keys.padPressed=0;
    keys.controller=false;
    keys.stick=keys.throttle=keys.brake=0;
    for(unsigned i=0;i<devices_.size();++i) {
        const auto& d=devices_[i];
        if(!d.id) continue;
        const bool connected=d.pad?SDL_GamepadConnected(d.pad):SDL_JoystickConnected(d.joystick);
        if(!connected) {closePad(i);continue;}
        auto& previous=keys.pads[i];
        PadState current;
        current.connected=true;
        if(active) {
            if(d.pad) readPad(current,d.pad);
            else readJoystick(current,d.joystick);
        }
        for(int k=1;k<47;++k) {
            current.latched[k]=current.value[k]>(previous.latched[k]?.35f:.55f);
            current.pressed[k]=previous.connected&&current.latched[k]&&!previous.latched[k];
        }
        previous=current;
        if(!keys.controller) {
            keys.stick=current.value[38]-current.value[37];
            keys.throttle=current.value[d.pad?42:2];
            keys.brake=current.value[d.pad?41:3];
        }
        keys.controller=true;
        auto menuButton=[&](int code,unsigned flag) {
            if(current.value[code]>.55f) keys.padHeld|=flag;
            if(current.pressed[code]) keys.padPressed|=flag;
        };
        if(d.pad) for(int k=1;k<=10;++k) menuButton(k,padCodes[k]);
        else {
            menuButton(2,XINPUT_GAMEPAD_A);
            menuButton(3,XINPUT_GAMEPAD_B);
            menuButton(10,XINPUT_GAMEPAD_START);
        }
        for(int k=0;k<4;++k) {
            menuButton(33+k,arrows[k]);
            menuButton(37+(k+2)%4,arrows[k]);
        }
    }
}
} // namespace median
