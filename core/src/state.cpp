#include <mu/state.h>

namespace mu {
std::string StatusText(const ModEntry& m) {
    const std::string installed = m.installedVersion.empty() ? "?" : m.installedVersion;
    const std::string arrow = m.latestVersion.empty() ? installed : installed + " \u2192 " + m.latestVersion;
    const std::string dot = "  \u00B7  ";
    switch (m.status) {
        case ModStatus::UpToDate: return installed + dot + "Up to date";
        case ModStatus::UpdateAvailable: return arrow + dot + "Update available";
        case ModStatus::Downloading:
            return arrow + dot + "Downloading " + std::to_string(static_cast<int>(m.progress * 100.f)) + "%";
        case ModStatus::Downloaded: return arrow + dot + "Downloaded. Restart PAYDAY 3 to apply";
        case ModStatus::Error: return installed + dot + "Error: " + m.errorText;
        case ModStatus::CannotAutoUpdate: return installed + dot + "Can't update automatically: " + m.errorText;
        case ModStatus::Ignored: return arrow + dot + "Ignored";
        case ModStatus::TurnedOff: return installed + dot + "Turned off after a crash";
        case ModStatus::TurnedOn: return installed + dot + "Turned on. Restart PAYDAY 3 to load it";
    }
    return installed;
}

bool HasUpdate(const ModEntry& m) {
    switch (m.status) {
        case ModStatus::UpdateAvailable:
        case ModStatus::Downloading:
        case ModStatus::Downloaded:
        case ModStatus::Ignored: return true;
        case ModStatus::Error: return !m.latestVersion.empty();
        default: return false;
    }
}

GvasDoc ToGvas(const StateDoc& state, const GvasHeader& header, std::string_view saveClass) {
    GvasDoc d;
    d.header = header;
    d.saveClass = std::string(saveClass);
    auto column = [&](auto field) {
        std::vector<std::string> v;
        for (const auto& m : state.mods) v.push_back(m.*field);
        return v;
    };
    std::vector<int32_t> status, changelogState;
    std::vector<double> progress;
    std::vector<std::string> statusText;
    int32_t updates = 0, downloaded = 0;
    for (const auto& m : state.mods) {
        status.push_back(static_cast<int32_t>(m.status));
        progress.push_back(static_cast<double>(m.progress));
        statusText.push_back(StatusText(m));
        changelogState.push_back(HasUpdate(m) ? static_cast<int32_t>(m.changelogState) : -1);
        updates += m.status == ModStatus::UpdateAvailable;
        downloaded += m.status == ModStatus::Downloaded;
    }
    const std::string summary = updates == 0 ? "No mod updates available"
                                : updates == 1 ? "1 mod update available"
                                               : std::to_string(updates) + " mod updates available";
    const std::string banner = downloaded == 0 ? ""
                               : "Restart PAYDAY 3 to apply " + std::to_string(downloaded) +
                                     (downloaded == 1 ? " downloaded update." : " downloaded updates.");
    d.props = {{"SessionId", state.sessionId},
               {"CheckComplete", state.checkComplete},
               {"ModFolder", column(&ModEntry::folder)},
               {"DisplayName", column(&ModEntry::displayName)},
               {"InstalledVersion", column(&ModEntry::installedVersion)},
               {"LatestVersion", column(&ModEntry::latestVersion)},
               {"UpdateNote", column(&ModEntry::updateNote)},
               {"ModPageUrl", column(&ModEntry::modPageUrl)},
               {"Status", status},
               {"Progress", progress},
               {"ErrorText", column(&ModEntry::errorText)},
               {"StatusText", statusText},
               {"Changelog", column(&ModEntry::changelog)},
               {"ChangelogState", changelogState},
               {"UpdateCount", updates},
               {"Summary", summary},
               {"Banner", banner},
               {"LastRequestId", state.lastRequestId}};
    return d;
}

std::optional<RequestDoc> FromGvas(const GvasDoc& doc) {
    auto id = doc.Find("RequestId");
    auto action = doc.Find("Action");
    auto folders = doc.Find("ModFolders");
    if (!id || !action) return std::nullopt;
    auto pid = std::get_if<int32_t>(id);
    auto pact = std::get_if<int32_t>(action);
    if (!pid || !pact || !((*pact >= 1 && *pact <= 6) || (*pact >= 10 && *pact <= 13))) return std::nullopt;
    const auto act = static_cast<RequestAction>(*pact);
    // The engine leaves default values out of a save (empty arrays and strings, 0): a missing property is its default.
    auto intOr = [&](const char* name, int32_t fallback) -> std::optional<int32_t> {
        const auto* v = doc.Find(name);
        if (!v) return fallback;
        const auto* p = std::get_if<int32_t>(v);
        return p ? std::optional<int32_t>(*p) : std::nullopt;
    };
    auto strOr = [&](const char* name) -> std::optional<std::string> {
        const auto* v = doc.Find(name);
        if (!v) return std::string{};
        const auto* p = std::get_if<std::string>(v);
        return p ? std::optional<std::string>(*p) : std::nullopt;
    };
    RequestDoc r{*pid, act, {}};
    if (folders) {
        auto pf = std::get_if<std::vector<std::string>>(folders);
        if (!pf) return std::nullopt;
        r.modFolders = *pf;
    }
    auto query = strOr("Query"), modFolder = strOr("ModFolder");
    auto sort = intOr("Sort", 0), page = intOr("Page", 1), modId = intOr("ModId", 0), category = intOr("Category", 0);
    if (!query || !modFolder || !sort || !page || !modId || !category) return std::nullopt;
    r.category = *category < 0 ? 0 : *category;
    r.query = *query;
    r.modFolder = *modFolder;
    r.sort = *sort;
    r.page = *page < 1 ? 1 : *page;
    r.modId = *modId;
    switch (act) {
        case RequestAction::Ping:
        case RequestAction::Browse:
            return r;
        case RequestAction::Details:
        case RequestAction::Download:
            if (r.modId <= 0) return std::nullopt;
            return r;
        case RequestAction::Link:
            if (r.modId <= 0 || r.modFolder.empty()) return std::nullopt;
            return r;
        default:
            if (r.modFolders.empty()) return std::nullopt;
            return r;
    }
}
}
