#include <mu/crash.h>
#include <mu/fileio.h>
#include <mu/ignore.h>
#include <mu/installed.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <windows.h>

namespace fs = std::filesystem;

namespace mu {
namespace {
std::string ReadAll(const fs::path& p, uintmax_t maxBytes = UINTMAX_MAX) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::error_code ec;
    const uintmax_t size = fs::file_size(p, ec);
    if (!ec && size > maxBytes) in.seekg(static_cast<std::streamoff>(size - maxBytes));  // a .pak keeps its index at the end
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string Tag(const std::string& xml, const std::string& name) {
    const std::string open = "<" + name + ">", close = "</" + name + ">";
    const auto a = xml.find(open);
    if (a == std::string::npos) return {};
    const auto b = xml.find(close, a + open.size());
    if (b == std::string::npos) return {};
    return xml.substr(a + open.size(), b - a - open.size());
}

std::string DecodeEntities(const std::string& s) {
    static const std::pair<const char*, char> kEntities[] = {
        {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}, {"&#10;", '\n'}, {"&#13;", '\r'}, {"&amp;", '&'}};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool done = false;
        if (s[i] == '&')
            for (auto& [name, ch] : kEntities)
                if (s.compare(i, strlen(name), name) == 0) {
                    out += ch;
                    i += strlen(name);
                    done = true;
                    break;
                }
        if (!done) out += s[i++];
    }
    return out;
}

bool PathChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }

bool IEquals(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

// True when data holds the asset's own file entry: "<leaf>.uasset"/".umap" (any case) right after a '/', a '\0' or
// its own length byte (IoStore directory index names are length-prefixed). Import names and paths inside packages
// carry no extension, so a mod that only uses the game asset does not match.
bool HasAssetEntry(const std::string& data, const std::string& leaf) {
    std::string lower(data);
    for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* ext : {".uasset", ".umap"}) {
        std::string needle = leaf + ext;
        for (auto& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const char lengthByte = static_cast<char>(needle.size() + 1);
        for (size_t at = lower.find(needle); at != std::string::npos; at = lower.find(needle, at + 1)) {
            const char before = at ? lower[at - 1] : '\0';
            if (before == '\0' || before == '/' || before == lengthByte) return true;
        }
    }
    return false;
}

bool ModPaksContain(const fs::path& modDir, const std::string& needle) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(modDir / "Content" / "Paks", ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        const auto ext = it->path().extension().wstring();
        const bool utoc = _wcsicmp(ext.c_str(), L".utoc") == 0, pak = _wcsicmp(ext.c_str(), L".pak") == 0;
        if (!utoc && !pak) continue;
        if (HasAssetEntry(ReadAll(it->path(), 16ull * 1024 * 1024), needle)) return true;
    }
    return false;
}
}  // namespace

std::optional<CrashReport> ReadCrashReport(const fs::path& crashDir) {
    const std::string xml = ReadAll(crashDir / "CrashContext.runtime-xml");
    const std::string ticks = Tag(xml, "TimeOfCrash");
    if (ticks.empty()) return std::nullopt;
    CrashReport r;
    r.id = crashDir.filename().string();
    try {
        r.time = static_cast<int64_t>((std::stoll(ticks) - 621355968000000000LL) / 10000000LL);
    } catch (...) {
        return std::nullopt;
    }
    r.message = DecodeEntities(Tag(xml, "ErrorMessage"));
    r.type = Tag(xml, "CrashType");
    return r;
}

std::vector<CrashReport> CrashReportsAfter(const fs::path& crashesDir, int64_t after) {
    std::vector<CrashReport> out;
    std::error_code ec;
    for (auto it = fs::directory_iterator(crashesDir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_directory(e2)) continue;
        // An Ensure report is non-fatal (the game kept running); everything else (Crash, Assert, Hang...) counts.
        if (auto r = ReadCrashReport(it->path()); r && r->time > after && !IEquals(r->type, "Ensure"))
            out.push_back(std::move(*r));
    }
    std::sort(out.begin(), out.end(), [](const CrashReport& a, const CrashReport& b) { return a.time < b.time; });
    return out;
}

std::vector<std::string> CrashAssetPaths(std::string_view msg) {
    std::vector<std::string> out;
    for (size_t i = 0; i < msg.size(); ++i) {
        if (msg[i] != '/') continue;
        const char before = i ? msg[i - 1] : ' ';
        if (!(std::isspace(static_cast<unsigned char>(before)) || before == '(' || before == '\'' || before == '"')) continue;
        size_t j = i, segments = 0;
        while (j < msg.size() && msg[j] == '/' && j + 1 < msg.size() && PathChar(msg[j + 1])) {
            ++j;
            while (j < msg.size() && PathChar(msg[j])) ++j;
            ++segments;
        }
        if (segments < 2) continue;
        std::string path(msg.substr(i, j - i));
        const auto root = path.substr(1, path.find('/', 1) - 1);
        if (!IEquals(root, "Script") && !IEquals(root, "Engine")) out.push_back(std::move(path));
        i = j - 1;
    }
    return out;
}

std::optional<ModInfo> FindCrashMod(std::string_view message, const std::vector<ModInfo>& mods, const fs::path& modsDir) {
    for (const auto& path : CrashAssetPaths(message)) {
        const auto root = path.substr(1, path.find('/', 1) - 1);
        if (IEquals(root, "Game")) {
            const std::string leaf = path.substr(path.rfind('/') + 1);
            const ModInfo* hit = nullptr;
            int hits = 0;
            for (const auto& m : mods)
                if (ModPaksContain(modsDir / fs::path(std::u8string(m.folder.begin(), m.folder.end())), leaf)) hit = &m, ++hits;
            if (hits == 1) return *hit;
            continue;  // none, or several mods: a later path in the message may still name the mod
        }
        for (const auto& m : mods)
            if (IEquals(m.upluginName, root)) return m;
    }
    return std::nullopt;
}
}  // namespace mu

namespace mu {
namespace {
fs::path U8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

bool MoveDir(const fs::path& from, const fs::path& to, std::string* error) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::rename(from, to, ec);
    if (!ec) return true;
    // Different drives: copy, then remove the original (a kill in between leaves the original in place).
    ec.clear();
    fs::copy(from, to, fs::copy_options::recursive, ec);
    if (!ec) fs::remove_all(from, ec);
    if (ec && error) *error = ec.message();
    return !ec;
}
}  // namespace

std::optional<CrashState> CrashState::Load(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    CrashState s;
    if (j.contains("handledUntil") && j["handledUntil"].is_number_integer()) s.handledUntil = j["handledUntil"].get<int64_t>();
    if (j.contains("launches") && j["launches"].is_array())
        for (auto& v : j["launches"])
            if (v.is_number_integer()) s.launches.push_back(v.get<int64_t>());
    return s;
}

void CrashState::Save(const fs::path& file) const {
    WriteFileAtomic(file, nlohmann::json{{"handledUntil", handledUntil}, {"launches", launches}}.dump(2));
}

void CrashState::RecordLaunch(int64_t now) {
    launches.push_back(now);
    if (launches.size() > kMaxLaunches) launches.erase(launches.begin(), launches.end() - kMaxLaunches);
}

bool EveryLaunchSinceCrashed(int64_t since, const std::vector<int64_t>& launches, const std::vector<int64_t>& crashTimes,
                             int64_t now) {
    int counted = 0;
    for (size_t i = 0; i < launches.size(); ++i) {
        const int64_t start = launches[i];
        if (start < since || start >= now) continue;
        const int64_t end = i + 1 < launches.size() ? launches[i + 1] : now;
        bool crashed = false;
        for (int64_t c : crashTimes) crashed |= c >= start && c < end;
        if (!crashed) return false;
        ++counted;
    }
    return counted > 0;
}

bool DisableMod(const fs::path& modsDir, const fs::path& disabledDir, const std::string& folder, std::string* error) {
    std::error_code ec;
    const auto from = modsDir / U8(folder), to = disabledDir / U8(folder);
    if (!fs::is_directory(from, ec)) {
        if (error) *error = "The mod folder is missing";
        return false;
    }
    fs::remove_all(to, ec);  // an older turned-off copy of the same mod
    return MoveDir(from, to, error);
}

bool EnableMod(const fs::path& modsDir, const fs::path& disabledDir, const std::string& folder, std::string* error) {
    std::error_code ec;
    const auto from = disabledDir / U8(folder), to = modsDir / U8(folder);
    if (!fs::is_directory(from, ec)) {
        if (error) *error = "The mod is not turned off";
        return false;
    }
    if (fs::exists(to, ec)) {
        if (error) *error = "A mod with that folder is installed again";
        return false;
    }
    return MoveDir(from, to, error);
}

std::vector<ModInfo> ScanDisabledMods(const fs::path& disabledDir) { return ScanMods(disabledDir); }

bool StageRollback(const fs::path& dataDir, const std::string& folder, std::string* error) {
    std::error_code ec;
    const auto backup = dataDir / "backup" / U8(folder), staged = dataDir / "staging" / U8(folder);
    if (!fs::is_directory(backup, ec)) {
        if (error) *error = "No previous version is kept for this mod";
        return false;
    }
    fs::remove_all(staged, ec);
    fs::create_directories(staged.parent_path(), ec);
    fs::copy(backup, staged, fs::copy_options::recursive, ec);
    if (ec) {
        if (error) *error = ec.message();
        fs::remove_all(staged, ec);
        return false;
    }
    auto rec = InstalledVersions::Load(dataDir / "installed.json");
    if (auto it = rec.entries.find(folder); it != rec.entries.end()) {
        if (!it->second.version.empty()) {
            auto ig = IgnoreList::Load(dataDir / "ignore.json");
            ig.folderToVersion[folder] = it->second.version;
            ig.Save(dataDir / "ignore.json");
        }
        rec.entries.erase(it);
        rec.Save(dataDir / "installed.json");
    }
    std::ofstream(staged / ".complete").put('1');  // InstallStaged's marker: the staged copy is whole
    return true;
}
}  // namespace mu
