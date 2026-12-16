#include <mu/ignore.h>
#include <mu/version.h>

#include <mu/fileio.h>
#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace mu {
IgnoreList IgnoreList::Load(const std::filesystem::path& file) {
    IgnoreList list;
    std::ifstream in(file, std::ios::binary);
    if (!in) return list;
    std::stringstream ss;
    ss << in.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) return list;
    for (auto& [k, v] : j.items())
        if (v.is_string()) list.folderToVersion[k] = v.get<std::string>();
    return list;
}

void IgnoreList::Save(const std::filesystem::path& file) const {
    nlohmann::json j = nlohmann::json::object();
    for (auto& [k, v] : folderToVersion) j[k] = v;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    WriteFileAtomic(file, j.dump(2));
}

bool IgnoreList::IsIgnored(const std::string& folder, const std::string& version) const {
    auto it = folderToVersion.find(folder);
    if (it == folderToVersion.end()) return false;
    // Upload labels ("upload 2026-11-16 06:34") are names, not versions: numeric comparison would cut them to the year.
    if (it->second.rfind("upload ", 0) == 0 || version.rfind("upload ", 0) == 0) return it->second == version;
    return CompareVersions(it->second, version) == 0;
}
}  // namespace mu
