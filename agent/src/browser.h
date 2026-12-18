#pragma once
#include "agent_core.h"

#include <mu/browse.h>
#include <mu/browse_state.h>
#include <mu/budget.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mu::agent {
inline constexpr const char* kOfflineText = "Can't reach ModWorkshop";
inline constexpr const char* kBusyText = "ModWorkshop is busy, try again in a minute";
inline constexpr const char* kDownloadFailedText = "Download failed";
// A download refusal that may pass next time (network, server, rate limit): Download stays clickable.
bool IsRetryable(const std::string& why);
inline constexpr int kPdmlModId = 59255;

// Shared by the agent thread (requests, update check, downloads) and the browse worker. Hold mu for every access.
struct BrowseShared {
    std::mutex mu;
    std::condition_variable cv;
    std::optional<RequestDoc> pendingBrowse;     // newest page request not started yet (a newer one replaces it)
    std::optional<RequestDoc> pendingDetails;    // newest details request not started yet (a newer one replaces it)
    std::vector<ModInfo> installed;              // after the update check: ScanMods + ApplyInstalledVersions
    std::map<int, ModStatus> updaterStatus;      // ModWorkshop id -> status from the update check
    std::map<int, float> downloading;            // ModWorkshop id -> progress while a Download runs
    std::set<int> queued;                        // ModWorkshop ids staged this launch
    std::map<int, std::string> blocked;          // ModWorkshop id -> reason found at download time
    RequestBudget budget;                        // one API budget for the whole agent
    std::map<std::string, std::string> apiCache; // API URL -> body (200 answers), for this launch
};

// GET an API URL through the shared cache and budget. status 0 = offline, 429 = busy (also when over budget).
HttpResponse ApiGet(IHttp& http, BrowseShared& shared, const std::string& url);

class Browser {
public:
    Browser(Paths paths, AgentConfig cfg, IHttp& http, LogFn log, BrowseShared& shared);
    // Takes a pending details request, else a pending page request, and answers it (writes the catalog or details slot). False if nothing was pending.
    bool RunOnce();
    // Rewrites the open catalog/details from shared (badges, progress) without network, when something changed.
    void RefreshFromShared();

private:
    void Browse(const RequestDoc& req);
    // Fetches the open page's missing thumbnails, stopping when a request is waiting (resumed when idle).
    void ContinueThumbnails();
    void Details(const RequestDoc& req);
    // Thumbnail as a cached PNG; empty on failure. full: the details image (<stem>_full.png, 1024 wide).
    std::string Thumbnail(const std::string& file, bool full);
    int32_t Badge(const MwsListItem& item);
    void FillAction(DetailsDoc& doc);
    void WriteCatalog();
    void WriteDetails();
    void WriteSlot(const char* slot, const GvasDoc& doc, std::vector<uint8_t>& last);

    Paths paths_;
    AgentConfig cfg_;
    IHttp& http_;
    LogFn log_;
    BrowseShared& shared_;
    std::vector<MwsListItem> items_;  // the open page
    size_t nextThumb_ = 0;             // first of items_ whose thumbnail was not tried yet
    std::optional<MwsModDetails> mod_;  // the open details
    CatalogDoc catalog_;
    DetailsDoc details_;
    bool catalogOpen_ = false, detailsOpen_ = false;
    std::vector<uint8_t> lastCatalog_, lastDetails_;
};
}
