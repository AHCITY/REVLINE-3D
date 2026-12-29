#pragma once
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace median {

inline constexpr std::size_t maxManifestBytes=256*1024;
inline constexpr std::size_t maxActivePackages=128;

struct Requirement {
    std::string id,range;
};

struct Manifest {
    int api{};
    std::string id,version,game,variantGroup,componentOf;
    std::vector<std::pair<std::string,std::string>> entries;
    std::set<std::string> claims,capabilities,overrides;
    std::vector<Requirement> required,optional,conflicts;
    bool gameplay{};
};

// Shared schema. Contents and referenced assets are validated by Content.cpp.
// Errors identify the offending declaration or graph edge via std::runtime_error.
Manifest parseManifest(const std::string& text);
bool synchronizedKey(const std::string& key);
// Shared by game and Manager import/export. A label or gauge name is never a filename.
std::string cockpitAsset(const std::string& key,const std::string& value);

// The caller chooses available packages. A managed game can only resolve IDs in
// its launch set, whereas a Manager may add required packages from the library.
std::vector<std::string> resolveManifests(const std::map<std::string,Manifest>& catalog,
                                          const std::vector<std::string>& ids);
std::vector<std::string> resolveManifestRefs(const std::map<std::string,const Manifest*>& catalog,
                                             const std::vector<std::string>& ids);
} // namespace median
