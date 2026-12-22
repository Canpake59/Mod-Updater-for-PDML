#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "../../core/tests/fake_http.h"
#include "../src/agent_core.h"

#include <miniz.h>
#include <mu/gvas.h>
#include <mu/install.h>
#include <mu/state.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace fs = std::filesystem;

namespace {
struct TempDir {
    fs::path p;
    explicit TempDir(const char* name) : p(fs::temp_directory_path() / name) { fs::remove_all(p); fs::create_directories(p); }
    ~TempDir() { std::error_code ec; fs::remove_all(p, ec); }
};

void Write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

std::string Read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string Zip(const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
    for (auto& [n, c] : entries) REQUIRE(mz_zip_writer_add_mem(&z, n.c_str(), c.data(), c.size(), MZ_DEFAULT_COMPRESSION));
    void* buf = nullptr;
    size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
    std::string out(static_cast<const char*>(buf), size);
    mz_zip_writer_end(&z);
    return out;
}

struct Env {
    TempDir t;
    mu::agent::Paths paths;
    mu::agent::AgentConfig cfg;
    FakeHttp http;
    std::vector<std::string> log;
    explicit Env(const char* name, const char* downloadUrl = "https://storage.modworkshop.net/a.zip") : t(name) {
        paths.modsDir = t.p / "Mods";
        paths.saveGamesDir = t.p / "SaveGames";
        paths.dataDir = t.p / "ModUpdater";
        paths.disabledDir = t.p / "DisabledMods";
        cfg.apiBase = "https://api.test";
        Write(paths.modsDir / "A/A.uplugin",
              R"({"FriendlyName":"Mod A","VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/1"})");
        http.responses["https://api.test/mods/1/files"] = {
            200, std::string(R"({"data":[{"id":5,"name":"A","version":"1.1","desc":"Better","type":"zip","created_at":"x","download_url":")") +
                     downloadUrl + R"(","size":10}]})"};
        http.downloads[downloadUrl] = Zip({{"A/A.uplugin", R"({"VersionName":"1.1"})"}, {"A/Content/x.pak", "PAK"}});
    }
    mu::GvasDoc State() const {
        auto bytes = Read(paths.saveGamesDir / "ModUpdater_State.sav");
        auto d = mu::ParseSave(std::vector<uint8_t>(bytes.begin(), bytes.end()));
        REQUIRE(d);
        return *d;
    }
    std::vector<int32_t> Status() const { return std::get<std::vector<int32_t>>(*State().Find("Status")); }
    void Request(int32_t id, int32_t action, std::vector<std::string> folders) {
        mu::GvasDoc d;
        d.header = mu::GameSaveHeader();
        d.saveClass = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C";
        d.props = {{"RequestId", id}, {"Action", action}, {"ModFolders", folders}};
        auto b = mu::WriteSave(d);
        Write(paths.saveGamesDir / "ModUpdater_Request.sav", std::string(b.begin(), b.end()));
    }
    mu::agent::Agent Make() {
        return mu::agent::Agent(paths, cfg, http, [this](const std::string& s) { log.push_back(s); });
    }
};
}  // namespace

TEST_CASE("agent_flow_end_to_end") {
    Env e("mu_agent1");
    auto agent = e.Make();
    agent.RunCheck();
    auto st = e.State();
    CHECK(st.saveClass == mu::kStateClass);
    CHECK(std::get<bool>(*st.Find("CheckComplete")));
    CHECK(e.Status() == std::vector<int32_t>{1});
    CHECK(std::get<std::vector<std::string>>(*st.Find("LatestVersion")) == std::vector<std::string>{"1.1"});

    e.Request(7, 1, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{3});
    CHECK(fs::exists(e.paths.dataDir / "staging/A/.complete"));
    CHECK(Read(e.paths.dataDir / "staging/A/A.uplugin") == R"({"VersionName":"1.1"})");
    CHECK_FALSE(fs::exists(e.paths.dataDir / "downloads/A.zip"));
    CHECK_FALSE(agent.ProcessRequests());  // same RequestId again: nothing to do
}

TEST_CASE("agent_ignores_stale_request_from_previous_launch") {
    Env e("mu_agent2");
    e.Request(7, 1, {"A"});
    auto agent = e.Make();
    agent.RunCheck();
    CHECK_FALSE(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{1});
}

TEST_CASE("agent_ignore_and_unignore") {
    Env e("mu_agent3");
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 2, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{6});
    CHECK(mu::IgnoreList::Load(e.paths.dataDir / "ignore.json").IsIgnored("A", "1.1"));
    e.Request(2, 3, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{1});
    CHECK_FALSE(mu::IgnoreList::Load(e.paths.dataDir / "ignore.json").IsIgnored("A", "1.1"));
}

TEST_CASE("agent_refuses_download_from_other_host") {
    Env e("mu_agent4", "https://evil.example/a.zip");
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 1, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{4});
    CHECK(std::get<std::vector<std::string>>(*e.State().Find("ErrorText"))[0].find("not allowed") != std::string::npos);
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A"));
}

TEST_CASE("agent_bad_zip_marks_error_and_stages_nothing") {
    Env e("mu_agent5");
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = "not a zip";
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 1, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{4});
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A/.complete"));
}

TEST_CASE("load_config_dev_override") {
    TempDir t("mu_cfg");
    CHECK(mu::agent::LoadConfig(t.p / "missing.ini").apiBase == "https://api.modworkshop.net");
    Write(t.p / "ModUpdater.ini", "; dev only\r\n[dev]\r\napi_base_url = http://127.0.0.1:8765/\r\n");
    auto c = mu::agent::LoadConfig(t.p / "ModUpdater.ini");
    CHECK(c.apiBase == "http://127.0.0.1:8765");
    CHECK(c.extraAllowedHost == "127.0.0.1:8765");
}

TEST_CASE("paths_resolve_from_game_root") {
    auto p = mu::agent::Paths::Resolve(L"D:\\G\\PAYDAY3");
    CHECK(p.modsDir == fs::path(L"D:\\G\\PAYDAY3\\Mods"));
    CHECK(p.saveGamesDir.filename() == "SaveGames");
    CHECK(p.dataDir.filename() == "ModUpdater");
    CHECK(p.dataDir.parent_path() == p.saveGamesDir.parent_path());
}

TEST_CASE("agent_ping_acknowledged_in_state") {
    Env e("mu_agent6");
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(55, 4, {});
    CHECK(agent.ProcessRequests());
    CHECK(std::get<int32_t>(*e.State().Find("LastRequestId")) == 55);
    CHECK(e.Status() == std::vector<int32_t>{1});
}

TEST_CASE("agent_update_star_means_all_available") {
    Env e("mu_agent7");
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 1, {"*"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{3});
}

TEST_CASE("agent_lists_updates_first") {
    Env e("mu_agent8");
    Write(e.paths.modsDir / "0First/0First.uplugin", R"({"VersionName":"1.0"})");  // no link: cannot auto-update
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(std::get<std::vector<std::string>>(*e.State().Find("ModFolder")) == std::vector<std::string>{"A", "0First"});
}

TEST_CASE("agent_lists_cannot_update_last_and_sorts_by_name") {
    Env e("mu_agent_sort");
    // Up to date (page's newest = installed), named so folder order differs from name order.
    for (auto [folder, name, id] : {std::tuple{"Zed", "alpha mod", 2}, std::tuple{"Bee", "Charlie Mod", 3}}) {
        Write(e.paths.modsDir / folder / (std::string(folder) + ".uplugin"),
              std::string(R"({"FriendlyName":")") + name + R"(","VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/)" +
                  std::to_string(id) + "\"}");
        e.http.responses["https://api.test/mods/" + std::to_string(id) + "/files"] = {
            200, R"({"data":[{"id":9,"name":"x","version":"1.0","type":"zip","created_at":"x","download_url":"https://storage.modworkshop.net/x.zip","size":10}]})"};
    }
    // Linked, but the page has no files: can't update for another reason, so it stays with the problems.
    Write(e.paths.modsDir / "Zzz/Zzz.uplugin",
          R"({"FriendlyName":"Zulu","VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/4"})");
    e.http.responses["https://api.test/mods/4/files"] = {200, R"({"data":[]})"};
    // No ModWorkshop link: listed last.
    Write(e.paths.modsDir / "Abc/Abc.uplugin", R"({"FriendlyName":"aardvark","VersionName":"1.0"})");
    Write(e.paths.modsDir / "Mmm/Mmm.uplugin", R"({"FriendlyName":"Bravo","VersionName":"1.0"})");
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(std::get<std::vector<std::string>>(*e.State().Find("ModFolder")) ==
          std::vector<std::string>{"A", "Zzz", "Zed", "Bee", "Abc", "Mmm"});
}

TEST_CASE("agent_stale_uplugin_version_not_offered_again_after_install") {
    // The mod page's file says 1.1, but the zip's .uplugin was never bumped (still 1.0).
    Env e("mu_agent9");
    e.http.downloads["https://storage.modworkshop.net/a.zip"] =
        Zip({{"A/A.uplugin", R"({"VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/1"})"}, {"A/Content/x.pak", "NEW"}});
    {
        auto agent = e.Make();
        agent.RunCheck();
        e.Request(7, 1, {"A"});
        CHECK(agent.ProcessRequests());
        CHECK(Read(e.paths.dataDir / "staging/A/.version") == "1.1");
    }
    REQUIRE(mu::InstallStaged(e.paths.modsDir, e.paths.dataDir).size() == 1);  // what the stub does at launch
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(std::get<std::vector<std::string>>(*e.State().Find("InstalledVersion")) == std::vector<std::string>{"1.1"});
}

namespace {
const char* kUplugin = R"({"FriendlyName":"Mod A","VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/1"})";
// Mod A's page lists no version; its one file was uploaded 2026-11-16 06:34.
void NoVersionPage(Env& e, const std::string& pak, int64_t size = 10) {
    e.http.responses["https://api.test/mods/1/files"] = {
        200, R"({"data":[{"id":5,"name":"A","version":"","desc":"","type":"zip","created_at":"2026-11-16T06:32:29.000000Z","updated_at":"2026-11-16T06:34:18.000000Z","download_url":"https://storage.modworkshop.net/a.zip","size":)" +
                 std::to_string(size) + "}]}"};
    e.http.responses["https://api.test/mods/1"] = {200, R"({"version":""})"};
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = Zip({{"A/A.uplugin", kUplugin}, {"A/Content/x.pak", pak}});
    Write(e.paths.modsDir / "A/Content/x.pak", "PAK");  // what is installed
}
std::vector<std::string> Strings(const Env& e, const char* name) {
    return std::get<std::vector<std::string>>(*e.State().Find(name));
}
}  // namespace

TEST_CASE("agent_no_version_same_contents_is_up_to_date_and_remembered") {
    Env e("mu_agent10");
    NoVersionPage(e, "PAK");
    {
        auto agent = e.Make();
        agent.RunCheck();
        CHECK(e.Status() == std::vector<int32_t>{0});
        CHECK(Strings(e, "InstalledVersion") == std::vector<std::string>{"upload 2026-11-16 06:34"});
        CHECK(e.http.downloadCalls == 1);
    }
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A"));  // a comparison never stages anything
    CHECK(fs::is_empty(e.paths.dataDir / "downloads"));
    auto agent = e.Make();
    agent.RunCheck();  // next launch: known, no download
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(e.http.downloadCalls == 1);
}

TEST_CASE("agent_no_version_different_contents_offers_the_upload_once") {
    Env e("mu_agent11");
    NoVersionPage(e, "NEWPAK");
    {
        auto agent = e.Make();
        agent.RunCheck();
        CHECK(e.Status() == std::vector<int32_t>{1});
        CHECK(Strings(e, "LatestVersion") == std::vector<std::string>{"upload 2026-11-16 06:34"});
        CHECK(e.http.downloadCalls == 1);
    }
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A"));
    auto agent = e.Make();
    agent.RunCheck();  // next launch: still an update, without downloading again to find out
    CHECK(e.Status() == std::vector<int32_t>{1});
    CHECK(e.http.downloadCalls == 1);

    e.Request(3, 1, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(e.Status() == std::vector<int32_t>{3});
    CHECK(Read(e.paths.dataDir / "staging/A/.version") == "upload 2026-11-16 06:34");
    REQUIRE(mu::InstallStaged(e.paths.modsDir, e.paths.dataDir).size() == 1);
    auto after = e.Make();
    after.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(e.http.downloadCalls == 2);  // only the update itself
}

TEST_CASE("agent_no_version_large_file_is_not_downloaded_to_compare") {
    Env e("mu_agent12");
    NoVersionPage(e, "PAK", 200ll * 1024 * 1024);
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{5});
    CHECK(e.http.downloadCalls == 0);
}

TEST_CASE("agent_no_version_failed_download_cannot_auto_update") {
    Env e("mu_agent13");
    NoVersionPage(e, "PAK");
    e.http.downloads.clear();
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{5});
    auto again = e.Make();
    again.RunCheck();  // a failed comparison is retried next launch, not remembered as a difference
    CHECK(e.http.downloadCalls == 2);
}

TEST_CASE("agent_no_version_update_installed_by_hand_is_noticed") {
    Env e("mu_agent14");
    NoVersionPage(e, "NEWPAK");
    {
        auto agent = e.Make();
        agent.RunCheck();
        CHECK(e.Status() == std::vector<int32_t>{1});
    }
    Write(e.paths.modsDir / "A/Content/x.pak", "NEWPAK");  // the user copies the new upload in by hand
    {
        auto agent = e.Make();
        agent.RunCheck();  // the folder changed: compare again
        CHECK(e.Status() == std::vector<int32_t>{0});
        CHECK(e.http.downloadCalls == 2);
    }
    auto agent = e.Make();
    agent.RunCheck();  // and from then on it is known
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(e.http.downloadCalls == 2);
}

TEST_CASE("agent_recorded_upload_then_newer_upload_installed_by_hand") {
    Env e("mu_agent15");
    NoVersionPage(e, "PAK");
    {
        auto agent = e.Make();
        agent.RunCheck();  // matches: recorded as "upload 2026-11-16 06:34"
        CHECK(e.Status() == std::vector<int32_t>{0});
    }
    // The author uploads again; the player already copied it in by hand.
    e.http.responses["https://api.test/mods/1/files"].body =
        R"({"data":[{"id":5,"name":"A","version":"","desc":"","type":"zip","created_at":"x","updated_at":"2026-12-01T10:00:00.000000Z","download_url":"https://storage.modworkshop.net/a.zip","size":10}]})";
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = Zip({{"A/A.uplugin", kUplugin}, {"A/Content/x.pak", "DECEMBER"}});
    Write(e.paths.modsDir / "A/Content/x.pak", "DECEMBER");
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(Strings(e, "InstalledVersion") == std::vector<std::string>{"upload 2026-12-01 10:00"});
}

TEST_CASE("agent_versioned_update_installed_by_hand_with_unbumped_uplugin") {
    // FireTypes case: the files say 1.1 but every zip's .uplugin still says 1.0.
    Env e("mu_agent16");
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = Zip({{"A/A.uplugin", kUplugin}, {"A/Content/x.pak", "P11"}});
    {
        auto agent = e.Make();
        agent.RunCheck();
        e.Request(7, 1, {"A"});
        CHECK(agent.ProcessRequests());
    }
    REQUIRE(mu::InstallStaged(e.paths.modsDir, e.paths.dataDir).size() == 1);
    // 1.2 comes out; the player installs it by hand (same unbumped .uplugin).
    e.http.responses["https://api.test/mods/1/files"].body =
        R"({"data":[{"id":5,"name":"A","version":"1.2","desc":"","type":"zip","created_at":"x","download_url":"https://storage.modworkshop.net/a.zip","size":10}]})";
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = Zip({{"A/A.uplugin", kUplugin}, {"A/Content/x.pak", "P1.2"}});
    Write(e.paths.modsDir / "A/Content/x.pak", "P1.2");
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{0});
    CHECK(Strings(e, "InstalledVersion") == std::vector<std::string>{"1.2"});
}

TEST_CASE("agent_no_version_mod_writing_its_own_logs_is_not_redownloaded") {
    Env e("mu_agent17");
    NoVersionPage(e, "NEWPAK");
    {
        auto agent = e.Make();
        agent.RunCheck();
        CHECK(e.Status() == std::vector<int32_t>{1});
    }
    Write(e.paths.modsDir / "A/Saved/mod.log", "written by the mod every launch");
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{1});
    CHECK(e.http.downloadCalls == 1);
}

TEST_CASE("agent_compare_download_is_capped_even_if_listed_size_lies") {
    Env e("mu_agent18");
    NoVersionPage(e, "PAK");  // lists size 10
    e.cfg.compareMaxBytes = 50;  // the real zip is larger
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(e.Status() == std::vector<int32_t>{5});
    CHECK(e.http.downloadCalls == 1);
    CHECK_FALSE(fs::exists(e.paths.dataDir / "compare/A"));
}

TEST_CASE("agent_answers_ping_while_still_checking") {
    Env e("mu_agent19");
    Write(e.paths.modsDir / "B/B.uplugin", R"({"VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/2"})");
    int32_t seenDuringCheck = 0;
    e.http.onGet = [&](const std::string& url) {
        if (url == "https://api.test/mods/1/files") e.Request(9, 4, {"*"});
        if (url == "https://api.test/mods/2/files") seenDuringCheck = std::get<int32_t>(*e.State().Find("LastRequestId"));
    };
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(seenDuringCheck == 9);
    CHECK(std::get<int32_t>(*e.State().Find("LastRequestId")) == 9);  // kept after the check
}

TEST_CASE("agent_queues_requests_made_during_a_download") {
    Env e("mu_agent20");
    Write(e.paths.modsDir / "B/B.uplugin", R"({"VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/2"})");
    e.http.responses["https://api.test/mods/2/files"] = {
        200, R"({"data":[{"id":6,"name":"B","version":"1.1","desc":"","type":"zip","created_at":"x","download_url":"https://storage.modworkshop.net/b.zip","size":10}]})"};
    e.http.downloads["https://storage.modworkshop.net/b.zip"] = Zip({{"B/B.uplugin", R"({"VersionName":"1.1"})"}});
    auto agent = e.Make();
    agent.RunCheck();
    e.http.onDownload = [&](const std::string& url) {
        if (url == "https://storage.modworkshop.net/a.zip") e.Request(8, 1, {"B"});  // clicked while A downloads
    };
    e.Request(7, 1, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(fs::exists(e.paths.dataDir / "staging/A/.complete"));
    CHECK(fs::exists(e.paths.dataDir / "staging/B/.complete"));
}

TEST_CASE("agent_survives_unexpected_error_during_check") {
    Env e("mu_agent21");
    e.http.onGet = [](const std::string&) { throw std::bad_alloc(); };
    auto agent = e.Make();
    CHECK_NOTHROW(agent.RunCheck());
    CHECK(std::get<bool>(*e.State().Find("CheckComplete")));  // the menu is not left waiting forever
    e.Request(3, 4, {"*"});
    CHECK(agent.ProcessRequests());  // and requests are still answered
}

TEST_CASE("agent_lists_turned_off_mods_and_turns_them_on") {
    Env e("mu_agent22");
    Write(e.paths.disabledDir / "Broken/Broken.uplugin", R"({"FriendlyName":"Broken Mod","VersionName":"0.9"})");
    auto agent = e.Make();
    agent.RunCheck();
    auto st = e.State();
    auto folders = std::get<std::vector<std::string>>(*st.Find("ModFolder"));
    auto text = std::get<std::vector<std::string>>(*st.Find("StatusText"));
    const auto i = static_cast<size_t>(std::find(folders.begin(), folders.end(), "Broken") - folders.begin());
    REQUIRE(i < folders.size());
    CHECK(e.Status()[i] == 7);
    CHECK(text[i].find("Turned off after a crash") != std::string::npos);
    CHECK(e.http.downloadCalls == 0);  // a turned-off mod is not checked online
    e.Request(5, 5, {"Broken"});
    CHECK(agent.ProcessRequests());
    CHECK(fs::exists(e.paths.modsDir / "Broken/Broken.uplugin"));
    CHECK_FALSE(fs::exists(e.paths.disabledDir / "Broken"));
    CHECK(e.Status()[i] == 8);
    text = std::get<std::vector<std::string>>(*e.State().Find("StatusText"));
    CHECK(text[i].find("Restart PAYDAY 3") != std::string::npos);
}

namespace {
std::string Changelog(const Env& e) { return Strings(e, "Changelog").at(0); }
int32_t ChangelogState(const Env& e) { return std::get<std::vector<int32_t>>(*e.State().Find("ChangelogState")).at(0); }
}  // namespace

TEST_CASE("agent_loads_a_changelog_when_asked") {
    Env e("mu_agent23");
    e.http.responses["https://api.test/mods/1"] = {
        200, R"({"id":1,"changelog":"# 1.1\n\n- **Fixed** [the door](https://x.test)\n\n# 1.0\n\nFirst"})"};
    auto agent = e.Make();
    agent.RunCheck();
    CHECK(ChangelogState(e) == 0);  // not fetched until the player opens it
    CHECK(Changelog(e).empty());
    e.Request(1, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(ChangelogState(e) == 1);
    CHECK(Changelog(e) == "1.1\n\n\u2022 Fixed the door");  // not 1.0, which is installed
    CHECK(e.Status() == std::vector<int32_t>{1});  // still just an available update
    CHECK(e.http.downloadCalls == 0);
}

TEST_CASE("agent_says_when_there_is_no_changelog") {
    Env e("mu_agent24");
    e.http.responses["https://api.test/mods/1"] = {200, R"({"id":1,"changelog":"  \n"})"};
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(ChangelogState(e) == 1);
    CHECK(Changelog(e) == "The author hasn't written a changelog for this mod.");
}

TEST_CASE("agent_changelog_failure_can_be_retried") {
    Env e("mu_agent25");
    e.http.responses["https://api.test/mods/1"] = {0, ""};
    auto agent = e.Make();
    agent.RunCheck();
    e.Request(1, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(ChangelogState(e) == 2);
    CHECK(Changelog(e).find("Can't reach ModWorkshop") != std::string::npos);
    CHECK(e.Status() == std::vector<int32_t>{1});  // the update itself can still be installed

    int32_t during = -5;
    e.http.onGet = [&](const std::string&) { during = ChangelogState(e); };
    e.http.responses["https://api.test/mods/1"] = {200, R"({"id":1,"changelog":"Fixed"})"};
    e.Request(2, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(during == 0);  // back to loading while it tries again
    CHECK(ChangelogState(e) == 1);
    CHECK(Changelog(e) == "Fixed");

    int calls = 0;
    e.http.onGet = [&](const std::string&) { ++calls; };
    e.Request(3, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(calls == 0);  // already loaded
}

TEST_CASE("agent_ignores_a_changelog_request_for_a_mod_without_an_update") {
    Env e("mu_agent26");
    e.http.responses["https://api.test/mods/1/files"].body =
        R"({"data":[{"id":5,"name":"A","version":"1.0","type":"zip","created_at":"x","download_url":"https://storage.modworkshop.net/a.zip","size":10}]})";
    auto agent = e.Make();
    agent.RunCheck();
    int calls = 0;
    e.http.onGet = [&](const std::string&) { ++calls; };
    e.Request(1, 6, {"A"});
    CHECK(agent.ProcessRequests());
    CHECK(calls == 0);
    CHECK(ChangelogState(e) == -1);
}
