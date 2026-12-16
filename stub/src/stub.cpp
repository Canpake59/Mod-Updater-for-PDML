// ModUpdater loader stub: installed as Binaries/Win64/dsound.dll (and WinGDK). All dsound exports are forwarded to
// the real System32 dsound.dll (proxy/dsound_forward.cpp). On load it installs staged mod updates — before the game
// mounts any mod paks — then starts the agent from Mods/ModUpdater on a background thread.
#include "agent_core.h"
#include "crash_check.h"

#include <mu/install.h>

#include <ctime>
#include <fstream>
#include <windows.h>

namespace fs = std::filesystem;

namespace {
std::wstring g_gameRoot;

void Log(const fs::path& dataDir, const std::string& line) {
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    std::ofstream out(dataDir / "ModUpdater.install.log", std::ios::binary | std::ios::app);
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &t);
    char ts[32];
    std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);
    out << ts << "  " << line << "\r\n";
}

// exe is …/PAYDAY3/Binaries/<Platform>/<exe>; the game root (holding Mods/) is two levels above its folder.
std::wstring GameRootFromExe() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    fs::path root = fs::path(std::wstring(buf, n)).parent_path().parent_path().parent_path();
    std::error_code ec;
    return fs::is_directory(root / L"Mods", ec) ? root.wstring() : std::wstring{};
}

void InstallStagedUpdates() {
    const auto paths = mu::agent::Paths::Resolve(g_gameRoot);
    std::error_code ec;
    if (!fs::is_directory(paths.dataDir / L"staging", ec)) return;
    for (const auto& r : mu::InstallStaged(paths.modsDir, paths.dataDir))
        Log(paths.dataDir, r.folder + (r.ok ? ": installed" : ": install failed: " + r.error));
}

// After a crash that names a mod, ask the player before the game loads any mod (ModUpdaterCrashCheck.exe; a separate
// process because showing a dialog here, under the loader lock, can deadlock).
void RunCrashCheckIfNeeded() {
    const auto paths = mu::agent::Paths::Resolve(g_gameRoot);
    if (!mu::agent::CrashCheckNeeded(paths, static_cast<int64_t>(std::time(nullptr)))) return;
    const fs::path exe = fs::path(g_gameRoot) / L"Mods" / L"ModUpdater" / L"Binaries" / L"Win64" / L"ModUpdaterCrashCheck.exe";
    std::error_code ec;
    if (!fs::exists(exe, ec)) return;
    // The game waits for the answer, at most 15 minutes; then the dialog is closed unanswered (= keep).
    std::string error;
    if (!mu::agent::RunAndWait(exe.wstring(), L"\"" + exe.wstring() + L"\" \"" + g_gameRoot + L"\"", 15 * 60 * 1000, &error))
        Log(paths.dataDir, "Crash check: " + error);
}

DWORD WINAPI StartAgent(void*) {
    const fs::path agent = fs::path(g_gameRoot) / L"Mods" / L"ModUpdater" / L"Binaries" / L"Win64" / L"ModUpdaterAgent.dll";
    std::error_code ec;
    if (!fs::exists(agent, ec)) return 0;
    HMODULE h = LoadLibraryExW(agent.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) return 0;
    using StartFn = void (*)(const wchar_t*);
    if (auto start = reinterpret_cast<StartFn>(GetProcAddress(h, "ModUpdaterAgentStart"))) start(g_gameRoot.c_str());
    return 0;
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    try {
        g_gameRoot = GameRootFromExe();
        if (g_gameRoot.empty()) return TRUE;
        RunCrashCheckIfNeeded();
        InstallStagedUpdates();  // also installs a rollback the crash check staged
        // After installing, so a mod installed at this launch counts this launch as "since the update".
        mu::agent::RecordLaunch(mu::agent::Paths::Resolve(g_gameRoot), static_cast<int64_t>(std::time(nullptr)));
        if (HANDLE t = CreateThread(nullptr, 0, StartAgent, nullptr, 0, nullptr)) CloseHandle(t);
    } catch (...) {
        // Never block the game from starting.
    }
    return TRUE;
}
