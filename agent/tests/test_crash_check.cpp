#include <doctest/doctest.h>

#include "../../core/tests/fake_http.h"
#include "../src/crash_check.h"

#include <miniz.h>

#include <mu/crash.h>
#include <mu/ignore.h>
#include <mu/installed.h>

#include <chrono>
#include <fstream>
#include <windows.h>

namespace fs = std::filesystem;
using mu::agent::CrashChoice;
using mu::agent::CrashPrompt;

namespace {
struct CrashEnv {
    fs::path root;
    mu::agent::Paths paths;
    std::vector<CrashPrompt> asked;
    CrashChoice answer = CrashChoice::Keep;
    std::vector<CrashChoice> answers;  // when set, answered in order (then `answer`)
    FakeHttp http;
    mu::agent::AgentConfig cfg;
    std::vector<std::string> work;
    explicit CrashEnv(const char* name) : root(fs::temp_directory_path() / name) {
        fs::remove_all(root);
        paths.modsDir = root / "Mods";
        paths.disabledDir = root / "DisabledMods";
        paths.dataDir = root / "ModUpdater";
        paths.crashesDir = root / "Crashes";
        paths.saveGamesDir = root / "SaveGames";
        Write(paths.modsDir / "A/A.uplugin",
              R"({"FriendlyName":"Mod A","VersionName":"1.1","ModPageURL":"https://modworkshop.net/mod/1"})");
        cfg.apiBase = "https://api.test";
        Files("1.1");
    }
    ~CrashEnv() { std::error_code ec; fs::remove_all(root, ec); }
    static void Write(const fs::path& p, const std::string& s) {
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << s;
    }
    void Crash(const std::string& id, int64_t when, const std::string& message) {
        Write(paths.crashesDir / id / "CrashContext.runtime-xml",
              "<FGenericCrashContext><ErrorMessage>" + message + "</ErrorMessage><TimeOfCrash>" +
                  std::to_string(621355968000000000LL + when * 10000000LL) + "</TimeOfCrash></FGenericCrashContext>");
    }
    void State(int64_t handledUntil, std::vector<int64_t> launches) {
        mu::CrashState s;
        s.handledUntil = handledUntil;
        s.launches = std::move(launches);
        s.Save(paths.dataDir / "crash.json");
    }
    void Files(const std::string& version) {
        http.responses["https://api.test/mods/1/files"] = {
            200, R"({"data":[{"id":5,"name":"A","version":")" + version +
                     R"(","type":"zip","created_at":"x","download_url":"https://storage.modworkshop.net/a.zip","size":10}]})"};
    }
    void Download(const std::string& version) {
        mz_zip_archive z{};
        REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
        const std::string up = R"({"VersionName":")" + version + R"("})";
        REQUIRE(mz_zip_writer_add_mem(&z, "A/A.uplugin", up.data(), up.size(), 0));
        void* buf = nullptr;
        size_t size = 0;
        REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
        http.downloads["https://storage.modworkshop.net/a.zip"] = std::string(static_cast<const char*>(buf), size);
        mz_free(buf);
        mz_zip_writer_end(&z);
    }
    std::string Run(int64_t now) {
        mu::agent::CrashUi ui;
        ui.ask = [this](const CrashPrompt& p) {
            asked.push_back(p);
            if (!answers.empty()) {
                auto a = answers.front();
                answers.erase(answers.begin());
                return a;
            }
            return answer;
        };
        ui.work = [this](const std::string& title, const std::function<void(const std::function<void(float)>&)>& job) {
            work.push_back(title);
            job([](float) {});
        };
        return mu::agent::RunCrashCheck(paths, now, http, cfg, ui);
    }
};
const char* kAMessage = "ObjectSerializationError: /A/UI/WBP_Thing (0x1) - Bad export index 5/4.";
}  // namespace

TEST_CASE("crash_check_first_use_ignores_old_reports") {
    CrashEnv e("mu_cc1");
    e.Crash("old", 500, kAMessage);
    CHECK_FALSE(mu::agent::CrashCheckNeeded(e.paths, 1000));
    auto s = mu::CrashState::Load(e.paths.dataDir / "crash.json");
    REQUIRE(s);
    CHECK(s->handledUntil == 1000);
    e.Crash("new", 1500, kAMessage);
    CHECK(mu::agent::CrashCheckNeeded(e.paths, 2000));
}

TEST_CASE("crash_check_turns_off_the_named_mod_and_asks_once") {
    CrashEnv e("mu_cc2");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.answer = CrashChoice::TurnOff;
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].modName == "Mod A");
    CHECK(e.asked[0].folder == "A");
    CHECK(e.asked[0].reason.find("older version of the game") != std::string::npos);
    CHECK_FALSE(e.asked[0].canRollBack);  // the updater never updated it
    CHECK_FALSE(fs::exists(e.paths.modsDir / "A"));
    CHECK(fs::exists(e.paths.disabledDir / "A/A.uplugin"));
    CHECK_FALSE(mu::agent::CrashCheckNeeded(e.paths, 2001));
    e.Run(2001);
    CHECK(e.asked.size() == 1);
}

TEST_CASE("crash_check_keep_changes_nothing") {
    CrashEnv e("mu_cc3");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Run(2000);
    CHECK(e.asked.size() == 1);
    CHECK(fs::exists(e.paths.modsDir / "A/A.uplugin"));
}

TEST_CASE("crash_check_offers_rollback_when_every_launch_since_update_crashed") {
    CrashEnv e("mu_cc4");
    CrashEnv::Write(e.paths.dataDir / "backup/A/A.uplugin", R"({"VersionName":"1.0"})");
    mu::InstalledVersions rec;
    rec.entries["A"] = {"1.1", "1.1", {"A.uplugin"}, "fp", 940};
    rec.Save(e.paths.dataDir / "installed.json");
    e.State(100, {800, 950});
    e.Crash("before", 850, kAMessage);  // a crash before the update does not count
    e.Crash("c1", 1000, kAMessage);
    e.answer = CrashChoice::RollBack;
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].canRollBack);
    CHECK(e.asked[0].previousVersion == "1.0");
    CHECK(fs::exists(e.paths.dataDir / "staging/A/.complete"));
    CHECK(mu::IgnoreList::Load(e.paths.dataDir / "ignore.json").folderToVersion.at("A") == "1.1");
}

TEST_CASE("crash_check_no_rollback_after_a_good_launch") {
    CrashEnv e("mu_cc5");
    CrashEnv::Write(e.paths.dataDir / "backup/A/A.uplugin", R"({"VersionName":"1.0"})");
    mu::InstalledVersions rec;
    rec.entries["A"] = {"1.1", "1.1", {"A.uplugin"}, "fp", 940};
    rec.Save(e.paths.dataDir / "installed.json");
    e.State(100, {950, 1100});  // the 950 launch went fine; 1100 crashed
    e.Crash("c1", 1200, kAMessage);
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK_FALSE(e.asked[0].canRollBack);
}

TEST_CASE("crash_check_does_not_ask_when_no_mod_is_named") {
    CrashEnv e("mu_cc6");
    e.State(100, {900});
    e.Crash("c1", 1000, "ObjectSerializationError: /PDML/Blueprints/WBP_X (0x1) Bad export index");
    e.Crash("c2", 1001, "D3D12 device removed");
    const auto log = e.Run(2000);
    CHECK(e.asked.empty());
    CHECK(log.find("c2") != std::string::npos);
    CHECK_FALSE(mu::agent::CrashCheckNeeded(e.paths, 2001));
}

TEST_CASE("record_launch_appends_launch_time") {
    CrashEnv e("mu_cc7");
    e.State(100, {900});
    mu::agent::RecordLaunch(e.paths, 2000);
    auto s = mu::CrashState::Load(e.paths.dataDir / "crash.json");
    REQUIRE(s);
    CHECK(s->handledUntil == 100);
    CHECK(s->launches == std::vector<int64_t>{900, 2000});
}

TEST_CASE("crash_check_offers_the_newer_version_and_stages_it") {
    CrashEnv e("mu_cc8");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Files("1.2");
    e.Download("1.2");
    e.answer = CrashChoice::Update;
    const auto log = e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].updateVersion == "1.2");
    REQUIRE(e.work.size() == 1);
    CHECK(e.work[0].find("1.2") != std::string::npos);
    CHECK(fs::exists(e.paths.dataDir / "staging/A/.complete"));
    std::ifstream v(e.paths.dataDir / "staging/A/.version");
    std::string staged;
    std::getline(v, staged);
    CHECK(staged == "1.2");
    CHECK(log.find("updating to 1.2") != std::string::npos);
}

TEST_CASE("crash_check_offers_an_ignored_newer_version_too") {
    CrashEnv e("mu_cc9");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Files("1.2");
    mu::IgnoreList ig;
    ig.folderToVersion["A"] = "1.2";
    ig.Save(e.paths.dataDir / "ignore.json");
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].updateVersion == "1.2");
}

TEST_CASE("crash_check_failed_update_asks_again_without_it") {
    CrashEnv e("mu_cc10");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Files("1.2");  // no download behind it
    e.answers = {CrashChoice::Update, CrashChoice::TurnOff};
    e.Run(2000);
    REQUIRE(e.asked.size() == 2);
    CHECK(e.asked[1].updateVersion.empty());
    CHECK(e.asked[1].updateNote.find("failed") != std::string::npos);
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A"));
    CHECK(fs::exists(e.paths.disabledDir / "A"));
}

TEST_CASE("crash_check_says_when_there_is_no_newer_version") {
    CrashEnv e("mu_cc11");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].updateVersion.empty());
    CHECK(e.asked[0].updateNote.find("no newer version") != std::string::npos);
}

TEST_CASE("crash_check_says_when_modworkshop_cannot_be_reached") {
    CrashEnv e("mu_cc12");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.http.responses.clear();
    e.http.onGet = [](const std::string&) {};
    e.http.responses["https://api.test/mods/1/files"] = {500, ""};
    e.Run(2000);
    REQUIRE(e.asked.size() == 1);
    CHECK(e.asked[0].updateVersion.empty());
    CHECK(e.asked[0].updateNote.find("Couldn't check") != std::string::npos);
}

TEST_CASE("crash_check_never_blames_the_updater_itself") {
    CrashEnv e("mu_cc13");
    CrashEnv::Write(e.paths.modsDir / "ModUpdater/ModUpdater.uplugin", R"({"FriendlyName":"Mod Updater"})");
    e.State(100, {900});
    e.Crash("c1", 1000, "ObjectSerializationError: /ModUpdater/WBP_ModUpdates (0x1) Bad export index 5/4.");
    const auto log = e.Run(2000);
    CHECK(e.asked.empty());
    CHECK(fs::exists(e.paths.modsDir / "ModUpdater/ModUpdater.uplugin"));
    CHECK(log.find("updater") != std::string::npos);
}

TEST_CASE("crash_check_turn_off_drops_a_staged_update_of_that_mod") {
    CrashEnv e("mu_cc14");
    CrashEnv::Write(e.paths.dataDir / "staging/A/A.uplugin", "{}");
    CrashEnv::Write(e.paths.dataDir / "staging/A/.complete", "1");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.answer = CrashChoice::TurnOff;
    e.Run(2000);
    CHECK(fs::exists(e.paths.disabledDir / "A"));
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging/A"));  // else the loader would install it right back
}

TEST_CASE("run_and_wait_stops_a_helper_that_takes_too_long") {
    const auto start = std::chrono::steady_clock::now();
    std::string error;
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring ping = std::wstring(sys) + L"\\PING.EXE";
    CHECK_FALSE(mu::agent::RunAndWait(ping, L"\"" + ping + L"\" -n 30 127.0.0.1", 300, &error));
    CHECK(error.find("timed out") != std::string::npos);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    CHECK(mu::agent::RunAndWait(ping, L"\"" + ping + L"\" -n 1 127.0.0.1", 10000, &error));
    CHECK_FALSE(mu::agent::RunAndWait(L"C:\\nope\\missing.exe", L"x", 1000, &error));
}

TEST_CASE("crash_check_failed_update_keeps_an_update_already_staged") {
    CrashEnv e("mu_cc15");
    CrashEnv::Write(e.paths.dataDir / "staging/A/A.uplugin", "{}");
    CrashEnv::Write(e.paths.dataDir / "staging/A/.complete", "1");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Files("1.2");
    mz_zip_archive z{};
    REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
    REQUIRE(mz_zip_writer_add_mem(&z, "readme.txt", "no mod here", 11, 0));  // not a mod archive: extract fails
    void* buf = nullptr;
    size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
    e.http.downloads["https://storage.modworkshop.net/a.zip"] = std::string(static_cast<const char*>(buf), size);
    mz_free(buf);
    mz_zip_writer_end(&z);
    e.answers = {CrashChoice::Update, CrashChoice::Keep};
    e.Run(2000);
    REQUIRE(e.asked.size() == 2);
    CHECK(fs::exists(e.paths.dataDir / "staging/A/.complete"));  // the earlier download is still there
    CHECK(fs::exists(e.paths.dataDir / "staging/A/A.uplugin"));
}

TEST_CASE("crash_check_unexpected_error_during_update_asks_again") {
    CrashEnv e("mu_cc16");
    e.State(100, {900});
    e.Crash("c1", 1000, kAMessage);
    e.Files("1.2");
    e.http.onDownload = [](const std::string&) { throw std::runtime_error("disk on fire"); };
    e.answers = {CrashChoice::Update, CrashChoice::Keep};
    std::string log;
    CHECK_NOTHROW(log = e.Run(2000));
    REQUIRE(e.asked.size() == 2);
    CHECK(e.asked[1].updateNote.find("disk on fire") != std::string::npos);
}
