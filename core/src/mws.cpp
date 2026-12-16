#include <mu/mws.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace mu {
std::string UploadLabel(const MwsFile& f) {
    // "2026-11-16T06:34:18.000000Z" -> "upload 2026-11-16 06:34"
    const auto& t = f.updatedAt;
    if (t.size() < 16 || t[4] != '-' || t[7] != '-' || t[10] != 'T' || t[13] != ':') return {};
    return "upload " + t.substr(0, 10) + " " + t.substr(11, 5);
}
namespace {
using nlohmann::json;

std::string Str(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end()) return {};
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number()) return it->dump();
    return {};
}

int64_t Int(const json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_number_integer()) ? it->get<int64_t>() : 0;
}

bool IEquals(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

std::string Lower(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}
}  // namespace

std::optional<std::vector<MwsFile>> ParseFilesResponse(std::string_view text) {
    auto j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    auto data = j.find("data");
    if (data == j.end() || !data->is_array()) return std::nullopt;
    std::vector<MwsFile> out;
    for (const auto& f : *data) {
        if (!f.is_object()) continue;
        MwsFile m;
        m.id = Int(f, "id");
        m.name = Str(f, "name");
        m.version = Str(f, "version");
        m.desc = Str(f, "desc");
        m.type = Str(f, "type");
        m.createdAt = Str(f, "created_at");
        m.updatedAt = Str(f, "updated_at");
        m.downloadUrl = Str(f, "download_url");
        m.label = Str(f, "label");
        m.size = Int(f, "size");
        out.push_back(std::move(m));
    }
    return out;
}

std::optional<std::string> ParseModVersion(std::string_view text) {
    auto j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("version")) return std::nullopt;
    return Str(j, "version");
}

Selection SelectFile(const std::vector<MwsFile>& files, const ModInfo& mod) {
    Selection s;
    // Legacy PAK uploads (label "PAK" or a bare .pak) are for the old ~mods install, never a PDML mod folder.
    std::vector<const MwsFile*> usable;
    for (const auto& f : files)
        if (!IEquals(f.label, "PAK") && !IEquals(f.type, "pak")) usable.push_back(&f);
    if (usable.empty()) {
        s.reason = files.empty() ? "No downloadable files on the mod page"
                                 : "Only PAK files on the mod page; no PDML version to install";
        return s;
    }
    auto newest = [&](auto&& keep) {
        const MwsFile* best = nullptr;
        for (const auto* f : usable)
            if (keep(*f) && (!best || f->createdAt > best->createdAt)) best = f;
        return best;
    };
    // The file named like the mod; else the only file left; else the file the author labelled PDML.
    const MwsFile* best =
        newest([&](const MwsFile& f) { return IEquals(f.name, mod.folder) || IEquals(f.name, mod.upluginName); });
    if (!best && usable.size() == 1) best = usable[0];
    if (!best) best = newest([](const MwsFile& f) { return IEquals(f.label, "PDML"); });
    if (!best) {
        s.reason = "Several files on the mod page and none matches this mod's name";
        return s;
    }
    if (Lower(best->type) != "zip") {
        s.reason = "Download is a " + best->type + " archive; only zip can be installed automatically";
        return s;
    }
    s.outcome = SelectOutcome::Selected;
    s.file = *best;
    return s;
}

bool IsAllowedDownloadUrl(std::string_view url, std::string_view extraAllowedHost) {
    auto hostOf = [&](std::string_view prefix) -> std::optional<std::string> {
        if (url.size() < prefix.size() || !IEquals(url.substr(0, prefix.size()), prefix)) return std::nullopt;
        auto rest = url.substr(prefix.size());
        auto end = rest.find_first_of("/?#");
        return Lower(rest.substr(0, end));
    };
    if (auto h = hostOf("https://"); h && *h == "storage.modworkshop.net") return true;
    if (!extraAllowedHost.empty()) {
        for (auto p : {"http://", "https://"})
            if (auto h = hostOf(p); h && *h == Lower(extraAllowedHost)) return true;
    }
    return false;
}
}  // namespace mu
