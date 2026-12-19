#include "Controls.h"

#include <algorithm>
#include <cmath>
#include <ostream>

namespace median {
namespace {
constexpr int gas=0,brake=1,left=2,right=3,handbrake=4,camera=5,horn=6,lights=7,flash=8;

bool allowed(int device,int key) {
    if(device<0||device>9||key<=0) return false;
    if(device==1&&(key==VK_LBUTTON||key==VK_RBUTTON||key==VK_XBUTTON1||key==VK_XBUTTON2)) return true;
    if(device<2) {
        return (key>='A'&&key<='Z')||(key>='0'&&key<='9')||key==VK_SPACE||
            (key>=VK_PRIOR&&key<=VK_DOWN)||key==VK_INSERT||key==VK_DELETE||
            (key>=VK_NUMPAD0&&key<=VK_DIVIDE&&key!=VK_SEPARATOR)||
            (key>=VK_OEM_1&&key<=VK_OEM_3)||(key>=VK_OEM_4&&key<=VK_OEM_7)||
            key==VK_TAB||key==VK_RETURN||key==VK_BACK||key==VK_SHIFT||key==VK_CONTROL||
            (key>=VK_F1&&key<=VK_F12&&key!=VK_F11&&key!=VK_F2&&key!=VK_F10&&key!=VK_F4);
    }
    if(device<6) return (key<=10&&key!=8)||(key>=33&&key<=46);
    return (key<=32&&key!=10)||(key>=33&&key<=40);
}

float value(const Controls& c,int index,const Buttons& b) {
    if(index<0||index>8||c.device<0||c.device>9) return 0;
    const int key=c.binds[index];
    if(c.device<2) return key>0&&key<256&&b.down(key)?1.f:0.f;
    const auto& p=b.pads[c.device-2];
    return p.connected&&key>0&&key<47?p.value[key]:0.f;
}
bool pressed(const Controls& c,int index,const Buttons& b) {
    const int key=c.binds[index];
    if(c.device<2) return key>0&&key<256&&b.hit(key);
    if(c.device>9||key<=0||key>=47) return false;
    const auto& p=b.pads[c.device-2];
    return p.connected&&p.pressed[key];
}
} // namespace

Controls defaults(int slot,int device) {
    static constexpr std::array<int,9> keyboard[4]={
        {'W','S','A','D',VK_SPACE,'V','E','L','F'},
        {VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_INSERT,VK_DELETE,VK_END,VK_HOME,VK_NEXT},
        {'Y','H','G','J','B','N','U','I','T'},
        {VK_NUMPAD8,VK_NUMPAD5,VK_NUMPAD4,VK_NUMPAD6,VK_NUMPAD0,VK_NUMPAD1,VK_NUMPAD7,VK_NUMPAD9,VK_NUMPAD3}
    };
    Controls out{device,keyboard[std::clamp(slot,0,3)]};
    if(device==1) {out.binds[gas]=VK_LBUTTON;out.binds[brake]=VK_RBUTTON;}
    if(device>=2) out.binds={42,41,37,38,3,4,1,5,6};
    if(device>=6) out.binds={2,3,37,38,1,4,5,6,7};
    return out;
}

bool valid(const Controls& c) {
    for(int i=0;i<9;++i) {
        if(!allowed(c.device,c.binds[i])) return false;
        for(int j=0;j<i;++j) if(c.binds[j]==c.binds[i]) return false;
    }
    return true;
}
bool connected(int device,const Buttons& b) {
    return device>=0&&device<10&&(device<2||b.pads[device-2].connected);
}
bool conflict(const Controls& a,const Controls& b) {
    if(a.device>=2||b.device>=2) {
        // Desktop assigns exactly one slot per SDL instance, even for mapped pads.
        return a.device==b.device;
    }
    if(a.device==1&&b.device==1) return true;
    for(int key:a.binds) if(std::find(b.binds.begin(),b.binds.end(),key)!=b.binds.end()) return true;
    return false;
}

int captureBinding(int device,const Buttons& b) {
    if(!connected(device,b)) return 0;
    for(int key=1;key<(device<2?256:47);++key) {
        if(!allowed(device,key)) continue;
        if(device<2?b.hit(key):b.pads[device-2].pressed[key]) return key;
    }
    return 0;
}

const char* deviceName(int device) {
    constexpr const char* names[]{"Keyboard","Keys + mouse","Gamepad 1","Gamepad 2","Gamepad 3","Gamepad 4",
                                  "Joystick 1","Joystick 2","Joystick 3","Joystick 4"};
    return device>=0&&device<10?names[device]:"Unknown";
}
const char* actionName(int index) {
    constexpr const char* names[]{"Throttle","Brake","Steer left","Steer right","Handbrake",
                                   "Camera","Horn","Headlights","High beams"};
    return index>=0&&index<9?names[index]:"Unknown";
}
std::string bindingName(int device,int code) {
    if(!allowed(device,code)) return "-";
    if(device>=2) {
        if(code<=32) {
            constexpr const char* names[]{"","A","B","X","Y","LB","RB","Back","Start","LS","RS"};
            return device<6?names[code]:"Button "+std::to_string(code);
        }
        constexpr const char* axes[]{"Pad up","Pad down","Pad left","Pad right",
            "Stick left","Stick right","Stick up","Stick down","LT","RT",
            "R stick left","R stick right","R stick up","R stick down"};
        return axes[code-33];
    }
    if((code>='A'&&code<='Z')||(code>='0'&&code<='9')) return std::string(1,static_cast<char>(code));
    if(code>=VK_NUMPAD0&&code<=VK_NUMPAD9) return "Num "+std::to_string(code-VK_NUMPAD0);
    if(code>=VK_F1&&code<=VK_F12) return "F"+std::to_string(code-VK_F1+1);
    switch(code) {
    case VK_SPACE:return "Space";
    case VK_SHIFT:return "Shift";
    case VK_CONTROL:return "Ctrl";
    case VK_TAB:return "Tab";
    case VK_BACK:return "Backspace";
    case VK_RETURN:return "Enter";
    case VK_LEFT:return "Left";
    case VK_RIGHT:return "Right";
    case VK_UP:return "Up";
    case VK_DOWN:return "Down";
    case VK_DELETE:return "Delete";
    case VK_INSERT:return "Insert";
    case VK_HOME:return "Home";
    case VK_END:return "End";
    case VK_NEXT:return "Page down";
    case VK_PRIOR:return "Page up";
    case VK_MULTIPLY:return "Num *";
    case VK_ADD:return "Num +";
    case VK_DIVIDE:return "Num /";
    case VK_SUBTRACT:return "Num -";
    case VK_DECIMAL:return "Num .";
    case VK_LBUTTON:return "Mouse left";
    case VK_RBUTTON:return "Mouse right";
    case VK_XBUTTON1:return "Mouse 4";
    case VK_XBUTTON2:return "Mouse 5";
    default: {
        if(code>=VK_OEM_1&&code<=VK_OEM_3) return std::string(1,";=,-./~"[code-VK_OEM_1]);
        if(code>=VK_OEM_4&&code<=VK_OEM_7) return std::string(1,"[\\]'"[code-VK_OEM_4]);
        return "Key "+std::to_string(code);
    }
    }
}

bool actionHeld(const Controls& c,int i,const Buttons& b) {
    return value(c,i,b)>.1f;
}
bool actionPressed(const Controls& c,int i,const Buttons& b) {
    return i>=0&&i<9&&pressed(c,i,b);
}

Commands sample(const Controls& c,const Buttons& b,bool solo) {
    Commands out;
    auto& input=out.drive;
    input.throttle=value(c,gas,b);
    input.brake=value(c,brake,b);
    input.steer=value(c,right,b)-value(c,left,b);
    input.analog=c.device>=2&&(c.binds[right]>36||c.binds[left]>36);
    input.handbrake=actionHeld(c,handbrake,b);
    out.camera=pressed(c,camera,b);
    out.lights=pressed(c,lights,b);
    out.horn=actionHeld(c,horn,b)||pressed(c,horn,b);
    out.flash=actionHeld(c,flash,b)||pressed(c,flash,b);
    if(c.device==1&&b.down(VK_MBUTTON)&&!actionHeld(c,left,b)&&!actionHeld(c,right,b)) {
        input.steer=b.mouseSteer;
        input.analog=true;
    }
    if(solo&&c.device==0) {
        // Never let solo arrow aliases overlap a custom binding.
        if(c.binds==defaults(0).binds) {
            if(b.down(VK_UP)) input.throttle=1;
            if(b.down(VK_DOWN)) input.brake=1;
            input.steer=float(b.down('D')||b.down(VK_RIGHT))-float(b.down('A')||b.down(VK_LEFT));
        }
        for(int device=2;device<10;++device) {
            if(!connected(device,b)) continue;
            const Commands pad=sample(defaults(0,device),b);
            input.throttle=std::max(input.throttle,pad.drive.throttle);
            input.brake=std::max(input.brake,pad.drive.brake);
            if(!input.steer) {input.steer=pad.drive.steer;input.analog=true;}
            input.handbrake|=pad.drive.handbrake;
            out.camera|=pad.camera;
            out.lights|=pad.lights;
            out.horn|=pad.horn;
            out.flash|=pad.flash;
            break;
        }
    }
    return out;
}

bool verifyControls(std::ostream& report) {
    bool pass=true;
    auto check=[&](bool ok,const char* message) {
        pass&=ok;
        report<<(ok?"PASS ":"FAIL ")<<message<<'\n';
    };
    bool layouts=true;
    for(int i=0;i<4;++i) {
        for(int d=0;d<10;++d) layouts&=valid(defaults(i,d));
        for(int j=0;j<i;++j) layouts&=!conflict(defaults(i),defaults(j))&&!conflict(defaults(i,1),defaults(j));
    }
    check(layouts,"Four disjoint keyboard layouts, mouse and pad defaults");
    auto first=defaults(0),second=defaults(1);
    Buttons b;
    b.held['W']=b.held['A']=b.held['E']=b.held[VK_DOWN]=b.held[VK_RIGHT]=true;
    b.held['Y']=b.held['U']=b.held[VK_NUMPAD8]=b.held[VK_NUMPAD6]=true;
    b.pressed['V']=b.pressed[VK_HOME]=true;
    auto a=sample(first,b),s=sample(second,b),u=sample(defaults(2),b),n=sample(defaults(3),b);
    check(a.drive.throttle==1&&a.horn&&a.drive.steer==-1&&a.camera&&!a.lights&&
          !s.horn&&s.drive.brake==1&&s.drive.throttle==0&&s.drive.steer==1&&s.lights&&!s.camera&&
          u.drive.throttle==1&&u.drive.steer==0&&u.horn&&!n.horn&&n.drive.steer==1&&n.drive.throttle==1,
          "Simultaneous four-seat chord, independent horn, steering and camera edges");
    b={}; b.held['D']=b.held['W']=b.held['H']=true;first.binds[horn]='H';
    a=sample(first,b);
    check(a.horn&&a.drive.steer==1&&a.drive.throttle==1,"Remapped H horn preserves keyboard steering");
    first=defaults(0); b={}; b.held[VK_UP]=b.held[VK_LEFT]=true;
    check(sample(first,b,true).drive.steer==-1&&sample(first,b,true).drive.throttle==1&&
          sample(first,b).drive.throttle==0,"Solo arrows do not leak into co-op");
    b={}; b.held[VK_LBUTTON]=b.held[VK_MBUTTON]=true;b.mouseSteer=.68f;
    const auto mouse=sample(defaults(0,1),b);
    check(mouse.drive.steer==.68f&&mouse.drive.throttle==1&&mouse.drive.analog&&sample(first,b).drive.steer==0,
          "Mouse pedals and mouse steering are isolated");
    b={};
    for(int i=0;i<4;++i) {
        auto& p=b.pads[i]; p.connected=true;p.value[42]=.20f*(i+1);
        p.value[i%2?37:38]=.75f;p.pressed[4]=i==2;p.value[1]=i==3;
    }
    bool pads=true;
    for(int i=0;i<4;++i) {
        const auto cmd=sample(defaults(i,2+i),b);
        pads&=cmd.drive.throttle==.20f*(i+1)&&cmd.drive.steer==(i%2?-.75f:.75f)&&cmd.camera==(i==2)&&cmd.horn==(i==3);
    }
    check(pads&&!sample(first,b).drive.throttle&&sample(first,b,true).drive.throttle==.20f,
          "Four independent analog pads and solo automatic selection");
    b.pads[0].connected=false;
    check(!sample(defaults(0,2),b).drive.throttle&&captureBinding(4,b)==4&&captureBinding(3,b)==0,
          "Disconnected input clears and remap capture stays on assigned pad");
    b={};b.pads[4].connected=true;b.pads[4].value[2]=1;b.pads[4].value[37]=.8f;
    const auto joy=sample(defaults(1,6),b);
    check(joy.drive.steer==-.8f&&joy.drive.throttle==1&&!conflict(defaults(0,2),defaults(1,6))&&conflict(defaults(0,2),defaults(1,2))&&
          !conflict(defaults(0,6),defaults(1,7)),"Joystick axis and button, independent device slots, duplicate slot prevention");
    second.binds[1]='E';
    bool reject=conflict(first,second);
    second.binds[1]=second.binds[0];reject&=!valid(second);
    second.binds[1]=VK_ESCAPE;reject&=!valid(second);
    second.binds[1]=900;reject&=!valid(second);
    check(reject,"Key conflicts, duplicates, reserved and invalid keys rejected");
    return pass;
}
} // namespace median
