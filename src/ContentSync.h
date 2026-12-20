#pragma once
#include "Content.h"
#include "Manifest.h"
#include <map>
#include <string_view>

namespace median {
// Hash exactly the OBJ buffer accepted by the loader, without reopening files.
Digest meshDigest(std::string_view bytes);
ModIdentity sharedIdentity(const Manifest&,const std::map<std::string,Digest>& meshes);
void finalizeContent(Content& mounted);
std::string digestHex(const Digest& digest);
}