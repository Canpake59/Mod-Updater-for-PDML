#include <doctest/doctest.h>
#include <mu/checker.h>

#include "fake_http.h"

namespace {
const char* kBase = "https://api.test";

mu::ModInfo Mod(const char* folder, const char* version, std::optional<int> id) {
    mu::ModInfo m;
    m.folder = folder; m.upluginName = folder; m.displayName = std::string(folder) + " Name";
    m.version = version; m.mwsId = id;
    if (id) m.modPageUrl = "https://modworkshop.net/mod/" + std::to_string(*id);
    return m;
}

std::string Files(const char* name, const char* version) {
    return std::string(R"({"data":[{"id":5,"name":")") + name + R"(","version":")" + version +
           R"(","desc":"Fixed stuff","type":"zip","created_at":"2026-12-01","download_url":"https://storage.modworkshop.net/a.zip","size":10}]})";
}

const mu::ModEntry& Find(const mu::StateDoc& s, const char* folder) {
    for (auto& m : s.mods) if (m.folder == folder) return m;
    FAIL("missing entry");
    throw 0;
}
}  // namespace

TEST_CASE("reports_update_available") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.1")};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, {}, "sess");
    CHECK(s.sessionId == "sess");
    CHECK(s.checkComplete);
    auto& a = Find(s, "A");
    CHECK(a.status == mu::ModStatus::UpdateAvailable);
    CHECK(a.displayName == "A Name");
    CHECK(a.installedVersion == "1.0");
    CHECK(a.latestVersion == "1.1");
    CHECK(a.updateNote == "Fixed stuff");
    CHECK(a.modPageUrl == "https://modworkshop.net/mod/1");
    CHECK(a.downloadUrl == "https://storage.modworkshop.net/a.zip");
}

TEST_CASE("up_to_date_when_equal") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.0")};
    auto s = mu::CheckForUpdates({Mod("A", "EA_1.0", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::UpToDate);
}

TEST_CASE("one_failing_mod_does_not_stop_others") {
    FakeHttp http;
    http.responses["https://api.test/mods/2/files"] = {200, Files("B", "2.0")};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1), Mod("B", "1.0", 2)}, http, kBase, {}, "s");
    CHECK(s.checkComplete);
    CHECK(Find(s, "A").status == mu::ModStatus::Error);
    CHECK(Find(s, "A").errorText.find("404") != std::string::npos);
    CHECK(Find(s, "B").status == mu::ModStatus::UpdateAvailable);
}

TEST_CASE("garbage_response_is_error") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, "<html>"};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::Error);
}

TEST_CASE("ignored_version_reports_ignored") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.1")};
    mu::IgnoreList ignore;
    ignore.folderToVersion["A"] = "1.1";
    CHECK(Find(mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, ignore, "s"), "A").status == mu::ModStatus::Ignored);
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.2")};
    CHECK(Find(mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, ignore, "s"), "A").status == mu::ModStatus::UpdateAvailable);
}

TEST_CASE("no_link_cannot_auto_update") {
    FakeHttp http;
    auto s = mu::CheckForUpdates({Mod("A", "1.0", std::nullopt)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::CannotAutoUpdate);
    CHECK(Find(s, "A").errorText == "No ModWorkshop link");
}

TEST_CASE("network_exception_is_error") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {0, ""};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::Error);
    CHECK(Find(s, "A").errorText.find("reach") != std::string::npos);
}

TEST_CASE("missing_file_version_falls_back_to_mod_version") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "")};
    http.responses["https://api.test/mods/1"] = {200, R"({"version":"3.0"})"};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").latestVersion == "3.0");
    CHECK(Find(s, "A").status == mu::ModStatus::UpdateAvailable);
}

TEST_CASE("ignore_list_roundtrip") {
    auto f = std::filesystem::temp_directory_path() / "mu_ignore.json";
    mu::IgnoreList a;
    a.folderToVersion["Ünï"] = "1.2";
    a.Save(f);
    auto b = mu::IgnoreList::Load(f);
    CHECK(b.IsIgnored("Ünï", "v1.2"));
    CHECK_FALSE(b.IsIgnored("Ünï", "1.3"));
    CHECK_FALSE(mu::IgnoreList::Load(f.string() + ".missing").IsIgnored("x", "1"));
    std::filesystem::remove(f);
}

namespace {
// A file with no version, uploaded at 2026-11-16 06:34, on a mod page that lists no version either.
FakeHttp NoVersionHttp(int64_t size = 10) {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {
        200, R"({"data":[{"id":5,"name":"A","version":"","desc":"","type":"zip","created_at":"2026-11-16T06:32:29.000000Z","updated_at":"2026-11-16T06:34:18.000000Z","download_url":"https://storage.modworkshop.net/a.zip","size":)" +
                 std::to_string(size) + "}]}"};
    http.responses["https://api.test/mods/1"] = {200, R"({"version":""})"};
    return http;
}
}  // namespace

TEST_CASE("no_version_anywhere_asks_for_a_content_check") {
    auto http = NoVersionHttp(393238);
    auto s = mu::CheckForUpdates({Mod("A", "1.0.0", 1)}, http, kBase, {}, "s");
    const auto& e = Find(s, "A");
    CHECK(e.needsContentCheck);
    CHECK(e.latestVersion == "upload 2026-11-16 06:34");
    CHECK(e.fileSize == 393238);
    CHECK(e.downloadUrl == "https://storage.modworkshop.net/a.zip");
    CHECK(e.status == mu::ModStatus::CannotAutoUpdate);  // until the agent has compared the files
}

TEST_CASE("no_version_recorded_upload_is_up_to_date") {
    auto http = NoVersionHttp();
    auto s = mu::CheckForUpdates({Mod("A", "upload 2026-11-16 06:34", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::UpToDate);
    CHECK_FALSE(Find(s, "A").needsContentCheck);
}

TEST_CASE("no_version_newer_upload_than_recorded_is_compared") {
    // It may already be installed by hand, or only its description was edited: compare rather than assume.
    auto http = NoVersionHttp();
    auto s = mu::CheckForUpdates({Mod("A", "upload 2026-10-01 12:00", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").needsContentCheck);
    CHECK(Find(s, "A").latestVersion == "upload 2026-11-16 06:34");
}

TEST_CASE("no_version_ignored_upload_is_ignored_without_a_check") {
    auto http = NoVersionHttp();
    mu::IgnoreList ignore;
    ignore.folderToVersion["A"] = "upload 2026-11-16 06:34";
    auto s = mu::CheckForUpdates({Mod("A", "1.0.0", 1)}, http, kBase, ignore, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::Ignored);
    CHECK_FALSE(Find(s, "A").needsContentCheck);
}

TEST_CASE("no_version_and_no_upload_time_cannot_auto_update") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "")};
    http.responses["https://api.test/mods/1"] = {200, R"({"version":""})"};
    auto s = mu::CheckForUpdates({Mod("A", "1.0", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").status == mu::ModStatus::CannotAutoUpdate);
    CHECK_FALSE(Find(s, "A").needsContentCheck);
}

TEST_CASE("ignored_upload_label_does_not_cover_later_uploads") {
    mu::IgnoreList ignore;
    ignore.folderToVersion["A"] = "upload 2026-11-16 06:34";
    CHECK(ignore.IsIgnored("A", "upload 2026-11-16 06:34"));
    CHECK_FALSE(ignore.IsIgnored("A", "upload 2026-12-01 10:00"));
    CHECK_FALSE(ignore.IsIgnored("A", "2026"));
}

TEST_CASE("recorded_upload_then_real_version_is_compared") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.3")};
    auto s = mu::CheckForUpdates({Mod("A", "upload 2026-11-16 06:34", 1)}, http, kBase, {}, "s");
    CHECK(Find(s, "A").needsContentCheck);
    CHECK(Find(s, "A").latestVersion == "1.3");
}

TEST_CASE("update_for_a_mod_changed_by_hand_is_compared") {
    FakeHttp http;
    http.responses["https://api.test/mods/1/files"] = {200, Files("A", "1.4")};
    auto mod = Mod("A", "1.3", 1);
    mod.changedByHand = true;
    auto s = mu::CheckForUpdates({mod}, http, kBase, {}, "s");
    CHECK(Find(s, "A").needsContentCheck);
    mod.changedByHand = false;
    CHECK(Find(mu::CheckForUpdates({mod}, http, kBase, {}, "s"), "A").status == mu::ModStatus::UpdateAvailable);
}

TEST_CASE("check_calls_back_after_each_mod") {
    FakeHttp http;
    int calls = 0;
    mu::CheckForUpdates({Mod("A", "1.0", 1), Mod("B", "1.0", 2)}, http, kBase, {}, "s", [&] { ++calls; });
    CHECK(calls == 2);
}
