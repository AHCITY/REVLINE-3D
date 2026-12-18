#pragma once
#include <filesystem>

namespace median {
bool replaceFile(const std::filesystem::path& src,const std::filesystem::path& dest);
bool isLink(const std::filesystem::path& file);
std::filesystem::path dataRoot();
std::filesystem::path localProfile();
}
