// ModUpdaterAgent.dll: loaded by the stub (dsound.dll proxy) on a background thread.
#include "agent_core.h"
#include "browser.h"
#include "winhttp_client.h"

#include <chrono>
#include <ctime>
#include <fstream>
#include <mutex>
#include <thread>
#include <windows.h>

namespace fs = std::filesystem;

namespace {
HMODULE g_self = nullptr;

fs::path SelfDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, buf, MAX_PATH);
    return fs::path(std::wstring(buf, n)).parent_path();
}

class FileLog {
public:
    explicit FileLog(const fs::path& file) {
        std::error_code ec;
        fs::create_directories(file.parent_path(), ec);
        fs::rename(file, fs::path(file).replace_extension(".old.log"), ec);  // keep the previous launch's log
        out_.open(file, std::ios::binary | std::ios::trunc);
    }
    void operator()(const std::string& line) {
        std::lock_guard lock(mu_);
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &t);
        char ts[32];
        std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);
        out_ << ts << "  " << line << "\r\n";
        out_.flush();
    }
private:
    std::mutex mu_;
    std::ofstream out_;
};

struct StartArgs {
    std::wstring gameRoot;
};

// The in-game browser's worker: list pages, details and thumbnails, so browsing never waits on the update check or
// a download. Wakes when the agent thread hands it a request, and every 250 ms to refresh badges and progress.
void BrowseLoop(mu::agent::Browser* browser, mu::agent::BrowseShared* shared, std::shared_ptr<FileLog> log) {
    for (;;) {
        try {
            {
                std::unique_lock lock(shared->mu);
                shared->cv.wait_for(lock, std::chrono::milliseconds(250), [&] { return shared->pendingBrowse || shared->pendingDetails; });
            }
            browser->RunOnce();
            browser->RefreshFromShared();
        } catch (const std::exception& e) {
            (*log)(std::string("Browse failed: ") + e.what());
        } catch (...) {
            (*log)("Browse failed: unknown error");
        }
    }
}

DWORD WINAPI AgentThread(void* p) {
    std::unique_ptr<StartArgs> args(static_cast<StartArgs*>(p));
    try {
        auto paths = mu::agent::Paths::Resolve(args->gameRoot);
        auto log = std::make_shared<FileLog>(paths.dataDir / "ModUpdater.log");
        auto cfg = mu::agent::LoadConfig(SelfDir() / "ModUpdater.ini");
        const auto modsDir = paths.modsDir.u8string();  // .string() throws on names outside the ANSI code page
        (*log)("ModUpdater agent 0.1.0 started; mods: " + std::string(modsDir.begin(), modsDir.end()));
        if (cfg.apiBase != "https://api.modworkshop.net") (*log)("DEV: api_base_url = " + cfg.apiBase);
        // Thumbnail cache upkeep: drop thumbnails unused for 30 days, keep the cache under 100 MB.
        mu::TrimThumbCache(paths.dataDir / "thumbs", std::filesystem::file_time_type::clock::now());
        mu::agent::WinHttpClient http;
        // The browse worker gets its own HTTP client: WinHTTP sessions are not shared across threads here.
        static mu::agent::WinHttpClient browseHttp;
        static mu::agent::BrowseShared shared;
        static mu::agent::Browser browser(paths, cfg, browseHttp, [log](const std::string& s) { (*log)(s); }, shared);
        std::thread(BrowseLoop, &browser, &shared, log).detach();
        mu::agent::Agent agent(paths, cfg, http, [log](const std::string& s) { (*log)(s); }, &shared);
        agent.RunCheck();
        (*log)("Check complete; watching for requests");
        for (;;) {
            Sleep(250);  // cheap: one small file read; keeps the Update button feeling immediate
            try {
                agent.ProcessRequests();
            } catch (const std::exception& e) {
                (*log)(std::string("Request failed: ") + e.what());
            }
        }
    } catch (...) {
        // Never take the game down.
    }
    return 0;
}
}  // namespace

extern "C" __declspec(dllexport) void ModUpdaterAgentStart(const wchar_t* gameRoot) {
    static bool started = false;
    if (started || !gameRoot) return;
    started = true;
    auto* args = new StartArgs{gameRoot};
    HANDLE h = CreateThread(nullptr, 0, AgentThread, args, 0, nullptr);
    if (h) CloseHandle(h); else delete args;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
