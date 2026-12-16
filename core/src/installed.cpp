#include <mu/installed.h>

#include <mu/fileio.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace mu {
namespace {
std::vector<std::string> Strings(const nlohmann::json& v, const char* key) {
    std::vector<std::string> out;
    if (v.contains(key) && v[key].is_array())
        for (const auto& x : v[key])
            if (x.is_string()) out.push_back(x.get<std::string>());
    return out;
}
}  // namespace

InstalledVersions InstalledVersions::Load(const std::filesystem::path& file) {
    InstalledVersions rec;
    std::ifstream in(file, std::ios::binary);
    if (!in) return rec;
    std::stringstream ss;
    ss << in.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) return rec;
    for (auto& [k, v] : j.items()) {
        if (!v.is_object() || !v.contains("version") || !v["version"].is_string()) continue;
        InstalledVersion e;
        e.version = v["version"].get<std::string>();
        if (v.contains("uplugin") && v["uplugin"].is_string()) e.upluginVersion = v["uplugin"].get<std::string>();
        e.files = Strings(v, "files");
        if (v.contains("fingerprint") && v["fingerprint"].is_string()) e.fingerprint = v["fingerprint"].get<std::string>();
        if (v.contains("installedAt") && v["installedAt"].is_number_integer()) e.installedAt = v["installedAt"].get<int64_t>();
        rec.entries[k] = e;
    }
    return rec;
}

void InstalledVersions::Save(const std::filesystem::path& file) const {
    nlohmann::json j = nlohmann::json::object();
    for (auto& [k, v] : entries)
        j[k] = {{"version", v.version}, {"uplugin", v.upluginVersion}, {"files", v.files}, {"fingerprint", v.fingerprint},
                {"installedAt", v.installedAt}};
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    WriteFileAtomic(file, j.dump(2));
}

void ApplyInstalledVersions(std::vector<ModInfo>& mods, const InstalledVersions& rec, const std::filesystem::path& modsDir) {
    for (auto& m : mods) {
        auto it = rec.entries.find(m.folder);
        if (it == rec.entries.end() || it->second.upluginVersion != m.version) continue;
        m.version = it->second.version;
        if (!modsDir.empty() && !it->second.fingerprint.empty() &&
            ModFingerprint(modsDir / std::filesystem::path(std::u8string(m.folder.begin(), m.folder.end())), it->second.files) != it->second.fingerprint)
            m.changedByHand = true;
    }
}

DifferingUploads DifferingUploads::Load(const std::filesystem::path& file) {
    DifferingUploads d;
    std::ifstream in(file, std::ios::binary);
    if (!in) return d;
    std::stringstream ss;
    ss << in.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) return d;
    for (auto& [k, v] : j.items()) {
        if (!v.is_object() || !v.contains("upload") || !v["upload"].is_string()) continue;
        DifferingUpload e;
        e.upload = v["upload"].get<std::string>();
        if (v.contains("fingerprint") && v["fingerprint"].is_string()) e.fingerprint = v["fingerprint"].get<std::string>();
        e.files = Strings(v, "files");
        d.entries[k] = e;
    }
    return d;
}

void DifferingUploads::Save(const std::filesystem::path& file) const {
    nlohmann::json j = nlohmann::json::object();
    for (auto& [k, v] : entries) j[k] = {{"upload", v.upload}, {"fingerprint", v.fingerprint}, {"files", v.files}};
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    WriteFileAtomic(file, j.dump(2));
}

std::vector<std::string> ModFiles(const std::filesystem::path& modDir) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(modDir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const auto rel = fs::relative(it->path(), modDir, ec).generic_u8string();
        if (ec) continue;
        std::string r(rel.begin(), rel.end());
        if (r == ".complete" || r == ".version") continue;
        out.push_back(std::move(r));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string ModFingerprint(const std::filesystem::path& modDir, const std::vector<std::string>& files) {
    namespace fs = std::filesystem;
    if (files.empty()) return {};
    uint64_t h = 1469598103934665603ull;  // FNV-1a over "path|size|time" per file
    auto mix = [&](const std::string& s) {
        for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    };
    for (const auto& f : files) {
        std::error_code ec;
        const fs::path p = modDir / fs::path(std::u8string(f.begin(), f.end()));
        const auto size = fs::file_size(p, ec);
        if (ec) { mix(f + "|missing\n"); continue; }
        const auto time = fs::last_write_time(p, ec).time_since_epoch().count();
        mix(f + "|" + std::to_string(size) + "|" + std::to_string(ec ? 0 : time) + "\n");
    }
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return std::to_string(files.size()) + "-" + buf;
}

void WriteStagedVersion(const std::filesystem::path& stagingModDir, const std::string& version) {
    std::ofstream(stagingModDir / ".version", std::ios::binary) << version;
}
}  // namespace mu
