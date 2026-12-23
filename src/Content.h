#pragma once

#include <array>
#include <map>
#include <cstdint>
#include <vector>
#include <string>
#include <filesystem>
#include <iosfwd>
#include <memory>

namespace median {

// Mounted once at startup. The simulation and renderer share the same dimensions
// and analytic centerline. The audio thread never accesses package storage.
struct Tuning {
    float drive=1, brake=1, grip=1, steering=1, drag=1, wetLoss=.105f;
};
struct Vertex { float x,y,z; };
struct Triangle { Vertex v[3]; unsigned rgb; float shade; };
using Mesh = std::shared_ptr<const std::vector<Triangle>>;
// Unspecified per-model values inherit the final global Sport settings.
struct CarTuning {
    float drive=-1, brake=-1, grip=-1, steering=-1, drag=-1, wetLoss=-1;
    Tuning resolve(Tuning t) const {
        if(drive>=0) t.drive=drive;
        if(brake>=0) t.brake=brake;
        if(grip>=0) t.grip=grip;
        if(steering>=0) t.steering=steering;
        if(drag>=0) t.drag=drag;
        if(wetLoss>=0) t.wetLoss=wetLoss;
        return t;
    }
};
struct CarModel {
    Mesh body;
    float halfWidth=.92f, halfLength=2.22f, tire=.335f, front=1.31f, rear=1.45f;
    float frontZ=2.229f, rearZ=2.194f;
    float beamHeight=.53f, tailHeight=.56f, track=.823f;
    std::string name="Coupe";
    // Built-in visual styles reuse existing simulation and network body classes.
    enum class Style { Standard, Sable, Rally, Kestrel, Arden };
    Style style=Style::Standard;
    CarTuning tuning;
    // Finish belongs to a model, never the shared OBJ. Keep automatic colours
    // distinct from black trim and from the permitted illuminated colours.
    enum class Rims { Default, Sport, Touring, Rally };
    enum class Cabin { Default, Coupe, Touring, Rally };
    Rims rims=Rims::Default;
    Cabin cabin=Cabin::Default;
    unsigned trim=0x1000000, headlamp=0, taillamp=0;
    float sideInset=0, frontInset=0, rearInset=0;
};
struct Prop {
    Mesh mesh;
    float at=0, lateral=12, y=0, angle=0, scale=1;
};
struct Stage {
    std::string name, sign;
    int biome=0;
    float night=0,rain=0;
};
struct Widget {
    std::string field;
    float x,y,size;
    unsigned color;
};
using Digest = std::array<std::uint8_t,32>;
struct ModIdentity {
    std::string id,version;
    Digest digest{};
};
struct Content {
    Digest fingerprint{};
    std::vector<ModIdentity> sharedMods;
    std::map<std::string,std::string> sharedOwners;
    Tuning tune;
    CarModel player;
    struct Entry { std::string id; CarModel car; };
    std::vector<Entry> garage;
    std::array<CarModel,6> traffic{};
    std::vector<float> knots;
    std::vector<Stage> stages;
    std::vector<Prop> props;
    std::vector<Widget> widgets;
    double spacing=180, stageLength=1540;
    float night=-1,rain=-1,density=1,cruise=1,drawScale=1,treeScale=1;
    unsigned sky=0xdf997f, asphalt=0x4f515b, foliage=0x314e4b;
    unsigned accent=0x76f4d5ff, redline=0xff694aff;
    float gaugeScale=1;
    int gaugeCorner=1, frameLimit=0;
    bool hideScore=false,hideDial=false,hideStatus=false;
    std::vector<std::string> packages;
    bool gameplay=false;
    double route(double s,bool derivative) const;
    int stage(double s) const;
    float condition(double s,bool wet) const;
};
inline Content content;
// Validation is side-effect free. Only the game's successful mount publishes content.
bool validateSelection(const std::filesystem::path& root,const std::vector<std::string>& ids,std::ostream& log);
bool validateSet(const std::filesystem::path& root,const std::string& order,std::ostream& log);
bool validatePackage(const std::filesystem::path& folder,std::ostream& log,bool inspect=false);
bool mountContent(const std::filesystem::path& root,const std::string& order,std::ostream& log);
bool previewContent(const std::filesystem::path& root,const std::string& order,std::ostream& log);
} // namespace median
