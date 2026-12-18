#pragma once
#include <mu/mods.h>

#include <filesystem>
#include <string>
#include <vector>

namespace mu {
struct ExtractResult {
    bool ok = false;
    std::string error;
};
// Extracts the folder of the archive that holds the mod's .uplugin into stagingModDir
// (replacing it), then writes stagingModDir/.complete. Rejects unsafe paths and name mismatches.
// version, when given, is written as stagingModDir/.version before .complete (see WriteStagedVersion).
ExtractResult ExtractModArchive(const std::filesystem::path& zip, const ModInfo& mod,
                                const std::filesystem::path& stagingModDir, const std::string& version = {});

// A mod from the in-game browser, not installed yet. The folder is the archive's .uplugin stem. Refuses ("You already
// have a folder with this name") when that folder exists in modsDir, disabledDir or stagingRoot. On success
// stagingRoot/<folder> is left exactly as ExtractModArchive leaves an update (.version when given, then .complete).
struct NewModExtract {
    bool ok = false;
    std::string folder, error;
};
NewModExtract ExtractNewModArchive(const std::filesystem::path& zip, const std::filesystem::path& stagingRoot,
                                   const std::filesystem::path& modsDir, const std::filesystem::path& disabledDir,
                                   const std::string& version);

// True when every file of the extracted mod (staging markers aside) exists in installedModDir with the same bytes.
// Files only the installed copy has (configs, logs) do not matter.
bool ModContentMatches(const std::filesystem::path& extractedModDir, const std::filesystem::path& installedModDir);

struct InstallResult {
    std::string folder;
    bool ok = false;
    std::string error;
};
// Installs every complete staging/<Mod> folder into modsDir/<Mod>, keeping the previous
// version in backup/<Mod>. Incomplete staging folders are deleted. Never leaves a mod missing.
std::vector<InstallResult> InstallStaged(const std::filesystem::path& modsDir,
                                         const std::filesystem::path& updaterDataDir);
// Normalizes an archive entry name ('\\' to '/'). False if it is absolute, escapes its root, or has a part Windows
// would write under another name or refuse: a trailing dot or space, <>:"|?* or control characters, or a device
// name such as CON or NUL.
bool SafeArchiveEntryName(std::string name, std::string& out);
}
