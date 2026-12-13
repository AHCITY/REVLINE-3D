#include "Desktop.h"

#include <windowsx.h>
#include <mmsystem.h>
#include <GL/gl.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <tuple>
#include <vector>

namespace median {

Desktop::~Desktop() {
    if(probe_) {
        SetEvent(stopProbe_);
        WaitForSingleObject(probe_,INFINITE);
        CloseHandle(probe_);
    }
    if(stopProbe_) CloseHandle(stopProbe_);
    restoreDesktop();
    if (gl_) {wglMakeCurrent(nullptr,nullptr); wglDeleteContext(gl_);}
    if (dc&&window) ReleaseDC(window,dc);
    if (window&&IsWindow(window)) DestroyWindow(window);
    if (input_) FreeLibrary(input_);
}

namespace {
MONITORINFOEXW monitorInfo(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize=sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info);
    return info;
}

std::vector<DEVMODEW> monitorModes(const wchar_t* device) {
    std::vector<DEVMODEW> modes;
    for(DWORD i=0;;++i) {
        DEVMODEW mode{};
        mode.dmSize=sizeof(mode);
        if(!EnumDisplaySettingsExW(device,i,&mode,0)) break;
        if(mode.dmBitsPerPel>=32 && mode.dmPelsWidth>=640 && mode.dmPelsHeight>=360
            && !(mode.dmDisplayFlags&DM_INTERLACED)) modes.push_back(mode);
    }
    return modes;
}
}

Resolution Desktop::desktopResolution() const {
    if(!exclusiveDevice_.empty())
        return {static_cast<int>(desktopMode_.dmPelsWidth),static_cast<int>(desktopMode_.dmPelsHeight)};
    const auto screen=monitorInfo(window).rcMonitor;
    return {static_cast<int>(screen.right-screen.left),static_cast<int>(screen.bottom-screen.top)};
}

std::vector<Resolution> Desktop::resolutions(DisplayMode mode) const {
    const auto monitor=monitorInfo(window);
    const Resolution native=desktopResolution();
    if(mode==DisplayMode::Borderless) return {native};
    std::vector<Resolution> sizes;
    for(const auto& setting : monitorModes(monitor.szDevice)) {
        const int w=static_cast<int>(setting.dmPelsWidth),h=static_cast<int>(setting.dmPelsHeight);
        if(mode==DisplayMode::Windowed&&(w>native.width||h>native.height)) continue;
        sizes.push_back({w,h});
    }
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
    if(hidden||GetSystemMetrics(SM_REMOTESESSION)) return false;
    // An isolated QA desktop must not switch the physical user's monitor.
    wchar_t name[128]{};
    if(!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,name,sizeof name,nullptr))
        return false;
    if(lstrcmpiW(name,L"Default")!=0) return false;
    const auto monitor=monitorInfo(window);
    DEVMODEW native{};
    native.dmSize=sizeof(native);
    if(!EnumDisplaySettingsExW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&native,0)) return false;
    native.dmFields=DM_BITSPERPEL|DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYFREQUENCY;
    return ChangeDisplaySettingsExW(monitor.szDevice,&native,nullptr,CDS_TEST,nullptr)==DISP_CHANGE_SUCCESSFUL;
}

void Desktop::restoreDesktop() {
    if(exclusiveApplied_) {
        if(ChangeDisplaySettingsExW(exclusiveDevice_.c_str(),&desktopMode_,nullptr,0,nullptr)!=DISP_CHANGE_SUCCESSFUL)
            ChangeDisplaySettingsExW(exclusiveDevice_.c_str(),nullptr,nullptr,0,nullptr);
        exclusiveApplied_=false;
    }
}

void Desktop::resumeExclusive() {
    if(exclusiveApplied_||exclusiveDevice_.empty()) return;
    exclusiveApplied_=ChangeDisplaySettingsExW(exclusiveDevice_.c_str(),&gameMode_,nullptr,
                                               CDS_FULLSCREEN,nullptr)==DISP_CHANGE_SUCCESSFUL;
    if(exclusiveApplied_) display(true,0,0);
}

bool Desktop::applyDisplay(const DisplayConfig& config) {
    if(hidden) {
        display(false,config.width,config.height);
        return true;
    }
    restoreDesktop();
    exclusiveDevice_.clear();
    if(config.mode!=DisplayMode::Exclusive) {
        display(config.mode==DisplayMode::Borderless,config.width,config.height);
        return true;
    }
    if(!exclusiveSupported()) return false;
    const auto monitor=monitorInfo(window);
    desktopMode_={};
    desktopMode_.dmSize=sizeof(desktopMode_);
    if(!EnumDisplaySettingsExW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&desktopMode_,0)) return false;
    int closest=100000;
    for(const auto& mode : monitorModes(monitor.szDevice)) {
        if(static_cast<int>(mode.dmPelsWidth)!=config.width||static_cast<int>(mode.dmPelsHeight)!=config.height) continue;
        const int delta=std::abs(static_cast<int>(mode.dmDisplayFrequency)-static_cast<int>(desktopMode_.dmDisplayFrequency));
        if(delta<closest) { gameMode_=mode; closest=delta; }
    }
    gameMode_.dmFields=DM_BITSPERPEL|DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYFREQUENCY;
    if(closest==100000||ChangeDisplaySettingsExW(monitor.szDevice,&gameMode_,nullptr,CDS_TEST,nullptr)!=DISP_CHANGE_SUCCESSFUL)
        return false;
    exclusiveDevice_=monitor.szDevice;
    resumeExclusive();
    if(!exclusiveApplied_) exclusiveDevice_.clear();
    return exclusiveApplied_;
}

bool Desktop::open(HINSTANCE instance,bool hiddenWindow,int w,int h) {
    using SetDpiContext=BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    SetDpiContext setDpi{};
    const auto address=GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetProcessDpiAwarenessContext");
    static_assert(sizeof(setDpi)==sizeof(address));
    std::memcpy(&setDpi,&address,sizeof setDpi);
    if(!setDpi||!setDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) SetProcessDPIAware();
    hidden=hiddenWindow;
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);
    wc.style=CS_OWNDC|CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc=receive;
    wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"RevlineGame";
    if(!RegisterClassExW(&wc)) return false;
    window=CreateWindowExW(0,wc.lpszClassName,L"Revline",WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT,CW_USEDEFAULT,w,h,nullptr,nullptr,instance,this);
    if(!window) return false;
    dc=GetDC(window);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize=sizeof(pfd);
    pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
    pfd.iPixelType=PFD_TYPE_RGBA;
    pfd.cColorBits=32; pfd.cDepthBits=24; pfd.cStencilBits=0;
    pfd.iLayerType=PFD_MAIN_PLANE;
    const int format=ChoosePixelFormat(dc,&pfd);
    if (!format||!SetPixelFormat(dc,format,&pfd)) return false;
    gl_=wglCreateContext(dc);
    if(!gl_||!wglMakeCurrent(dc,gl_)) return false;
    const auto swapProc=wglGetProcAddress("wglSwapIntervalEXT");
    if(reinterpret_cast<std::uintptr_t>(swapProc)>3&&
        reinterpret_cast<std::intptr_t>(swapProc)!=-1) {
        static_assert(sizeof(swap_)==sizeof(swapProc));
        std::memcpy(&swap_,&swapProc,sizeof swap_);
    }
    if (!hidden) {
        input_=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!input_) input_=LoadLibraryExW(L"xinput9_1_0.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(input_) {
            const FARPROC proc=GetProcAddress(input_,"XInputGetState");
            static_assert(sizeof(getPad_)==sizeof(proc));
            std::memcpy(&getPad_,&proc,sizeof getPad_);
        }
        stopProbe_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(stopProbe_) probe_=CreateThread(nullptr,0,probeThread,this,0,nullptr);
    }
    display(false,w,h);
    if(!hidden) {
        ShowWindow(window,SW_SHOW);
        SetForegroundWindow(window);
        visible=true;
    }
    return true;
}

void Desktop::display(bool fullscreen,int w,int h) {
    const DWORD style=(fullscreen||hidden) ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    SetWindowLongPtrW(window,GWL_STYLE,style|(IsWindowVisible(window)?WS_VISIBLE:0));
    if(hidden) {
        RECT outer{0,0,w,h};
        AdjustWindowRect(&outer,style,FALSE);
        SetWindowPos(window,nullptr,0,0,outer.right-outer.left,outer.bottom-outer.top,
                     SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    } else {
        MONITORINFO monitor{};
        monitor.cbSize=sizeof(monitor);
        GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY),&monitor);
        if(fullscreen) {
            const auto r=monitor.rcMonitor;
            SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        } else {
            RECT outer{0,0,w,h};
            AdjustWindowRect(&outer,style,FALSE);
            const auto r=monitor.rcWork;
            const int workW=r.right-r.left,workH=r.bottom-r.top;
            const int frameW=outer.right-outer.left-w,frameH=outer.bottom-outer.top-h;
            const double scale=std::max(.1,std::min({1.0,(workW-frameW)/static_cast<double>(w),
                (workH-frameH)/static_cast<double>(h)}));
            const int winW=static_cast<int>(w*scale)+frameW;
            const int winH=static_cast<int>(h*scale)+frameH;
            if (IsZoomed(window)) ShowWindow(window,SW_RESTORE);
            SetWindowPos(window,HWND_TOP,r.left+(workW-winW)/2,r.top+(workH-winH)/2,winW,winH,SWP_FRAMECHANGED);
        }
    }
    RECT client{};
    GetClientRect(window,&client);
    width=client.right; height=client.bottom;
}

bool Desktop::swapInterval(int interval) const { return swap_&&swap_(interval); }
void Desktop::present() const { SwapBuffers(dc); }

void Desktop::poll() {
    keys.pressed.fill(false);
    keys.typed.clear();
    keys.padPressed=0;
    keys.click=false;
    keys.mouseMoved=false;
    MSG message;
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
        if(message.message==WM_QUIT) alive=false;
        if(message.message==WM_KEYDOWN||message.message==WM_SYSKEYDOWN)
            TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if(!exclusiveDevice_.empty()) {
        if(active&&visible&&alive) resumeExclusive();
        else restoreDesktop();
    }
    const float dx=keys.mouseX*2.f/std::max(1,width)-1;
    keys.mouseSteer=std::copysign(std::clamp((std::abs(dx)-.04f)/.67f,0.f,1.f),dx);
    if(!hidden) pollPads();
}

namespace {
bool legacyInput(unsigned index,JOYINFOEX& data) {
    data.dwSize=sizeof(data);
    data.dwFlags=JOY_RETURNX|JOY_RETURNY|JOY_RETURNBUTTONS|JOY_RETURNPOV;
    data.dwPOV=JOY_POVCENTERED;
    return joyGetPosEx(index,&data)==JOYERR_NOERROR;
}

float axis(int signal,int deadZone,int limit) {
    const auto amount=std::clamp(float(std::abs(signal)-deadZone)/(limit-deadZone),0.f,1.f);
    return signal<0?-amount:amount;
}
void stickPair(PadState& p,int first,float x,float y) {
    p.value[first]=std::max(0.f,-x);
    p.value[first+1]=std::max(0.f,x);
    p.value[first+2]=std::max(0.f,y);
    p.value[first+3]=std::max(0.f,-y);
}
constexpr unsigned padCodes[]={0,XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_B,XINPUT_GAMEPAD_X,
    XINPUT_GAMEPAD_Y,XINPUT_GAMEPAD_LEFT_SHOULDER,XINPUT_GAMEPAD_RIGHT_SHOULDER,
    XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_START,XINPUT_GAMEPAD_LEFT_THUMB,XINPUT_GAMEPAD_RIGHT_THUMB};
constexpr unsigned arrows[]={XINPUT_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_DOWN,
                             XINPUT_GAMEPAD_DPAD_LEFT,XINPUT_GAMEPAD_DPAD_RIGHT};
void readPad(PadState& p,const XINPUT_GAMEPAD& source) {
    for(int i=1;i<=10;++i) p.value[i]=bool(source.wButtons&padCodes[i]);
    for(int i=0;i<4;++i) p.value[i+33]=bool(source.wButtons&arrows[i]);
    stickPair(p,37,axis(source.sThumbLX,3800,32767),axis(source.sThumbLY,3800,32767));
    stickPair(p,43,axis(source.sThumbRX,5200,32767),axis(source.sThumbRY,5200,32767));
    p.value[41]=axis(source.bLeftTrigger,18,255);
    p.value[42]=axis(source.bRightTrigger,18,255);
}
void readLegacy(PadState& p,const JOYINFOEX& j) {
    for(int i=0;i<32;++i) p.value[i+1]=bool(j.dwButtons&(1u<<i));
    if(j.dwPOV!=JOY_POVCENTERED&&j.dwPOV<36000) {
        const int dir=((j.dwPOV+2250)/4500)%8;
        p.value[33]=dir<=1||dir==7;
        p.value[34]=dir>=3&&dir<=5;
        p.value[35]=dir>=5;
        p.value[36]=dir>=1&&dir<=3;
    }
    stickPair(p,37,axis(int(j.dwXpos)-32768,4600,32767),axis(32768-int(j.dwYpos),4600,32767));
}
} // namespace

DWORD WINAPI Desktop::probeThread(void* context) {
    auto& desktop=*static_cast<Desktop*>(context);
    do {
        desktop.probeMissing();
    } while(WaitForSingleObject(desktop.stopProbe_,950)==WAIT_TIMEOUT);
    return 0;
}
void Desktop::probeMissing() {
    const unsigned missing=(~presentPads_.load())&255u;
    const auto legacyCount=joyGetNumDevs();
    for(unsigned i=0;i<4;++i) {
        XINPUT_STATE state{};
        if((missing&(1u<<i))&&getPad_&&getPad_(i,&state)==ERROR_SUCCESS)
            presentPads_.fetch_or(1u<<i);
        JOYINFOEX joy{};
        if((missing&(16u<<i))&&i<legacyCount&&legacyInput(i,joy))
            presentPads_.fetch_or(16u<<i);
    }
}

void Desktop::pollPads() {
    if(!probe_&&GetTickCount64()>=nextProbe_) {
        probeMissing();
        nextProbe_=GetTickCount64()+1200;
    }
    const unsigned mask=presentPads_.load();
    keys.padHeld=keys.padPressed=0;
    keys.controller=false;
    keys.stick=keys.throttle=keys.brake=0;
    for(unsigned i=0;i<keys.pads.size();++i) {
        auto& previous=keys.pads[i];
        if(!(mask&(1u<<i))) {
            if(previous.connected) previous={};
            continue;
        }
        PadState current;
        if(i<4) {
            XINPUT_STATE state{};
            current.connected=getPad_&&getPad_(i,&state)==ERROR_SUCCESS;
            if(current.connected&&active) readPad(current,state.Gamepad);
        } else {
            JOYINFOEX state{};
            current.connected=legacyInput(i-4,state);
            if(current.connected&&active) readLegacy(current,state);
        }
        if(!current.connected) {
            presentPads_.fetch_and(~(1u<<i));
            previous={};
            continue;
        }
        // Keep axis noise near the activation point from repeating menu moves or toggles.
        for(int k=1;k<47;++k) {
            current.latched[k]=current.value[k]>(previous.latched[k]?.35f:.55f);
            current.pressed[k]=previous.connected&&current.latched[k]&&!previous.latched[k];
        }
        previous=current;
        if(!keys.controller) {
            keys.stick=current.value[38]-current.value[37];
            keys.throttle=current.value[i<4?42:2];
            keys.brake=current.value[i<4?41:3];
        }
        keys.controller=true;
        // Windows often exposes Xbox pads twice. Aggregate one API for menus only.
        if(i>=4&&(mask&15u)) continue;
        auto menuButton=[&](int code,unsigned flag) {
            if(current.value[code]>.55f) keys.padHeld|=flag;
            if(current.pressed[code]) keys.padPressed|=flag;
        };
        if(i<4) for(int k=1;k<=10;++k) menuButton(k,padCodes[k]);
        else {
            menuButton(2,XINPUT_GAMEPAD_A);
            menuButton(3,XINPUT_GAMEPAD_B);
            menuButton(10,XINPUT_GAMEPAD_START);
        }
        for(int k=0;k<4;++k) {
            menuButton(33+k,arrows[k]);
            menuButton(37+(k+2)%4,arrows[k]); // left stick as a menu fallback for pads without a hat
        }
    }
}

void Desktop::releaseMouse() {
    for(int key:{VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2}) keys.held[key]=false;
    if(GetCapture()==window) ReleaseCapture();
}

LRESULT CALLBACK Desktop::receive(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE) {
        const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lp);
        auto* self=static_cast<Desktop*>(create->lpCreateParams);
        self->window=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
    }
    auto* self=reinterpret_cast<Desktop*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    return self?self->event(msg,wp,lp):DefWindowProcW(hwnd,msg,wp,lp);
}

LRESULT Desktop::event(UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_CLOSE:
        alive=false;
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_SIZE:
        width=LOWORD(lp); height=HIWORD(lp); visible=wp!=SIZE_MINIMIZED&&!hidden;
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DPICHANGED:
        if(!hidden&&(GetWindowLongPtrW(window,GWL_STYLE)&WS_OVERLAPPEDWINDOW)) {
            const RECT& r=*reinterpret_cast<RECT*>(lp);
            SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto* minimum=reinterpret_cast<MINMAXINFO*>(lp);
        minimum->ptMinTrackSize.x=660; minimum->ptMinTrackSize.y=412;
        return 0;
    }
    case WM_ACTIVATEAPP:
        active=wp!=0;
        if(!active) {releaseMouse();keys={};}
        return 0;
    case WM_KILLFOCUS: releaseMouse(); keys={}; break;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE: releaseMouse(); break;
    case WM_CHAR:
        if(wp>=32&&wp<=126&&keys.typed.size()<64) keys.typed.push_back(static_cast<char>(wp));
        return 0;
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        // Distinguish keypad navigation from the dedicated arrows even with Num Lock off.
        const int scan=(lp>>16)&255;
        if(!(lp&(1<<24))&&scan>=0x47&&scan<=0x53) {
            constexpr int numeric[]{VK_NUMPAD7,VK_NUMPAD8,VK_NUMPAD9,VK_SUBTRACT,
                VK_NUMPAD4,VK_NUMPAD5,VK_NUMPAD6,VK_ADD,VK_NUMPAD1,VK_NUMPAD2,VK_NUMPAD3,
                VK_NUMPAD0,VK_DECIMAL};
            wp=numeric[scan-0x47];
        }
        if(wp<keys.held.size()) {
            const bool down=msg==WM_KEYDOWN;
            if(down&&!keys.held[wp]) keys.pressed[wp]=true;
            keys.held[wp]=down;
        }
        if(msg==WM_SYSKEYUP) break;
        return 0;
    }
    case WM_MOUSEMOVE: {
        const int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
        if(x!=keys.mouseX||y!=keys.mouseY) keys.mouseMoved=true;
        keys.mouseX=x; keys.mouseY=y;
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONUP:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP:
    case WM_MBUTTONDOWN: case WM_MBUTTONUP:
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: {
        const bool xbutton=msg==WM_XBUTTONDOWN||msg==WM_XBUTTONUP;
        const int index=xbutton?(GET_XBUTTON_WPARAM(wp)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2):
            msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP?VK_LBUTTON:
            msg==WM_RBUTTONDOWN||msg==WM_RBUTTONUP?VK_RBUTTON:VK_MBUTTON;
        const bool down=msg==WM_LBUTTONDOWN||msg==WM_RBUTTONDOWN||msg==WM_MBUTTONDOWN||msg==WM_XBUTTONDOWN;
        if(down&&!keys.held[index]) keys.pressed[index]=true;
        keys.held[index]=down;
        if(down&&!hidden) SetCapture(window);
        if(!down&&!keys.held[VK_LBUTTON]&&!keys.held[VK_RBUTTON]&&!keys.held[VK_MBUTTON]&&
           !keys.held[VK_XBUTTON1]&&!keys.held[VK_XBUTTON2]&&GetCapture()==window) ReleaseCapture();
        keys.mouseX=GET_X_LPARAM(lp);
        keys.mouseY=GET_Y_LPARAM(lp);
        // Later motion in this poll must never redirect a click to another row.
        if(msg==WM_LBUTTONDOWN&&!keys.click) {
            keys.clickX=keys.mouseX; keys.clickY=keys.mouseY;
            keys.click=true;
        }
        return xbutton?TRUE:0;
    }
    default: break;
    }
    return DefWindowProcW(window,msg,wp,lp);
}

bool Desktop::capture(const std::filesystem::path& path) const {
    if(!width||!height) return false;
    const std::size_t stride=(static_cast<std::size_t>(width)*3+3)&~std::size_t(3);
    std::vector<unsigned char> pixels(stride*height);
    glPixelStorei(GL_PACK_ALIGNMENT,4);
    constexpr GLenum bgr=0x80E0;
    glReadBuffer(GL_BACK);
    glReadPixels(0,0,width,height,bgr,GL_UNSIGNED_BYTE,pixels.data());
    if(glGetError()!=GL_NO_ERROR) return false;
    BITMAPFILEHEADER head{};
    head.bfType=0x4d42;
    head.bfOffBits=sizeof(head)+sizeof(BITMAPINFOHEADER);
    head.bfSize=head.bfOffBits+static_cast<DWORD>(pixels.size());
    BITMAPINFOHEADER info{};
    info.biSize=sizeof(info); info.biWidth=width; info.biHeight=height;
    info.biPlanes=1; info.biBitCount=24; info.biSizeImage=static_cast<DWORD>(pixels.size());
    std::ofstream file(path,std::ios::binary);
    file.write(reinterpret_cast<const char*>(&head),sizeof(head));
    file.write(reinterpret_cast<const char*>(&info),sizeof(info));
    file.write(reinterpret_cast<const char*>(pixels.data()),static_cast<std::streamsize>(pixels.size()));
    return static_cast<bool>(file);
}

std::filesystem::path localProfile() {
    const DWORD needed=GetEnvironmentVariableW(L"LOCALAPPDATA",nullptr,0);
    if(needed>1) {
        std::wstring path(needed,L'\0');
        const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),needed);
        if(size&&size<needed) {
            path.resize(size);
            return std::filesystem::path(path)/L"Revline"/L"profile.txt";
        }
    }
    return std::filesystem::path(L"profile.txt");
}

} // namespace median

