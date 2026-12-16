#pragma once
#include <mu/mods.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace mu {
// What the updater installed, per mod folder. Needed because authors often forget to bump VersionName in the
// .uplugin they upload (FireTypes 1.3 still says 1.1.2), which would offer the same update forever.
struct InstalledVersion {
    std::string version;         // ModWorkshop version that was installed
    std::string upluginVersion;  // what the installed .uplugin said at the time
    std::vector<std::string> files;  // the mod's own files as installed (relative, '/')
    std::string fingerprint;         // ModFingerprint of those files right after installing
    int64_t installedAt = 0;         // Unix seconds; 0 for records written before this field existed
};
struct InstalledVersions {
    std::map<std::string, InstalledVersion> entries;
    static InstalledVersions Load(const std::filesystem::path& file);
    void Save(const std::filesystem::path& file) const;
};
// While a mod's .uplugin still says what it said when we installed it, report the installed ModWorkshop version.
// If the .uplugin changed (updated by hand), it wins.
// With modsDir, also flags mods whose recorded files changed since (ModInfo::changedByHand).
void ApplyInstalledVersions(std::vector<ModInfo>& mods, const InstalledVersions& rec,
                            const std::filesystem::path& modsDir = {});
// Uploads found to differ from the installed files, with a fingerprint of the installed folder at the time,
// so a by-hand change of the folder triggers a new comparison.
struct DifferingUpload {
    std::string upload, fingerprint;
    std::vector<std::string> files;  // the upload's files; the fingerprint covers only these
};
struct DifferingUploads {
    std::map<std::string, DifferingUpload> entries;
    static DifferingUploads Load(const std::filesystem::path& file);
    void Save(const std::filesystem::path& file) const;
};
// A mod folder's own files, relative with '/', sorted; staging markers left out.
std::vector<std::string> ModFiles(const std::filesystem::path& modDir);
// Cheap summary of the given files in modDir (size and last write time each, or missing); changes when any of them
// does. Files the mod writes itself (logs, configs) are not in the list, so they do not change it.
std::string ModFingerprint(const std::filesystem::path& modDir, const std::vector<std::string>& files);

// Records, in a staged mod folder, which ModWorkshop version it is; InstallStaged moves this into installed.json.
void WriteStagedVersion(const std::filesystem::path& stagingModDir, const std::string& version);
}
