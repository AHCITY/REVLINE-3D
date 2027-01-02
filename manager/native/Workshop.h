#pragma once
#include "Gallery.h"

namespace manager {
// Authoring files are independent of the library. Validation and publishing
// operate on a private snapshot, never on the live selection.
fs::path projectRoot(const Library& lib);
fs::path createProject(const Library& lib,const std::string& id,const std::string& kind);
Image previewProject(const Library&,const fs::path&,const std::function<bool()>& cancelled,bool interior=false,const std::string& angle={});
std::set<std::string> projectAssets(const median::Manifest&);
std::string validateProject(const Library& lib,const fs::path& folder);
fs::path exportProject(const Library& lib,const fs::path& folder,bool bundle=false);
std::string projectStamp(const fs::path& folder);
int workshopCLI(int argc,char** argv,const fs::path& game);
void workshopChecks(Library& lib);
}
