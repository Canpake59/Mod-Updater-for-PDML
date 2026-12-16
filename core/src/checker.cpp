#include <mu/checker.h>
#include <mu/mws.h>
#include <mu/version.h>

namespace mu {
namespace {
std::string HttpError(const HttpResponse& r) {
    if (r.status == 0) return "Could not reach ModWorkshop";
    return "ModWorkshop returned " + std::to_string(r.status);
}

ModEntry CheckOne(const ModInfo& mod, IHttp& http, std::string_view apiBase, const IgnoreList& ignore) {
    ModEntry e;
    e.folder = mod.folder;
    e.displayName = mod.displayName;
    e.installedVersion = mod.version;
    e.modPageUrl = mod.modPageUrl;
    if (!mod.mwsId) {
        e.status = ModStatus::CannotAutoUpdate;
        e.errorText = "No ModWorkshop link";
        return e;
    }
    const std::string modUrl = std::string(apiBase) + "/mods/" + std::to_string(*mod.mwsId);
    auto resp = http.Get(modUrl + "/files");
    if (resp.status != 200) { e.status = ModStatus::Error; e.errorText = HttpError(resp); return e; }
    auto files = ParseFilesResponse(resp.body);
    if (!files) { e.status = ModStatus::Error; e.errorText = "Unexpected response from ModWorkshop"; return e; }

    auto sel = SelectFile(*files, mod);
    if (sel.file) {
        e.latestVersion = sel.file->version;
        e.updateNote = sel.file->desc;
        e.downloadUrl = sel.file->downloadUrl;
    }
    if (e.latestVersion.empty()) {
        auto modResp = http.Get(modUrl);
        if (modResp.status == 200)
            if (auto v = ParseModVersion(modResp.body)) e.latestVersion = *v;
    }
    if (sel.outcome != SelectOutcome::Selected) {
        e.status = ModStatus::CannotAutoUpdate;
        e.errorText = sel.reason;
        return e;
    }
    if (e.latestVersion.empty()) {
        e.status = ModStatus::CannotAutoUpdate;
        e.errorText = "ModWorkshop lists no version for this mod";
        // No version anywhere: name the newest upload by its time. If that is what the updater installed (or
        // found identical) last time, it is current; a different recorded upload means the author re-uploaded;
        // otherwise the agent compares the upload's files with the installed ones.
        const std::string label = UploadLabel(*sel.file);
        if (label.empty()) return e;
        e.latestVersion = label;
        e.errorText.clear();
        if (mod.version == label) e.status = ModStatus::UpToDate;
        else if (ignore.IsIgnored(mod.folder, label)) e.status = ModStatus::Ignored;
        else {
            e.needsContentCheck = true;
            e.fileSize = sel.file->size;
            e.errorText = "ModWorkshop lists no version for this mod";
        }
        return e;
    }
    // A recorded upload label can't be compared with a real version, and a mod whose files changed by hand may
    // already be this version: both are offered as an update only after the agent compared the files.
    const bool recordedUpload = mod.version.rfind("upload ", 0) == 0;
    if (!recordedUpload && !IsUpdateAvailable(mod.version, e.latestVersion)) e.status = ModStatus::UpToDate;
    else if (ignore.IsIgnored(mod.folder, e.latestVersion)) e.status = ModStatus::Ignored;
    else {
        e.status = ModStatus::UpdateAvailable;
        if (recordedUpload || mod.changedByHand) {
            e.needsContentCheck = true;
            e.fileSize = sel.file->size;
        }
    }
    return e;
}
}  // namespace

StateDoc CheckForUpdates(const std::vector<ModInfo>& mods, IHttp& http, std::string_view apiBase,
                         const IgnoreList& ignore, std::string sessionId, const std::function<void()>& afterEach) {
    StateDoc s;
    s.sessionId = std::move(sessionId);
    for (const auto& m : mods) {
        s.mods.push_back(CheckOne(m, http, apiBase, ignore));
        if (afterEach) afterEach();
    }
    s.checkComplete = true;
    return s;
}
}  // namespace mu
