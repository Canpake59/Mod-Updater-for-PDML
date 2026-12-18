#include "browser.h"

#include "thumbs.h"

#include <mu/browse_rules.h>
#include <mu/gvas.h>

#include <chrono>
#include <fstream>
#include <thread>
#include <windows.h>

namespace fs = std::filesystem;

namespace mu::agent {
namespace {
constexpr const char* kImageBase = "https://storage.modworkshop.net/mods/images/";
constexpr uint64_t kMaxImageBytes = 8ull << 20;

std::string Utf8(const fs::path& p) {
    const auto s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}

// What the browser needs from BrowseShared, copied under the lock.
struct Snapshot {
    std::vector<ModInfo> installed;
    std::map<int, ModStatus> updaterStatus;
    std::map<int, float> downloading;
    std::set<int> queued;
    std::map<int, std::string> blocked;
};
Snapshot Snap(BrowseShared& s) {
    std::lock_guard lock(s.mu);
    return {s.installed, s.updaterStatus, s.downloading, s.queued, s.blocked};
}

const ModInfo* InstalledById(const Snapshot& s, int64_t id) {
    for (const auto& m : s.installed)
        if (m.mwsId && *m.mwsId == id) return &m;
    return nullptr;
}

std::string ErrorText(const HttpResponse& r, bool details) {
    if (r.status == 0) return kOfflineText;
    if (r.status == 429) return kBusyText;
    if (details && r.status == 404) return "This mod is no longer on ModWorkshop";
    return "ModWorkshop error (HTTP " + std::to_string(r.status) + ")";
}
}  // namespace

HttpResponse ApiGet(IHttp& http, BrowseShared& shared, const std::string& url) {
    using Clock = RequestBudget::Clock;
    {
        std::unique_lock lock(shared.mu);
        if (auto it = shared.apiCache.find(url); it != shared.apiCache.end()) return {200, it->second};
        auto wait = shared.budget.WaitNeeded(Clock::now());
        if (wait > std::chrono::seconds(2)) return {429, {}};
        if (wait.count() > 0) {
            lock.unlock();
            std::this_thread::sleep_for(wait);
            lock.lock();
        }
        shared.budget.Record(Clock::now());
    }
    HttpResponse r = http.Get(url);
    std::lock_guard lock(shared.mu);
    if (r.status == 200) shared.apiCache[url] = r.body;
    if (r.status == 429) shared.budget.BlockUntil(Clock::now() + std::chrono::seconds(60));
    return r;
}

Browser::Browser(Paths paths, AgentConfig cfg, IHttp& http, LogFn log, BrowseShared& shared)
    : paths_(std::move(paths)), cfg_(std::move(cfg)), http_(http), log_(std::move(log)), shared_(shared) {}

bool Browser::RunOnce() {
    std::optional<RequestDoc> req;
    {
        std::lock_guard lock(shared_.mu);
        req.swap(shared_.pendingDetails);  // what the player is looking at now
        if (!req) req.swap(shared_.pendingBrowse);
    }
    if (!req) return false;
    if (req->action == RequestAction::Browse)
        Browse(*req);
    else if (req->action == RequestAction::Details)
        Details(*req);
    return true;
}

void Browser::Browse(const RequestDoc& req) {
    catalogOpen_ = true;
    items_.clear();
    catalog_ = CatalogDoc{};
    catalog_.forRequestId = req.requestId;
    catalog_.page = req.page;
    WriteCatalog();  // status 0: loading
    const auto r = ApiGet(http_, shared_, ListUrl(cfg_.apiBase, req.query, req.sort, req.page, req.category));
    if (r.status != 200) {
        catalog_.status = 2;
        catalog_.errorText = ErrorText(r, false);
        log_("Browse failed: " + catalog_.errorText);
        WriteCatalog();
        return;
    }
    auto page = ParseListResponse(r.body);
    if (!page) {
        catalog_.status = 2;
        catalog_.errorText = "ModWorkshop sent an unexpected answer";
        WriteCatalog();
        return;
    }
    items_ = page->mods;
    catalog_.status = 1;
    catalog_.page = page->page;
    catalog_.totalPages = page->lastPage;
    for (const auto& m : items_)
        catalog_.tiles.push_back({static_cast<int32_t>(m.id), TileName(m.name), m.author, FormatCount(m.downloads), {}, Badge(m)});
    WriteCatalog();
    nextThumb_ = 0;
    ContinueThumbnails();
}

void Browser::ContinueThumbnails() {
    while (catalogOpen_ && catalog_.status == 1 && nextThumb_ < items_.size() && nextThumb_ < catalog_.tiles.size()) {
        {
            std::lock_guard lock(shared_.mu);
            if (shared_.pendingBrowse || shared_.pendingDetails) return;  // the player moved on: answer that first
        }
        const size_t i = nextThumb_++;
        if (items_[i].thumbFile.empty()) continue;
        catalog_.tiles[i].thumbPath = Thumbnail(items_[i].thumbFile, false);
        if (!catalog_.tiles[i].thumbPath.empty()) WriteCatalog();
    }
}

void Browser::Details(const RequestDoc& req) {
    detailsOpen_ = true;
    mod_.reset();
    details_ = DetailsDoc{};
    details_.forRequestId = req.requestId;
    details_.modId = req.modId;
    WriteDetails();  // status 0: loading
    const auto r = ApiGet(http_, shared_, cfg_.apiBase + "/mods/" + std::to_string(req.modId));
    if (r.status != 200) {
        details_.status = 2;
        details_.errorText = ErrorText(r, true);
        WriteDetails();
        return;
    }
    mod_ = ParseModDetails(r.body);
    if (!mod_) {
        details_.status = 2;
        details_.errorText = "ModWorkshop sent an unexpected answer";
        WriteDetails();
        return;
    }
    const auto& m = *mod_;
    details_.status = 1;
    details_.name = m.name;
    details_.author = m.author;
    details_.version = m.version;
    details_.updated = m.updatedAt.substr(0, 10);
    details_.downloads = FormatCount(m.downloads);
    details_.shortDesc = m.shortDesc;
    details_.description = DescToPlainText(m.desc);
    details_.pageUrl = m.pageUrl;
    FillAction(details_);
    WriteDetails();
    if (!m.thumbFile.empty()) {
        details_.imagePath = Thumbnail(m.thumbFile, true);
        if (!details_.imagePath.empty()) WriteDetails();
    }
}

void Browser::FillAction(DetailsDoc& doc) {
    if (!mod_) return;
    const auto& m = *mod_;
    const Snapshot s = Snap(shared_);
    const int id = static_cast<int>(m.id);
    doc.action = 0;
    doc.actionReason.clear();
    doc.linkFolder.clear();
    doc.progress = 0.f;
    if (const ModInfo* inst = InstalledById(s, m.id)) {
        auto st = s.updaterStatus.find(id);
        doc.action = (st != s.updaterStatus.end() && st->second == ModStatus::UpdateAvailable) ? 2 : 1;
        doc.linkFolder = inst->folder;
    } else if (auto d = s.downloading.find(id); d != s.downloading.end()) {
        doc.action = 3;
        doc.progress = d->second;
    } else if (s.queued.count(id)) {
        doc.action = 4;
    } else if (auto folder = MatchUnlinked(s.installed, m.name, m.primary ? m.primary->name : std::string{})) {
        doc.action = 6;
        doc.linkFolder = *folder;
    } else if (auto b = s.blocked.find(id); b != s.blocked.end()) {
        doc.action = IsRetryable(b->second) ? 0 : 5;
        doc.actionReason = b->second;
    } else if (auto c = ChooseFromDetails(m); !c.file && !c.needsFilesList) {
        doc.action = 5;
        doc.actionReason = c.reason;
    }
    doc.deps.clear();
    for (const auto& dep : m.deps) {
        if (dep.optional || dep.modId == kPdmlModId) continue;
        DetailsDep out{dep.name.empty() ? dep.url : dep.name, 0};
        const auto refused = s.blocked.find(static_cast<int>(dep.modId));
        if (InstalledById(s, dep.modId) || s.queued.count(static_cast<int>(dep.modId)))
            out.state = 0;
        else if (refused != s.blocked.end()) {
            out.state = IsRetryable(refused->second) ? 1 : 2;
            // The mod itself was staged without it: say which dependency is missing and why.
            if (doc.action == 4 && doc.actionReason.empty())
                doc.actionReason = out.name + " was not installed: " + refused->second;
        } else if (MatchUnlinked(s.installed, dep.name, dep.primary ? dep.primary->name : std::string{}))
            out.state = 3;
        else {
            // Same rule as the download: no file on the record means the files list decides, not "site only".
            const FileChoice c = ChooseForDependency(dep);
            out.state = (c.file || c.needsFilesList) ? 1 : 2;
        }
        doc.deps.push_back(std::move(out));
    }
}

bool IsRetryable(const std::string& why) {
    return why == kOfflineText || why == kBusyText || why == kDownloadFailedText ||
           why.starts_with("ModWorkshop error") || why == "ModWorkshop sent an unexpected answer" ||
           why == "Could not list the mod's files";
}

int32_t Browser::Badge(const MwsListItem& item) {
    const Snapshot s = Snap(shared_);
    const int id = static_cast<int>(item.id);
    if (InstalledById(s, item.id)) {
        auto st = s.updaterStatus.find(id);
        return (st != s.updaterStatus.end() && st->second == ModStatus::UpdateAvailable) ? 2 : 1;
    }
    if (s.downloading.count(id)) return 3;
    if (s.queued.count(id)) return 4;
    if (MatchUnlinked(s.installed, item.name, {})) return 6;
    const auto b = s.blocked.find(id);
    if ((b != s.blocked.end() && !IsRetryable(b->second)) || item.disableModManagers || !item.hasDownload) return 5;
    return 0;
}

std::string Browser::Thumbnail(const std::string& file, bool full) {
    const fs::path dir = paths_.dataDir / "thumbs";
    std::string stem = fs::path(file).stem().string();
    if (full) stem += "_full";
    const fs::path png = dir / (stem + ".png");
    std::error_code ec;
    if (fs::exists(png, ec)) {
        fs::last_write_time(png, fs::file_time_type::clock::now(), ec);  // "last used", for the cache trim
        return Utf8(png);
    }
    fs::create_directories(dir, ec);
    const fs::path part = dir / (stem + ".part");
    const std::string url = std::string(kImageBase) + (full ? "" : "thumbnail_") + file;
    bool ok = http_.Download(url, part, nullptr, kMaxImageBytes) && ConvertImageToPng(part, png, full ? 1024 : 512);
    fs::remove(part, ec);
    return ok ? Utf8(png) : std::string{};
}

void Browser::RefreshFromShared() {
    ContinueThumbnails();
    if (catalogOpen_ && catalog_.status == 1) {
        for (size_t i = 0; i < items_.size() && i < catalog_.tiles.size(); ++i) catalog_.tiles[i].badge = Badge(items_[i]);
        WriteCatalog();
    }
    if (detailsOpen_ && details_.status == 1) {
        FillAction(details_);
        WriteDetails();
    }
}

void Browser::WriteCatalog() { WriteSlot(kCatalogSlot, ToGvas(catalog_, GameSaveHeader()), lastCatalog_); }
void Browser::WriteDetails() { WriteSlot(kDetailsSlot, ToGvas(details_, GameSaveHeader()), lastDetails_); }

void Browser::WriteSlot(const char* slot, const GvasDoc& doc, std::vector<uint8_t>& last) {
    const auto bytes = WriteSave(doc);
    if (bytes == last) return;  // nothing changed: leave the file alone
    std::error_code ec;
    fs::create_directories(paths_.saveGamesDir, ec);
    const auto target = paths_.saveGamesDir / (std::string(slot) + ".sav");
    const auto tmp = fs::path(target).concat(L".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) return;
    }
    if (MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        last = bytes;
    else
        log_(std::string("Could not write ") + slot + " (error " + std::to_string(GetLastError()) + ")");
}
}
