#pragma once
#include "Manifest.h"
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <stdexcept>

namespace manager {
namespace fs = std::filesystem;
using Names = std::vector<std::string>;
inline void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}
std::string lower(std::string text);
bool plain(const fs::path& path, bool directory=false);
std::string decodeMusic(const std::string& file);
std::string read(const fs::path& file, size_t limit);
void write(const fs::path& file, const std::string& bytes);

struct Temporary {
    fs::path dir;
    explicit Temporary(const fs::path& parent);
    Temporary(const Temporary&)=delete;
    ~Temporary();
};
struct Package {
    median::Manifest manifest;
    bool vehiclePreview{},addsCar{};
    fs::path folder, images;
    std::string id, title, version, author, kind, problem, summary, description, license, website, icon, tags, sourceDigest;
    std::string compatibility="API 1";
    Names needs, gallery, info;
    std::set<std::string> claims;
};
using Catalog = std::map<std::string,Package>;
struct Patch {
    std::string id,source,manifest,review,version;
};
bool bundledGarageFix(std::string source);
void checkPatchType(const std::string& source);
Patch compilePatch(const std::string& source);
struct Library {
    fs::path home, game, root, stock, cache;
    Catalog items;
    Names active;
    size_t installedCars=0;
    size_t enabledCars() const;
    std::string activationProblem;
    Library(const fs::path& managerHome, const fs::path& executable);
    void init();
    void load();
    bool enabled(const std::string& id) const;
    Names resolve(const Names& ids) const;
    Names stage(const fs::path& input, const Temporary& temp, size_t* stagedBytes=nullptr,std::vector<Patch>* patches=nullptr) const;
    Names health() const;
    void commit(const Names& ids, const Temporary& temp);
    void toggle(const std::string& id);
    void applyPatches(const std::vector<Patch>& patches,bool rollback=false);
    void applyPatch(const Patch& patch,bool rollback=false);
    void rollbackPatch(const std::string& id);
    void remove(const std::string& id);
    fs::path archiveSelection();
    fs::path prepareLaunch(const std::string& profile={});
    void launch(bool stockOnly,const std::string& profile={});
    void save(const Names& ids);
private:
    bool hadOrderFile=false;
    std::string orderFile;
    void checkOrderFile() const;
    void recover();
    void transact(const Names& ids,const Temporary* incoming,const Names& selection);
};
void verify(const fs::path& output, Library& library, bool display);
} // namespace manager
