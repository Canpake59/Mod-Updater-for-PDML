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

GvasDoc ToGvas(const StateDoc& state, const GvasHeader& header, std::string_view saveClass) {
    GvasDoc d;
    d.header = header;
    d.saveClass = std::string(saveClass);
    auto column = [&](auto field) {
        std::vector<std::string> v;
        for (const auto& m : state.mods) v.push_back(m.*field);
        return v;
    };
    std::vector<int32_t> status;
    std::vector<double> progress;
    std::vector<std::string> statusText;
    int32_t updates = 0, downloaded = 0;
    for (const auto& m : state.mods) {
        status.push_back(static_cast<int32_t>(m.status));
        progress.push_back(static_cast<double>(m.progress));
        statusText.push_back(StatusText(m));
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
    if (!pid || !pact || *pact < 1 || *pact > 5) return std::nullopt;
    const auto act = static_cast<RequestAction>(*pact);
    // The engine leaves out empty arrays, so a ping has no ModFolders property at all.
    std::vector<std::string> list;
    if (folders) {
        auto pf = std::get_if<std::vector<std::string>>(folders);
        if (!pf) return std::nullopt;
        list = *pf;
    }
    if (list.empty() && act != RequestAction::Ping) return std::nullopt;
    return RequestDoc{*pid, act, list};
}
}
