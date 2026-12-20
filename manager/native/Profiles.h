#pragma once
#include "Library.h"

namespace manager {
// Portable lock files reference the shared package store. The vectors are
// parallel and ordered by the resolver, independently of the library view.
struct Profile {
    std::string name;
    Names ids, versions;
    std::string problem;
    bool restore=false, builtin=false;
};

class Profiles {
    Library& library;
    Profile capture(const std::string& name) const;
    Profile get(const std::string& name) const;
public:
    explicit Profiles(Library& source):library(source) {}
    std::vector<Profile> list() const;
    std::string save(const std::string& name) const;
    std::string snapshot() const;
    void verifyActive(const std::string& name) const;
    void apply(const std::string& name) const;
    std::string importFile(const fs::path& path) const;
    fs::path exportFile(const std::string& name) const;
    void remove(const std::string& name) const;
};
void verifyProfiles(Library& library);
} // namespace manager
