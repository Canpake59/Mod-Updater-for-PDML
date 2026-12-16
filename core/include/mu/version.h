#pragma once
#include <string>
#include <string_view>

namespace mu {
// Strips prefixes such as "EA_", "v", "Version " and returns the dotted numeric part,
// or the trimmed input if no numeric part exists.
std::string NormalizeVersion(std::string_view v);
// <0: latest is newer, 0: same, >0: installed is newer.
int CompareVersions(std::string_view installed, std::string_view latest);
bool IsUpdateAvailable(std::string_view installed, std::string_view latest);
}
