#pragma once
#include <filesystem>

namespace median {
bool replaceFile(const std::filesystem::path& src,const std::filesystem::path& dest);
bool isLink(const std::filesystem::path& file);
// Copy-only first launch migration. Existing files at the destination always win.
void importPlayerData(const std::filesystem::path& root,const std::filesystem::path& oldRoot);
std::filesystem::path dataRoot();
std::filesystem::path localProfile();
}
