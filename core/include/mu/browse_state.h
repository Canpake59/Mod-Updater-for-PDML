#pragma once
#include <mu/gvas.h>

#include <cstdint>
#include <string>
#include <vector>

namespace mu {
// Save slots the in-game browser reads; only the agent writes them.
inline constexpr const char* kCatalogSlot = "ModUpdater_Catalog";
inline constexpr const char* kDetailsSlot = "ModUpdater_Details";
inline constexpr const char* kCatalogClass = "/ModUpdater/SaveGame_ModUpdater_Catalog.SaveGame_ModUpdater_Catalog_C";
inline constexpr const char* kDetailsClass = "/ModUpdater/SaveGame_ModUpdater_Details.SaveGame_ModUpdater_Details_C";

// Badge: 0 none, 1 installed, 2 update available, 3 downloading, 4 queued, 5 can't install here, 6 installed, not linked.
struct CatalogTile {
    int32_t modId = 0;
    std::string name, author, downloads, thumbPath;
    int32_t badge = 0;
};
// Status: 0 loading, 1 ready, 2 error.
struct CatalogDoc {
    int32_t forRequestId = 0, status = 0;
    std::string errorText;
    int32_t page = 1, totalPages = 1;
    std::vector<CatalogTile> tiles;
};
// DepState: 0 installed, 1 will be downloaded, 2 must be installed from the site, 3 installed but not linked.
struct DetailsDep {
    std::string name;
    int32_t state = 0;
};
// Action: 0 download, 1 installed, 2 update available, 3 downloading, 4 queued, 5 open mod page only, 6 link.
struct DetailsDoc {
    int32_t forRequestId = 0, status = 0;
    std::string errorText;
    int32_t modId = 0;
    std::string name, author, version, updated, downloads, shortDesc, description, pageUrl, imagePath;
    int32_t action = 0;
    std::string actionReason;
    float progress = 0.f;
    std::string linkFolder;  // the installed folder (Action 1, 2, 6)
    std::vector<DetailsDep> deps;
};

GvasDoc ToGvas(const CatalogDoc& doc, const GvasHeader& header);
GvasDoc ToGvas(const DetailsDoc& doc, const GvasHeader& header);
}
