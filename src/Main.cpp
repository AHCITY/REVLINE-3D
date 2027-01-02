#include "Desktop.h"
#include "ModDiagnostic.h"
#include "Room.h"
#include "Crew.h"
#include "Interface.h"
#include "Perf.h"
#include "Profile.h"
#include "Simulation.h"
#include "Sound.h"
#include "Vehicles.h"
#include "World.h"

#include "Paths.h"
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <limits>

namespace median {
namespace {
using Clock=std::chrono::steady_clock;
struct Award {const char* title;const char* goal;};
constexpr Award awards[]={
    {"Finding Rhythm","Chain 3 overtakes"},
    {"Slipstream","Chain 8 overtakes"},
    {"Thread the Needle","Chain 15 overtakes"},
    {"Unbroken","Chain 25 overtakes"},
    {"Close Call","Make 3 close passes in one run"},
    {"Inches Apart","Make 12 close passes in one run"},
    {"Precision Driver","Make 30 close passes in one run"},
    {"On the Edge","Make 2 razor passes in one run"},
    {"Scalpel","Make 8 razor passes in one run"},
    {"Moving Up","Pass 15 cars in one run"},
    {"Clear Ahead","Pass 50 cars in one run"},
    {"Centurion","Pass 100 cars in one run"},
    {"Clean Start","Drive 2 km without an impact"},
    {"Untouched","Drive 8 km without an impact"},
    {"Long Haul","Drive 15 km in one run"},
    {"Five Figures","Score 10,000 in one run"},
    {"Personal Summit","Score 50,000 in one run"},
    {"Against the Clock","Finish Rush with 10 passes"},
    {"Perfect Rush","Finish Rush clean with 20 passes"},
    {"Rush Hour","Pass 25 cars clean in dense traffic"}
};
unsigned earnedAwards(const Sim& s){
    if(s.mode==Mode::Practice)return 0;
    const bool clean=s.impacts==0, rush=s.mode==Mode::Rush&&!content.timed.custom()&&s.finished&&!s.crashed&&s.elapsed>=89.9f;
    const bool hit[]={s.bestCombo>=3,s.bestCombo>=8,s.bestCombo>=15,s.bestCombo>=25,
        s.closePasses>=3,s.closePasses>=12,s.closePasses>=30,s.razorPasses>=2,s.razorPasses>=8,
        s.passes>=15,s.passes>=50,s.passes>=100,clean&&s.player.s>=2000,clean&&s.player.s>=8000,
        s.player.s>=15000,s.score>=10000,s.score>=50000,rush&&s.passes>=10,
        rush&&clean&&s.passes>=20,s.traffic==2&&clean&&s.passes>=25};
    static_assert(std::size(hit)==std::size(awards));
    unsigned result=0;
    for(unsigned i=0;i<std::size(hit);++i)if(hit[i])result|=1u<<i;
    return result;
}

// Main-thread events only. Never write per-frame state, invite codes or packets.
std::filesystem::path diagnosticsRoot;
void diagnose(const char* event,const std::string& detail) noexcept {
    try {
        namespace fs=std::filesystem;
        if(diagnosticsRoot.empty())return;
        auto file=diagnosticsRoot/"events.log";
        if(isLink(file))return;
        std::error_code ec;
        auto length=fs::file_size(file,ec);
        if(!ec&&(!fs::is_regular_file(file)||fs::hard_link_count(file)!=1))return;
        auto message=detail.substr(0,500);
        for(auto& c:message)if(static_cast<unsigned char>(c)<32)c=' ';
        std::ofstream out(file,(!ec&&length>=262144)?std::ios::trunc:std::ios::app);
        if(!(out<<std::time(nullptr)<<'\t'<<event<<'\t'<<message<<'\n'))SDL_Log("Cannot write diagnostics.");
    }catch(...){SDL_Log("Cannot record event %s",event);}
}

constexpr std::uint32_t rushSeed=0xB46A0C63u;
constexpr std::uint32_t verificationSeed=2174336076u;
const char* trafficName(int v){return v==0?"Light":v==2?"Dense":"Medium";}
const char* yesNo(bool value) { return value ? "On" : "Off"; }
const char* displayTitle(DisplayMode mode) {
    if(mode==DisplayMode::Borderless) return "Borderless Fullscreen";
    if(mode==DisplayMode::Exclusive) return "Exclusive Fullscreen";
    return "Windowed";
}
std::string resolutionTitle(Resolution size) {
    return std::to_string(size.width)+" x "+std::to_string(size.height);
}
float mix(float a,float b,float t) {return a+(b-a)*t;}
int cycle(int value,int step,int n) {return (value+step+n)%n;}
std::uint32_t newSeed() {
    auto ticks=static_cast<std::uint64_t>(Clock::now().time_since_epoch().count());
    ticks=(ticks^(ticks>>30))*0xbf58476d1ce4e5b9ULL;
    ticks=(ticks^(ticks>>27))*0x94d049bb133111ebULL;
    return static_cast<std::uint32_t>(ticks^(ticks>>31));
}

class Game {
public:
    explicit Game(std::filesystem::path path) :
        crewPath_(path.parent_path()/((path.filename()==L"modded-profile.txt"||path.filename().u8string().rfind("managed-",0)==0)?L"modded-crew.txt":L"crew.txt")),
        profile_(std::move(path)) {}
    bool open(bool hidden);
    void loop();
    bool preview(const std::filesystem::path& path,bool thumbnail,const std::string& target);
    bool showcase(const std::filesystem::path& path);
    bool verifyGarage(const std::filesystem::path& path);
    bool verify(const std::filesystem::path& directory,std::ostream& report,bool profileOnly,bool smoke);

private:
    void go(Screen screen);
    void start(Mode mode,std::uint32_t seed);
    void finish();
    void update(const Buttons& buttons,double dt);
    void render(float dt);
    void frame(const RoadView& view,bool benchmark=false);
    void settings(int row,int change);
    void displayChoice(int row,int direction);
    void previewDisplay(DisplayConfig config);
    void confirmDisplay(bool keep);
    void tickDisplayConfirmation();
    void persist() { saveError_=!profile_.save(); }
    void audio();
    void back();
    void activate(int direction=1);
    MenuView menu() const;
    RunView run() const;
    void recordFrame(double elapsed);
    void shutdown();

    struct SeatState {
        BodyMotion motion{};
        Indicator indicator{};
        Player previous{};
        float flash{},horn{},eventAge{99},cameraAge{99};
        int lights{-1},watch{-1},camera{};
        bool braking{},armed{};
    };
    std::filesystem::path crewPath_;
    Crew crew_,savedCrew_;
    Room net_;
    std::vector<ModIssue> modIssues_;
    int modPage_{};
    bool networkDrive_{},web_{},private_{};
    int netPage_{},netEdit_{},channel_{1};
    uint32_t driveRound_{};
    Identity driver_;
    std::string invite_;
    void networkMenu(MenuView&) const;
    void networkAction(int);
    void networkBack();
    void networkText(const Buttons&);
    void networkTick(const Buttons&,double);
    void setupNetworkDrive();
    void endNetworkDrive();
    void connectRoom(bool,uint64_t,std::string);
    void signalInput(const Buttons&,Indicator&) const;
    PassGrade teamGrade_{};
    Team team_;
    std::array<SeatState,4> state_{};
    std::array<CarModel,4> models_{};
    std::vector<Car> visibleTraffic_;
    std::array<Car,4> peers_{};
    bool showroom_{};
    bool smoke_{};
    bool coop_{},editingName_{},capture_{},testing_{};
    int seat_{-1},controlAction_{};
    float startTime_{};
    std::string typed_,warning_,startupNotice_;
    void saveCrew() {saveError_=!crew_.save(crewPath_);}
    Controls& mapping() {return seat_<0?crew_.solo:crew_.seats[seat_].input;}
    void prepVehicles();
    void beginTeam(bool retry=false);
    void updateTeam(const Buttons& b,double dt);
    void renderTeam(float dt);
    void finishTeam();
    void toLobby();
    void crewMenu(MenuView& view) const;
    void chooseCrew(int direction);
    void captureInput(const Buttons& b);
    void tune(DriveInput& d) const;
    int teamScore() const;
    bool verifyTeam(const std::filesystem::path&,std::ostream&);
    Desktop desktop_;
    Interface ui_;
    Profile profile_;
    unsigned pendingAwards_{};
    float awardAge_{};
    Vehicles vehicles_;
    WorldRenderer world_;
    Sim sim_;
    Sound sound_;
    Player previous_;
    Screen screen_{Screen::Home}, settingsFrom_{Screen::Home};
    Screen confirmFrom_{Screen::Display};
    int confirmFromFocus_{};
    DisplayConfig proposedDisplay_;
    WindowPlacement previousPlacement_{};
    Clock::time_point displayDeadline_{};
    std::string displayNotice_;
    bool exclusiveAvailable_{};
    bool vsync_{};
    Mode recordMode_{Mode::Flow};
    int focus_{};
    BodyMotion motion_{};
    Indicator soloIndicator_{};
    int lightOverride_{-1}; // Automatic at dusk until the first manual toggle.
    float flashTime_{}, hornTime_{};
    bool beams(float night) const { return flashTime_>0 || (lightOverride_<0 ? night>.32f : lightOverride_!=0); }
    // Session choices never own the mounted solo inventory. Meshes are shared.
    int garageIndex_{};
    std::string studioPage_="main";
    float studioClock_=0,turntable_=0;
    Content::MenuState studioState_;
    int studioHover_=-1,studioDown_=-1;
    float pressLeft_=0;
    int swatch_=-1;
    std::string finishName()const{
        return swatch_<0?std::string(paintName(profile_.settings.paint)):content.palette.at(swatch_).name;
    }
    // Garage idle cinematic.
    float idleTime_=0,idleBlend_=0,idleClock_=0;
    bool studioIdle_=false;
    bool studioEvent(const std::string& event){
        studioState_.dispatch(content,event);
        if(studioState_.destination.empty())return false;
        studioPage_=studioState_.destination;
        studioClock_=0;
        focus_=0;
        studioHover_=studioDown_=-1;
        return true;
    }
    int idleMouseX_=-1,idleMouseY_=-1;
    bool studioActivity(const Buttons& b);
    void restoreGarage(bool rendererReady);
    bool hornArmed_{};
    bool personalBest_{}, saveError_{}, haveRun_{}, committed_{}, controller_{}, braking_{};
    bool crashTransition_{};
    unsigned lastEvent_{}, uiEvent_{}, audioEvent_{};
    int settingsPage_=-1,gearBind_=-1,pendingShift_=0;
    void gearbox(DriveInput& input,const Buttons& b){
        auto& s=profile_.settings;
        if(!s.manual){pendingShift_=0;return;}
        input.manual=true;input.clutch=b.down(s.gears[2]);
        if(!input.clutch)pendingShift_=0;
        else if(b.hit(s.gears[0])||b.hit(s.gears[1]))
            pendingShift_=int(b.hit(s.gears[0]))-int(b.hit(s.gears[1]));
        input.shift=pendingShift_;
    }
    std::vector<int> modSettings()const{
        std::vector<int> slots;
        for(int i=0;i<int(content.elements.size());++i){
            const auto& e=content.elements[i];
            if(e.fieldSlot==i&&(e.kind=="toggle"||e.kind=="slider"))slots.push_back(i);
        }
        return slots;
    }
    float yawGoal_{},pitchGoal_{},orbitYaw_{},orbitPitch_{},orbitDx_{},orbitDy_{};
    Uint64 lastOrbitMove_{};
    void advanceOrbit(float x,float y,float dt,Uint64 now){
        // Integrate slow deliberate motion but ignore one-count sensor chatter.
        orbitDx_+=x;orbitDy_+=y;
        if(std::hypot(orbitDx_,orbitDy_)>=2.f){
            yawGoal_=std::remainder(yawGoal_+orbitDx_*.004f,6.2831853f);
            pitchGoal_=std::clamp(pitchGoal_+orbitDy_*.003f,-.35f,.58f);
            orbitDx_=orbitDy_=0;lastOrbitMove_=now;
        }
        bool returning=profile_.settings.orbitCenter&&now-lastOrbitMove_>=5000;
        if(returning)yawGoal_=pitchGoal_=0;
        float gain=1-std::exp(-dt*(returning?5.f:8.f));
        orbitYaw_=std::remainder(orbitYaw_+gain*std::remainder(yawGoal_-orbitYaw_,6.2831853f),6.2831853f);
        orbitPitch_+=gain*(pitchGoal_-orbitPitch_);
        if(returning&&std::abs(orbitYaw_)+std::abs(orbitPitch_)<.001f)orbitYaw_=orbitPitch_=0;
    }
    void cameraSettings(RoadView& v,bool primary){
        v.offsetX=profile_.settings.cameraX*.01f;
        v.offsetY=profile_.settings.cameraY*.01f;
        if(primary){v.orbitYaw=orbitYaw_;v.orbitPitch=orbitPitch_;}
    }
    void orbitInput(float dt){
        bool orbit=(coop_?state_[0].camera:profile_.settings.camera)==4;
        bool capture=orbit&&!ui_.popup&&desktop_.active&&desktop_.visible&&screen_==Screen::Driving;
        bool current=SDL_GetWindowRelativeMouseMode(desktop_.window);
        if(current!=capture){
            if(!SDL_SetWindowRelativeMouseMode(desktop_.window,capture))return;
            lastOrbitMove_=SDL_GetTicks();orbitDx_=orbitDy_=0;
            SDL_GetRelativeMouseState(nullptr,nullptr);
        }
        if(!orbit||!haveRun_)yawGoal_=pitchGoal_=orbitYaw_=orbitPitch_=orbitDx_=orbitDy_=0;
        if(!capture)return;
        float x=0,y=0;
        SDL_GetRelativeMouseState(&x,&y);
        advanceOrbit(x,y,dt,SDL_GetTicks());
    }
    float eventAge_{1000},cameraAge_{1000},fps_{},p95_{};
    double accumulator_{},demoS_{176.0},sumFrame_{};
    std::array<double,180> timings_{};
    std::size_t timingCount_{},timingNext_{};
};

bool Game::open(bool hidden) {
    if(hidden)profile_.load();
    else {
        startupNotice_=profile_.loadOrRecover();
        if(!startupNotice_.empty())diagnose("profile",startupNotice_);
    }
    auto& config=profile_.settings.display;
    if(!desktop_.open(hidden,1280,720,profile_.settings.quality==3)) return false;
    if(!ui_.init()) { ui_.release(); SDL_SetError("Cannot load interface fonts or textures. Check the assets folder.");return false; }
    crew_.load(crewPath_,profile_.settings.paint,profile_.settings.camera);
    restoreGarage(false);
    vehicles_.init(world_);
    driver_.paint=profile_.settings.paint;
    driver_.name=crew_.seats[0].name;
    if(hidden) {crew_.solo=defaults(0);}
    visibleTraffic_.reserve(185);
    exclusiveAvailable_=desktop_.exclusiveSupported();
    if(!hidden) {
        if(!desktop_.applyDisplay(config)) {
            config.mode=DisplayMode::Windowed;
            diagnose("display.fallback",SDL_GetError());
            if(!desktop_.applyDisplay(config))return false;
            if(startupNotice_.empty())startupNotice_="Display mode unavailable. Switched to windowed mode.";
        }
        vsync_=desktop_.swapInterval(1);
        if(!sound_.init()){
            diagnose("audio.unavailable",SDL_GetError());
            if(startupNotice_.empty())startupNotice_="Sound unavailable. Check the playback device and restart.";
        }
        diagnose("garage.ready",std::to_string(crew_.roster.size())+" cars, "+std::to_string(content.packages.size())+" packages");
    } else desktop_.swapInterval(0);
    return true;
}
void Game::shutdown() {
    net_.close();
    sound_.shutdown();
    vehicles_.release();
    world_.release();
    ui_.release();
}
void Game::restoreGarage(bool rendererReady) {
    if(crew_.roster.empty())return;
    garageIndex_=0;
    for(size_t i=1;i<crew_.roster.size();++i)
        if(crew_.roster[i].id==profile_.settings.model)garageIndex_=int(i);
    const auto& model=crew_.roster[garageIndex_].model;
    bool changed=content.player.body!=model.body;
    content.player=model;
    if(rendererReady){
        vehicles_.useCar(-1);
        if(changed||!vehicles_.playerReady())vehicles_.selectPlayer();
    }
}
void Game::go(Screen screen) {
    studioHover_=studioDown_=-1;
    if(screen==Screen::Garage){
        studioPage_="main";studioClock_=turntable_=0;
        idleBlend_=idleTime_=idleClock_=0;
        studioIdle_=false;
        studioState_={};studioEvent("open");
    }
    if(screen==Screen::Home)studioClock_=0;
    if(screen==Screen::Home||screen==Screen::Garage)restoreGarage(true);
    screen_=screen;
    capture_=editingName_=testing_=false;
    warning_.clear();
    focus_=0;
}
void Game::displayChoice(int row,int direction) {
    auto& c=proposedDisplay_;
    if(row==0)
        c.mode=static_cast<DisplayMode>(cycle(static_cast<int>(c.mode),direction,exclusiveAvailable_?3:2));
    if(row>1||c.mode==DisplayMode::Borderless) return;
    const auto sizes=desktop_.resolutions(c.mode);
    if(sizes.empty()) return;
    auto nearest=sizes.begin();
    int closest=std::numeric_limits<int>::max();
    for(auto i=sizes.begin();i!=sizes.end();++i) {
        const int distance=std::abs(i->width-c.width)+std::abs(i->height-c.height);
        if(distance<closest) { nearest=i; closest=distance; }
    }
    const auto target=sizes[cycle(static_cast<int>(nearest-sizes.begin()),row==0?0:direction,
                                  static_cast<int>(sizes.size()))];
    c.width=target.width; c.height=target.height;
}
void Game::previewDisplay(DisplayConfig config) {
    const auto prior=profile_.settings.display;
    if(config.mode==prior.mode&&(config.mode==DisplayMode::Borderless||
       (config.width==prior.width&&config.height==prior.height))) return;
    previousPlacement_={};
    if(!desktop_.hidden&&prior.mode==DisplayMode::Windowed) {
        previousPlacement_=desktop_.placement();
    }
    if(!desktop_.applyDisplay(config)) {
        desktop_.applyDisplay(prior);
        desktop_.restorePlacement(previousPlacement_);
        displayNotice_="That mode could not be applied.";
        return;
    }
    if(!desktop_.hidden) vsync_=desktop_.swapInterval(1);
    proposedDisplay_=config;
    displayNotice_.clear();
    confirmFrom_=screen_;
    confirmFromFocus_=focus_;
    displayDeadline_=Clock::now()+std::chrono::seconds(10);
    go(Screen::ConfirmDisplay);
    focus_=1;
    accumulator_=0;
}
void Game::confirmDisplay(bool keep) {
    if(keep) {
        profile_.settings.display=proposedDisplay_;
        persist();
    } else {
        auto& prior=profile_.settings.display;
        if(!desktop_.applyDisplay(prior)) {
            prior.mode=DisplayMode::Windowed;
            desktop_.applyDisplay(prior);
            persist();
        }
        desktop_.restorePlacement(previousPlacement_);
        if(!desktop_.hidden) vsync_=desktop_.swapInterval(1);
        proposedDisplay_=prior;
    }
    go(confirmFrom_);
    focus_=confirmFromFocus_;
}
void Game::tickDisplayConfirmation() {
    if(screen_==Screen::ConfirmDisplay&&Clock::now()>=displayDeadline_)
        confirmDisplay(false);
}
void Game::start(Mode mode,std::uint32_t seed) {
    if(!connected(crew_.solo.device,desktop_.keys)) {
        warning_="Controller disconnected. Select another device in Controls.";return;
    }
    coop_=false;
    sim_.handling(profile_.settings.classicHandling,profile_.settings.weather,profile_.settings.difficulty);
    sim_.traffic=profile_.settings.traffic;
    sim_.start(mode,seed);
    previous_=sim_.player;
    world_.resetCamera();
    go(Screen::Driving);
    haveRun_=true;
    committed_=false;
    personalBest_=false;
    braking_=false;
    motion_={};soloIndicator_={};
    lightOverride_=-1;
    flashTime_=hornTime_=0;
    hornArmed_=false;
    lastEvent_=0;
    eventAge_=1000;
    cameraAge_=1000;
    accumulator_=0;
}
void Game::finish() {
    if(!haveRun_||committed_) return;
    committed_=true;
    personalBest_=profile_.add(sim_.mode,{sim_.score,sim_.bestCombo,sim_.closePasses,
                                           static_cast<int>(std::ceil(sim_.elapsed)),sim_.player.s,sim_.seed});
    if(sim_.mode!=Mode::Practice&&sim_.score>0) persist();
    go(Screen::Results);
}

RunView Game::run() const {
    RunView r;
    r.player=&sim_.player;
    r.mode=sim_.mode;
    r.event=sim_.event;
    r.score=sim_.score; r.best=profile_.best(sim_.mode); r.combo=sim_.combo; r.bestCombo=sim_.bestCombo;
    r.passes=sim_.passes; r.closePasses=sim_.closePasses; r.razorPasses=sim_.razorPasses;
    r.multiplier=sim_.multiplier(); r.comboTime=sim_.comboTime; r.elapsed=sim_.elapsed;
    r.remaining=sim_.remaining(); r.density=sim_.density;
    r.eventAge=eventAge_; r.cameraAge=cameraAge_;
    r.fps=fps_; r.p95=p95_;
    r.camera=profile_.settings.camera;
    r.classicHud=profile_.settings.classicHud;
    r.lights=beams(world_.night());
    r.high=flashTime_>0;
    r.weather=profile_.settings.weather; r.showFps=profile_.settings.fps;
    r.saveError=saveError_; r.controller=controller_;
    r.district=districtName(haveRun_?sim_.player.s:demoS_);
    return r;
}
MenuView Game::menu() const {
    MenuView view;
    view.screen=screen_;
    view.focus=focus_;
    view.profile=&profile_;
    view.recordMode=recordMode_;
    view.personalBest=personalBest_;
    view.crashed=sim_.crashed;
    if(screen_==Screen::Network){networkMenu(view);return view;}
    if(networkDrive_&&screen_==Screen::Pause){
        view.rows={{"Resume","",""},{"Controls","",""},{"Leave room","",""}};
        if(net_.host)view.rows.insert(view.rows.begin()+2,{"End drive for all","",""});
        view.tip="The session continues while this menu is open.";
        return view;
    }
    crewMenu(view);
    if(screen_==Screen::Home||screen_==Screen::Pause) view.notice=warning_;
    if(screen_==Screen::Home&&view.notice.empty())view.notice=startupNotice_;
    const auto& s=profile_.settings;
    const auto row=[](const char* title,const std::string& description="") {return Row{title,"",description,false};};
    const auto choice=[](const char* title,std::string value,const char* description="") {
        return Row{title,std::move(value),description,true};
    };
    switch(screen_) {
    case Screen::Home:
        if(!content.homeItems.empty()&&view.notice.empty()){
            view.studioPage="home";view.studioClock=studioClock_;
        }
        view.rows={row("Endless","Chain close passes in heavier traffic."),
            row(modeTitle(Mode::Rush),content.timed.custom()?content.timed.description():"Same traffic every run. Beat your best."),
            row("Practice","Lighter traffic without permanent damage."),
            row("Split screen","2-4 drivers. One highway, one team score."),
            row("Multiplayer","LAN and online rooms."),row("Local records"),row("Settings"),row("Controls"),row("Garage"),row("Quit")};
        break;
    case Screen::Pause:
        view.rows={row("Resume"),row("Retry this seed"),row("Settings"),row("End run"),row("Controls")};
        break;
    case Screen::Results:
        view.rows={row("Retry this seed"),row(sim_.mode==Mode::Rush?"Local records":"New run"),row("Main menu")};
        break;
    case Screen::Settings: {
        const char* quality[]={"Low","Standard","High","Ultra"};
        if(s.quality==3&&!desktop_.msaa)view.tip="Ultra is active. Restart for 4x anti-aliasing on supported displays.";
        if(focus_==11)view.tip="Dense traffic adds CPU and GPU load and may lower FPS.";
        if(focus_==6)view.tip="All game audio, including music and engines.";
        if(focus_==7)view.tip="Player engines only. Music, horns and road sounds stay at their current level.";
        view.rows={choice("Graphics",quality[s.quality]),row("Display"),
            choice("Weather effects",yesNo(s.weather)),choice("Default camera",cameraTitle(s.camera)),
            choice("First-person FOV",std::to_string(s.firstPersonFov)+" deg"),
            choice("Chase FOV",std::to_string(s.chaseFov)+" deg"),
            choice("Master volume",std::to_string(s.volume)+"%"),
            choice("Engine volume",std::to_string(s.engine)+"%"),
            choice("Steering sensitivity",std::to_string(s.sensitivity)+"%"),
            choice(settingsFrom_==Screen::Pause?"Handling (locked)":"Handling difficulty",handlingName(s.classicHandling,s.difficulty)),
            choice("HUD",s.hideHud?"None":s.classicHud?"Classic":"Instrumental"),choice("Traffic density",trafficName(s.traffic)),row("Vehicle"),row("Back")};
        break;
    }
    case Screen::DriverControls:
        for(int i=0;i<crew_.count;++i)view.rows.push_back(row(crew_.seats[i].name.c_str()));
        view.rows.push_back(row("Back"));
        break;
    case Screen::Vehicle:
        if(settingsPage_==-2){
            view.heading="Transmission";
            view.rows={choice("Transmission",s.manual?"Manual":"Automatic")};
            const char* keys[]={"Gear up","Gear down","Clutch"};
            for(int i=0;i<3;++i)view.rows.push_back(choice(keys[i],gearBind_==i?"Press a key":bindingName(0,s.gears[i])));
            view.rows.push_back(choice("Passenger",s.passenger==1?"Person":s.passenger==2?"Pet":"Off"));
            view.rows.push_back(row("Back"));
            view.tip=gearBind_>=0?"Press a free key. Esc cancels.":"Hold clutch to shift. Local driver 1 or compatible online host.";
            break;
        }
        if(settingsPage_>=0){
            auto slots=modSettings();
            for(int i=settingsPage_;i<std::min(int(slots.size()),settingsPage_+10);++i){
                int slot=slots[i];const auto& e=content.elements[slot];
                auto name=e.field.substr(6);std::replace(name.begin(),name.end(),'_',' ');
                int local=ui_.popupState.items[slot].local;
                view.rows.push_back(choice(name.c_str(),e.kind=="toggle"?std::string(yesNo(local)):std::to_string(local)+"%"));
            }
            if(slots.size()>10)view.rows.push_back(row("Next page"));
            view.rows.push_back(row("Back"));view.heading="Mod settings";view.tip="Mod settings   /   This session only";
            break;
        }
        view.rows={choice("Automatic Blinkers",yesNo(s.autoBlinkers)),choice("First-Person Camera FX",yesNo(s.cameraFx)),
            choice("Sound engine",s.classicAudio?"Classic 1.7":"Dynamic"),
            choice("Chase / Orbit X",std::to_string(s.cameraX)+" cm"),
            choice("Chase / Orbit Y",std::to_string(s.cameraY)+" cm"),
            choice("Orbit auto-center (5s)",yesNo(s.orbitCenter)),row("Reset camera offsets"),
            choice("Music volume",std::to_string(s.music)+"%"),choice("Traffic volume",std::to_string(s.trafficVolume)+"%"),
            choice("Weather volume",std::to_string(s.weatherVolume)+"%"),choice("Effects volume",std::to_string(s.effects)+"%"),row("Back")};
        view.rows.insert(view.rows.end()-1,row("Transmission and passenger"));
        if(!modSettings().empty())view.rows.insert(view.rows.end()-1,row("Mod settings"));
        if(focus_>=11){view.tip="Select a category or go back.";break;}
        if(focus_>=7){view.tip="Adjust the mix with left / right or click a volume bar.";break;}
        if(focus_>=3){view.tip="Left / right   Adjust in 5 cm steps";break;}
        view.tip="Z   Left      X   Right      C   Hazards";
        break;
    case Screen::Display: {
        const auto& c=proposedDisplay_;
        const bool borderless=c.mode==DisplayMode::Borderless;
        view.notice=displayNotice_;
        view.rows={choice("Mode",displayTitle(c.mode),exclusiveAvailable_?
               "Choose Windowed, Borderless Fullscreen, or Exclusive Fullscreen.":
               "This display offers Windowed and Borderless Fullscreen."),
            borderless?Row{"Resolution",resolutionTitle(desktop_.desktopResolution()),"Borderless uses the desktop size.",false}:
                choice("Resolution",resolutionTitle({c.width,c.height}),"Choose a supported resolution for the current monitor."),
            row("Apply display mode","Try these display settings with a 10-second confirmation.")};
        const char* labels[]={"Bloom","Volumetric light","Color grading","Planar reflections","PBR textures","World instancing"};
        const char* tips[]={"Softens bright headlights, tail lamps and street lights.",
            "Adds depth-aware sun shafts and mist around street lights.",
            "Balances contrast and color before the HUD is drawn.",
            "Mirrors nearby scenery and vehicles on wet pavement.",
            "Adds fine surface relief and material highlights.",
            "Batches repeated scenery to reduce draw calls."};
        for(unsigned i=0;i<6;++i){
            const bool ultra=Graphics::minimum(i)==3;
            const bool available=s.quality>=Graphics::minimum(i);
            const bool enabled=!(s.disabledEffects&(1u<<i));
            view.rows.push_back(choice(labels[i],!enabled?"Off":available?"On":
                ultra?"On at Ultra":"On at High+",tips[i]));
        }
        view.rows.push_back(row("Back","Return to general settings."));
        view.tip="Effects change immediately. Your choices carry across presets.";
        break;
    }
    case Screen::ConfirmDisplay: {
        const int seconds=std::max(0,static_cast<int>(std::ceil(
            std::chrono::duration<double>(displayDeadline_-Clock::now()).count())));
        view.notice="Reverting in "+std::to_string(seconds)+(seconds==1?" second.":" seconds.");
        view.rows={row("Keep Changes"),row("Revert")};
        break;
    }
    case Screen::Garage:
        if(!content.studioItems.empty()){
            view.slots=studioState_.slots;view.studioPage=studioPage_;view.studioClock=studioClock_;view.studioDim=idleBlend_;
            view.subtitle=std::to_string(garageIndex_+1)+" / "+std::to_string(crew_.roster.size());
            view.heading=finishName();
            for(const auto& it:content.studioItems)if(it.page==studioPage_&&it.interactive())
                view.rows.push_back({it.caption,"",it.action,it.action=="car"||it.action=="paint"});
            break;
        }
        if(!crew_.roster.empty()){
            const auto& id=crew_.roster[garageIndex_].id;
            view.subtitle=std::to_string(garageIndex_+1)+" / "+std::to_string(crew_.roster.size());
            if(id!="-"&&id.front()!='@')view.subtitle+="    "+id.substr(0,32);
            view.rows.push_back(choice("Car",content.player.name));
        }
        view.rows.push_back(choice("Paint",finishName()));
        view.rows.push_back(row("Back"));
        break;
    case Screen::Records:
        view.rows={choice("Leaderboard",modeTitle(recordMode_)),
                   row("Back")};
        break;

    default: break;
    }
    return view;
}
void Game::settings(int row,int change) {
    auto& s=profile_.settings;
    switch(row) {
    case 0: s.quality=cycle(s.quality,change,4); break;
    case 2: s.weather=!s.weather; break;
    case 3: s.camera=cycle(s.camera,change,5); break;
    case 4: s.firstPersonFov=std::clamp(s.firstPersonFov+change*2,50,95); break;
    case 5: s.chaseFov=std::clamp(s.chaseFov+change*2,45,80); break;
    case 6: s.volume=std::clamp(s.volume+change*5,0,100); break;
    case 7: s.engine=std::clamp(s.engine+change*5,0,100); break;
    case 8: s.sensitivity=std::clamp(s.sensitivity+change*10,0,100); break;
    case 9: if(settingsFrom_==Screen::Pause)return; cycleHandling(s.classicHandling,s.difficulty,change); break;
    case 10: {
        const int layout=cycle(s.hideHud?2:s.classicHud?1:0,change,3);
        s.classicHud=layout==1;s.hideHud=layout==2;
        break;
    }
    case 11: s.traffic=cycle(s.traffic,change,3);sim_.traffic=s.traffic;break;
    default: return;
    }
    sim_.handling(s.classicHandling,s.weather,s.difficulty);
    if(coop_&&!networkDrive_) team_.handling(s.classicHandling,s.weather,s.difficulty);
    persist();
}
void Game::back() {
    if(screen_==Screen::Garage&&studioPage_!="main"){studioPage_="main";studioClock_=0;focus_=0;studioHover_=studioDown_=-1;return;}
    if(screen_==Screen::Network){networkBack();return;}
    if(screen_==Screen::Vehicle&&settingsPage_!=-1){focus_=settingsPage_==-2?11:12;settingsPage_=-1;gearBind_=-1;return;}
    if(screen_==Screen::Vehicle){go(Screen::Settings);focus_=12;return;}
    if(screen_==Screen::DriverControls){go(Screen::Pause);focus_=4;seat_=-1;return;}
    if(screen_==Screen::Controls&&haveRun_){
        if(networkDrive_){savedCrew_.solo=crew_.solo;saveError_=!savedCrew_.save(crewPath_);}
        else saveCrew();
        if(coop_&&!networkDrive_){go(Screen::DriverControls);focus_=seat_;}
        else {go(Screen::Pause);focus_=networkDrive_?1:4;}
        seat_=-1;return;
    }
    if(networkDrive_){go(screen_==Screen::Driving?Screen::Pause:Screen::Driving);return;}
    switch(screen_) {
    case Screen::Driving:
        hornTime_=flashTime_=0;
        for(auto& d:state_) { d.horn=d.flash=0; d.armed=false; }
        hornArmed_=false;
        go(Screen::Pause); accumulator_=0; break;
    case Screen::Pause:
        if(coop_&&!(warning_=crew_.issue(desktop_.keys)).empty()) break;
        if(!coop_&&!connected(crew_.solo.device,desktop_.keys)) {
            warning_="Reconnect the controller or end this run.";break;
        }
        go(Screen::Driving); break;
    case Screen::Settings: go(settingsFrom_); break;
    case Screen::Display: go(Screen::Settings); focus_=1; break;
    case Screen::ConfirmDisplay: confirmDisplay(false); break;
    case Screen::Controls:
        saveCrew();
        if(seat_>=0) {go(Screen::Seat);focus_=5;break;}
        go(Screen::Home);focus_=7;break;
    case Screen::Seat: saveCrew();go(Screen::Lobby);focus_=6+seat_;break;
    case Screen::TeamResults: toLobby(); break;
    case Screen::Lobby:
        saveCrew(); seat_=-1;haveRun_=coop_=false;
        vehicles_.prepareTeam({},0);
        world_.resetCamera();go(Screen::Home);focus_=3;break;
    case Screen::Garage:
    case Screen::Results:
    case Screen::Records:
        haveRun_=false;
        go(Screen::Home);
        world_.resetCamera();
        break;
    default: break;
    }
}
void Game::activate(int direction) {
    if(screen_==Screen::Garage||screen_==Screen::Home){studioDown_=focus_;pressLeft_=.14f;}
    if(screen_==Screen::Network){networkAction(direction);return;}
    if(screen_==Screen::Vehicle){
        auto& s=profile_.settings;
        if(settingsPage_==-2){
            if(focus_==0){s.manual=!s.manual;persist();}
            else if(focus_<=3)gearBind_=focus_-1;
            else if(focus_==4){s.passenger=cycle(s.passenger,direction<0?-1:1,3);persist();}
            else back();
            return;
        }
        auto slots=modSettings();
        if(settingsPage_>=0){
            int n=std::min(10,int(slots.size())-settingsPage_);
            if(focus_<n){
                int slot=slots[settingsPage_+focus_];auto& value=ui_.popupState.items[slot].local;
                value=content.elements[slot].kind=="toggle"?!value:std::clamp(value+(direction<0?-5:5),0,100);
            }else if(focus_==n&&slots.size()>10){
                settingsPage_=settingsPage_+10>=int(slots.size())?0:settingsPage_+10;focus_=0;
            }else back();
            return;
        }
        if(focus_==11){settingsPage_=-2;focus_=0;return;}
        if(focus_==12&&!slots.empty()){settingsPage_=focus_=0;return;}
        if(focus_>=11)back();
        else if(focus_>=7){
            int* values[]={&s.music,&s.trafficVolume,&s.weatherVolume,&s.effects};
            auto& value=*values[focus_-7];value=std::clamp(value+(direction<0?-5:5),0,100);persist();
        }
        else if(focus_>=3){
            int step=direction<0?-5:5;
            if(focus_==3)s.cameraX=std::clamp(s.cameraX+step,-100,100);
            if(focus_==4)s.cameraY=std::clamp(s.cameraY+step,-75,150);
            if(focus_==5)s.orbitCenter=!s.orbitCenter;
            if(focus_==6)s.cameraX=s.cameraY=0;
            persist();
        }
        else {auto& on=focus_==2?profile_.settings.classicAudio:focus_?profile_.settings.cameraFx:profile_.settings.autoBlinkers;on=!on;persist();}
        return;
    }
    if(screen_==Screen::DriverControls){
        if(focus_>=crew_.count)back();else {seat_=focus_;go(Screen::Controls);}
        return;
    }
    if(screen_==Screen::Pause&&networkDrive_){
        if(!focus_)back();
        else if(focus_==1){seat_=-1;go(Screen::Controls);}
        else if(net_.host&&focus_==2){team_.finished=true;net_.finish();go(Screen::Network);}
        else networkBack();
        return;
    }
    switch(screen_) {
    case Screen::Home:
        if(focus_<3) {
            const Mode mode=static_cast<Mode>(focus_);
            const auto seed=mode==Mode::Rush ? rushSeed : (desktop_.hidden ? verificationSeed : newSeed());
            start(mode,seed);
        } else if(focus_==3) toLobby();
        else if(focus_==4) {netPage_=0;go(Screen::Network);}
        else if(focus_==5) {recordMode_=Mode::Flow; go(Screen::Records);}
        else if(focus_==6) {settingsFrom_=screen_; go(Screen::Settings);}
        else if(focus_==7) {seat_=-1;go(Screen::Controls);}
        else if(focus_==8) go(Screen::Garage);
        else desktop_.alive=false;
        break;
    case Screen::Pause:
        if(focus_==0) back();
        if(focus_==1) {if(coop_) beginTeam(true); else start(sim_.mode,sim_.seed);}
        if(screen_==Screen::Pause&&focus_==2) {settingsFrom_=screen_; go(Screen::Settings);}
        if(screen_==Screen::Pause&&focus_==4){seat_=-1;go(coop_?Screen::DriverControls:Screen::Controls);}
        if(screen_==Screen::Pause&&focus_==3) {if(coop_) finishTeam(); else finish();}
        break;
    case Screen::Results:
        if(focus_==0) start(sim_.mode,sim_.seed);
        else if(focus_==1) {
            if(sim_.mode==Mode::Rush) {recordMode_=Mode::Rush; haveRun_=false; go(Screen::Records);}
            else start(sim_.mode,newSeed());
        } else back();
        break;
    case Screen::Settings:
        if(focus_==13) back();
        else if(focus_==12)go(Screen::Vehicle);
        else if(focus_==1) {
            proposedDisplay_=profile_.settings.display;
            displayNotice_.clear();
            go(Screen::Display);
        }
        else settings(focus_,direction);
        break;
    case Screen::Display:
        if(focus_==9) back();
        else if(focus_>=3&&focus_<9){
            profile_.settings.disabledEffects^=1u<<(focus_-3);
            persist();
        }
        else if(focus_==2) previewDisplay(proposedDisplay_);
        else displayChoice(focus_,direction);
        break;
    case Screen::ConfirmDisplay: confirmDisplay(focus_==0); break;
    case Screen::Garage: {
        const int paintRow=crew_.roster.empty()?0:1;

        auto& s=profile_.settings;
        int target=focus_;
        if(!content.studioItems.empty()){
            auto current=menu();
            if(focus_<0||size_t(focus_)>=current.rows.size())break;
            auto action=current.rows[focus_].description;
            if(action.rfind("emit:",0)==0){studioEvent(action.substr(5));break;}
            if(studioEvent(action))break;
            if(action.rfind("page:",0)==0){studioPage_=action.substr(5);studioClock_=0;focus_=0;studioHover_=studioDown_=-1;break;}
            if(action=="back"){back();break;}
            if(action=="drive"){start(Mode::Practice,newSeed());break;}
            if(action=="reset"){swatch_=-1;s.paint=0;persist();break;}
            if(action=="next"||action=="paint_next")direction=1;
            if(action=="prev"||action=="paint_prev")direction=-1;
            target=action.rfind("paint",0)==0?paintRow:0;
            if(action=="random"&&!crew_.roster.empty())direction=int(newSeed()%crew_.roster.size())-garageIndex_;
        }
        if(target>paintRow){back();break;}
        if(target==paintRow){
            // Extra local paint IDs must never enter profiles or the wire format.
            int selected=cycle(swatch_<0?s.paint:kPaintCount+swatch_,direction,kPaintCount+int(content.palette.size()));
            swatch_=selected>=kPaintCount?selected-kPaintCount:-1;
            if(swatch_<0)s.paint=selected;
        }
        else {
            garageIndex_=cycle(garageIndex_,direction,static_cast<int>(crew_.roster.size()));
            const auto& entry=crew_.roster[garageIndex_];
            s.model=entry.id;
            content.player=entry.model;
            vehicles_.selectPlayer();
        }
        studioEvent(target==paintRow?"paint_changed":"car_changed");
        persist();
        break;
    }
    case Screen::Records:
        if(focus_==0) recordMode_=recordMode_==Mode::Flow?Mode::Rush:Mode::Flow;
        else back();
        break;
    case Screen::Controls:
    case Screen::Seat:
    case Screen::Lobby:
    case Screen::TeamResults: chooseCrew(direction); break;
    default: break;
    }
}
bool Game::studioActivity(const Buttons& b){
    bool busy=b.click||b.padPressed||b.padHeld||!b.typed.empty()||std::abs(b.stick)>.2f||b.throttle>.1f||b.brake>.1f;
    for(size_t i=0;i<b.held.size();++i)busy|=b.held[i]||b.pressed[i];
    if(b.mouseMoved){
        // Ignore sensor jitter of a resting mouse.
        busy|=std::abs(b.mouseX-idleMouseX_)+std::abs(b.mouseY-idleMouseY_)>3;
        idleMouseX_=b.mouseX;idleMouseY_=b.mouseY;
    }
    return busy;
}
void Game::update(const Buttons& b,double dt) {
    controller_=b.controller;
    const float step=std::clamp(static_cast<float>(dt),0.f,.1f);
    pressLeft_=std::max(0.f,pressLeft_-step);
    if(b.padPressed||b.hit(VK_UP)||b.hit(VK_DOWN))studioHover_=-1;
    const bool busy=screen_==Screen::Garage&&studioActivity(b);
    const bool studio=screen_==Screen::Garage&&content.studioShots.count("idle")&&!content.studioItems.empty();
    idleTime_=studio&&!busy?idleTime_+step:0;
    const bool cinematic=studio&&idleTime_>=content.idleDelay;
    const bool wasHidden=idleBlend_>.5f;
    if(studio&&cinematic!=studioIdle_){
        studioIdle_=cinematic;
        studioEvent(cinematic?"idle":"wake");
    }
    idleBlend_=studio?std::clamp(idleBlend_+(cinematic?step/content.idleIn:-step/content.idleOut),0.f,1.f):0.f;
    idleClock_=idleBlend_>0?idleClock_+step:0;
    // The first click on a faded menu only wakes it.
    if(studio&&wasHidden&&b.click)return;
    if(screen_==Screen::Home)studioClock_+=step;
    if(screen_==Screen::Garage)turntable_=std::remainder(turntable_+step*studioState_.spin,360.f);
    if(screen_==Screen::Vehicle&&gearBind_>=0){
        if(b.hit(VK_ESCAPE)){gearBind_=-1;return;}
        int key=captureBinding(0,b);
        if(key){
            auto& keys=profile_.settings.gears;
            auto& active=coop_?crew_.seats[0].input:crew_.solo;
            if((active.device<2&&std::find(active.binds.begin(),active.binds.end(),key)!=active.binds.end())||
                (keys[gearBind_]!=key&&std::find(keys.begin(),keys.end(),key)!=keys.end())){
                warning_="Key already assigned. Choose another.";return;
            }
            keys[gearBind_]=key;gearBind_=-1;warning_.clear();persist();
        }
        return;
    }
    if(net_.stage!=Room::Idle){
        auto prev=screen_;auto stage=net_.stage;
        networkTick(b,dt);
        if(screen_!=prev||net_.stage!=stage){focus_=0;netEdit_=0;warning_=net_.stage==Room::Idle?warning_:"";return;}
        if(screen_==Screen::Network)focus_=std::clamp(focus_,0,int(menu().rows.size())-1);
    }
    if(netEdit_){networkText(b);return;}
    if(testing_) {
        if(b.hit(VK_ESCAPE)||b.pad(XINPUT_GAMEPAD_START)) testing_=false;
        return;
    }
    if(capture_||editingName_) {captureInput(b);return;}
    if(net_.stage==Room::Idle&&b.hit(VK_F11)&&screen_!=Screen::ConfirmDisplay) {
        auto config=profile_.settings.display;
        config.mode=config.mode==DisplayMode::Windowed?DisplayMode::Borderless:DisplayMode::Windowed;
        previewDisplay(config);
        return;
    }
#include "PopupInput.inl"
    if(b.hit(VK_F2)) {profile_.settings.fps=!profile_.settings.fps; persist();}
    if(b.hit(VK_ESCAPE)||b.pad(XINPUT_GAMEPAD_START)||
        (screen_!=Screen::Driving&&b.pad(XINPUT_GAMEPAD_B))) {
        ++uiEvent_;
        back();
        return;
    }
    if(screen_==Screen::Driving) {
        if(networkDrive_)return;
        if(coop_) {updateTeam(b,dt);return;}
        if(!connected(crew_.solo.device,b)) {
            back();warning_="Controller disconnected. Reconnect or end this run.";return;
        }
        signalInput(b,soloIndicator_);
        auto command=sample(crew_.solo,b,true);
        if(command.lights)
            lightOverride_=!(lightOverride_<0 ? world_.night()>.32f : lightOverride_!=0);
        if(!command.horn||actionPressed(crew_.solo,6,b)||b.pad(XINPUT_GAMEPAD_A)) hornArmed_=true;
        hornTime_=command.horn&&hornArmed_?.095f:std::max(0.f,hornTime_-static_cast<float>(dt));
        flashTime_=command.flash?.185f:std::max(0.f,flashTime_-static_cast<float>(dt));
        if(command.camera) {
            profile_.settings.camera=cycle(profile_.settings.camera,1,5);
            cameraAge_=0;
            persist();
        }
        auto input=command.drive;gearbox(input,b);
        tune(input);
        braking_=input.brake>.1f||input.handbrake;
        accumulator_+=std::min(dt,.075);
        while(accumulator_>=kStep) {
            previous_=sim_.player;
            sim_.step(input);input.shift=pendingShift_=0;
            const unsigned unlocked=earnedAwards(sim_)&~profile_.achievements;
            if(unlocked){
                profile_.achievements|=unlocked;
                pendingAwards_|=unlocked;
                persist();
            }
            motion_.step(previous_,sim_.player);
            soloIndicator_.tick(sim_.player.steer,profile_.settings.autoBlinkers);
            accumulator_-=kStep;
            if(sim_.finished) {finish();break;}
        }
        eventAge_+=static_cast<float>(dt);
        cameraAge_+=static_cast<float>(dt);
        if(sim_.event.id!=lastEvent_) {lastEvent_=sim_.event.id; eventAge_=0; ++audioEvent_;}
        return;
    }
    if(screen_==Screen::Home&&connected(crew_.solo.device,b)) warning_.clear();
    if(!haveRun_&&screen_!=Screen::Garage&&screen_!=Screen::Seat) demoS_+=18.0*dt;
    if(!b.mouseMoved&&!b.click&&!b.padPressed&&
       !b.hit(VK_DOWN)&&!b.hit(VK_UP)&&!b.hit(VK_LEFT)&&!b.hit(VK_RIGHT)&&!b.hit(VK_RETURN)) return;
    auto current=menu();
    const int total=static_cast<int>(current.rows.size());
    if(!total) return;
    if(b.click||b.mouseMoved) {
        const int index=ui_.hit(current,b.click?b.clickX:b.mouseX,b.click?b.clickY:b.mouseY);
        if(!current.studioPage.empty())studioHover_=index;
        if(index>=0) {
            current.focus=focus_=index;
            if(b.click){
                int channel=screen_==Screen::Settings&&index>=6&&index<=7?index-6:
                    screen_==Screen::Vehicle&&settingsPage_==-1&&index>=7&&index<=10?index-5:-1;
                int value=ui_.volumeAt(current,b.clickX);
                if(channel>=0&&value>=0){
                    auto& s=profile_.settings;
                    int* levels[]={&s.volume,&s.engine,&s.music,&s.trafficVolume,&s.weatherVolume,&s.effects};
                    *levels[channel]=value;persist();return;
                }
            }
            if(b.click) {++uiEvent_; activate(ui_.clickDirection(current,b.clickX)); return;}
        }
    }
    const int direction=static_cast<int>(b.hit(VK_DOWN)||b.pad(XINPUT_GAMEPAD_DPAD_DOWN))-
                        static_cast<int>(b.hit(VK_UP)||b.pad(XINPUT_GAMEPAD_DPAD_UP));
    if(direction) {focus_=cycle(focus_,direction,total); ++uiEvent_;}
    const int change=static_cast<int>(b.hit(VK_RIGHT)||b.pad(XINPUT_GAMEPAD_DPAD_RIGHT))-
                     static_cast<int>(b.hit(VK_LEFT)||b.pad(XINPUT_GAMEPAD_DPAD_LEFT));
    if(change&&(screen_==Screen::Network||screen_==Screen::Vehicle||screen_==Screen::Seat||screen_==Screen::Lobby||screen_==Screen::Controls)&&
       current.rows[focus_].adjustable) {activate(change);++uiEvent_;return;}
    if(change&&screen_==Screen::Settings&&focus_<12) {settings(focus_,change);++uiEvent_;}
    if(change&&screen_==Screen::Display&&current.rows[focus_].adjustable) {activate(change);++uiEvent_;}
    if(change&&screen_==Screen::Garage&&current.rows[focus_].adjustable) {activate(change); ++uiEvent_;}
    if(change&&screen_==Screen::Records&&focus_==0) {activate();++uiEvent_;}
    if(b.hit(VK_RETURN)||b.pad(XINPUT_GAMEPAD_A)) {++uiEvent_;activate();}
}

void Game::frame(const RoadView& view,bool benchmark) {
    const bool previewing=screen_==Screen::Seat;
    const int paint=previewing?crew_.seats[seat_].paint:
        swatch_>=0?kPaintCount+swatch_:profile_.settings.paint;
    if(desktop_.msaa){if(view.quality==3)glEnable(0x809D);else glDisable(0x809D);}
    vehicles_.useCar(previewing?seat_:-1);
    vehicles_.setFrame(view.menu?static_cast<float>(demoS_/18):sim_.elapsed,paint);
    // One render sample for body, mirrors, light blockers and water effects.
    visibleTraffic_.clear();
    if(view.menu||benchmark) {
        const int count=benchmark?43:15;
        for(int i=count;i>0;--i) {
            const double offset=i*15.9+16+14*std::sin(i*5.17);
            const int lane=(i*5+i/4)%4;
            Car car{view.s+offset,laneX(lane),26.f,0,.91f,2.19f,
                    static_cast<Body>(i%6),(i*5)%kPaintCount,0,i%4==0};
            if(i%6==5) {car.halfLength=4.1f;car.halfWidth=1.12f;}
            visibleTraffic_.push_back(car);
        }
    } else {
        const auto blend=screen_==Screen::Driving
            ? static_cast<float>(std::clamp(accumulator_/kStep,0.0,1.0)) : 1.f;
        for(auto car : sim_.cars) {
            car.s=car.previousS+(car.s-car.previousS)*blend;
            car.x=mix(car.previousX,car.x,blend);
            car.yaw=mix(car.previousYaw,car.yaw,blend);
            visibleTraffic_.push_back(car);
        }
    }
    if(!view.menu&&view.camera==1)vehicles_.wings(visibleTraffic_,view.s,view.lateral,view.yaw,0,0);
    const bool studio=view.garage&&content.studioMesh;
    if(studio)visibleTraffic_.clear();
    world_.draw(view,desktop_.width,desktop_.height);
    const float night=world_.night();
    const bool lights=view.menu?night>.32f:beams(night);
    vehicles_.setMotion(view.menu?BodyMotion{}:motion_,lights,!view.menu&&flashTime_>0);
    if(!studio)world_.reflect(view,visibleTraffic_,vehicles_);
    if(lights) vehicles_.headlights(view.s,view.lateral,view.yaw,night,&visibleTraffic_);
    vehicles_.beginCars(night);
    for(const auto& car:visibleTraffic_) {
        if(world_.visible(car.s,car.x,1.10f,car.halfLength+1))
            vehicles_.draw(car,view.s,night,view.quality,false,0,world_.cameraIndex()==0&&car.s<view.s&&car.s>view.s-11&&std::abs(car.x-view.lateral)<1.9f);
    }
    const int camera=world_.cameraIndex();
    const bool cockpit=!view.menu&&camera==1;
    Car own{view.s,view.lateral,view.speed,view.yaw,content.player.halfWidth,content.player.halfLength,Body::Coupe,
            profile_.settings.paint,0,!view.menu&&braking_};
    own.paint=paint;
    if(studio&&!previewing)own.yaw+=turntable_*float(kPi/180);
    if(!view.menu) {own.signal=soloIndicator_.side;own.signalTime=soloIndicator_.age;}
    if(previewing) {
        own.body=crew_.vehicle(seat_).body; own.paint=paint;
        own.halfWidth=models_[seat_].halfWidth; own.halfLength=models_[seat_].halfLength;
    }
    if(studio&&content.floorMirror>0&&view.effect(3)){
        visibleTraffic_.push_back(own);
        world_.reflect(view,visibleTraffic_,vehicles_);
        visibleTraffic_.clear();
    }
    if(view.menu||camera==0||camera==2) {
        vehicles_.draw(own,view.s,night,view.quality,true,view.steer,false,!view.menu&&camera==2);
    }
    glDisable(GL_TEXTURE_2D);
    if(!studio)world_.atmosphere(view);
    if(camera==0)visibleTraffic_.push_back(own);
    world_.precipitation(view,visibleTraffic_,&vehicles_,own.body);
    if(camera==0)visibleTraffic_.pop_back();
    if(cockpit) {
        Player cabin=sim_.player;
        cabin.s=view.s; cabin.x=view.lateral; cabin.yaw=view.yaw;
        if(!view.cameraFx)vehicles_.setMotion({},lights,flashTime_>0);
        vehicles_.cockpit(cabin,night,visibleTraffic_,profile_.settings.passenger);
    }
    world_.drawEffects(view,desktop_.width,desktop_.height);
    if(!benchmark&&!showroom_&&!profile_.settings.hideHud&&screen_==Screen::Driving)
        vehicles_.rearView(visibleTraffic_,view.s,view.lateral,night,0,0,desktop_.width,desktop_.height,false,view.yaw,cockpit);
    const RunView r=run();
    if(showroom_) return;
    if(screen_==Screen::Driving) {if(!profile_.settings.hideHud)ui_.hud(r);}
    else {
        MenuView m=menu();
        m.run=&r;
        // Sample hover after submitting the 3D scene, as close to presentation
        // as possible. Avoid stealing focus from keyboard or controller input.
        if(!netEdit_&&!testing_&&!capture_&&!editingName_&&desktop_.active&&!desktop_.hidden&&desktop_.keys.mouseMoved&&!desktop_.keys.click&&
           !desktop_.keys.padPressed&&!desktop_.keys.hit(VK_UP)&&!desktop_.keys.hit(VK_DOWN)) {
            int x,y;
            if(desktop_.cursor(x,y)) {
                int hover=ui_.hit(m,x,y);
                if(!m.studioPage.empty())studioHover_=hover;
                if(hover>=0) m.focus=focus_=hover;
            }
        }
        m.hovered=studioHover_;
        m.pressed=pressLeft_>0?studioDown_:-1;
        ui_.menu(m);
    }
}
void Game::render(float dt) {
    if(desktop_.width<1||desktop_.height<1) return;
    ui_.resize(desktop_.width,desktop_.height);
    if(coop_&&haveRun_) {renderTeam(dt);return;}
    world_.useView(0);
    RoadView view;
    view.dt=haveRun_&&screen_!=Screen::Driving?0:dt;
    const auto& s=profile_.settings;
    view.quality=s.quality; view.setEffects(s.disabledEffects); view.weather=s.weather;view.cameraFx=s.cameraFx;
    view.camera=s.camera;
    view.firstPersonFov=static_cast<float>(s.firstPersonFov);
    view.chaseFov=static_cast<float>(s.chaseFov);
    if(!haveRun_) {
        view.menu=true; view.garage=screen_==Screen::Garage||screen_==Screen::Seat; view.s=view.garage?410.:demoS_; view.lateral=laneX(2); view.speed=42;
        view.camera=0;view.showroom=showroom_;
        if(view.garage&&content.studioMesh)view.weather=false;
        if(screen_==Screen::Garage){
            studioClock_+=std::clamp(dt,0.f,.1f);
            view.studioClock=studioClock_;view.studioPage=studioState_.camera.empty()?studioPage_:studioState_.camera;
            view.studioIdle=idleBlend_;view.studioIdleClock=idleClock_;
        }
    } else {
        const auto& p=sim_.player;
        const double t=screen_==Screen::Driving ? std::clamp(accumulator_/kStep,0.0,1.0) : 1.0;
        view.s=previous_.s+(p.s-previous_.s)*t;
        view.lateral=mix(previous_.x,p.x,static_cast<float>(t));
        view.yaw=mix(previous_.yaw,p.yaw,static_cast<float>(t));
        view.speed=p.speed; view.steer=p.steer; view.impact=p.impact;
        view.loadSide=p.lateralG;view.loadLong=p.longitudinalG;view.heave=motion_.lift;
    }
    cameraSettings(view,true);
    if(screen_==Screen::Settings&&focus_>=3&&focus_<=5){
        view.menu=false;view.camera=focus_==4?1:focus_==5?0:s.camera;
        if(!haveRun_)view.speed=0;
    }
    if(screen_==Screen::Vehicle&&settingsPage_==-1&&focus_>=3&&focus_<=6){
        view.menu=false;view.camera=0;view.speed=0;
    }
    frame(view);
    if(pendingAwards_&&(screen_==Screen::Driving||screen_==Screen::Results)){
        unsigned i=0;
        while(!(pendingAwards_&(1u<<i)))++i;
        if(!profile_.settings.hideHud)ui_.award(awards[i].title,awards[i].goal,awardAge_);
        awardAge_+=std::clamp(dt,0.f,.1f);
        if(awardAge_>=3.6f){pendingAwards_&=pendingAwards_-1;awardAge_=0;}
    }
}
Voice engineVoice(const CarModel& model) {
    if(model.style==CarModel::Style::Arden||model.name=="Sable GT")return Voice::Sable;
    if(model.name=="Rally RS")return Voice::Rally;
    if(model.style==CarModel::Style::Kestrel||model.name=="Sprint GT")return Voice::Sprint;
    return Voice::Coupe;
}
void Game::audio() {
    SoundState a;
    a.rpm=sim_.player.rpm; a.load=sim_.player.load; a.speed=sim_.player.speed; a.slip=sim_.player.slip;
    a.impact=sim_.player.impact; a.gear=sim_.player.gear;
    a.offRoad=sim_.player.offRoad;
    a.horn=screen_==Screen::Driving&&hornTime_>0;
    a.classic=profile_.settings.classicAudio;
    a.voice=engineVoice(content.player);a.engineClip=content.player.engineClip;
    a.localHorn=a.horn;
    a.lateral=sim_.player.lateralG;
    if(soloIndicator_.side)a.indicator=soloIndicator_.age;
    a.rain=profile_.settings.weather?content.condition(sim_.player.s,true):0.f;
    a.driving=screen_==Screen::Driving||
        (screen_==Screen::Results&&sim_.crashed&&crashTransition_);
    a.paused=haveRun_&&(screen_==Screen::Pause||screen_==Screen::Settings||
        screen_==Screen::Display||screen_==Screen::ConfirmDisplay);
    const auto& mix=profile_.settings;
    a.music=mix.music*.01f;a.trafficVolume=mix.trafficVolume*.01f;a.weatherVolume=mix.weatherVolume*.01f;a.effects=mix.effects*.01f;
    a.master=profile_.settings.volume*.01f; a.engine=profile_.settings.engine*.01f;
    a.mute=!desktop_.active;
    a.camera=static_cast<Camera>(profile_.settings.camera);
    a.scoreEvent=audioEvent_; a.grade=sim_.event.grade; a.uiEvent=uiEvent_;
    float closest=36;
    if(!coop_) for(const auto& c : sim_.cars) {
        if(!a.classic&&a.driving)a.observe(sim_.player,c);
        const float gap=static_cast<float>(c.s-sim_.player.s);
        if(std::abs(gap)<closest) {
            closest=std::abs(gap);
            a.trafficDistance=gap;
            a.trafficPan=std::clamp((c.x-sim_.player.x)/5.f,-1.f,1.f);
            a.trafficClosing=std::abs(sim_.player.speed-c.speed);
        }
    }
    if(coop_&&haveRun_&&!networkDrive_&&team_.count>=2){
        SoundScene scene;
        scene.count=team_.count;
        const auto tiles=splitTiles(desktop_.width,desktop_.height,team_.count,crew_.layout);
        for(int i=0;i<scene.count;++i){
            const auto& racer=team_.racers[i];
            const auto& p=racer.player;
            auto& seat=scene.seats[i];
            seat=a;
            seat.voice=engineVoice(models_[i]);seat.engineClip=models_[i].engineClip;
            seat.camera=static_cast<Camera>(state_[i].camera);
            seat.driving=screen_==Screen::Driving&&!racer.finished&&!racer.crashed;
            seat.rpm=p.rpm;seat.speed=p.speed;seat.load=p.load;seat.gear=p.gear;
            seat.slip=p.slip;seat.offRoad=p.offRoad;seat.impact=p.impact;
            seat.lateral=p.lateralG;
            seat.horn=seat.localHorn=seat.driving&&state_[i].horn>0;
            seat.indicator=state_[i].indicator.side?state_[i].indicator.age:-1.f;
            seat.grade=teamGrade_;
            if(i)seat.uiEvent=seat.scoreEvent=0;
            seat.rain=profile_.settings.weather?content.condition(p.s,true):0;
            seat.shelter=std::clamp((17.f-float(std::abs(std::remainder(p.s-300.,530.))))/11.f,0.f,1.f);
            const auto& tile=tiles[i];
            scene.pan[i]=(2.f*tile.x+tile.w)/std::max(1,desktop_.width)-1;
            if(!seat.driving)continue;
            float nearest=36;
            for(const auto& c:team_.racers[0].cars){
                if(!seat.classic)seat.observe(p,c);
                float gap=float(c.s-p.s);
                if(std::abs(gap)>=nearest)continue;
                nearest=std::abs(gap);
                seat.trafficDistance=gap;
                seat.trafficPan=std::clamp((c.x-p.x)/6.f,-1.f,1.f);
                seat.trafficClosing=std::abs(p.speed-c.speed);
            }
        }
        sound_.updateScene(scene);
        crashTransition_=false;
        return;
    }
    if(coop_&&haveRun_) {
        int lead=networkDrive_?net_.me:0;
        for(int i=0;i<team_.count;++i) {
            const auto& car=team_.racers[i];
            if(networkDrive_&&net_.players[i].gone)continue;
            if(team_.racers[lead].crashed&&!car.crashed) lead=i;
            if(networkDrive_&&std::abs(car.player.s-team_.racers[net_.me].player.s)>65)continue;
            if(state_[i].horn>0&&a.driving) a.horn=true;
            a.peerRpm[i]=car.crashed?0.f:car.player.rpm;
            a.peerLoad[i]=car.player.load;
        }
        const auto& r=team_.racers[lead];
        a.peerRpm[lead]=0;
        a.localHorn=state_[lead].horn>0;
        a.indicator=state_[lead].indicator.side?state_[lead].indicator.age:-1.f;
        a.voice=engineVoice(models_[lead]);a.engineClip=models_[lead].engineClip;
        a.lateral=r.player.lateralG;
        a.rain=(networkDrive_?net_.weather:profile_.settings.weather)?content.condition(r.player.s,true):0.f;
        if(!a.classic)for(int i=0;i<team_.count;++i) {
            if(i==lead||team_.racers[i].crashed||(networkDrive_&&net_.players[i].gone))continue;
            const auto& peer=team_.racers[i].player;
            const float gap=float(peer.s-r.player.s),dx=peer.x-r.player.x;
            const float distance=std::sqrt(4+gap*gap+dx*dx);
            a.peerVoice[i]=engineVoice(models_[i]);
            a.peerPan[i]=dx/distance;
            a.peerGain[i]=std::max(networkDrive_?0.f:.26f,1.f/(1.f+.085f*distance)-.13f);
            a.peerPitch[i]=std::clamp(343.f/(343.f-(r.player.speed-peer.speed)*gap/distance),.78f,1.29f);
            a.peerHorn[i]=state_[i].horn>0;
            if(a.peerGain[i]>0)a.peerRpm[i]=peer.rpm;
        }
        if(!a.classic)for(const auto& c:team_.racers[0].cars)a.observe(r.player,c);
        a.rpm=r.player.rpm;a.load=r.player.load;a.gear=r.player.gear;
        a.speed=r.player.speed;a.offRoad=r.player.offRoad;a.slip=r.player.slip;
        a.impact=r.player.impact;a.grade=teamGrade_;a.camera=static_cast<Camera>(state_[lead].camera);
        a.trafficDistance=100;
        for(int i=0;i<team_.count;++i) {
            const auto& driver=team_.racers[i];
            if(driver.crashed||(networkDrive_&&i!=lead)) continue;
            a.impact=std::max(a.impact,driver.player.impact);
            for(const auto& c:team_.racers[0].cars) {
                const float gap=static_cast<float>(c.s-driver.player.s);
                if(std::abs(gap)>=closest) continue;
                closest=std::abs(gap);
                a.trafficDistance=gap;
                a.trafficPan=std::clamp((c.x-driver.player.x)/6.f,-1.f,1.f);
                a.trafficClosing=std::abs(driver.player.speed-c.speed);
            }
        }
        a.driving=screen_==Screen::Driving;
    }
    if(!a.classic&&a.driving) {
        const double at=coop_?team_.racers[networkDrive_?net_.me:0].player.s:sim_.player.s;
        // Bridge spans align with the 53 x 10 m road furniture pattern.
        a.shelter=std::clamp((17.f-float(std::abs(std::remainder(at-300.,530.))))/11.f,0.f,1.f);
    }
    sound_.update(a);
    crashTransition_=false;
}
void Game::recordFrame(double elapsed) {
    sumFrame_+=elapsed-timings_[timingNext_];
    timings_[timingNext_]=elapsed;
    timingNext_=(timingNext_+1)%timings_.size();
    timingCount_=std::min(timingCount_+1,timings_.size());
    fps_=static_cast<float>(timingCount_/std::max(.0001,sumFrame_));
    if(profile_.settings.fps && (timingNext_%15)==0) {
        auto sorted=timings_;
        std::sort(sorted.begin(),sorted.begin()+timingCount_);
        p95_=static_cast<float>(sorted[(timingCount_-1)*95/100]*1000);
    }
}
void Game::loop() {
    auto last=Clock::now();
    auto nextFrame=last;
    bool previouslyActive=false;
    while(desktop_.alive) {
        const auto begin=Clock::now();
        const double real=std::chrono::duration<double>(begin-last).count();
        const double dt=std::clamp(real,0.0,.075);
        last=begin;
        desktop_.poll();
        if(!desktop_.alive) break;
        tickDisplayConfirmation();
        if(!desktop_.active||!desktop_.visible) {
            orbitInput(0);
            previouslyActive=false;
            if(net_.stage!=Room::Idle){
                auto old=net_.stage;
                networkTick(Buttons{},dt);
                if(net_.stage!=old)focus_=netEdit_=0;
            }
            else if(screen_==Screen::Driving) back();
            audio();
            SDL_WaitEventTimeout(nullptr,30);
            if(!desktop_.visible) continue;
        } else {
            if(previouslyActive) recordFrame(real);
            previouslyActive=true;
            const bool wasDriving=screen_==Screen::Driving;
            if(desktop_.width>0&&desktop_.height>0) ui_.resize(desktop_.width,desktop_.height);
            update(desktop_.keys,dt);
            orbitInput(float(dt));
            crashTransition_=wasDriving&&screen_==Screen::Results;
            audio();
        }
        render(static_cast<float>(dt));
        desktop_.present();
        const bool interactive=desktop_.active&&screen_!=Screen::Driving;
        if(interactive) glFinish(); // bound queued menu frames, never stall the driving pass
        const int cap=content.frameLimit?content.frameLimit:(vsync_?144:60);
        const auto minimumInterval=std::chrono::nanoseconds(1000000000/cap);
        nextFrame+=minimumInterval;
        if(nextFrame<begin) nextFrame=begin+minimumInterval;
        const auto wait=std::chrono::duration<double,std::milli>(nextFrame-Clock::now()).count();
        if(wait>0) {
            const int ms=static_cast<int>(std::ceil(wait));
            if(interactive&&!content.frameLimit) {
                if(SDL_WaitEventTimeout(nullptr,ms))
                    nextFrame=Clock::now();
            } else SDL_Delay(ms);
        }
    }
    shutdown();
}

#include "NetworkPlay.inl"
#include "LocalPlay.inl"

#include "../tests/Showcase.inl"

bool Game::verifyGarage(const std::filesystem::path& path) {
    std::ofstream report(path/"garage-test.txt");
    bool ok=content.garage.size()>=3;
    const auto count=content.garage.size();
    auto select=[&](int index){focus_=index;activate(1);};
    auto inspect=[&](const std::string& tag) {
        auto current=menu();
        render(1.f/60);
        bool valid=screen_==Screen::Garage&&current.rows.size()==3&&content.garage.size()==count&&
            profile_.settings.model==crew_.roster[garageIndex_].id&&content.player.body==crew_.roster[garageIndex_].model.body;
        report<<tag<<" "<<garageIndex_<<" "<<content.player.name<<" "<<profile_.settings.model<<" "<<current.rows.size()<<"\n";
        ok&=valid&&desktop_.capture(path/(tag+".bmp"));
    };
    if(ok){
        select(8);
        ok&=crew_.roster.size()==count+4;
        if(!garageIndex_){profile_.settings.model=content.garage[1].id;restoreGarage(true);}
        inspect("before");
        // A stationary cursor must never alternate direction as car names change.
        for(int x=195;x<=480;++x) {
            int sign=0;
            for(size_t i=0;i<crew_.roster.size();++i) {
                MenuView current=menu();
                current.rows[0].value=crew_.roster[i].model.name;
                int step=ui_.clickDirection(current,x);
                if(sign&&step!=sign){
                    report<<"FAIL direction changed at x="<<x<<" for "<<current.rows[0].value<<"\n";
                    ok=false;break;
                }
                sign=step;
            }
        }
        for(int direction:{1,-1}){
            Buttons b;
            b.click=true;b.clickX=direction>0?454:226;b.clickY=214;
            for(size_t i=0;i<crew_.roster.size();++i){
                auto next=cycle(garageIndex_,direction,int(crew_.roster.size()));
                update(b,1./60);
                ok&=garageIndex_==next&&profile_.settings.model==crew_.roster[next].id&&vehicles_.playerReady();
            }
        }
        const auto selectedId=profile_.settings.model;
        net_.count=2;net_.mode=Mode::Practice;
        net_.players[0].id.car=3;net_.players[1].id.car=4;
        setupNetworkDrive();endNetworkDrive();net_.close();go(Screen::Home);select(8);
        ok&=profile_.settings.model==selectedId&&vehicles_.playerReady()&&crew_.roster.size()==count+4;
        inspect("after-network");
        if(districtName(2800)==std::string("Night Wharf")){
            back();select(2);
            sim_.player.s=2800;sim_.player.speed=44;
            for(auto& car:sim_.cars){car.s+=2800;car.previousS=car.s;}
            const auto saved=profile_.settings;
            profile_.settings.weather=true;
            auto scene=[&](int camera,int fov,double s,const char* filename){
                profile_.settings.camera=camera;profile_.settings.firstPersonFov=fov;
                sim_.player.s=s;previous_=sim_.player;world_.resetCamera();
                for(int frame=0;frame<24;++frame)render(1.f/60);
                ok&=desktop_.capture(path/filename);
            };
            scene(0,72,2800,"wharf.bmp");
            scene(1,72,2800,"wet-cabin.bmp");
            scene(1,95,2800,"wet-wide.bmp");
            back();
            const auto frozen=world_.weatherClock();
            for(int i=0;i<12;++i)render(1.f/60);
            ok&=world_.weatherClock()==frozen;
            back();
            scene(1,50,1650,"gallery.bmp");
            ok&=world_.rainExposure(1650)==0&&world_.rainExposure(300)==0&&world_.rainExposure(2800)==1;
            ok&=world_.weatherClock()>frozen;
            profile_.settings=saved;
            back();select(3);select(2);select(8);
            report<<"Wet cabin, cover, pause and resume "<<(ok?"PASS":"FAIL")<<"\n";
        }
        for(int mode=0;mode<3;++mode) {
            auto car=content.player.body;
            back();select(mode);
            Buttons drive; drive.held['W']=true;
            for(int i=0;i<90;++i){update(drive,1./60);if(i%10==0)render(1.f/60);}
            ok&=screen_==Screen::Driving;
            back();select(3);
            if(mode==2){ // Emulate a stale player binding on session teardown.
                content.player=crew_.roster.front().model;
                vehicles_.selectPlayer();
            }
            select(2);select(8);
            inspect("mode-"+std::to_string(mode));
            ok&=car==content.player.body&&vehicles_.playerReady();
            for(size_t i=0;i<crew_.roster.size();++i) {
                select(0);render(1.f/60);
                ok&=content.player.body==crew_.roster[garageIndex_].model.body;
            }
            ok&=content.player.body==car;
            select(0);if(!garageIndex_)select(0);
        }
    }
    ok&=glGetError()==GL_NO_ERROR;
    report<<(ok?"PASS":"FAIL")<<"\n";
    shutdown();return ok;
}

bool Game::preview(const std::filesystem::path& path,bool thumbnail,const std::string& target) {
    if(thumbnail&&!content.emitters.empty())profile_.settings.quality=3;
    showroom_=thumbnail&&content.studioItems.empty();
    go(Screen::Garage);
    if(!content.studioItems.empty())studioClock_=10;
    if(!crew_.roster.empty()&&(garageIndex_==0||!target.empty())) {
        // A dependency can add a later-sorting car. Resolve the requested package by ID.
        const auto& requested=target.empty()&&!content.garage.empty()?content.garage.back().id:target;
        garageIndex_=0;
        for(size_t i=1;i<crew_.roster.size();++i) if(crew_.roster[i].id==requested)garageIndex_=int(i);
        content.player=crew_.roster[garageIndex_].model;
        vehicles_.selectPlayer();
    }
    render(1.f/60);
    bool ok=desktop_.capture(path/L"garage.bmp");
    if(thumbnail&&std::getenv("REVLINE_STUDIO_QA")){
        ok&=world_.ultra.ready&&world_.ultra.studio.id!=0&&!content.emitters.empty();
        ok&=studioState_.spin!=0;
        focus_=1;
        profile_.settings.paint=0;
        activate(-1);
        ok&=swatch_==int(content.palette.size())-1&&swatch_>=0;
        render(1.f/60);
        activate(1);
        ok&=swatch_<0;
        focus_=0;
        ok&=world_.graphics.stats.planar&&world_.graphics.stats.reflectedCars==1;
        Buttons neutral;
        for(int i=0;i<110;++i)update(neutral,.1);
        ok&=idleBlend_>.99f&&studioState_.slots[2]==100;
        Buttons wake;wake.click=true;
        update(wake,.1);
        ok&=screen_==Screen::Garage&&idleBlend_<1&&studioState_.slots[2]==0;
        idleBlend_=idleClock_=idleTime_=0;
    }
    if(thumbnail&&(content.studioMesh||!content.studioItems.empty())){
        showroom_=true;
        studioClock_+=4;
        render(1.f/60);
        ok&=desktop_.capture(path/L"studio.bmp");
    }
    if(thumbnail&&!content.homeItems.empty()){
        showroom_=false;go(Screen::Home);studioClock_=10;
        render(1.f/60);ok&=desktop_.capture(path/L"home.bmp");
    }
    showroom_=false;
    start(Mode::Practice,verificationSeed);
    Buttons drive; drive.held['W']=true;
    for(int i=0;i<(thumbnail?21:220);++i) {
        drive.held['A']=i>=100&&i<139;
        update(drive,1./60);
        render(1.f/60);
        if(i==20) ok&=desktop_.capture(path/L"route.bmp");
        if(i==135) ok&=desktop_.capture(path/L"turn.bmp");
    }
    if(thumbnail) {
        if(!content.props.empty()){
            // Center the largest visible mesh from two sides, clear of the player.
            const Prop* subject=&content.props.front();
            float radius=0,center=0;
            for(const auto& prop:content.props){
                float low=80,high=-80,width=0;
                for(const auto& tri:*prop.mesh)for(auto p:tri.v){
                    low=std::min(low,p.y);high=std::max(high,p.y);
                    width=std::max(width,std::hypot(p.x,p.z));
                }
                float r=prop.scale*std::hypot(.5f*(high-low),width);
                if(r>radius){radius=r;subject=&prop;center=prop.y+prop.scale*.5f*(low+high);}
            }
            showroom_=true;
            for(int i=0;i<2;++i){
                RoadView scene;scene.s=subject->at;scene.camera=3;scene.quality=2;
                float span=std::clamp(2.6f*radius,3.f,140.f);
                float side=std::copysign(span*.73f,subject->lateral);
                float ahead=(i?1.f:-1.f)*span*.69f;
                float h=std::max(1.6f,center+span*(i?.36f:.1f));
                scene.capture={subject->lateral-side,h,ahead,std::atan2(side,-ahead),std::atan2(center-h,span)};
                world_.resetCamera();frame(scene);
                ok&=desktop_.capture(path/(i?"prop-alt.bmp":"prop.bmp"));
            }
            showroom_=false;
        }
        // Only the hidden Manager preview uses this isolated camera and profile.
        profile_.settings.camera=1;
        world_.resetCamera();
        render(1.f/60);
        ok&=desktop_.capture(path/L"cockpit.bmp");
        if(std::getenv("REVLINE_TRUCK_QA")){
            for(int cam=0;cam<4;++cam){
                profile_.settings.camera=cam;
                world_.resetCamera();
                render(1.f/60);
                ok&=desktop_.capture(path/("truck-"+std::to_string(cam)+".bmp"));
            }
            profile_.settings.camera=1;
        }
        if(std::getenv("REVLINE_COCKPIT_QA")){
            profile_.settings.quality=3;
            profile_.settings.firstPersonFov=95;
            for(int i=0;i<3;++i){
                sim_.player.s=i==2?6530:118;
                sim_.player.steer=float(i-1);
                previous_=sim_.player;
                world_.resetCamera();
                render(1.f/60);
                ok&=desktop_.capture(path/("mounts-"+std::to_string(i)+".bmp"));
            }
            if(!content.elements.empty()){
                Buttons open;open.pressed[VK_F10]=true;update(open,1./60);
                render(1.f/60);
                ok&=ui_.popup&&desktop_.capture(path/"panel.bmp");
            }
        }
    }
    if(!thumbnail&&!content.stages.empty()) {
        for(size_t i=0;i<content.stages.size();++i) {
            sim_.player.s=(i+.15)*content.stageLength;
            previous_=sim_.player;
            world_.resetCamera();
            render(1.f/60);
            if(i<8) ok&=desktop_.capture(path/("stage-"+std::to_string(i)+".bmp"));
        }
    }
    ok&=glGetError()==GL_NO_ERROR;
    shutdown();
    return ok;
}

bool Game::verify(const std::filesystem::path& directory,std::ostream& report,bool profileOnly,bool smoke) {
    smoke_=smoke;
    bool pass=true;
    const auto check=[&](bool success,const char* message) {
        report<<(success?"PASS ":"FAIL ")<<message<<'\n';
        pass=pass&&success;
    };
    report<<"GPU "<<reinterpret_cast<const char*>(glGetString(GL_RENDERER))
          <<" / OpenGL "<<reinterpret_cast<const char*>(glGetString(GL_VERSION))<<'\n';
    // Standalone hidden benchmark only. Never change a player's saved options.
    if(profileOnly&&std::getenv("REVLINE_EFFECT_STUDY")){
        desktop_.display(false,1920,1080);
        ui_.resize(desktop_.width,desktop_.height);
        report<<"MSAA "<<desktop_.msaa<<'\n';
        const bool captures=std::getenv("REVLINE_CAPTURE_STUDY");
        if(captures)showroom_=true; // hide only the menu layer
        const char* names[]={"complete","no-bloom","no-volume","no-grade","no-planar","no-pbr","no-instances","all-disabled","instances-only"};
        const unsigned masks[]={0,1,2,4,8,16,32,63,31};
        for(int i=0;i<9;++i){
            RoadView v;
            v.quality=3;v.speed=63;v.lateral=-1.75f;v.setEffects(masks[i]);
            for(double distance:{5740.,6530.,118.,1650.}){
                if(!captures&&distance!=5740.)continue;
                v.s=distance;
                world_.useView(0);world_.resetCamera();
                v.dt=0;
                for(int j=0;j<(captures?3:30);++j)frame(v,true);
                const auto& fx=world_.graphics.stats;
                const auto& batch=world_.instances.stats;
                unsigned active=fx.bloom+2*fx.volume+4*fx.grade+8*fx.planar+16*world_.ultra.pbrReady+32*batch.active;
                report<<names[i]<<" at "<<distance<<" active "<<active<<" draws "<<batch.draws<<" uploaded "<<batch.uploads<<'\n';
                const unsigned expected=std::getenv("REVLINE_LEGACY_GL")?0:
                    ((world_.rain()<.11f?55u:63u)&~masks[i]);
                check(active==expected&&!batch.uploads,"requested passes active and warm buffers reused");
                if(captures){
                    check(desktop_.capture(directory/(std::string(names[i])+"-"+std::to_string(int(distance))+".bmp")),"capture effect");
                }else {
                    v.dt=1.f/60;
                    profileRender(report,desktop_.width,desktop_.height,3,[&]{v.s+=v.speed/60.;frame(v,true);},names[i]);
                }
                check(glGetError()==GL_NO_ERROR,"effect switch and resolve");
            }
        }
        return pass;
    }
    const auto benchmark=[&] {
        const auto bench=[&](int w,int h,int q) {
            desktop_.display(false,w,h);
            ui_.resize(desktop_.width,desktop_.height);
            RoadView view;
            view.quality=q; view.camera=0; view.s=5740; view.speed=63; view.lateral=-1.75f;
            world_.resetCamera();
            for(int n=0;n<(smoke_?2:30);++n) frame(view,true);
            check(world_.rain()>.75f&&world_.night()>.7f,"benchmark exercises wet highway at night");
            const auto& fx=world_.graphics.stats;
            const auto& batch=world_.instances.stats;
            report<<"Graphics q="<<q<<" instances="<<batch.active<<" draws="<<batch.draws
                  <<" submitted="<<batch.submitted<<" culled="<<batch.culled<<" uploads="<<batch.uploads
                  <<" bytes="<<batch.residentBytes<<" pbr="<<world_.ultra.pbrReady
                  <<" mirror="<<fx.planar<<" cars="<<fx.reflectedCars<<" bloom="<<fx.bloom
                  <<" grade="<<fx.grade<<" volume="<<fx.volume<<" lamps="<<fx.lights<<'\n';
            if(q==3){
                report<<"Ultra material path "<<(world_.ultra.ready?"active":"legacy")<<'\n';
                if(!profileOnly){
                    check(desktop_.capture(directory/L"cp2-wet.bmp"),"Ultra wet traffic");
                    for(int camera:{0,2,1}){
                        view.s=118;view.camera=camera;world_.resetCamera();
                        frame(view,true);
                        check(desktop_.capture(directory/("cp2-day-"+std::to_string(camera)+".bmp")),"Ultra daylight");
                    }
                    const int savedPaint=profile_.settings.paint;
                    view.camera=0;view.menu=view.garage=view.showroom=showroom_=true;
                    for(int paint:{0,2,3,6}){
                        profile_.settings.paint=paint;
                        world_.resetCamera();
                        frame(view,true);
                        check(desktop_.capture(directory/("cp2-paint-"+std::to_string(paint)+".bmp")),"Ultra finish");
                    }
                    profile_.settings.paint=savedPaint;
                    view.menu=view.garage=view.showroom=showroom_=false;
                    view.s=5740;view.camera=0;world_.resetCamera();
                    frame(view,true);
                }
            }
            if(!smoke_) profileRender(report,desktop_.width,desktop_.height,q,[&] {
                view.s+=view.speed/60.0;
                frame(view,true);
            });
            if(!profileOnly&&q==1&&w==1280) check(desktop_.capture(directory/L"07-rain-night.bmp"),"wet night render capture");
        };
        for(int q=0;q<3;++q) bench(1280,720,q);
        bench(1920,1080,1);
        bench(1920,1080,2);
        bench(1920,1080,3);
    };
    if(profileOnly) {
        benchmark();
        check(glGetError()==GL_NO_ERROR,"benchmark OpenGL state");
        return pass;
    }
    const auto legacyPath=directory/L"legacy-profile.txt";
    {
        std::ofstream legacy(legacyPath);
        legacy<<"MEDIAN_SHIFT 1\n2 2 1 5 80 90 50 1 1 0\n11373 5 9 76 3234.5 21\n";
        for(int i=0;i<9;++i) legacy<<"0 0 0 0 0 0\n";
    }
    Profile legacy(legacyPath);
    check(legacy.load()&&legacy.best(Mode::Flow)==11373&&legacy.settings.paint==5&&
          legacy.settings.display.mode==DisplayMode::Borderless&&legacy.settings.display.width==1600,
          "version 1 profile preserves records, paint, and display selection");
    legacy.settings.vehiclePack=1;
    check(legacy.save()&&legacy.load()&&legacy.settings.vehiclePack==0&&legacy.settings.paint==5&&
          legacy.best(Mode::Flow)==11373,"v1.1 pack selection migrates without losing paint or scores");
    BodyMotion test;
    Player prev{},cur{};
    prev.speed=40; cur.speed=40+6*kStep; cur.yaw=.24f*kStep;
    for(int i=0;i<48;++i) test.step(prev,cur);
    check(test.pitch>.45f&&test.roll>1.f,"accelerating right turn compresses rear and outside");
    cur.speed=40-12*kStep; cur.yaw=0;
    for(int i=0;i<60;++i) test.step(prev,cur);
    check(test.pitch<-1.f&&std::abs(test.roll)<.12f,"brake dive and roll recovery");
    const auto press=[&](int key) {
        Buttons b;b.pressed[static_cast<std::size_t>(key)]=true;update(b,1.0/60);
    };
    const auto snapshot=[&](const wchar_t* name) {
        for(int i=0;i<(smoke_?2:24);++i) render(1.f/60);
        return desktop_.capture(directory/name);
    };
    check(snapshot(L"01-menu.bmp"),"hidden desktop draws the title screen");
    if(!profileOnly){
        for(int i=0;i<6;++i)press(VK_DOWN);
        press(VK_RETURN);press(VK_UP);press(VK_UP);press(VK_RETURN);
        press(VK_LEFT);
        Profile stored(directory/L"test-profile.txt");
        bool saved=screen_==Screen::Vehicle&&stored.load()&&!stored.settings.autoBlinkers;
        check(saved&&snapshot(L"01-vehicle.bmp"),"automatic blinkers off survives profile restart");
        press(VK_DOWN);press(VK_LEFT);
        check(stored.load()&&!stored.settings.cameraFx,"first-person FX preference survives restart");
        press(VK_RIGHT);press(VK_DOWN);press(VK_LEFT);
        check(stored.load()&&stored.settings.classicAudio,"Classic sound preference survives restart");
        press(VK_RIGHT);
        check(stored.load()&&!stored.settings.classicAudio,"Dynamic audio restored");
        press(VK_DOWN);press(VK_RIGHT);press(VK_DOWN);press(VK_LEFT);press(VK_DOWN);press(VK_LEFT);
        check(stored.load()&&stored.settings.cameraX==5&&stored.settings.cameraY==-5&&!stored.settings.orbitCenter,"Camera preferences");
        press(VK_RIGHT);press(VK_DOWN);press(VK_RETURN);
        check(stored.load()&&!stored.settings.cameraX&&!stored.settings.cameraY&&stored.settings.orbitCenter,"Offset reset");
        for(int i=0;i<4;++i){press(VK_DOWN);press(VK_LEFT);}
        focus_=3;back();focus_=5;
        auto originalLens=profile_.settings.chaseFov;
        render(0);press(VK_RIGHT);render(0);
        check(world_.verticalFov()==profile_.settings.chaseFov,"Frozen settings preview updates lens");
        profile_.settings.chaseFov=originalLens;go(Screen::Vehicle);focus_=6;
        advanceOrbit(500,400,.05f,1000);
        advanceOrbit(1,0,.05f,5999);
        check(yawGoal_>1&&pitchGoal_==.58f,"Orbit holds before five seconds and limits pitch");
        advanceOrbit(-1,0,.05f,6000);
        check(!yawGoal_&&!pitchGoal_,"Five seconds of real idle time starts return despite sensor noise");
        for(int i=0;i<120;++i)advanceOrbit(0,0,1.f/60,6001+i*17);
        check(!orbitYaw_&&!orbitPitch_,"Orbit returns to center");
        profile_.settings.orbitCenter=false;advanceOrbit(100,0,.05f,9000);advanceOrbit(0,0,.05f,15000);
        check(yawGoal_>.3f,"Disabled auto-center holds orbit");
        profile_.settings.orbitCenter=true;advanceOrbit(0,0,2,16000);
        check(stored.load()&&stored.settings.music==95&&stored.settings.trafficVolume==95&&stored.settings.weatherVolume==95&&stored.settings.effects==95,"Mix settings persist");
        press(VK_ESCAPE);press(VK_ESCAPE);press(VK_RETURN);
        Buttons turn;turn.held['D']=true;
        for(int i=0;i<22;++i)update(turn,1./60);
        bool disabled=!soloIndicator_.side;
        press('Z');bool manual=soloIndicator_.side==-1;
        press('C');bool both=soloIndicator_.side==2;
        press('C');
        check(disabled&&manual&&both&&soloIndicator_.side==0,"manual and hazard keys work with automatic blinkers off");
        haveRun_=false;profile_.settings.autoBlinkers=true;persist();go(Screen::Home);
    }
    if(!profileOnly) {
        // Exercise the actual window queue with multiple crossings per frame.
        bool accurate=true;
        std::array<double,160> times{};
        glFinish();
        for(int n=0;n<160;++n) {
            const auto t=Clock::now();
            for(int j=0;j<25;++j) {
                const int index=(n*5+j)%10;
                desktop_.injectMouse(160,175+45*index+(index>=5?18:0));
            }
            desktop_.poll();
            update(desktop_.keys,1./120);
            accurate&=focus_==(n*5+24)%10;
            render(1.f/120);
            glFinish();
            times[n]=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        }
        std::sort(times.begin(),times.end());
        check(accurate,"4000 queued mouse moves select the latest row in all 160 frames");
        report<<"Menu queue through GPU completion median "<<times[80]<<" ms, p95 "<<times[152]<<" ms, excluding presentation.\n";
        desktop_.injectMouse(160,175+45*7+18,true);
        desktop_.injectMouse(160,195);
        desktop_.poll();
        update(desktop_.keys,1./60);
        check(screen_==Screen::Controls,"movement after button down cannot redirect the click");
        go(Screen::Home);
    }
    press(VK_RETURN);
    check(screen_==Screen::Driving&&sim_.mode==Mode::Flow,"Enter starts a rolling Endless run");
    {
        auto saved=content.elements;
        bool full=content.fullHud,weather=profile_.settings.weather;
        content.fullHud=true;
        content.elements={{false,"dial","rpm",40,40,130,130,8000,0xffaa44ff},
            {true,"panel","-",520,210,240,300,1,0xff6600ff},
            {true,"action","weather",536,225,206,24,1,0xffffffff}};
        press(VK_F10);
        render(.016);
        unsigned char pixel[4]{};
        glReadPixels(desktop_.width/2,desktop_.height/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        check(ui_.popup&&pixel[0]>235&&pixel[1]>85&&pixel[2]<25,"custom HUD popup reaches framebuffer");
        press(VK_F6);
        check(profile_.settings.weather!=weather,"mod action changes solo weather");
        press(VK_F6);press(VK_ESCAPE);
        check(!ui_.popup&&screen_==Screen::Driving&&profile_.settings.weather==weather,"popup closes without pausing");
        profile_.settings.hideHud=true;
        press(VK_F10);render(.016);
        check(!ui_.popup,"HUD None cannot open an invisible mod menu");
        profile_.settings.hideHud=false;
#include "PopupVerify.inl"
        content.fullHud=full;content.elements=std::move(saved);
    }
    Buttons throttle; throttle.held['W']=true;
    for(int i=0;i<360&&screen_==Screen::Driving&&sim_.score==0;++i) update(throttle,1.0/60);
    check(sim_.score>0&&sim_.passes>0,"normal throttle input reaches an overtake and increases the score");
    check(snapshot(L"02-chase.bmp"),"chase rendering and instruments");
    if(!profileOnly){
        auto prior=sim_.cars;
        sim_.cars.assign(1,Car{});
        auto& lead=sim_.cars[0];
        lead.x=lead.previousX=sim_.player.x+.6f;lead.body=Body::Sedan;
        lead.s=lead.previousS=sim_.player.s+11;
        lightOverride_=1;
        check(snapshot(L"02-partial-beam.bmp"),"offset lead vehicle in low beam");
        lead.x=lead.previousX=sim_.player.x;
        lead.s=lead.previousS=sim_.player.s+7;
        check(snapshot(L"02-close-beam.bmp"),"close lead vehicle in low beam");
        // Render stable network IDs for the near traffic variants.
        const int kinds[][3]={{1,1,1},{0,2,3},{3,4,5}};
        const unsigned ids[][3]={{5,7,6},{3,4,1},{2,10,13}};
        for(int row=0;row<3;++row){
            sim_.cars.clear();
            for(int k=0;k<3;++k){
                Car v;
                int n=kinds[row][k];
                v.id=ids[row][k]; v.body=Body(n);
                v.halfWidth=vehicleWidths[n];v.halfLength=vehicleLengths[n];
                v.s=v.previousS=sim_.player.s+6+v.halfLength;
                v.x=v.previousX=sim_.player.x+(k-1)*3.43f;
                v.paint=(k+row*3+1)%kPaintCount;
                sim_.cars.push_back(v);
            }
            render(1.f/60);
            check(desktop_.capture(directory/("traffic-"+std::to_string(row)+".bmp"))&&glGetError()==GL_NO_ERROR,
                "render replicated vehicle variants");
        }
        sim_.cars=std::move(prior);lightOverride_=-1;
    }
    if(!profileOnly) {
        const int master=profile_.settings.volume,motor=profile_.settings.engine;
        const int masterStep=master>=5?-1:1,motorStep=motor>=5?-1:1;
        Profile soundProfile(directory/L"test-profile.txt");
        settings(6,masterStep);
        check(soundProfile.load()&&soundProfile.settings.volume==master+5*masterStep&&soundProfile.settings.engine==motor,
              "Master adjustment preserves the saved engine level");
        settings(6,-masterStep);
        settings(7,motorStep);
        check(soundProfile.load()&&soundProfile.settings.volume==master&&soundProfile.settings.engine==motor+5*motorStep,
              "Engine adjustment preserves the saved master level");
        settings(7,-motorStep);
        settings(11,1);
        Profile trafficProfile(directory/L"test-profile.txt");
        check(trafficProfile.load()&&trafficProfile.settings.traffic==2,"Density preference survives restart");
        settings(11,-1);
        settings(10,1);
        check(profile_.settings.classicHud&&snapshot(L"02-classic.bmp"),"Classic HUD is selectable");
        settings(9,1);
        settingsFrom_=Screen::Pause;
        settings(9,1);
        check(profile_.settings.difficulty==2,"Pause menu keeps the active handling difficulty locked");
        settingsFrom_=Screen::Home;
        Profile hardProfile(directory/L"test-profile.txt");
        check(hardProfile.load()&&hardProfile.settings.difficulty==2,"Hard difficulty survives restart");
        settings(9,1);settings(9,1);
        Profile options(directory/L"test-profile.txt");
        check(options.load()&&options.settings.classicHandling&&options.settings.classicHud&&sim_.classic(),
              "classic options persist and handling switches live");
        settings(9,1);settings(9,1);settings(10,1);
        check(options.load()&&options.settings.hideHud,"HUD None survives restart");
        settings(10,1);
        check(!profile_.settings.hideHud&&!profile_.settings.classicHud,"Instrumental HUD restores");
    }
    press('C');
    check(profile_.settings.camera==0,"retired C binding leaves chase camera selected");
    press('L');
    check(beams(0),"low beams toggle on in daylight");
    press('F'); press('E');
    check(hornTime_>0&&flashTime_>0&&snapshot(L"02-flash.bmp"),"brief horn and high-beam taps register");
    for(int i=0;i<16;++i) update(Buttons{},1./60);
    check(hornTime_==0&&flashTime_==0&&beams(0),"flash returns to low beams and horn releases");
    press('L');
    check(!beams(1),"manual lights off overrides automatic mode");
    lightOverride_=-1;
    press('V');
    world_.resetCamera(); // Capture the cabin after the cut, not the fade to black.
    check(profile_.settings.camera==1&&snapshot(L"03-cockpit.bmp"),"V switches to cockpit");
    profile_.settings.firstPersonFov=95;
    world_.resetCamera();
    check(snapshot(L"03-wide.bmp"),"maximum cockpit FOV");
    const auto savedCars=sim_.cars;
    for(float side:{-1.f,1.f}) {
        Car car{sim_.player.s-10,sim_.player.x+side*kLaneWidth,29};
        car.previousS=car.s; car.previousX=car.x;
        car.paint=side<0?1:4;
        sim_.cars.push_back(car);
    }
    check(snapshot(L"03-mirrors.bmp"),"passing traffic visible in both side mirrors");
    sim_.cars=savedCars;
    profile_.settings.firstPersonFov=50;
    world_.resetCamera();
    check(snapshot(L"03-tight.bmp"),"minimum cockpit FOV");
    profile_.settings.firstPersonFov=72;
    press('V');
    world_.resetCamera();
    check(profile_.settings.camera==2&&snapshot(L"04-hood.bmp")&&world_.cameraIndex()==2,"hood rendering");
    press('V');
    check(profile_.settings.camera==3&&snapshot(L"05-bumper.bmp"),"bumper rendering");
    press(VK_ESCAPE);
    const float pausedAt=sim_.elapsed;
    update(throttle,.05);
    check(screen_==Screen::Pause&&sim_.elapsed==pausedAt,"pause freezes simulation");
    press(VK_UP);press(VK_RETURN);
    bool pausedControls=screen_==Screen::Controls;
    press(VK_DOWN);press(VK_RETURN);press('R');press(VK_ESCAPE);
    check(pausedControls&&crew_.solo.binds[0]=='R'&&screen_==Screen::Pause&&sim_.elapsed==pausedAt,"pause remaps throttle without restarting");
    crew_.solo=defaults(0);saveCrew();focus_=0;
    press(VK_DOWN);press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);
    check(screen_==Screen::Results&&profile_.best(Mode::Flow)>0,"End run saves a scored result");
    check(snapshot(L"06-results.bmp"),"results rendering");
    {
        Sim probe;
        probe.bestCombo=2;
        check(!earnedAwards(probe),"No early unlock");
        probe.bestCombo=3;
        check(earnedAwards(probe)==1,"First chain threshold");
        probe.mode=Mode::Practice;
        check(!earnedAwards(probe),"Practice excluded");
        probe.mode=Mode::Rush;probe.finished=true;probe.elapsed=90;probe.passes=25;probe.traffic=2;
        check((earnedAwards(probe)>>17)==7,"Rush and traffic awards");
        probe.impacts=1;
        check((earnedAwards(probe)>>17)==1,"Impact invalidates clean awards");
        Profile a(directory/"awards.txt"),b(directory/"awards.txt");
        a.achievements=earnedAwards(probe);
        check(a.save()&&b.load()&&b.achievements==a.achievements,"Achievement persistence");
    }
    Profile roundTrip(directory/L"test-profile.txt");
    check(roundTrip.load()&&roundTrip.best(Mode::Flow)==sim_.score&&roundTrip.settings.camera==3,
          "saved high score and camera reload from disk");
    const unsigned seed=sim_.seed;
    press(VK_RETURN);
    check(screen_==Screen::Driving&&sim_.seed==seed&&sim_.score==0&&sim_.elapsed==0,
          "retry keeps the seed and resets run state");
    press(VK_ESCAPE);press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);
    check(screen_==Screen::Settings,"settings opens from pause");
    const int oldQuality=profile_.settings.quality;
    press(VK_LEFT);
    check(profile_.settings.quality==cycle(oldQuality,-1,4),"graphics setting changes through real menu input");
    check(snapshot(L"08-settings.bmp"),"settings and graphics value render");
    press(VK_DOWN);press(VK_RETURN);
    for(int i=0;i<3;++i)press(VK_DOWN);
    const unsigned beforeMask=profile_.settings.disabledEffects;
    for(int i=0;i<6;++i){
        press(VK_RIGHT);
        Profile readBack(directory/L"test-profile.txt");
        check(screen_==Screen::Display&&readBack.load()&&readBack.settings.disabledEffects==(beforeMask^(1u<<i))&&
              readBack.achievements==profile_.achievements,"independent visual preference persists without changing achievements");
        press(VK_LEFT);
        if(i<5)press(VK_DOWN);
    }
    check(profile_.settings.disabledEffects==beforeMask&&snapshot(L"08-effects.bmp"),"graphics choices round-trip");
    press(VK_ESCAPE);
    press(VK_ESCAPE);press(VK_ESCAPE);
    check(screen_==Screen::Driving,"settings returns to paused run, then resumes");
    press(VK_ESCAPE);press(VK_DOWN);press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);press(VK_ESCAPE);
    press(VK_DOWN);press(VK_RETURN);
    check(screen_==Screen::Driving&&sim_.mode==Mode::Rush&&sim_.seed==rushSeed,"menu starts the fixed Rush challenge");
    Buttons brake; brake.held['S']=true;
    for(int i=0;i<5410&&screen_==Screen::Driving;++i) update(brake,1.0/60);
    check(screen_==Screen::Results&&sim_.elapsed==Sim::rushLength&&!sim_.crashed,
          "Rush timer flows into results after exactly 90 seconds");
    press(VK_ESCAPE);press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);
    check(screen_==Screen::Driving&&sim_.mode==Mode::Practice,"menu starts the separate Practice mode");
    if(!profileOnly&&crew_.roster.size()>1){
        auto saved=content.elements;
        const auto car=garageIndex_;
        content.elements={{true,"button","practice.next",100,100,280,36,1,0xffffffff}};
        press(VK_F10);press(VK_RETURN);
        check(!ui_.popup&&garageIndex_!=car&&sim_.mode==Mode::Practice,"Practice car selection restarts the session");
        content.elements[0].field="practice.previous";
        press(VK_F10);press(VK_RETURN);
        check(garageIndex_==car&&!ui_.popup,"Practice car selection returns to previous entry");
        content.elements=std::move(saved);
    }
    if(!profileOnly) {
    press(VK_F11);
    check(screen_==Screen::ConfirmDisplay&&profile_.settings.display.mode==DisplayMode::Windowed,
          "preview keeps unconfirmed display changes out of the profile");
    check(snapshot(L"09-display-confirm.bmp"),"display confirmation renders");
    press(VK_RETURN);
    check(screen_==Screen::Driving&&profile_.settings.display.mode==DisplayMode::Windowed,
          "default Revert action restores the previous display");
    press(VK_F11); press(VK_UP); press(VK_RETURN);
    check(screen_==Screen::Driving&&profile_.settings.display.mode==DisplayMode::Borderless,
          "Keep Changes commits the new display mode");
    press(VK_F11);
    displayDeadline_=Clock::now();
    tickDisplayConfirmation();
    check(screen_==Screen::Driving&&profile_.settings.display.mode==DisplayMode::Borderless,
          "elapsed confirmation deadline reverts to the last kept mode");
    press(VK_ESCAPE);press(VK_DOWN);press(VK_DOWN);press(VK_DOWN);press(VK_RETURN);press(VK_ESCAPE);
    for(int i=0;i<8;++i) press(VK_DOWN);
    press(VK_RETURN);
    check(screen_==Screen::Garage,"garage has its own menu");
    press(VK_ESCAPE);
    for(int i=0;i<7;++i) press(VK_DOWN);
    press(VK_RETURN);
    check(screen_==Screen::Controls&&snapshot(L"10-controls.bmp"),"controls show camera, horn and lights");
    press(VK_ESCAPE);
    press(VK_DOWN); // Back from Controls retains its selection on the title menu.
    press(VK_RETURN);
    const int paint=profile_.settings.paint;
    check(screen_==Screen::Garage&&snapshot(L"10-garage.bmp"),"original coupe paint preview");
    for(size_t n=0;n<crew_.roster.size();++n){
        press(VK_RIGHT);
        render(1.f/60);
        check(content.player.name==crew_.roster[garageIndex_].model.name&&vehicles_.playerReady()&&
            desktop_.capture(directory/("stock-"+std::to_string(garageIndex_)+".bmp")),"solo garage car and renderer");
    }
    press(VK_DOWN);press(VK_RETURN);
    check(profile_.settings.paint!=paint&&snapshot(L"11-original-pack.bmp"),"garage changes paint");
    Buttons leftClick;
    leftClick.click=true;
    const float scale=std::min(desktop_.width/1280.f,desktop_.height/720.f);
    leftClick.clickX=static_cast<int>(desktop_.width*.058f+scale*308);
    leftClick.clickY=static_cast<int>(desktop_.height*.5f-scale*96);
    leftClick.mouseMoved=true;
    leftClick.mouseX=leftClick.clickX; leftClick.mouseY=leftClick.clickY+int(50*scale);
    update(leftClick,1./60);
    check(profile_.settings.paint==paint,"left paint arrow cycles backward");
    press(VK_RETURN);press(VK_ESCAPE);press(VK_RETURN);
    // A wet weather value alone does not prove rain reached the framebuffer.
    // Count changed pixels in the middle half and across the entire back buffer.
    desktop_.display(false,1280,720);
    const auto visibleRain=[&](double at,int quality,bool weather,int camera) {
        RoadView v;v.s=at;v.quality=quality;v.speed=46;v.weather=weather;v.camera=camera;
        world_.resetCamera();
        const int w=desktop_.width,h=desktop_.height;
        world_.draw(v,w,h);
        std::vector<unsigned char> before(w*h*4),after(before.size());
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,before.data());
        world_.precipitation(v,{});
        world_.drawEffects(v,w,h);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,after.data());
        int middle=0,total=0;
        for(int i=0;i<w*h;++i) if(std::abs(int(after[4*i+1])-int(before[4*i+1]))>10) {
            ++total;
            if(i%w>w/4&&i%w<3*w/4)++middle;
        }
        report<<"Rain at "<<at<<" m, quality "<<quality<<" visible "<<total<<" middle "<<middle<<"\n";
        return std::pair{total,middle};
    };
    for(int q=0;q<=2;++q){
        const auto wet=visibleRain(5740,q,true,q);
        check(wet.first>1300&&wet.second>240,"visible rain through the driving view in West Channel");
    }
    check(visibleRain(6570,1,true,3).second>240,"rain continues in Inner Harbor");
    check(!visibleRain(5740,1,false,0).first&&!visibleRain(4200,1,true,0).first&&
          !visibleRain(7800,1,true,1).first,"dry road and disabled weather leave the scene clear");
    const auto course=[&](int q,const wchar_t* image) {
        desktop_.display(false,1920,1080);
        ui_.resize(desktop_.width,desktop_.height);
        RoadView view;
        view.s=410; view.lateral=laneX(2); view.quality=q; view.speed=38;
        world_.resetCamera();
        frame(view,true);
        return desktop_.capture(directory/image);
    };
    check(course(0,L"12-sky-low.bmp")&&course(1,L"13-sky-standard.bmp")&&course(2,L"14-sky-high.bmp"),
          "matched daytime shots across all presets");
    const auto layout=[&](int w,int h,const wchar_t* file) {
        desktop_.display(false,w,h);
        return desktop_.width==w&&desktop_.height==h&&snapshot(file);
    };
    profile_.settings.camera=0;
    check(layout(1600,900,L"15-dial-900.bmp"),"chase instruments at 1600 by 900");
    check(layout(1920,1080,L"15-dial-1080.bmp"),"chase instruments at Full HD");
    check(layout(1024,768,L"15-layout-4x3.bmp"),"UI at 4:3");
    check(layout(2560,1080,L"16-layout-ultrawide.bmp"),"UI at ultrawide aspect");
    check(layout(2560,1440,L"17-layout-1440p.bmp"),"UI at 1440p");
    check(layout(3840,2160,L"18-layout-4k.bmp"),"UI at 4K");
    start(Mode::Practice,verificationSeed);
    profile_.settings.camera=1;
    profile_.settings.firstPersonFov=95;
    check(layout(2560,1080,L"19-cabin-ultra.bmp"),"wide cockpit on ultrawide display");
    profile_.settings.camera=0;
    desktop_.display(false,1280,720);
    ui_.resize(desktop_.width,desktop_.height);
    RoadView nightView;
    nightView.s=5740; nightView.lateral=-1.75f; nightView.speed=63;
    world_.resetCamera();
    for(int i=0;i<3;++i) {
        lightOverride_=i>0;
        flashTime_=i==2?.2f:0;
        frame(nightView,true);
        check(desktop_.capture(directory/(i==0?L"20-off.bmp":i==1?L"21-low.bmp":L"22-high.bmp")),"night lighting comparison");
    }
    lightOverride_=-1; flashTime_=0;
    for(int region=0;region<6;++region) {
        RoadView districtView;
        districtView.s=region*content.stageLength+205;
        districtView.quality=1;districtView.lateral=-1.75f;districtView.speed=44;
        world_.resetCamera();
        frame(districtView,true);
        check(desktop_.capture(directory/("district-"+std::to_string(region)+".bmp")),"stock district rendering");
    }
    }
    benchmark();
    if(!profileOnly) check(verifyTeam(directory,report),"local multiplayer integration");
    check(glGetError()==GL_NO_ERROR,"OpenGL reported no errors throughout rendering");
    shutdown();
    return pass;
}
} // namespace
} // namespace median

int main(int count,char** args) try {
    struct Quit { ~Quit() { SDL_Quit(); } } cleanup;
    const std::string action=count>=2?args[1]:"";
    const bool profileOnly=action=="--profile",verify=profileOnly||action=="--verify"||action=="--smoke";
    const bool check=action=="--check-mod",preview=action=="--preview-mods",order=action=="--mod-list";
    const bool inspect=action=="--inspect";
    const bool validate=action=="--validate-set",showcase=action=="--preview-set";
    const bool managed=action=="--managed"||validate||showcase;
    const auto path=count>=3?std::filesystem::u8path(args[2]):std::filesystem::path{};
    const auto diagnostics=count>=4?std::filesystem::u8path(args[3]):std::filesystem::path{};
    const auto output=path.empty()?std::filesystem::path(".qa"):path;
    if(action.empty()||action=="--managed"||order){
        median::diagnosticsRoot=median::dataRoot();
        std::filesystem::create_directories(median::diagnosticsRoot);
    }
    if(action=="--showcase"&&count==3) {
        // Refuse existing destinations, including a real profile folder.
        std::error_code ec;
        if(!std::filesystem::create_directories(path,ec))return 2;
        median::Game game(path/"shoot.txt");
        if(!game.open(true))return 2;
        return game.showcase(path)?0:3;
    }
    if(action=="--verify-garage"&&(count==3||count==4)) {
        std::filesystem::create_directories(path);
        std::ofstream report(path/"test-set.txt");
        // Use an isolated profile and real managed models from the build.
        auto orderFile=count==4?diagnostics:std::filesystem::current_path()/"mods"/"garage-test.txt";
        if(!median::mountContent(orderFile.parent_path(),orderFile.filename().u8string(),report))return 3;
        median::Game demo(path/"profile.txt");
        if(!demo.open(true))return 2;
        return demo.verifyGarage(path)?0:3;
    }
    if(verify) {
        std::error_code error;
        std::filesystem::create_directories(output,error);
        if(error) return 2;
        std::ofstream report(output/L"Verification.txt");
        if(!report) return 2;
        const bool simulation=median::Sim::verify(report);
        const bool sound=median::verifySound(report);
        const bool local=median::Team::verify(report)&&median::verifyControls(report);
        auto testPath=output/L"test-profile.txt";
        median::Profile reset(testPath);
        reset.settings.volume=0;
        if(std::getenv("REVLINE_TEST_MSAA"))reset.settings.quality=3;
        if(!reset.save()) return 2;
        median::Game game(testPath);
        if(!game.open(true)) {
            report<<"FAIL SDL desktop / OpenGL initialization "<<SDL_GetError()<<"\n";
            return 2;
        }
        const bool integrated=game.verify(output,report,profileOnly,action=="--smoke");
        report<<(simulation&&sound&&local&&integrated?"ALL CHECKS PASSED\n":"VERIFICATION FAILED\n");
        return simulation&&sound&&local&&integrated?0:3;
    }
    auto base=SDL_GetBasePath();
    if(!base) return 1;
    const auto root=std::filesystem::u8path(base)/"mods";
    std::ostringstream log;
    bool valid=true;
    // There is deliberately no implicit load order on a normal game launch.
    if(check||inspect) valid=!path.empty()&&median::validatePackage(path,log,inspect);
    else if(managed) {
        std::error_code err;
        if(!path.is_absolute()||!std::filesystem::is_regular_file(path,err)||median::isLink(path)) {
            if(action=="--managed")SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Cannot open mod selection",
                "Reopen the Manager, refresh the library and launch again.",nullptr);
            return 2;
        }
        valid=median::mountContent(path.parent_path(),path.filename().u8string(),log);
        if(!valid&&!validate) {
            if(action=="--managed"){
                auto file=median::diagnosticsRoot/"mods.log";
                if(!median::isLink(file)&&(!std::filesystem::exists(file)||std::filesystem::hard_link_count(file)==1))
                    std::ofstream(file)<<log.str();
                median::diagnose("mods.failure","See mods.log");
                auto message=median::modProblem(log.str())+"\n\nContent Manager > Health > Check library. Full report in mods.log.";
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Mod selection failed",message.c_str(),nullptr);
            }
            return 3;
        }
    }
    else if(preview||order) {
        std::string list="loadorder.txt";
        if(order) {
            auto name=path.u8string();
            if(name.empty()||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=name.npos) return 2;
            list.assign(name.begin(),name.end());
        }
        valid=preview?median::previewContent(root,list,log):median::mountContent(root,list,log);
        if(!valid&&!preview) return 3;
    }
    if(check||inspect||validate) {
        if(!diagnostics.empty()) std::ofstream(diagnostics)<<log.str();
        return valid?0:3;
    }
    if(preview||showcase) {
        const auto& outputPath=showcase?diagnostics:path;
        if(outputPath.empty()) return 2;
        std::error_code error;
        std::filesystem::create_directories(outputPath,error);
        if(error) return 2;
        std::ofstream(outputPath/L"mods.log")<<log.str();
        median::Game demo(outputPath/L"preview-profile.txt");
        if(!demo.open(true)) return 2;
        return demo.preview(outputPath,showcase,showcase&&count==5?args[4]:"")&&valid?0:3;
    }
    std::filesystem::path profile;
    try {profile=median::diagnosticsRoot.empty()?median::localProfile():median::diagnosticsRoot/"profile.txt";}
    catch(const std::exception& error) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Cannot open Revline player data",error.what(),nullptr);
        return 2;
    }
    if(!log.str().empty()) {
        std::error_code error;
        std::filesystem::create_directories(profile.parent_path(),error);
        auto file=profile.parent_path()/"mods.log";
        if(!median::isLink(file)&&(!std::filesystem::exists(file)||std::filesystem::hard_link_count(file)==1))
            std::ofstream(file)<<log.str();
    }
#ifndef _WIN32
    // Import existing scores once, leaving the old game's saves untouched.
    if(profile.has_parent_path()) {
        std::error_code ec;
        auto legacy=profile.parent_path().parent_path()/L"MedianShift";
        for(auto name:{L"profile.txt",L"modded-profile.txt"}) {
            const auto target=profile.parent_path()/name;
            if(!std::filesystem::exists(target,ec)&&std::filesystem::is_regular_file(legacy/name,ec)) {
                std::filesystem::create_directories(profile.parent_path(),ec);
                std::filesystem::copy_file(legacy/name,target,std::filesystem::copy_options::skip_existing,ec);
            }
        }
    }
#endif
    if(median::content.gameplay||(managed&&!median::content.packages.empty())) {
        auto modded=profile.parent_path()/L"modded-profile.txt";
        if(action=="--managed"&&count==5&&std::string(args[3])=="--slot") {
            const std::string slot=args[4];
            if(slot.size()!=24||slot.find_first_not_of("abcdef0123456789")!=slot.npos) return 2;
            modded=profile.parent_path()/("managed-"+slot+".txt");
            if(std::filesystem::exists(modded)&&(median::isLink(modded)||!std::filesystem::is_regular_file(modded)))return 2;
        }
        std::error_code ec;
        if(!std::filesystem::exists(modded,ec)) {
            median::Profile original(profile), fresh(modded);
            if(original.load()) {fresh.settings=original.settings; fresh.save();}
        }
        profile=modded;
    }
    median::Game game(profile);
    if(!game.open(false)) {
        median::diagnose("startup.failure",SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Revline",
            "Cannot initialize Revline. Check the display driver and the assets folder.",nullptr);
        return 1;
    }
    game.loop();
    try { median::shutdownInternet(); }
    catch(const std::exception& e) {SDL_Log("Online shutdown failed: %s",e.what());return 1;}
    return 0;
}catch(const std::exception& error) {
    SDL_Log("Revline stopped: %s",error.what());
    median::diagnose("fatal.exception",error.what());
    if(count<2||std::string_view(args[1])=="--managed")
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Revline stopped",error.what(),nullptr);
    return 1;
}
