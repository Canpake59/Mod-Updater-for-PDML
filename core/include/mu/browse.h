#pragma once
#include <mu/mws.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mu {
// One tile of the in-game browser, from GET /games/853/mods.
struct MwsListItem {
    int64_t id = 0;
    std::string name, author, thumbFile;
    int64_t downloads = 0;
    bool disableModManagers = false, hasDownload = true;
};
struct MwsListPage {
    std::vector<MwsListItem> mods;
    int page = 1, lastPage = 1;
    int64_t total = 0;
};
std::optional<MwsListPage> ParseListResponse(std::string_view json);

// A dependency from GET /mods/{id}; the record of the mod it points to is embedded.
struct MwsDependency {
    int64_t modId = 0;
    bool optional = false, offsite = false;
    std::string name, url;
    bool disableModManagers = false;
    std::optional<MwsFile> primary;
};
struct MwsModDetails {
    int64_t id = 0;
    std::string name, author, version, updatedAt, shortDesc, desc, pageUrl, thumbFile;
    int64_t downloads = 0;
    bool disableModManagers = false;
    std::optional<MwsFile> primary;  // the author's primary download
    std::vector<MwsDependency> deps;
};
std::optional<MwsModDetails> ParseModDetails(std::string_view json);

// A list page of PDML mods (tag 98) for PAYDAY 3 (game 853), 12 a page.
// sort: 0 downloads, 1 bumped_at, 2 published_at, 3 likes, 4 name.
// category: a ModWorkshop category id (subcategories included), 0 for all.
std::string ListUrl(std::string_view apiBase, std::string_view query, int sort, int page, int category = 0);
// A mod description (markdown, sometimes BBCode) as plain text for the details view: markers removed, links kept
// as their text, code and spoiler fences dropped with their content kept, at most maxChars bytes (cut on a UTF-8
// boundary) followed by "… (more on the mod page)".
std::string DescToPlainText(std::string_view markdown, size_t maxChars = 4000);
// The part of a changelog (as the author wrote it) that an update brings: the sections of the versions newer than
// installed, up to and including latest, in the author's order. When installed says no version ("", "upload <date>")
// only latest's section. The whole changelog when it has no version headings or none of them fits.
std::string ChangelogForUpdate(std::string_view changelog, std::string_view installed, std::string_view latest);
// 410 -> "410", 12915 -> "12.9k", 1250000 -> "1.3M".
std::string FormatCount(int64_t n);
// A mod name short enough for a browse tile: at most 40 characters; a longer one is cut to 39, back to the last
// space when there is one in the second half, and ends in "\u2026". Counts characters, never splits one.
std::string TileName(std::string_view name);
}
