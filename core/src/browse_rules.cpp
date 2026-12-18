#include <mu/browse_rules.h>
#include <mu/install.h>

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;

namespace mu {
namespace {
std::string Lower(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}

std::string ArchiveReason(const std::string& type) { return Lower(type) + " archive"; }

FileChoice FromPrimary(const std::optional<MwsFile>& primary, bool optOut) {
    FileChoice c;
    if (optOut) {
        c.reason = "Author asks to download from the site";
        return c;
    }
    if (!primary || primary->downloadUrl.empty()) {
        c.needsFilesList = true;
        return c;
    }
    if (Lower(primary->label) == "pak" || Lower(primary->type) == "pak") {
        c.needsFilesList = true;  // a legacy PAK upload is primary; a PDML file may still be on the page
        return c;
    }
    if (Lower(primary->type) != "zip") {
        c.reason = ArchiveReason(primary->type);
        return c;
    }
    c.file = primary;
    return c;
}

const std::set<std::string> kProgramExts = {".dll", ".exe", ".bat", ".cmd", ".ps1", ".vbs", ".js", ".asi", ".lua"};
}  // namespace

FileChoice ChooseFromDetails(const MwsModDetails& d) { return FromPrimary(d.primary, d.disableModManagers); }

FileChoice ChooseFromFiles(const MwsModDetails& d, const std::vector<MwsFile>& files) {
    FileChoice c;
    if (d.disableModManagers) {
        c.reason = "Author asks to download from the site";
        return c;
    }
    if (files.empty()) {
        c.reason = "No download on the mod page";
        return c;
    }
    ModInfo asMod;
    asMod.folder = asMod.upluginName = asMod.displayName = d.name;
    Selection s = SelectFile(files, asMod);
    if (s.outcome == SelectOutcome::Selected && s.file) {
        c.file = s.file;
        return c;
    }
    if (s.reason.rfind("Several files", 0) == 0) {
        c.reason = "Several files; pick one on the site";
    } else if (s.reason.rfind("Download is a ", 0) == 0) {
        // "Download is a rar archive; ..." -> "rar archive"
        const auto type = s.reason.substr(14, s.reason.find(' ', 14) - 14);
        c.reason = ArchiveReason(type);
    } else if (s.reason.rfind("No downloadable files", 0) == 0) {
        c.reason = "No download on the mod page";
    } else {
        c.reason = s.reason;
    }
    return c;
}

FileChoice ChooseForDependency(const MwsDependency& dep) {
    if (dep.offsite) {
        FileChoice c;
        c.reason = "Download is on another site";
        return c;
    }
    return FromPrimary(dep.primary, dep.disableModManagers);
}

std::optional<std::string> ArchiveProblem(const fs::path& zip) {
    std::ifstream in(zip, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    mz_zip_archive z{};
    if (bytes.empty() || !mz_zip_reader_init_mem(&z, bytes.data(), bytes.size(), 0))
        return "Download is not a valid zip archive";
    struct Closer { mz_zip_archive* z; ~Closer() { mz_zip_reader_end(z); } } closer{&z};

    size_t shallowest = SIZE_MAX, atShallowest = 0;
    const mz_uint count = mz_zip_reader_get_num_files(&z);
    for (mz_uint i = 0; i < count; ++i) {
        char buf[1024] = {};
        mz_zip_reader_get_filename(&z, i, buf, sizeof(buf));
        std::string name;
        if (!SafeArchiveEntryName(buf, name)) return "Archive contains an unsafe path";
        if (mz_zip_reader_is_file_a_directory(&z, i)) continue;
        const size_t slash = name.rfind('/');
        const size_t dot = name.rfind('.');
        const std::string ext =
            (dot == std::string::npos || (slash != std::string::npos && dot < slash)) ? std::string{} : Lower(name.substr(dot));
        if (kProgramExts.count(ext)) return "Contains program files";
        if (ext == ".uplugin") {
            const size_t depth = static_cast<size_t>(std::count(name.begin(), name.end(), '/'));
            if (depth < shallowest) {
                shallowest = depth;
                atShallowest = 1;
            } else if (depth == shallowest) {
                ++atShallowest;
            }
        }
    }
    if (shallowest == SIZE_MAX) return "Not a PDML mod (no .uplugin in the download)";
    if (atShallowest > 1) return "Archive holds more than one mod";
    return std::nullopt;
}

std::string NormalizeModName(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    if (!s.empty() && s.front() == '[') {
        const size_t close = s.find(']');
        if (close != std::string_view::npos) s.remove_prefix(close + 1);
    }
    std::string out;
    for (unsigned char c : s)
        if (c != ' ' && c != '_' && c != '-' && c != '.') out += static_cast<char>(std::tolower(c));
    return out;
}

std::optional<std::string> MatchUnlinked(const std::vector<ModInfo>& installed, std::string_view mwsName,
                                         std::string_view primaryFileName) {
    std::string file(primaryFileName);
    if (const size_t dot = file.rfind('.'); dot != std::string::npos) file.resize(dot);
    const std::string a = NormalizeModName(mwsName), b = NormalizeModName(file);
    for (const auto& m : installed) {
        if (m.mwsId) continue;
        for (const auto* n : {&m.folder, &m.upluginName, &m.displayName}) {
            const std::string x = NormalizeModName(*n);
            if (!x.empty() && (x == a || x == b)) return m.folder;
        }
    }
    return std::nullopt;
}
}
