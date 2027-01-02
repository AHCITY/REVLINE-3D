#pragma once

#include "GameTypes.h"
#include "Profile.h"
#include <string>
#include <vector>

namespace median {

enum class Screen { Home, Driving, Pause, Results, Settings, Display, ConfirmDisplay, Garage, Records, Controls, Lobby, Seat, TeamResults, Network, Vehicle, DriverControls };

struct Row {
    std::string title, value, description;
    bool adjustable{};
};

struct RunView {
    const Player* player{};
    Mode mode{Mode::Flow};
    ScoreEvent event;
    int score{}, best{}, combo{}, bestCombo{}, passes{}, closePasses{}, razorPasses{};
    float multiplier{}, comboTime{}, elapsed{}, remaining{}, density{};
    float eventAge{1000}, cameraAge{1000}, fps{}, p95{};
    int camera{};
    bool classicHud{},lights{}, high{}, weather{}, showFps{}, saveError{}, controller{};
    const char* district{};
};

struct SeatLine {
    std::string name,model,paint,device,keys;
    unsigned tint{};
    int score{},passes{},combo{},number{};
    double distance{};
    bool online{};
};
struct Marker {float u{},v{}; int index{};unsigned color{};};
struct SplitHud {
    int index{},count{},total{};
    const std::string* name{};
    unsigned tint{};
    float start{};
    bool out{},spectating{};
    std::string watching;
    std::array<Marker,3> markers{};
    std::string rank{},connection{};
};
struct MenuView {
    std::string studioPage;
    float studioDim=0;
    int hovered=-1,pressed=-1;
    std::array<int,16> slots{};
    float studioClock{};
    Screen screen{Screen::Home};
    std::vector<Row> rows;
    const Profile* profile{};
    const RunView* run{};
    Mode recordMode{Mode::Flow};
    int focus{};
    bool personalBest{}, crashed{};
    std::string notice,tip,subtitle;
    std::array<SeatLine,4> seats{};
    std::array<bool,9> held{};
    int count{},slot{},best{},total{};
    bool team{},capture{},drivers{},results{};
    std::string heading;
};

class Interface {
public:
    bool init();
    void release();
    void resize(int width, int height);
    void splitHud(int w,int h,const RunView&,const SplitHud&);
    void hud(const RunView& run) const;
    void award(const char* name,const char* goal,float age) const;
    bool popup{};
    struct PopupState {
        struct Item {
            std::string label;
            float fraction{};
            bool locked{};
            int local{};
        };
        std::array<Item,HudElement::maxItems> items{};
        int focus=-1,drag=-1;
        float dragX=0,dragWidth=1;
        bool dirty{};
    } popupState;
    void menu(const MenuView& menu) const;
    int volumeAt(const MenuView&,int px) const;
    int clickDirection(const MenuView& menu,int pixelX) const;
    int hit(const MenuView& menu, int pixelX,int pixelY) const;

private:
    struct Font {
        unsigned texture{};
        int width{}, height{}, cellW{}, cellH{}, pixels{};
        int advance[128]{};
    };
    Font fonts_[4]{};
    mutable std::map<std::string,unsigned> art_;
    unsigned dial_[3]{};
    bool initDial();
    void dialFace(float rpm) const;
    int fontTier_{};
    bool fontSet(int tier);
    const Font& fontFor(int face,float size) const;
    float width_{1280},height_{720},scale_{1};

    bool loadFont(Font& font,int pixels,int weight);
    void modHud(const RunView&) const;
    void drawInstruments(const RunView& run) const;
    void begin() const;
    void end() const;
    void text(float x,float y,const std::string& word,float size,unsigned color,int face=0) const;
    float measure(const std::string& word,float size,int face=0) const;
    void right(float x,float y,const std::string& word,float size,unsigned color,int face=0) const;
    void center(float x,float y,const std::string& word,float size,unsigned color,int face=0) const;
};

const char* modeTitle(Mode mode);
const char* cameraTitle(int camera);

} // namespace median
