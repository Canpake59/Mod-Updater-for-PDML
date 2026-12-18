#pragma once
#include <mu/browse.h>
#include <mu/mods.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mu {
// Which file the in-game browser would install, or why it can't (reason is shown to the player).
struct FileChoice {
    std::optional<MwsFile> file;
    std::string reason;
    bool needsFilesList = false;  // ask GET /mods/{id}/files, then ChooseFromFiles
};
// Before any download, from GET /mods/{id}: opt-out, then the primary file (a zip not labelled PAK is chosen;
// rar / 7z can't be installed; anything else needs the files list).
FileChoice ChooseFromDetails(const MwsModDetails& d);
// When ChooseFromDetails needs the files list: SelectFile with the ModWorkshop mod name standing in for the folder.
FileChoice ChooseFromFiles(const MwsModDetails& d, const std::vector<MwsFile>& files);
// The same rules for a dependency, from the record embedded in its parent's details.
FileChoice ChooseForDependency(const MwsDependency& dep);
// After download, before staging: "Contains program files" (.dll .exe .bat .cmd .ps1 .vbs .js .asi .lua), not a
// zip, unsafe paths, no .uplugin, or more than one mod. nullopt when the archive can be staged.
std::optional<std::string> ArchiveProblem(const std::filesystem::path& zip);
// Lowercase, without a leading "[...]" tag and without spaces, '_', '-' and '.'.
std::string NormalizeModName(std::string_view s);
// An installed mod with no ModWorkshop link whose folder, .uplugin name or display name matches mwsName or the
// primary file's name without extension (all normalized). Returns its folder.
std::optional<std::string> MatchUnlinked(const std::vector<ModInfo>& installed, std::string_view mwsName,
                                         std::string_view primaryFileName);
}
