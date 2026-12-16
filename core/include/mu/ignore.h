#pragma once
#include <filesystem>
#include <map>
#include <string>

namespace mu {
struct IgnoreList {
    std::map<std::string, std::string> folderToVersion;  // version stored normalized
    static IgnoreList Load(const std::filesystem::path& file);
    void Save(const std::filesystem::path& file) const;
    bool IsIgnored(const std::string& folder, const std::string& version) const;
};
}
