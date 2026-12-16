#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <mu/gvas.h>
#include <string>
#include <vector>

namespace mu {
enum class ModStatus : int32_t {
    UpToDate = 0, UpdateAvailable = 1, Downloading = 2, Downloaded = 3, Error = 4, CannotAutoUpdate = 5, Ignored = 6,
    TurnedOff = 7,  // moved to DisabledMods after a crash (crash_check.h)
    TurnedOn = 8    // moved back this session; loads at the next launch
};

struct ModEntry {
    std::string folder, displayName, installedVersion, latestVersion, updateNote, modPageUrl, errorText;
    ModStatus status = ModStatus::UpToDate;
    float progress = 0.f;
    std::string downloadUrl;  // agent-internal; not written to the save file
    // Agent-internal: the page lists no version, so the agent compares the newest upload (latestVersion holds its
    // "upload <date> <time>" label) with the installed files.
    bool needsContentCheck = false;
    int64_t fileSize = 0;
};

struct StateDoc {
    std::string sessionId;
    bool checkComplete = false;
    int32_t lastRequestId = 0;  // last request the agent handled (pings included), so the menu knows it is running
    std::vector<ModEntry> mods;
};

enum class RequestAction : int32_t { Update = 1, Ignore = 2, Unignore = 3, Ping = 4, TurnOn = 5 };
struct RequestDoc {
    int32_t requestId = 0;
    RequestAction action = RequestAction::Update;
    std::vector<std::string> modFolders;
};

inline constexpr const char* kStateSlot = "ModUpdater_State";
inline constexpr const char* kRequestSlot = "ModUpdater_Request";
inline constexpr const char* kStateClass = "/ModUpdater/SaveGame_ModUpdater_State.SaveGame_ModUpdater_State_C";

// State as the menu mod's SaveGame_ModUpdater_State: one parallel array per field, Progress as doubles,
// plus display fields (StatusText, UpdateCount, Summary, Banner) and LastRequestId.
GvasDoc ToGvas(const StateDoc& state, const GvasHeader& header, std::string_view saveClass);
// One line for the menu, e.g. "1.0 → 1.1  ·  Update available".
std::string StatusText(const ModEntry& m);
// nullopt when the request is not actionable (missing id/folders, unknown action).
std::optional<RequestDoc> FromGvas(const GvasDoc& doc);
}
