#pragma once
#include <mu/mods.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mu {
struct MwsFile {
    int64_t id = 0;
    std::string name, version, desc, type, createdAt, updatedAt, downloadUrl;
    std::string label;  // the uploader's label, e.g. "PDML", "PAK", "Uncooked files"
    int64_t size = 0;
};

// Parses GET /mods/{id}/files. nullopt on malformed JSON.
std::optional<std::vector<MwsFile>> ParseFilesResponse(std::string_view json);
// Parses GET /mods/{id} and returns its "version".
std::optional<std::string> ParseModVersion(std::string_view json);
// Parses GET /mods/{id} and returns its "changelog" (markdown, as the author wrote it); "" when there is none.
std::optional<std::string> ParseModChangelog(std::string_view json);

// Names an upload by when it was last changed, "upload 2026-11-16 06:34", for files without a version.
// Empty when updated_at does not say.
std::string UploadLabel(const MwsFile& f);

enum class SelectOutcome { Selected, CannotAutoUpdate };
struct Selection {
    SelectOutcome outcome = SelectOutcome::CannotAutoUpdate;
    std::optional<MwsFile> file;
    std::string reason;
};
Selection SelectFile(const std::vector<MwsFile>& files, const ModInfo& mod);

// https on storage.modworkshop.net, or any scheme on extraAllowedHost ("host:port") when non-empty.
bool IsAllowedDownloadUrl(std::string_view url, std::string_view extraAllowedHost);
}
