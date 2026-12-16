#include "crash_check.h"

#include <mu/checker.h>
#include <mu/crash.h>
#include <mu/ignore.h>
#include <mu/mws.h>
#include <mu/install.h>
#include <mu/installed.h>
#include <mu/mods.h>

#include <windows.h>

namespace fs = std::filesystem;

namespace mu::agent {
namespace {
fs::path StateFile(const Paths& p) { return p.dataDir / "crash.json"; }

std::string Reason(const std::string& message) {
    if (message.find("ObjectSerializationError") != std::string::npos || message.find("Bad export") != std::string::npos)
        return "This usually means the mod was made for an older version of the game.";
    return "The game's crash report names this mod.";
}
}  // namespace

bool CrashCheckNeeded(const Paths& paths, int64_t now) {
    auto state = CrashState::Load(StateFile(paths));
    if (!state) {
        CrashState first;
        first.handledUntil = now;
        first.Save(StateFile(paths));
        return false;
    }
    return !CrashReportsAfter(paths.crashesDir, state->handledUntil).empty();
}

std::string RunCrashCheck(const Paths& paths, int64_t now, IHttp& http, const AgentConfig& cfg, const CrashUi& ui) {
    const auto& ask = ui.ask;
    auto state = CrashState::Load(StateFile(paths)).value_or(CrashState{now, {}});
    const auto crashes = CrashReportsAfter(paths.crashesDir, state.handledUntil);
    if (crashes.empty()) return "No new crash report";
    const auto& crash = crashes.back();
    state.handledUntil = crash.time;  // asked about once, whatever happens next
    state.Save(StateFile(paths));

    const auto mods = ScanMods(paths.modsDir);
    const auto mod = FindCrashMod(crash.message, mods, paths.modsDir);
    if (!mod) return "Crash " + crash.id + " names no installed mod";
    // Like PDML: turning off the updater would also remove this dialog and the TURN ON screen, so never offer it.
    if (_stricmp(mod->upluginName.c_str(), "ModUpdater") == 0)
        return "Crash " + crash.id + " names the updater itself; no dialog";

    CrashPrompt prompt;
    prompt.modName = mod->displayName.empty() ? mod->folder : mod->displayName;
    prompt.folder = mod->folder;
    prompt.reason = Reason(crash.message);
    const auto folderPath = fs::path(std::u8string(mod->folder.begin(), mod->folder.end()));
    const auto rec = InstalledVersions::Load(paths.dataDir / "installed.json");
    if (auto it = rec.entries.find(mod->folder); it != rec.entries.end() && it->second.installedAt > 0) {
        const auto backups = ScanMods(paths.dataDir / "backup");
        for (const auto& b : backups)
            if (b.folder == mod->folder) prompt.previousVersion = b.version.empty() ? "the previous version" : b.version;
        std::vector<int64_t> crashTimes;
        for (const auto& c : CrashReportsAfter(paths.crashesDir, it->second.installedAt - 1)) crashTimes.push_back(c.time);
        prompt.canRollBack = !prompt.previousVersion.empty() &&
                             EveryLaunchSinceCrashed(it->second.installedAt, state.launches, crashTimes, now);
    }
    if (!prompt.canRollBack) prompt.previousVersion.clear();

    // Usually the game was updated and the mod needs its newer version: check ModWorkshop for this mod only.
    std::string downloadUrl;
    ModInfo checked = *mod;
    if (!checked.mwsId) {
        prompt.updateNote = "It has no ModWorkshop link, so it can't be updated from here.";
    } else {
        std::vector<ModInfo> one{checked};
        ApplyInstalledVersions(one, rec);
        checked = one[0];
        const auto result = CheckForUpdates(one, http, cfg.apiBase, IgnoreList{}, "crash-check");
        const ModEntry* e = result.mods.empty() ? nullptr : &result.mods[0];
        const bool newer = e && (e->status == ModStatus::UpdateAvailable || e->needsContentCheck) && !e->downloadUrl.empty();
        if (newer && IsAllowedDownloadUrl(e->downloadUrl, cfg.extraAllowedHost)) {
            prompt.updateVersion = e->latestVersion;
            downloadUrl = e->downloadUrl;
        } else if (e && (e->status == ModStatus::Error || (e->status == ModStatus::CannotAutoUpdate && !newer))) {
            prompt.updateNote = "Couldn't check ModWorkshop for a newer version.";
        } else {
            prompt.updateNote = "ModWorkshop has no newer version yet.";
        }
    }

    const std::string head = "Crash " + crash.id + " names " + mod->folder + ": ";
    for (;;) {
        std::string error;
        switch (ask(prompt)) {
            case CrashChoice::Update: {
                bool ok = false;
                ui.work("Updating " + prompt.modName + " to " + prompt.updateVersion,
                        [&](const std::function<void(float)>& progress) {
                          try {
                            std::error_code ec;
                            const auto zip = paths.dataDir / "downloads" / (folderPath.wstring() + L".zip");
                            fs::create_directories(zip.parent_path(), ec);
                            if (!http.Download(downloadUrl, zip, progress)) {
                                error = "the download failed";
                                fs::remove(zip, ec);
                                return;
                            }
                            // Extracted beside the staging slot first: a failure must not cost an update the agent
                            // already staged for this mod. (InstallStaged drops the dot-folder if left incomplete.)
                            const auto staged = paths.dataDir / "staging" / folderPath;
                            const auto temp = paths.dataDir / "staging" / (L".crash-" + folderPath.wstring());
                            fs::remove_all(temp, ec);
                            const auto r = ExtractModArchive(zip, checked, temp, prompt.updateVersion);
                            fs::remove(zip, ec);
                            if (!r.ok) {
                                error = r.error;
                                fs::remove_all(temp, ec);
                                return;
                            }
                            fs::remove_all(staged, ec);
                            fs::rename(temp, staged, ec);
                            if (ec) {
                                error = ec.message();
                                fs::remove_all(temp, ec);
                                return;
                            }
                            ok = true;
                          } catch (const std::exception& ex) {
                            error = ex.what();
                          } catch (...) {
                            error = "unexpected error";
                          }
                        });
                if (ok) return head + "updating to " + prompt.updateVersion;
                prompt.updateNote = "The update to " + prompt.updateVersion + " failed (" + error + ").";
                prompt.updateVersion.clear();
                continue;  // ask again without the update
            }
            case CrashChoice::TurnOff: {
                // An update already downloaded for this mod would be installed right back by the loader.
                std::error_code ec;
                fs::remove_all(paths.dataDir / "staging" / folderPath, ec);
            }
                return head + (DisableMod(paths.modsDir, paths.disabledDir, mod->folder, &error)
                                   ? "turned off"
                                   : "turning off failed: " + error);
            case CrashChoice::RollBack:
                return head + (StageRollback(paths.dataDir, mod->folder, &error) ? "rolling back to " + prompt.previousVersion
                                                                                 : "rollback failed: " + error);
            case CrashChoice::Keep:
                return head + "kept";
        }
    }
}

bool RunAndWait(const std::wstring& exe, std::wstring commandLine, unsigned long timeoutMs, std::string* error) {
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        if (error) *error = "could not start: error " + std::to_string(GetLastError());
        return false;
    }
    const DWORD waited = WaitForSingleObject(pi.hProcess, timeoutMs);
    bool ok = waited == WAIT_OBJECT_0;
    if (!ok) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);
        if (error) *error = "timed out; stopped it";
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return ok;
}

void RecordLaunch(const Paths& paths, int64_t now) {
    auto state = CrashState::Load(StateFile(paths)).value_or(CrashState{now, {}});
    state.RecordLaunch(now);
    state.Save(StateFile(paths));
}
}  // namespace mu::agent
