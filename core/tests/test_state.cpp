#include <doctest/doctest.h>
#include <mu/gvas.h>
#include <mu/state.h>

namespace {
const char* kStateClass = "/ModUpdater/SaveGame_ModUpdater_State.SaveGame_ModUpdater_State_C";
const char* kRequestClass = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C";

mu::StateDoc TwoMods() {
    mu::StateDoc s;
    s.sessionId = "sess-1";
    s.checkComplete = true;
    mu::ModEntry a;
    a.folder = "A"; a.displayName = "Mod Á"; a.installedVersion = "1.0"; a.latestVersion = "1.1";
    a.updateNote = "Fixes 🎉"; a.modPageUrl = "https://modworkshop.net/mod/1"; a.status = mu::ModStatus::UpdateAvailable;
    mu::ModEntry b;
    b.folder = "B"; b.displayName = "B"; b.installedVersion = "2"; b.status = mu::ModStatus::CannotAutoUpdate;
    b.errorText = "No ModWorkshop link"; b.progress = 0.5f;
    s.mods = {a, b};
    return s;
}
}  // namespace

TEST_CASE("state_to_gvas_parallel_arrays") {
    auto g = mu::ToGvas(TwoMods(), mu::GvasHeader{}, kStateClass);
    CHECK(g.saveClass == kStateClass);
    CHECK(std::get<std::string>(*g.Find("SessionId")) == "sess-1");
    CHECK(std::get<bool>(*g.Find("CheckComplete")) == true);
    for (const char* n : {"ModFolder", "DisplayName", "InstalledVersion", "LatestVersion", "UpdateNote", "ModPageUrl", "ErrorText"})
        CHECK_MESSAGE(std::get<std::vector<std::string>>(*g.Find(n)).size() == 2, n);
    CHECK(std::get<std::vector<int32_t>>(*g.Find("Status")) == std::vector<int32_t>{1, 5});
    // UE 5.5 Blueprint Float arrays are doubles (spike finding).
    CHECK(std::get<std::vector<double>>(*g.Find("Progress")) == std::vector<double>{0.0, 0.5});
}

TEST_CASE("state_roundtrips_through_bytes") {
    auto base = mu::GameSaveHeader();
    auto bytes = mu::WriteSave(mu::ToGvas(TwoMods(), base, kStateClass));
    auto back = mu::ParseSave(bytes);
    REQUIRE(back);
    CHECK(std::get<std::vector<std::string>>(*back->Find("UpdateNote"))[0] == "Fixes 🎉");
    CHECK(std::get<std::vector<std::string>>(*back->Find("ErrorText"))[1] == "No ModWorkshop link");
}

TEST_CASE("request_from_gvas") {
    mu::GvasDoc d;
    d.saveClass = kRequestClass;
    d.props = {{"RequestId", int32_t{3}}, {"Action", int32_t{1}}, {"ModFolders", std::vector<std::string>{"A", "B"}}};
    auto r = mu::FromGvas(d);
    REQUIRE(r);
    CHECK(r->requestId == 3);
    CHECK(r->action == mu::RequestAction::Update);
    CHECK(r->modFolders == std::vector<std::string>{"A", "B"});
}

TEST_CASE("request_missing_props_is_nullopt") {
    // The engine omits default-valued properties, so a request without an id, action or folders is not actionable.
    mu::GvasDoc d;
    d.props = {{"RequestId", int32_t{3}}, {"Action", int32_t{1}}};
    CHECK_FALSE(mu::FromGvas(d).has_value());
    d.props = {{"Action", int32_t{1}}, {"ModFolders", std::vector<std::string>{"A"}}};
    CHECK_FALSE(mu::FromGvas(d).has_value());
    d.props = {{"RequestId", int32_t{3}}, {"Action", int32_t{9}}, {"ModFolders", std::vector<std::string>{"A"}}};
    CHECK_FALSE(mu::FromGvas(d).has_value());
}

TEST_CASE("state_has_display_fields_for_the_menu") {
    auto s = TwoMods();
    s.lastRequestId = 42;
    mu::ModEntry c;
    c.folder = "C"; c.displayName = "C"; c.installedVersion = "1"; c.latestVersion = "2"; c.status = mu::ModStatus::Downloaded;
    s.mods.push_back(c);
    auto g = mu::ToGvas(s, mu::GvasHeader{}, kStateClass);
    CHECK(std::get<int32_t>(*g.Find("UpdateCount")) == 1);
    CHECK(std::get<int32_t>(*g.Find("LastRequestId")) == 42);
    CHECK(std::get<std::string>(*g.Find("Summary")) == "1 mod update available");
    CHECK(std::get<std::string>(*g.Find("Banner")) == "Restart PAYDAY 3 to apply 1 downloaded update.");
    auto text = std::get<std::vector<std::string>>(*g.Find("StatusText"));
    REQUIRE(text.size() == 3);
    CHECK(text[0] == "1.0 \xE2\x86\x92 1.1  \xC2\xB7  Update available");
    CHECK(text[1] == "2  \xC2\xB7  Can't update automatically: No ModWorkshop link");
    CHECK(text[2] == "1 \xE2\x86\x92 2  \xC2\xB7  Downloaded. Restart PAYDAY 3 to apply");
}

TEST_CASE("changelog_is_offered_only_for_mods_with_an_update") {
    mu::StateDoc s;
    auto add = [&](mu::ModStatus st, const char* latest) {
        mu::ModEntry m;
        m.folder = "M" + std::to_string(s.mods.size());
        m.status = st;
        m.latestVersion = latest;
        s.mods.push_back(m);
    };
    add(mu::ModStatus::UpdateAvailable, "1.1");
    add(mu::ModStatus::UpToDate, "1.0");
    add(mu::ModStatus::Downloading, "1.1");
    add(mu::ModStatus::Downloaded, "1.1");
    add(mu::ModStatus::Ignored, "1.1");
    add(mu::ModStatus::CannotAutoUpdate, "1.1");
    add(mu::ModStatus::TurnedOff, "");
    add(mu::ModStatus::Error, "1.1");  // the download failed: the update is still there
    add(mu::ModStatus::Error, "");     // the check failed: nothing known
    s.mods[0].changelog = "Fixed things";
    s.mods[0].changelogState = mu::ChangelogState::Ready;
    s.mods[2].changelogState = mu::ChangelogState::Failed;
    auto d = mu::ToGvas(s, mu::GameSaveHeader(), mu::kStateClass);
    CHECK(std::get<std::vector<int32_t>>(*d.Find("ChangelogState")) ==
          std::vector<int32_t>{1, -1, 2, 0, 0, -1, -1, 0, -1});
    auto text = std::get<std::vector<std::string>>(*d.Find("Changelog"));
    REQUIRE(text.size() == s.mods.size());
    CHECK(text[0] == "Fixed things");
    CHECK(text[1].empty());
}

TEST_CASE("changelog_request_needs_a_mod") {
    mu::GvasDoc d;
    d.props = {{"RequestId", 3}, {"Action", 6}, {"ModFolders", std::vector<std::string>{"A"}}};
    auto r = mu::FromGvas(d);
    REQUIRE(r);
    CHECK(r->action == mu::RequestAction::Changelog);
    CHECK(r->modFolders == std::vector<std::string>{"A"});
    d.props = {{"RequestId", 3}, {"Action", 6}};
    CHECK_FALSE(mu::FromGvas(d));
}

TEST_CASE("status_text_variants") {
    mu::ModEntry m;
    m.installedVersion = "1"; m.latestVersion = "2";
    m.status = mu::ModStatus::UpToDate; CHECK(mu::StatusText(m) == "1  \xC2\xB7  Up to date");
    m.status = mu::ModStatus::Downloading; m.progress = 0.456f; CHECK(mu::StatusText(m) == "1 \xE2\x86\x92 2  \xC2\xB7  Downloading 45%");
    m.status = mu::ModStatus::Error; m.errorText = "Download failed"; CHECK(mu::StatusText(m) == "1  \xC2\xB7  Error: Download failed");
    m.status = mu::ModStatus::Ignored; CHECK(mu::StatusText(m) == "1 \xE2\x86\x92 2  \xC2\xB7  Ignored");
}

TEST_CASE("summary_plural_and_none") {
    mu::StateDoc s;
    CHECK(mu::ToGvas(s, {}, kStateClass).Find("Summary") != nullptr);
    CHECK(std::get<std::string>(*mu::ToGvas(s, {}, kStateClass).Find("Summary")) == "No mod updates available");
    CHECK(std::get<std::string>(*mu::ToGvas(s, {}, kStateClass).Find("Banner")).empty());
    mu::ModEntry a; a.status = mu::ModStatus::UpdateAvailable;
    s.mods = {a, a};
    CHECK(std::get<std::string>(*mu::ToGvas(s, {}, kStateClass).Find("Summary")) == "2 mod updates available");
}

TEST_CASE("ping_request_without_folders") {
    mu::GvasDoc d;
    d.props = {{"RequestId", int32_t{9}}, {"Action", int32_t{4}}};
    auto r = mu::FromGvas(d);
    REQUIRE(r);
    CHECK(r->action == mu::RequestAction::Ping);
    CHECK(r->modFolders.empty());
}
