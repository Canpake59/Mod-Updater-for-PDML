#pragma once
#include <mu/mods.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mu {
// One game crash report: Saved/Crashes/<id>/CrashContext.runtime-xml.
struct CrashReport {
    std::string id;        // folder name
    int64_t time = 0;      // TimeOfCrash, Unix seconds (UTC)
    std::string message;   // ErrorMessage, XML entities decoded
    std::string type;      // CrashType: Crash, Assert, Hang, GPUCrash, Ensure (non-fatal)...
};

std::optional<CrashReport> ReadCrashReport(const std::filesystem::path& crashDir);
// Reports dated after `after` (Unix seconds), oldest first.
std::vector<CrashReport> CrashReportsAfter(const std::filesystem::path& crashesDir, int64_t after);
// Unreal asset paths a crash message names, in order, e.g. "/SightReticle/UI/WBP_SightSizeControls".
std::vector<std::string> CrashAssetPaths(std::string_view message);
// The installed mod a crash message names: by the path's first part (the plugin's name), or for /Game/ paths by
// the one mod whose .utoc/.pak lists the asset. nullopt when none, or more than one, matches.
std::optional<ModInfo> FindCrashMod(std::string_view message, const std::vector<ModInfo>& mods,
                                    const std::filesystem::path& modsDir);

// crash.json in the updater's data folder: the newest crash report already handled and recent launch times.
struct CrashState {
    int64_t handledUntil = 0;
    std::vector<int64_t> launches;  // Unix seconds, oldest first, at most kMaxLaunches
    static constexpr size_t kMaxLaunches = 20;
    static std::optional<CrashState> Load(const std::filesystem::path& file);  // nullopt when missing/unreadable
    void Save(const std::filesystem::path& file) const;
    void RecordLaunch(int64_t now);
};

// True when at least one launch started at or after `since` (before `now`), and every one of them was followed by a
// crash before the next launch (or before `now` for the last one).
bool EveryLaunchSinceCrashed(int64_t since, const std::vector<int64_t>& launches, const std::vector<int64_t>& crashTimes,
                             int64_t now);

// Turning a mod off moves Mods/<folder> to disabledDir/<folder> (same drive: one rename); EnableMod moves it back.
bool DisableMod(const std::filesystem::path& modsDir, const std::filesystem::path& disabledDir, const std::string& folder,
                std::string* error = nullptr);
bool EnableMod(const std::filesystem::path& modsDir, const std::filesystem::path& disabledDir, const std::string& folder,
               std::string* error = nullptr);
// Mods in disabledDir (folders holding a .uplugin).
std::vector<ModInfo> ScanDisabledMods(const std::filesystem::path& disabledDir);

// Stages the updater's backup of a mod (dataDir/backup/<folder>) as an install, so InstallStaged puts it back (and
// keeps the version that crashed as the new backup). The crashed version, from installed.json, is ignored, and its
// installed.json entry is dropped so the restored .uplugin version is shown.
bool StageRollback(const std::filesystem::path& dataDir, const std::string& folder, std::string* error = nullptr);
}  // namespace mu
