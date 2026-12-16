// ModUpdaterCrashCheck.exe: started (and waited for) by the loader at launch when a new crash report exists.
// Shows one dialog for a crash that names a mod; see crash_check.h.
#include "crash_check.h"
#include "winhttp_client.h"

#include <atomic>
#include <thread>

#include <ctime>
#include <fstream>
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' " \
                        "processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
std::wstring W(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

HRESULT CALLBACK OnDialog(HWND wnd, UINT msg, WPARAM, LPARAM, LONG_PTR) {
    if (msg == TDN_CREATED) {  // the game has no window yet; make sure the question is not hidden behind anything
        SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        SetForegroundWindow(wnd);
    }
    return S_OK;
}

mu::agent::CrashChoice Ask(const mu::agent::CrashPrompt& p) {
    const std::wstring name = W(p.modName);
    const std::wstring title = L"PAYDAY 3 crashed because of " + name;
    std::wstring body = W(p.reason);
    if (!p.updateNote.empty()) body += L"\n\n" + W(p.updateNote);
    body += L"\n\nWhat should happen before the game starts?";
    const std::wstring update = L"Update to " + W(p.updateVersion) +
                                L"\nDownloads the newest version from ModWorkshop now, then starts the game. Usually the "
                                L"fix after a game update.";
    const std::wstring rollBack = L"Roll back to " + W(p.previousVersion) +
                                  L"\nPuts back the version you had before the last update. The version that crashed "
                                  L"won't be offered again until the author uploads a newer one.";
    const std::wstring turnOff = L"Turn " + name + L" off\nMoves it out of the Mods folder. You can turn it back on "
                                 L"in the Mod Updater screen (F7).";
    const std::wstring keep = L"Keep it and start\nChanges nothing.";
    std::vector<TASKDIALOG_BUTTON> buttons;
    if (!p.updateVersion.empty()) buttons.push_back({103, update.c_str()});
    if (p.canRollBack) buttons.push_back({100, rollBack.c_str()});
    buttons.push_back({101, turnOff.c_str()});
    buttons.push_back({102, keep.c_str()});

    TASKDIALOGCONFIG cfg{};
    cfg.cbSize = sizeof cfg;
    cfg.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    cfg.pszWindowTitle = L"PAYDAY 3 Mod Updater";
    cfg.pszMainIcon = TD_WARNING_ICON;
    cfg.pszMainInstruction = title.c_str();
    cfg.pszContent = body.c_str();
    cfg.cButtons = static_cast<UINT>(buttons.size());
    cfg.pButtons = buttons.data();
    cfg.nDefaultButton = buttons.front().nButtonID;
    cfg.pfCallback = OnDialog;
    int pressed = 0;
    if (FAILED(TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr))) return mu::agent::CrashChoice::Keep;
    if (pressed == 103) return mu::agent::CrashChoice::Update;
    if (pressed == 100) return mu::agent::CrashChoice::RollBack;
    if (pressed == 101) return mu::agent::CrashChoice::TurnOff;
    return mu::agent::CrashChoice::Keep;
}
struct WorkState {
    const std::function<void(const std::function<void(float)>&)>* job;
    std::atomic<float> progress{0.f};
    std::atomic<bool> done{false};
    std::thread worker;
};

HRESULT CALLBACK OnWork(HWND wnd, UINT msg, WPARAM, LPARAM, LONG_PTR data) {
    auto* w = reinterpret_cast<WorkState*>(data);
    switch (msg) {
        case TDN_CREATED:
            SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SendMessageW(wnd, TDM_ENABLE_BUTTON, IDCANCEL, FALSE);
            SendMessageW(wnd, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM(0, 100));
            w->worker = std::thread([w] {
                (*w->job)([w](float p) { w->progress = p; });
                w->done = true;
            });
            break;
        case TDN_TIMER:
            SendMessageW(wnd, TDM_SET_PROGRESS_BAR_POS, static_cast<WPARAM>(w->progress * 100.f), 0);
            if (w->done) SendMessageW(wnd, TDM_CLICK_BUTTON, IDCANCEL, 0);
            break;
        case TDN_BUTTON_CLICKED:
            return w->done ? S_OK : S_FALSE;  // stays open until the job ends
    }
    return S_OK;
}

void Work(const std::string& title, const std::function<void(const std::function<void(float)>&)>& job) {
    WorkState w;
    w.job = &job;
    const std::wstring heading = W(title);
    TASKDIALOGCONFIG cfg{};
    cfg.cbSize = sizeof cfg;
    cfg.dwFlags = TDF_SHOW_PROGRESS_BAR | TDF_CALLBACK_TIMER;
    cfg.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    cfg.pszWindowTitle = L"PAYDAY 3 Mod Updater";
    cfg.pszMainInstruction = heading.c_str();
    cfg.pszContent = L"The game starts when this is done.";
    cfg.pfCallback = OnWork;
    cfg.lpCallbackData = reinterpret_cast<LONG_PTR>(&w);
    if (FAILED(TaskDialogIndirect(&cfg, nullptr, nullptr, nullptr)) && !w.worker.joinable()) job([](float) {});
    if (w.worker.joinable()) w.worker.join();
}
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc < 2) return 2;
    try {
        const auto paths = mu::agent::Paths::Resolve(argv[1]);
        wchar_t self[MAX_PATH];
        const DWORD n = GetModuleFileNameW(nullptr, self, MAX_PATH);
        const auto cfg = mu::agent::LoadConfig(std::filesystem::path(std::wstring(self, n)).parent_path() / "ModUpdater.ini");
        // Short timeouts: nothing is on screen yet while this mod is checked on ModWorkshop.
        mu::agent::WinHttpClient http(3000);
        mu::agent::CrashUi ui{Ask, Work};
        const std::string result =
            mu::agent::RunCrashCheck(paths, static_cast<int64_t>(std::time(nullptr)), http, cfg, ui);
        std::error_code ec;
        std::filesystem::create_directories(paths.dataDir, ec);
        std::ofstream log(paths.dataDir / "ModUpdater.install.log", std::ios::binary | std::ios::app);
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &t);
        char ts[32];
        std::strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);
        log << ts << "  " << result << "\r\n";
    } catch (...) {
        return 1;
    }
    return 0;
}
