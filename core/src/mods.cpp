#include <mu/mods.h>

#include <nlohmann/json.hpp>

#include <cctype>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace mu {
namespace {
std::string ToUtf8(const fs::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

std::string GetString(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return {};
    return it->get<std::string>();
}
}  // namespace

std::optional<int> ParseModWorkshopId(std::string_view url) {
    static const std::regex re(R"(^https?://(www\.)?modworkshop\.net/mod/(\d{1,9})(?:[/?#].*)?$)", std::regex::icase);
    std::match_results<std::string_view::const_iterator> m;
    if (!std::regex_match(url.begin(), url.end(), m, re)) return std::nullopt;
    return std::stoi(m[2].str());
}

std::optional<ModInfo> ReadUplugin(const fs::path& upluginFile) {
    std::ifstream in(upluginFile, std::ios::binary);
    if (!in) return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
    auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;

    ModInfo m;
    m.folder = ToUtf8(upluginFile.parent_path().filename());
    m.upluginName = ToUtf8(upluginFile.stem());
    m.displayName = GetString(j, "FriendlyName");
    if (m.displayName.empty()) m.displayName = m.upluginName;
    m.version = GetString(j, "VersionName");
    if (m.version.empty()) m.version = GetString(j, "SemVersion");
    m.modPageUrl = GetString(j, "ModPageURL");
    m.mwsId = ParseModWorkshopId(m.modPageUrl);
    return m;
}

std::vector<ModInfo> ScanMods(const fs::path& modsDir) {
    std::vector<ModInfo> out;
    std::error_code ec;
    // error_code forms throughout: a folder that can't be read is skipped, never an exception in the game.
    for (auto it = fs::directory_iterator(modsDir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_directory(e2)) continue;
        if (_wcsicmp(it->path().filename().c_str(), L"PDML") == 0) continue;
        for (auto f = fs::directory_iterator(it->path(), e2); !e2 && f != fs::directory_iterator(); f.increment(e2)) {
            std::error_code e3;
            if (f->is_regular_file(e3) && _wcsicmp(f->path().extension().c_str(), L".uplugin") == 0) {
                if (auto m = ReadUplugin(f->path())) out.push_back(std::move(*m));
                break;
            }
        }
    }
    // Links the player added for mods whose .uplugin has none (or the wrong one): "Folder = page URL" per line.
    std::ifstream in(modsDir / "ModUpdater" / "ModLinks.txt", std::ios::binary);
    std::string line;
    auto trim = [](std::string s) {
        const auto b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return std::string();
        return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
    };
    for (bool first = true; std::getline(in, line); first = false) {
        if (first && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        const auto eq = line.find('=');
        if (eq == std::string::npos || trim(line).rfind('#', 0) == 0) continue;
        const auto folder = trim(line.substr(0, eq)), url = trim(line.substr(eq + 1));
        const auto id = ParseModWorkshopId(url);
        if (!id) continue;
        for (auto& m : out)
            if (_stricmp(m.folder.c_str(), folder.c_str()) == 0) {
                m.modPageUrl = url;
                m.mwsId = id;
            }
    }
    return out;
}
}  // namespace mu
