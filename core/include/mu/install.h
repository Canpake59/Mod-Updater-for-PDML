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
}
