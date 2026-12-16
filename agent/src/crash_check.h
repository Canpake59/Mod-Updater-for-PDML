#pragma once
// After a crash that names a mod: ask the player, before the game loads any mod, whether to roll the mod back
// (when the updater just updated it), turn it off, or keep it. See docs/superpowers/specs/2026-12-16-crash-helper-design.md.
#include "agent_core.h"

#include <cstdint>
#include <functional>
#include <string>

namespace mu::agent {
struct CrashPrompt {
    std::string modName, folder, reason;
    bool canRollBack = false;
    std::string previousVersion;  // the backup's .uplugin version, when canRollBack
    // A newer ModWorkshop version (the usual fix after a game update); empty when there is none or the check failed.
    std::string updateVersion;
    std::string updateNote;  // why there is no update to offer, e.g. "ModWorkshop has no newer version yet."
};
enum class CrashChoice { Keep, TurnOff, RollBack, Update };
struct CrashUi {
    std::function<CrashChoice(const CrashPrompt&)> ask;
    // Runs a long job (the update download) while showing `title`; the job reports progress 0..1.
    std::function<void(const std::string& title, const std::function<void(const std::function<void(float)>&)>& job)> work;
};

// For the loader: true when a crash report newer than the last one handled exists. On first use it only records
// "now", so crash reports from before the updater was installed never ask anything.
bool CrashCheckNeeded(const Paths& paths, int64_t now);
// For the helper program: handles the newest unhandled crash report (asking at most once), returns a log line.
// The named mod is checked on ModWorkshop first (ignored versions included), so a newer version can be offered.
std::string RunCrashCheck(const Paths& paths, int64_t now, IHttp& http, const AgentConfig& cfg, const CrashUi& ui);
// Starts exe and waits; past timeoutMs the process is ended (so a forgotten dialog can never act on a running game).
bool RunAndWait(const std::wstring& exe, std::wstring commandLine, unsigned long timeoutMs, std::string* error = nullptr);
// For the loader, after the check and installs: remembers this launch.
void RecordLaunch(const Paths& paths, int64_t now);
}  // namespace mu::agent
