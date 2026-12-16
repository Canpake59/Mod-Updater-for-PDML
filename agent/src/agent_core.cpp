#include "agent_core.h"

#include <mu/crash.h>

#include <mu/checker.h>
#include <mu/gvas.h>
#include <mu/install.h>
#include <mu/installed.h>
#include <mu/mws.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <windows.h>
#include <objbase.h>

namespace fs = std::filesystem;

namespace mu::agent {
namespace {
std::string Trim(std::string s) {
    const char* ws = " \t\r\n";
    s.erase(0, s.find_first_not_of(ws));
    s.erase(s.find_last_not_of(ws) + 1);
    return s;
}

std::optional<std::vector<uint8_t>> ReadAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::optional<RequestDoc> ReadRequest(const fs::path& p) {
    auto bytes = ReadAll(p);
    if (!bytes) return std::nullopt;
    auto doc = ParseSave(*bytes);
    if (!doc) return std::nullopt;
    return FromGvas(*doc);
}

fs::path LocalAppData() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    return (n > 0 && n < MAX_PATH) ? fs::path(buf) : fs::temp_directory_path();
}
}  // namespace

Paths Paths::Resolve(const std::wstring& gameRoot) {
    Paths p;
    p.modsDir = fs::path(gameRoot) / L"Mods";
    const auto saved = LocalAppData() / L"PAYDAY3" / L"Saved";
    p.saveGamesDir = saved / L"SaveGames";
    p.dataDir = saved / L"ModUpdater";
    p.crashesDir = saved / L"Crashes";
    p.disabledDir = fs::path(gameRoot) / L"DisabledMods";
    return p;
}

AgentConfig LoadConfig(const fs::path& ini) {
    AgentConfig c;
    std::ifstream in(ini);
    std::string line, section;
    while (std::getline(in, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') { section = line.substr(1, line.size() - 2); continue; }
        auto eq = line.find('=');
        if (eq == std::string::npos || section != "dev") continue;
        if (Trim(line.substr(0, eq)) != "api_base_url") continue;
        std::string url = Trim(line.substr(eq + 1));
        while (!url.empty() && url.back() == '/') url.pop_back();
        auto scheme = url.find("://");
        if (url.empty() || scheme == std::string::npos) continue;
        c.apiBase = url;
        auto rest = url.substr(scheme + 3);
        c.extraAllowedHost = rest.substr(0, rest.find('/'));
    }
    return c;
}

std::string NewSessionId() {
    GUID g{};
    if (FAILED(CoCreateGuid(&g))) return std::to_string(GetTickCount64());
    char buf[40];
    snprintf(buf, sizeof buf, "%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X", g.Data1, g.Data2, g.Data3, g.Data4[0],
             g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}

Agent::Agent(Paths paths, AgentConfig cfg, IHttp& http, LogFn log)
    : paths_(std::move(paths)), cfg_(std::move(cfg)), http_(http), log_(std::move(log)) {}

fs::path Agent::RequestFile() const { return paths_.saveGamesDir / (std::string(kRequestSlot) + ".sav"); }

void Agent::RunCheck() {
    try {
        RunCheckUnguarded();
        return;
    } catch (const std::exception& ex) {
        log_(std::string("Check failed: ") + ex.what());
    } catch (...) {
        log_("Check failed: unknown error");
    }
    // Keep going: finish the state so the menu isn't left on "Checking...", and keep answering requests.
    state_.checkComplete = true;
    WriteState();
}

void Agent::RunCheckUnguarded() {
    // A request left from an earlier launch must never be replayed.
    if (auto stale = ReadRequest(RequestFile())) lastRequestId_ = stale->requestId;
    std::error_code ec;
    fs::remove(RequestFile(), ec);

    ignore_ = IgnoreList::Load(paths_.dataDir / "ignore.json");
    mods_ = ScanMods(paths_.modsDir);
    upluginVersions_.clear();
    for (const auto& m : mods_) upluginVersions_[m.folder] = m.version;
    ApplyInstalledVersions(mods_, InstalledVersions::Load(paths_.dataDir / "installed.json"), paths_.modsDir);
    state_ = StateDoc{};
    state_.sessionId = NewSessionId();
    WriteState();
    log_("Checking " + std::to_string(mods_.size()) + " mods against " + cfg_.apiBase);
    {
        auto done = CheckForUpdates(mods_, http_, cfg_.apiBase, ignore_, state_.sessionId, [this] { PollRequests(); });
        done.lastRequestId = state_.lastRequestId;  // pings answered during the check
        done.checkComplete = false;                  // until the content comparisons are done too
        state_ = std::move(done);
    }
    for (auto& m : state_.mods)
        if (m.needsContentCheck) CompareContents(m);
    // Mods turned off after a crash: listed so they can be turned back on; not checked online.
    for (const auto& d : ScanDisabledMods(paths_.disabledDir)) {
        ModEntry e;
        e.folder = d.folder;
        e.displayName = d.displayName;
        e.installedVersion = d.version;
        e.modPageUrl = d.modPageUrl;
        e.updateNote = "Turn it back on to load it at the next launch.";
        e.status = ModStatus::TurnedOff;
        state_.mods.push_back(std::move(e));
    }
    state_.checkComplete = true;
    // Updates first, then problems, then everything that needs nothing, and last the mods with no ModWorkshop
    // link (nothing the updater can ever do for them). Alphabetical by name within each group.
    auto rank = [](const ModEntry& m) {
        switch (m.status) {
            case ModStatus::UpdateAvailable: case ModStatus::Downloading: case ModStatus::Downloaded: return 0;
            case ModStatus::Error: return 1;
            case ModStatus::CannotAutoUpdate: return m.errorText == kNoModWorkshopLink ? 5 : 2;
            case ModStatus::TurnedOff: case ModStatus::TurnedOn: return 2;
            case ModStatus::Ignored: return 3;
            default: return 4;
        }
    };
    auto lower = [](const ModEntry& m) {
        std::string s = m.displayName.empty() ? m.folder : m.displayName;
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::stable_sort(state_.mods.begin(), state_.mods.end(), [&](const ModEntry& a, const ModEntry& b) {
        const int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : lower(a) < lower(b);
    });
    for (const auto& m : state_.mods)
        log_(m.folder + ": installed '" + m.installedVersion + "', latest '" + m.latestVersion + "', status " +
             std::to_string(static_cast<int>(m.status)) + (m.errorText.empty() ? "" : " (" + m.errorText + ")"));
    WriteState();
}

void Agent::WriteState() {
    std::error_code ec;
    fs::create_directories(paths_.saveGamesDir, ec);
    const auto bytes = WriteSave(ToGvas(state_, GameSaveHeader(), kStateClass));
    const auto target = paths_.saveGamesDir / (std::string(kStateSlot) + ".sav");
    const auto tmp = fs::path(target).concat(L".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) { log_("Could not write " + tmp.string()); return; }
    }
    if (!MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        log_("Could not replace state save (error " + std::to_string(GetLastError()) + ")");
}

ModEntry* Agent::FindMod(const std::string& folder) {
    for (auto& m : state_.mods)
        if (m.folder == folder) return &m;
    return nullptr;
}

void Agent::PollRequests() {
    auto req = ReadRequest(RequestFile());
    if (!req || (lastRequestId_ && *lastRequestId_ == req->requestId)) return;
    lastRequestId_ = req->requestId;
    state_.lastRequestId = req->requestId;
    if (req->action != RequestAction::Ping) queue_.push_back(std::move(*req));
    WriteState();  // acknowledges the request
}

bool Agent::ProcessRequests() {
    const auto before = lastRequestId_;
    PollRequests();
    bool handled = lastRequestId_ != before;
    while (!queue_.empty()) {
        auto req = std::move(queue_.front());
        queue_.pop_front();
        Handle(req);
        handled = true;
    }
    return handled;
}

void Agent::Handle(const RequestDoc& request) {
    RequestDoc req = request;
    if (req.action == RequestAction::Update && req.modFolders.size() == 1 && req.modFolders[0] == "*") {
        req.modFolders.clear();
        for (const auto& m : state_.mods)
            if (m.status == ModStatus::UpdateAvailable) req.modFolders.push_back(m.folder);
    }
    log_("Request " + std::to_string(req.requestId) + ", action " + std::to_string(static_cast<int>(req.action)));
    for (const auto& folder : req.modFolders) {
        ModEntry* m = FindMod(folder);
        if (!m) { log_("Unknown mod in request: " + folder); continue; }
        switch (req.action) {
            case RequestAction::Update: Update(*m); break;
            case RequestAction::Ignore:
                if (m->latestVersion.empty()) break;
                ignore_.folderToVersion[m->folder] = m->latestVersion;
                if (m->status == ModStatus::UpdateAvailable) m->status = ModStatus::Ignored;
                break;
            case RequestAction::Unignore:
                ignore_.folderToVersion.erase(m->folder);
                if (m->status == ModStatus::Ignored) m->status = ModStatus::UpdateAvailable;
                break;
            case RequestAction::TurnOn: {
                if (m->status != ModStatus::TurnedOff) break;
                std::string error;
                if (EnableMod(paths_.modsDir, paths_.disabledDir, m->folder, &error)) {
                    m->status = ModStatus::TurnedOn;
                    m->updateNote.clear();
                } else {
                    log_(m->folder + ": could not turn on: " + error);
                    m->status = ModStatus::Error;
                    m->errorText = "Could not turn it back on: " + error;
                }
                break;
            }
            default: break;
        }
    }
    if (req.action != RequestAction::Update) ignore_.Save(paths_.dataDir / "ignore.json");
    WriteState();
}

void Agent::Update(ModEntry& m) {
    const bool retry = m.status == ModStatus::Error && !m.downloadUrl.empty();
    if (m.status != ModStatus::UpdateAvailable && m.status != ModStatus::Ignored && !retry) {
        log_(m.folder + ": not updatable (status " + std::to_string(static_cast<int>(m.status)) + ")");
        return;
    }
    const ModInfo* info = nullptr;
    for (const auto& i : mods_)
        if (i.folder == m.folder) info = &i;
    auto fail = [&](const std::string& why) {
        m.status = ModStatus::Error;
        m.errorText = why;
        m.progress = 0.f;
        log_(m.folder + ": " + why);
    };
    if (!info || m.downloadUrl.empty()) return fail("No download available");
    if (!IsAllowedDownloadUrl(m.downloadUrl, cfg_.extraAllowedHost)) return fail("Download host not allowed: " + m.downloadUrl);

    m.status = ModStatus::Downloading;
    m.errorText.clear();
    m.progress = 0.f;
    WriteState();
    std::error_code ec;
    const auto zip = paths_.dataDir / "downloads" / (m.folder + ".zip");
    fs::create_directories(zip.parent_path(), ec);
    std::chrono::steady_clock::time_point last{};
    log_(m.folder + ": downloading " + m.downloadUrl);
    const bool ok = http_.Download(m.downloadUrl, zip, [&](float p) {
        m.progress = p;
        auto now = std::chrono::steady_clock::now();
        if (now - last >= std::chrono::milliseconds(250)) { last = now; WriteState(); PollRequests(); }
    });
    if (!ok) { fs::remove(zip, ec); return fail("Download failed"); }
    auto r = ExtractModArchive(zip, *info, paths_.dataDir / "staging" / m.folder, m.latestVersion);
    fs::remove(zip, ec);
    if (!r.ok) {
        fs::remove_all(paths_.dataDir / "staging" / m.folder, ec);
        return fail(r.error);
    }
    m.status = ModStatus::Downloaded;
    m.progress = 1.f;
    log_(m.folder + ": staged " + m.latestVersion + ", installs at next launch");
}
void Agent::CompareContents(ModEntry& m) {
    // Bounded (listed size and actual bytes) so a launch never pulls a huge file just to compare.
    // Uploads already found to differ, valid while the installed folder is unchanged (a by-hand update changes
    // it, and then the upload is compared again).
    const auto differsFile = paths_.dataDir / "differs.json";
    auto differs = DifferingUploads::Load(differsFile);
    const auto installedDir = paths_.modsDir / m.folder;
    auto settle = [&](ModStatus s) {
        m.status = s;
        m.errorText.clear();
        m.needsContentCheck = false;
    };
    if (auto it = differs.entries.find(m.folder); it != differs.entries.end() && it->second.upload == m.latestVersion &&
                                                  it->second.fingerprint == ModFingerprint(installedDir, it->second.files))
        return settle(ModStatus::UpdateAvailable);
    if (m.downloadUrl.empty() || !IsAllowedDownloadUrl(m.downloadUrl, cfg_.extraAllowedHost)) return;
    if (m.fileSize < 0 || static_cast<uint64_t>(m.fileSize) > cfg_.compareMaxBytes) {
        if (m.status == ModStatus::CannotAutoUpdate)
            m.errorText = "ModWorkshop lists no version, and the file is too large to compare";
        return;
    }
    const ModInfo* info = nullptr;
    for (const auto& i : mods_)
        if (i.folder == m.folder) info = &i;
    if (!info) return;

    std::error_code ec;
    const auto zip = paths_.dataDir / "downloads" / (m.folder + ".compare.zip");
    const auto dir = paths_.dataDir / "compare" / m.folder;
    fs::create_directories(zip.parent_path(), ec);
    log_(m.folder + ": no version listed; comparing " + m.latestVersion + " with the installed files");
    std::chrono::steady_clock::time_point last{};
    const bool downloaded = http_.Download(m.downloadUrl, zip, [&](float) {
        auto now = std::chrono::steady_clock::now();
        if (now - last >= std::chrono::milliseconds(250)) { last = now; PollRequests(); }
    }, cfg_.compareMaxBytes);
    const auto extracted = downloaded ? ExtractModArchive(zip, *info, dir) : ExtractResult{false, "Download failed"};
    fs::remove(zip, ec);
    if (!extracted.ok) {
        fs::remove_all(dir, ec);
        log_(m.folder + ": could not compare (" + extracted.error + ")");
        return;  // stays "can't update automatically"; tried again next launch
    }
    const bool same = ModContentMatches(dir, installedDir);
    const auto files = ModFiles(dir);
    fs::remove_all(dir, ec);
    if (same) {
        // Remember it like an install, so later launches know this upload without downloading it.
        auto rec = InstalledVersions::Load(paths_.dataDir / "installed.json");
        rec.entries[m.folder] =
            InstalledVersion{m.latestVersion, upluginVersions_[m.folder], files, ModFingerprint(installedDir, files)};
        rec.Save(paths_.dataDir / "installed.json");
        if (differs.entries.erase(m.folder)) differs.Save(differsFile);
        m.installedVersion = m.latestVersion;
        log_(m.folder + ": installed files match " + m.latestVersion);
        return settle(ModStatus::UpToDate);
    }
    differs.entries[m.folder] = DifferingUpload{m.latestVersion, ModFingerprint(installedDir, files), files};
    differs.Save(differsFile);
    log_(m.folder + ": installed files differ from " + m.latestVersion);
    settle(ModStatus::UpdateAvailable);
}
}  // namespace mu::agent
