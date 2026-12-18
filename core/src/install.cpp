#include <mu/install.h>
#include <mu/installed.h>

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>

namespace fs = std::filesystem;

namespace mu {
namespace {
constexpr const wchar_t* kCompleteMarker = L".complete";
constexpr const wchar_t* kVersionMarker = L".version";  // written by WriteStagedVersion
constexpr const wchar_t* kOldPrefix = L".mu-old-";
constexpr const wchar_t* kNewPrefix = L".mu-new-";

std::string ToUtf8(const fs::path& p) {
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
}

fs::path FromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

bool IEquals(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

bool SafeComponent(std::string_view c) {
    if (c.empty() || c.back() == '.' || c.back() == ' ') return false;  // also "." and ".."
    for (unsigned char ch : c)
        if (ch < 0x20 || std::string_view("<>:\"|?*").find(static_cast<char>(ch)) != std::string_view::npos) return false;
    std::string base(c.substr(0, c.find('.')));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    for (auto& ch : base) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    static const char* kDevices[] = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"};
    for (const char* d : kDevices)
        if (base == d) return false;
    if (base.size() == 4 && (base.starts_with("COM") || base.starts_with("LPT")) && base[3] >= '0' && base[3] <= '9')
        return false;
    return true;
}
}  // namespace

bool SafeArchiveEntryName(std::string name, std::string& out) {
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.empty() || name[0] == '/') return false;
    size_t start = 0;
    while (start < name.size()) {
        size_t end = name.find('/', start);
        if (end == std::string::npos) end = name.size();
        if (!SafeComponent(std::string_view(name).substr(start, end - start))) return false;
        start = end + 1;
    }
    out = std::move(name);
    return true;
}

namespace {
void RemoveAllQuiet(const fs::path& p) {
    std::error_code ec;
    fs::remove_all(p, ec);
}

bool StartsWith(const std::wstring& s, const wchar_t* prefix) { return s.rfind(prefix, 0) == 0; }

// Undo a swap that was interrupted by a crash: put the old folder back if the mod is missing.
void RecoverInterrupted(const fs::path& modsDir) {
    std::error_code ec;
    std::vector<fs::path> entries;
    for (const auto& e : fs::directory_iterator(modsDir, ec)) entries.push_back(e.path());
    for (const auto& p : entries) {
        std::wstring name = p.filename().wstring();
        if (StartsWith(name, kNewPrefix)) {
            RemoveAllQuiet(p);
        } else if (StartsWith(name, kOldPrefix)) {
            fs::path target = modsDir / name.substr(wcslen(kOldPrefix));
            if (!fs::exists(target, ec)) fs::rename(p, target, ec);
            else RemoveAllQuiet(p);
        }
    }
}

InstallResult InstallOne(const fs::path& modsDir, const fs::path& staged, const fs::path& backupRoot) {
    InstallResult r;
    r.folder = ToUtf8(staged.filename());
    const std::wstring name = staged.filename().wstring();
    const fs::path target = modsDir / name;
    const fs::path newDir = modsDir / (kNewPrefix + name);
    const fs::path oldDir = modsDir / (kOldPrefix + name);
    std::error_code ec;

    // 1. Copy the staged mod next to the target (works across drives).
    RemoveAllQuiet(newDir);
    fs::copy(staged, newDir, fs::copy_options::recursive, ec);
    if (!ec) fs::remove(newDir / kCompleteMarker, ec);
    if (!ec) fs::remove(newDir / kVersionMarker, ec);
    if (ec) {
        RemoveAllQuiet(newDir);
        r.error = "Could not copy the update into Mods: " + ec.message();
        return r;
    }
    // 2. Move the current version aside (same drive, so this is a rename).
    const bool hadOld = fs::exists(target, ec);
    if (hadOld) {
        fs::rename(target, oldDir, ec);
        if (ec) {
            RemoveAllQuiet(newDir);
            r.error = "Mod files are in use: " + ec.message();
            return r;
        }
    }
    // 3. Move the new version in; on failure put the old one back.
    fs::rename(newDir, target, ec);
    if (ec) {
        std::error_code ec2;
        if (hadOld) fs::rename(oldDir, target, ec2);
        RemoveAllQuiet(newDir);
        r.error = "Could not install the update: " + ec.message();
        return r;
    }
    // 4. Keep only the last previous version as a backup.
    if (hadOld) {
        const fs::path backup = backupRoot / name;
        RemoveAllQuiet(backup);
        fs::create_directories(backupRoot, ec);
        fs::copy(oldDir, backup, fs::copy_options::recursive, ec);
        RemoveAllQuiet(oldDir);
    }
    r.ok = true;  // the caller records the install, then deletes the staged copy
    return r;
}
}  // namespace

bool ModContentMatches(const fs::path& extractedModDir, const fs::path& installedModDir) {
    std::error_code ec;
    if (!fs::is_directory(installedModDir, ec)) return false;
    auto sameBytes = [](const fs::path& a, const fs::path& b) {
        std::error_code e;
        if (fs::file_size(a, e) != fs::file_size(b, e) || e) return false;
        std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
        if (!fa || !fb) return false;
        std::vector<char> ba(1 << 16), bb(1 << 16);
        while (fa && fb) {
            fa.read(ba.data(), static_cast<std::streamsize>(ba.size()));
            fb.read(bb.data(), static_cast<std::streamsize>(bb.size()));
            if (fa.gcount() != fb.gcount() || !std::equal(ba.begin(), ba.begin() + fa.gcount(), bb.begin())) return false;
        }
        return true;
    };
    for (auto it = fs::recursive_directory_iterator(extractedModDir, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const auto rel = fs::relative(it->path(), extractedModDir, ec);
        if (ec) return false;
        if (rel == fs::path(kCompleteMarker) || rel == fs::path(kVersionMarker)) continue;
        if (!fs::is_regular_file(installedModDir / rel, ec) || !sameBytes(it->path(), installedModDir / rel)) return false;
    }
    return !ec;
}

namespace {
// Extracts the folder of the archive that holds its shallowest .uplugin into the directory destFor(stem) returns
// (replaced), after checkStem(stem) accepts it (empty string = accepted, else the error). Writes .version (when
// given) and .complete. Every entry is validated before anything is written.
ExtractResult ExtractCore(const fs::path& zip, const std::function<std::string(const std::string&)>& checkStem,
                          const std::function<fs::path(const std::string&)>& destFor, const std::string& version,
                          std::string* stemOut = nullptr) {
    ExtractResult res;
    std::ifstream in(zip, std::ios::binary);
    if (!in) { res.error = "Could not open the downloaded file"; return res; }
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    mz_zip_archive z{};
    if (bytes.empty() || !mz_zip_reader_init_mem(&z, bytes.data(), bytes.size(), 0)) {
        res.error = "Download is not a valid zip archive";
        return res;
    }
    struct Closer { mz_zip_archive* z; ~Closer() { mz_zip_reader_end(z); } } closer{&z};

    const mz_uint count = mz_zip_reader_get_num_files(&z);
    std::vector<std::string> names(count);
    std::string upluginEntry;
    size_t upluginDepth = SIZE_MAX;
    for (mz_uint i = 0; i < count; ++i) {
        char buf[1024] = {};
        mz_zip_reader_get_filename(&z, i, buf, sizeof(buf));
        if (!SafeArchiveEntryName(buf, names[i])) { res.error = "Archive contains an unsafe path"; return res; }
        if (mz_zip_reader_is_file_a_directory(&z, i)) continue;
        if (!IEquals(ToUtf8(FromUtf8(names[i]).extension()), ".uplugin")) continue;
        size_t depth = static_cast<size_t>(std::count(names[i].begin(), names[i].end(), '/'));
        if (depth < upluginDepth) { upluginDepth = depth; upluginEntry = names[i]; }
    }
    if (upluginEntry.empty()) { res.error = "Archive does not contain a .uplugin file"; return res; }
    const std::string stem = ToUtf8(FromUtf8(upluginEntry).stem());
    if (!SafeComponent(stem)) { res.error = "Archive contains an unsafe path"; return res; }
    if (std::string err = checkStem(stem); !err.empty()) { res.error = err; return res; }
    if (stemOut) *stemOut = stem;
    const size_t slash = upluginEntry.rfind('/');
    const std::string prefix = slash == std::string::npos ? "" : upluginEntry.substr(0, slash + 1);

    const fs::path stagingModDir = destFor(stem);
    RemoveAllQuiet(stagingModDir);
    std::error_code ec;
    fs::create_directories(stagingModDir, ec);
    for (mz_uint i = 0; i < count; ++i) {
        if (mz_zip_reader_is_file_a_directory(&z, i)) continue;
        if (names[i].compare(0, prefix.size(), prefix) != 0) continue;
        size_t size = 0;
        void* data = mz_zip_reader_extract_to_heap(&z, i, &size, 0);
        if (!data) { RemoveAllQuiet(stagingModDir); res.error = "Archive is damaged"; return res; }
        const fs::path dest = stagingModDir / FromUtf8(names[i].substr(prefix.size()));
        fs::create_directories(dest.parent_path(), ec);
        std::ofstream out(dest, std::ios::binary);
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        mz_free(data);
        if (!out) { RemoveAllQuiet(stagingModDir); res.error = "Could not write extracted files"; return res; }
    }
    if (!version.empty()) WriteStagedVersion(stagingModDir, version);
    std::ofstream(stagingModDir / kCompleteMarker).put('1');
    res.ok = true;
    return res;
}

bool ExistsIgnoringCase(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    if (fs::exists(dir / FromUtf8(name), ec)) return true;  // the file system's own case rules (non-ASCII too)
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
        if (IEquals(ToUtf8(it->path().filename()), name)) return true;
    return false;
}
}  // namespace

ExtractResult ExtractModArchive(const fs::path& zip, const ModInfo& mod, const fs::path& stagingModDir,
                                const std::string& version) {
    return ExtractCore(
        zip,
        [&](const std::string& stem) {
            return IEquals(stem, mod.upluginName) || IEquals(stem, mod.folder)
                       ? std::string{}
                       : "Archive is for a different mod (" + stem + ")";
        },
        [&](const std::string&) { return stagingModDir; }, version);
}

NewModExtract ExtractNewModArchive(const fs::path& zip, const fs::path& stagingRoot, const fs::path& modsDir,
                                   const fs::path& disabledDir, const std::string& version) {
    NewModExtract out;
    std::string stem;
    auto r = ExtractCore(
        zip,
        [&](const std::string& s) {
            for (const auto* dir : {&modsDir, &disabledDir, &stagingRoot})
                if (ExistsIgnoringCase(*dir, s)) return std::string("You already have a folder with this name");
            return std::string{};
        },
        [&](const std::string& s) { return stagingRoot / FromUtf8(s); }, version, &stem);
    out.ok = r.ok;
    out.error = r.error;
    if (r.ok) out.folder = stem;
    return out;
}

std::vector<InstallResult> InstallStaged(const fs::path& modsDir, const fs::path& updaterDataDir) {
    std::vector<InstallResult> results;
    RecoverInterrupted(modsDir);
    const fs::path stagingRoot = updaterDataDir / "staging";
    std::error_code ec;
    std::vector<fs::path> staged;
    for (auto it = fs::directory_iterator(stagingRoot, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->is_directory(e2)) staged.push_back(it->path());
    }
    for (const auto& s : staged) {
        // Dot-folders are someone's unfinished work (e.g. the crash dialog's temporary copy), never a mod.
        if (!fs::exists(s / kCompleteMarker, ec) || s.filename().wstring().rfind(L".", 0) == 0) {
            RemoveAllQuiet(s);
            continue;
        }
        std::string stagedVersion;
        if (std::ifstream vin(s / kVersionMarker, std::ios::binary); vin) std::getline(vin, stagedVersion);
        const auto stagedFiles = ModFiles(s);
        results.push_back(InstallOne(modsDir, s, updaterDataDir / "backup"));
        if (results.back().ok && !stagedVersion.empty()) {
            // Remember what we installed, and what its .uplugin says (see installed.h).
            const fs::path recFile = updaterDataDir / "installed.json";
            auto rec = InstalledVersions::Load(recFile);
            std::string upluginVersion;
            std::error_code e2;
            for (auto f = fs::directory_iterator(modsDir / s.filename(), e2); !e2 && f != fs::directory_iterator(); f.increment(e2))
                if (f->path().extension() == ".uplugin")
                    if (auto info = ReadUplugin(f->path())) upluginVersion = info->version;
            const auto installedDir = modsDir / s.filename();
            rec.entries[results.back().folder] = {stagedVersion, upluginVersion, stagedFiles,
                                                  ModFingerprint(installedDir, stagedFiles),
                                                  static_cast<int64_t>(std::time(nullptr))};
            rec.Save(recFile);
        }
        // Only now: a kill before this point just repeats the same install at the next launch.
        if (results.back().ok) RemoveAllQuiet(s);
    }
    return results;
}
}  // namespace mu
