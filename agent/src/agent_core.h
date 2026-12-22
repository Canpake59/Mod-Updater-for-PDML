#pragma once
#include <mu/browse.h>
#include <mu/http.h>
#include <mu/ignore.h>
#include <mu/mods.h>
#include <mu/state.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace mu::agent {
struct Paths {
    std::filesystem::path modsDir, saveGamesDir, dataDir;
    std::filesystem::path crashesDir;   // the game's crash reports (Saved/Crashes)
    std::filesystem::path disabledDir;  // mods turned off after a crash (DisabledMods, next to Mods)
    // gameRoot is the folder that holds Mods/ and Binaries/ (…/PAYDAY3/PAYDAY3).
    static Paths Resolve(const std::wstring& gameRoot);
};

struct AgentConfig {
    std::string apiBase = "https://api.modworkshop.net";
    std::string extraAllowedHost;  // host[:port] of a dev api_base_url, also allowed for downloads
    // Largest file downloaded only to compare it with an installed no-version mod (listed size and actual bytes).
    uint64_t compareMaxBytes = 64ull * 1024 * 1024;
};
// Reads [dev] api_base_url from ModUpdater.ini next to the agent; defaults when absent.
AgentConfig LoadConfig(const std::filesystem::path& ini);

using LogFn = std::function<void(const std::string&)>;
struct BrowseShared;  // browser.h

class Agent {
public:
    // shared: the in-game browser's state (browser.h); null when there is no browse worker.
    Agent(Paths paths, AgentConfig cfg, IHttp& http, LogFn log, BrowseShared* shared = nullptr);
    // Forgets any request left from an earlier launch, then checks every mod once and writes the state save.
    void RunCheck();
    // Handles ModUpdater_Request.sav if it holds a RequestId not handled yet. True if a request was handled.
    bool ProcessRequests();

private:
    void WriteState();
    void RunCheckUnguarded();
    // Reads the request file: answers a ping at once and queues anything else for ProcessRequests. Called during
    // the check and during downloads too, so the menu never thinks the agent is missing and no click is lost.
    void PollRequests();
    void Handle(const RequestDoc& req);
    void Update(ModEntry& m);
    // Fetches the changelog from the mod's page for its row in the menu, unless it is already there.
    void LoadChangelog(ModEntry& m);
    // For a mod whose page lists no version: compares the newest upload with the installed files (once per
    // upload) and settles m as up to date or as an update.
    void CompareContents(ModEntry& m);
    ModEntry* FindMod(const std::string& folder);
    // The in-game browser (needs shared_).
    void PublishToShared();  // installed mods and update-check results, for badges and matching
    void DownloadMod(int modId);
    bool DownloadOne(const MwsModDetails& d);
    void LinkMod(const RequestDoc& req);
    std::filesystem::path RequestFile() const;

    Paths paths_;
    AgentConfig cfg_;
    IHttp& http_;
    LogFn log_;
    StateDoc state_;
    std::vector<ModInfo> mods_;
    std::map<std::string, std::string> upluginVersions_;  // folder -> VersionName as the .uplugin says it
    IgnoreList ignore_;
    std::optional<int32_t> lastRequestId_;
    std::deque<RequestDoc> queue_;
    BrowseShared* shared_ = nullptr;
};

std::string NewSessionId();
}
