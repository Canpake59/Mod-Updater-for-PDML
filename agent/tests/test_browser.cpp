#include <doctest/doctest.h>

#include "../../core/tests/fake_http.h"
#include "../src/agent_core.h"
#include "../src/browser.h"

#include <mu/browse.h>
#include <mu/gvas.h>

#include <nlohmann/json.hpp>

#include <fstream>
#include <iterator>
#include <sstream>

namespace fs = std::filesystem;

namespace {
const std::string kApi = "http://fake.api";

std::string ReadFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::string Mws(const char* f) { return ReadFile(fs::path(MU_TEST_DATA) / "mws" / f); }

struct Env {
    fs::path root;
    mu::agent::Paths paths;
    FakeHttp http;
    mu::agent::BrowseShared shared;
    std::vector<std::string> log;
    explicit Env(const char* name) : root(fs::temp_directory_path() / name) {
        fs::remove_all(root);
        paths.modsDir = root / "Mods";
        paths.saveGamesDir = root / "SaveGames";
        paths.dataDir = root / "data";
        paths.crashesDir = root / "Crashes";
        paths.disabledDir = root / "DisabledMods";
        for (const auto& d : {paths.modsDir, paths.saveGamesDir, paths.dataDir}) fs::create_directories(d);
    }
    ~Env() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    mu::agent::AgentConfig Cfg() const {
        mu::agent::AgentConfig c;
        c.apiBase = kApi;
        c.extraAllowedHost = "fake.api";
        return c;
    }
    mu::agent::Browser MakeBrowser() {
        return mu::agent::Browser(paths, Cfg(), http, [this](const std::string& s) { log.push_back(s); }, shared);
    }
    void Pending(mu::RequestDoc r) {
        std::lock_guard lock(shared.mu);
        (r.action == mu::RequestAction::Details ? shared.pendingDetails : shared.pendingBrowse) = std::move(r);
    }
    std::optional<mu::GvasDoc> Slot(const char* slot) {
        const auto bytes = ReadFile(paths.saveGamesDir / (std::string(slot) + ".sav"));
        if (bytes.empty()) return std::nullopt;
        return mu::ParseSave(std::vector<uint8_t>(bytes.begin(), bytes.end()));
    }
};

mu::RequestDoc BrowseReq(int id, std::string query = "", int sort = 0, int page = 1) {
    mu::RequestDoc r;
    r.requestId = id;
    r.action = mu::RequestAction::Browse;
    r.query = std::move(query);
    r.sort = sort;
    r.page = page;
    return r;
}
mu::RequestDoc DetailsReq(int id, int modId) {
    mu::RequestDoc r;
    r.requestId = id;
    r.action = mu::RequestAction::Details;
    r.modId = modId;
    return r;
}

template <class T>
T Prop(const mu::GvasDoc& d, const char* name) {
    const auto* v = d.Find(name);
    if (!v) return T{};  // default values may be left out
    const auto* p = std::get_if<T>(v);
    REQUIRE_MESSAGE(p, name);
    return *p;
}

std::string ThumbUrl(const std::string& file) { return "https://storage.modworkshop.net/mods/images/thumbnail_" + file; }

mu::MwsListPage ListFixture() {
    auto p = mu::ParseListResponse(Mws("list_page.json"));
    REQUIRE(p);
    return *p;
}

mu::ModInfo Installed(std::string folder, std::optional<int> id, std::string display = "") {
    mu::ModInfo m;
    m.folder = m.upluginName = folder;
    m.displayName = display.empty() ? folder : display;
    m.mwsId = id;
    return m;
}
}  // namespace

TEST_CASE("browse_writes_catalog_then_thumbnails") {
    Env e("mu_browser_thumbs");
    const auto list = ListFixture();
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, Mws("list_page.json")};
    for (size_t i = 0; i < 3; ++i) e.http.downloads[ThumbUrl(list.mods[i].thumbFile)] = Mws("thumb.webp");
    std::optional<mu::GvasDoc> first;
    e.http.onDownload = [&](const std::string&) {
        if (!first) first = e.Slot(mu::kCatalogSlot);
    };
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(11));
    REQUIRE(b.RunOnce());
    REQUIRE(first);
    CHECK(Prop<int32_t>(*first, "ForRequestId") == 11);
    CHECK(Prop<int32_t>(*first, "Status") == 1);
    CHECK(Prop<std::vector<std::string>>(*first, "Name").size() == 12);
    for (const auto& t : Prop<std::vector<std::string>>(*first, "ThumbPath")) CHECK(t.empty());
    auto last = e.Slot(mu::kCatalogSlot);
    REQUIRE(last);
    const auto thumbs = Prop<std::vector<std::string>>(*last, "ThumbPath");
    REQUIRE(thumbs.size() == 12);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(!thumbs[i].empty());
        CHECK(fs::exists(fs::path(std::u8string(thumbs[i].begin(), thumbs[i].end()))));
        CHECK(fs::path(thumbs[i]).extension() == ".png");
    }
    CHECK(Prop<int32_t>(*last, "Page") == 1);
    CHECK(Prop<int32_t>(*last, "TotalPages") == 16);
    CHECK(Prop<std::vector<std::string>>(*last, "Downloads")[0] == mu::FormatCount(list.mods[0].downloads));
    CHECK_FALSE(b.RunOnce());  // nothing pending
}

TEST_CASE("long_names_are_shortened_on_tiles") {
    Env e("mu_browser_longname");
    auto j = nlohmann::json::parse(Mws("list_page.json"));
    const std::string longName = "Da Capo Main Menu Track + Addon (Early Version Prototype)";
    j["data"][0]["name"] = longName;
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, j.dump()};
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(12));
    REQUIRE(b.RunOnce());
    auto cat = e.Slot(mu::kCatalogSlot);
    REQUIRE(cat);
    const auto names = Prop<std::vector<std::string>>(*cat, "Name");
    REQUIRE(names.size() == 12);
    CHECK(names[0] == mu::TileName(longName));
    CHECK(names[0] != longName);
}

TEST_CASE("failed_thumbnail_leaves_path_empty") {
    Env e("mu_browser_badthumb");
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, Mws("list_page.json")};
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(3));
    REQUIRE(b.RunOnce());
    auto last = e.Slot(mu::kCatalogSlot);
    REQUIRE(last);
    CHECK(Prop<std::vector<int32_t>>(*last, "ModId").size() == 12);
    for (const auto& t : Prop<std::vector<std::string>>(*last, "ThumbPath")) CHECK(t.empty());
    CHECK(Prop<int32_t>(*last, "Status") == 1);
}

TEST_CASE("browse_badges") {
    Env e("mu_browser_badges");
    auto json = nlohmann::json::parse(Mws("list_page.json"));
    json["data"][5]["disable_mod_managers"] = true;
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, json.dump()};
    const auto list = ListFixture();
    {
        std::lock_guard lock(e.shared.mu);
        e.shared.installed = {Installed("Other", static_cast<int>(list.mods[1].id)),
                              Installed("Up", static_cast<int>(list.mods[2].id)),
                              Installed("SomeFolder", std::nullopt, "Custom FOV & Weapon FOV")};
        e.shared.updaterStatus[static_cast<int>(list.mods[2].id)] = mu::ModStatus::UpdateAvailable;
        e.shared.queued.insert(static_cast<int>(list.mods[3].id));
        e.shared.downloading[static_cast<int>(list.mods[4].id)] = 0.4f;
        e.shared.blocked[static_cast<int>(list.mods[6].id)] = "Contains program files";
    }
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(1));
    REQUIRE(b.RunOnce());
    auto badges = Prop<std::vector<int32_t>>(*e.Slot(mu::kCatalogSlot), "Badge");
    REQUIRE(badges.size() == 12);
    CHECK(badges[0] == 6);  // "[PD3] Custom FOV & Weapon FOV" matches the unlinked folder's display name
    CHECK(badges[1] == 1);
    CHECK(badges[2] == 2);
    CHECK(badges[3] == 4);
    CHECK(badges[4] == 3);
    CHECK(badges[5] == 5);  // opted out
    CHECK(badges[6] == 5);  // blocked at download time
    CHECK(badges[7] == 0);
    // A finished download changes the badge without another request.
    {
        std::lock_guard lock(e.shared.mu);
        e.shared.downloading.erase(static_cast<int>(list.mods[4].id));
        e.shared.queued.insert(static_cast<int>(list.mods[4].id));
    }
    b.RefreshFromShared();
    CHECK(Prop<std::vector<int32_t>>(*e.Slot(mu::kCatalogSlot), "Badge")[4] == 4);
}

TEST_CASE("repeat_browse_uses_cache") {
    Env e("mu_browser_cache");
    int gets = 0;
    e.http.onGet = [&](const std::string& u) {
        if (u.find("/games/853/mods") != std::string::npos) ++gets;
    };
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, Mws("list_page.json")};
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(1));
    REQUIRE(b.RunOnce());
    e.Pending(BrowseReq(2));
    REQUIRE(b.RunOnce());
    CHECK(gets == 1);
    CHECK(Prop<int32_t>(*e.Slot(mu::kCatalogSlot), "ForRequestId") == 2);
}

TEST_CASE("details_lists_dependency_states") {
    Env e("mu_browser_details");
    e.http.responses[kApi + "/mods/47754"] = {200, Mws("mod_47754.json")};
    auto b = e.MakeBrowser();
    e.Pending(DetailsReq(4, 47754));
    REQUIRE(b.RunOnce());
    auto d = e.Slot(mu::kDetailsSlot);
    REQUIRE(d);
    CHECK(Prop<int32_t>(*d, "ForRequestId") == 4);
    CHECK(Prop<int32_t>(*d, "Status") == 1);
    CHECK(Prop<std::string>(*d, "Name").starts_with("Moolah"));
    CHECK(Prop<std::string>(*d, "Author") == "braidy08");
    CHECK(Prop<std::string>(*d, "Version") == "2.0");
    CHECK(Prop<std::string>(*d, "PageUrl") == "https://modworkshop.net/mod/47754");
    CHECK(Prop<int32_t>(*d, "Action") == 0);
    CHECK(Prop<std::vector<std::string>>(*d, "DepName") == std::vector<std::string>{"Jukebox Mod"});
    CHECK(Prop<std::vector<int32_t>>(*d, "DepState") == std::vector<int32_t>{1});

    {
        std::lock_guard lock(e.shared.mu);
        e.shared.installed = {Installed("HeistJukebox", 48329), Installed("Moolah", 47754)};
    }
    e.Pending(DetailsReq(5, 47754));
    REQUIRE(b.RunOnce());
    d = e.Slot(mu::kDetailsSlot);
    CHECK(Prop<std::vector<int32_t>>(*d, "DepState") == std::vector<int32_t>{0});
    CHECK(Prop<int32_t>(*d, "Action") == 1);
    CHECK(Prop<std::string>(*d, "LinkFolder") == "Moolah");

    {
        std::lock_guard lock(e.shared.mu);
        e.shared.installed = {Installed("Jukebox_Mod", std::nullopt), Installed("Moolah", std::nullopt)};
    }
    e.Pending(DetailsReq(6, 47754));
    REQUIRE(b.RunOnce());
    d = e.Slot(mu::kDetailsSlot);
    CHECK(Prop<std::vector<int32_t>>(*d, "DepState") == std::vector<int32_t>{3});
    CHECK(Prop<int32_t>(*d, "Action") == 6);
    CHECK(Prop<std::string>(*d, "LinkFolder") == "Moolah");
}

TEST_CASE("details_opt_out_offers_mod_page") {
    Env e("mu_browser_optout");
    e.http.responses[kApi + "/mods/47754"] = {200, Mws("mod_optout.json")};
    auto b = e.MakeBrowser();
    e.Pending(DetailsReq(1, 47754));
    REQUIRE(b.RunOnce());
    auto d = e.Slot(mu::kDetailsSlot);
    CHECK(Prop<int32_t>(*d, "Action") == 5);
    CHECK(Prop<std::string>(*d, "ActionReason") == "Author asks to download from the site");
}

TEST_CASE("busy_and_offline_messages") {
    Env e("mu_browser_busy");
    int gets = 0;
    e.http.onGet = [&](const std::string&) { ++gets; };
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {429, "{}"};
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(1));
    REQUIRE(b.RunOnce());
    auto c = e.Slot(mu::kCatalogSlot);
    CHECK(Prop<int32_t>(*c, "Status") == 2);
    CHECK(Prop<std::string>(*c, "ErrorText") == mu::agent::kBusyText);
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, Mws("list_page.json")};
    e.Pending(BrowseReq(2));
    REQUIRE(b.RunOnce());
    CHECK(gets == 1);  // still blocked: no new request
    CHECK(Prop<std::string>(*e.Slot(mu::kCatalogSlot), "ErrorText") == mu::agent::kBusyText);

    Env o("mu_browser_offline");
    o.http.responses[mu::ListUrl(kApi, "x", 0, 1)] = {0, ""};
    auto ob = o.MakeBrowser();
    o.Pending(BrowseReq(1, "x"));
    REQUIRE(ob.RunOnce());
    CHECK(Prop<std::string>(*o.Slot(mu::kCatalogSlot), "ErrorText") == mu::agent::kOfflineText);
}

TEST_CASE("no_network_before_first_browse") {
    Env e("mu_browser_quiet");
    std::vector<std::string> urls;
    e.http.onGet = [&](const std::string& u) { urls.push_back(u); };
    e.http.onDownload = [&](const std::string& u) { urls.push_back(u); };
    fs::create_directories(e.paths.modsDir / "A");
    std::ofstream(e.paths.modsDir / "A" / "A.uplugin") << R"({"VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/47754"})";
    mu::agent::Agent agent(e.paths, e.Cfg(), e.http, [](const std::string&) {}, &e.shared);
    agent.RunCheck();
    auto b = e.MakeBrowser();
    CHECK_FALSE(b.RunOnce());
    for (const auto& u : urls) {
        CHECK(u.find("/games/853/mods") == std::string::npos);
        CHECK(u.find("/mods/images") == std::string::npos);
    }
}

// ---------------------------------------------------------------- Task 9: Download and Link
#include <miniz.h>

namespace {
std::string ZipBytes(const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
    for (const auto& [name, content] : entries)
        REQUIRE(mz_zip_writer_add_mem(&z, name.c_str(), content.data(), content.size(), MZ_DEFAULT_LEVEL));
    void* buf = nullptr;
    size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
    std::string out(static_cast<const char*>(buf), size);
    mz_free(buf);
    mz_zip_writer_end(&z);
    return out;
}

std::string FileUrl(int id) { return "https://storage.modworkshop.net/mods/files/" + std::to_string(id) + ".zip"; }

// A mod record like GET /mods/{id}, with a zip primary file and required dependencies (embedded records).
std::string ModJson(int id, const std::string& name, std::vector<std::pair<int, std::string>> deps = {},
                    bool optOut = false) {
    nlohmann::json j = {{"id", id}, {"name", name}, {"version", "1.0"}, {"disable_mod_managers", optOut},
                        {"page_url", "https://modworkshop.net/mod/" + std::to_string(id)},
                        {"user", {{"name", "author"}}},
                        {"download", {{"id", id * 10}, {"name", name}, {"type", "zip"}, {"label", ""},
                                      {"version", "1.0"}, {"download_url", FileUrl(id)}}}};
    j["dependencies"] = nlohmann::json::array();
    for (auto& [depId, depName] : deps)
        j["dependencies"].push_back(
            {{"mod_id", depId}, {"optional", false}, {"offsite", false}, {"url", nullptr},
             {"mod", {{"id", depId}, {"name", depName}, {"disable_mod_managers", false},
                      {"download_relation", {{"id", depId * 10}, {"name", depName}, {"type", "zip"}, {"label", ""},
                                             {"version", "1.0"}, {"download_url", FileUrl(depId)}}}}}});
    return j.dump();
}

void AddMod(Env& e, int id, const std::string& folder, std::vector<std::pair<int, std::string>> deps = {},
            std::string uplugin = "{}", std::vector<std::pair<std::string, std::string>> extra = {}) {
    e.http.responses[kApi + "/mods/" + std::to_string(id)] = {200, ModJson(id, folder, deps)};
    std::vector<std::pair<std::string, std::string>> entries{{folder + "/" + folder + ".uplugin", uplugin},
                                                             {folder + "/Content/Paks/Windows/x.pak", "PAK"}};
    for (auto& x : extra) entries.push_back(x);
    e.http.downloads[FileUrl(id)] = ZipBytes(entries);
}

void WriteRequest(Env& e, const std::vector<std::pair<std::string, mu::PropValue>>& props) {
    mu::GvasDoc d;
    d.header = mu::GameSaveHeader();
    d.saveClass = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C";
    d.props = props;
    const auto b = mu::WriteSave(d);
    std::ofstream(e.paths.saveGamesDir / "ModUpdater_Request.sav", std::ios::binary)
        .write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

void Download(Env& e, mu::agent::Agent& agent, int32_t requestId, int32_t modId) {
    WriteRequest(e, {{"RequestId", requestId}, {"Action", int32_t(12)}, {"ModId", modId}});
    agent.ProcessRequests();
}

mu::agent::Agent MakeAgent(Env& e) {
    return mu::agent::Agent(e.paths, e.Cfg(), e.http, [&e](const std::string& s) { e.log.push_back(s); }, &e.shared);
}

bool Staged(Env& e, const char* folder) { return fs::exists(e.paths.dataDir / "staging" / folder / ".complete"); }
}  // namespace

TEST_CASE("download_stages_mod_and_dependency") {
    Env e("mu_dl_dep");
    AddMod(e, 100, "Main", {{200, "Lib"}});
    AddMod(e, 200, "Lib", {}, R"({"ModPageURL":"https://modworkshop.net/mod/200"})");
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 100);
    CHECK(Staged(e, "Main"));
    CHECK(Staged(e, "Lib"));
    {
        std::lock_guard lock(e.shared.mu);
        CHECK(e.shared.queued.count(100));
        CHECK(e.shared.queued.count(200));
        CHECK(e.shared.downloading.empty());
        CHECK(e.shared.blocked.empty());
    }
    const auto links = ReadFile(e.paths.modsDir / "ModUpdater" / "ModLinks.txt");
    CHECK(links.find("Main = https://modworkshop.net/mod/100") != std::string::npos);
    CHECK(links.find("Lib =") == std::string::npos);  // its .uplugin already links ModWorkshop
    CHECK(ReadFile(e.paths.dataDir / "staging" / "Main" / ".version") == "1.0");
    CHECK(fs::is_empty(e.paths.dataDir / "downloads"));
}

TEST_CASE("refused_dependency_is_reported_on_the_queued_mod") {
    // Real case: Custom Masks needs Custom Master Materials, whose zip is a plain PAK mod (no .uplugin).
    Env e("mu_dl_paklib");
    AddMod(e, 100, "Main", {{200, "Lib"}});
    e.http.responses[kApi + "/mods/200"] = {200, ModJson(200, "Lib")};
    e.http.downloads[FileUrl(200)] = ZipBytes({{"zLib_P.pak", "PAK"}});
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 100);
    CHECK(Staged(e, "Main"));
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging" / "zLib_P"));
    {
        std::lock_guard lock(e.shared.mu);
        REQUIRE(e.shared.blocked.count(200));
        CHECK(e.shared.blocked[200] == "Not a PDML mod (no .uplugin in the download)");
    }
    auto b = e.MakeBrowser();
    e.Pending(DetailsReq(7, 100));
    REQUIRE(b.RunOnce());
    auto d = e.Slot(mu::kDetailsSlot);
    REQUIRE(d);
    CHECK(Prop<int32_t>(*d, "Action") == 4);
    CHECK(Prop<std::vector<int32_t>>(*d, "DepState") == std::vector<int32_t>{2});
    CHECK(Prop<std::string>(*d, "ActionReason") ==
          "Lib was not installed: Not a PDML mod (no .uplugin in the download)");
}

TEST_CASE("dependency_without_embedded_download_will_be_downloaded") {
    // Real case: Carla Body Pillow (58444) -> Dynamic Bodypillow (59579), whose dependency record has no
    // download_relation. The download looks at the files list, so the details must not say "from the site".
    Env e("mu_dep_nofile");
    auto j = nlohmann::json::parse(ModJson(100, "Main", {{200, "Lib"}}));
    j["dependencies"][0]["mod"]["download_relation"] = nullptr;
    e.http.responses[kApi + "/mods/100"] = {200, j.dump()};
    auto b = e.MakeBrowser();
    e.Pending(DetailsReq(8, 100));
    REQUIRE(b.RunOnce());
    auto d = e.Slot(mu::kDetailsSlot);
    REQUIRE(d);
    CHECK(Prop<std::vector<int32_t>>(*d, "DepState") == std::vector<int32_t>{1});
}

TEST_CASE("dependencies_are_not_staged_when_the_mod_is_refused") {
    Env e("mu_dl_rootfail");
    AddMod(e, 100, "Main", {{200, "Lib"}}, "{}", {{"Main/Binaries/Win64/hook.dll", "MZ"}});
    AddMod(e, 200, "Lib", {{300, "Base"}});
    AddMod(e, 300, "Base");
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 100);
    CHECK_FALSE(Staged(e, "Main"));
    CHECK_FALSE(Staged(e, "Lib"));
    CHECK_FALSE(Staged(e, "Base"));
    std::lock_guard lock(e.shared.mu);
    CHECK(e.shared.blocked[100] == "Contains program files");
    CHECK(e.shared.queued.empty());
}

TEST_CASE("a_refused_dependency_does_not_bring_its_own_dependencies") {
    Env e("mu_dl_midfail");
    AddMod(e, 100, "Main", {{200, "Lib"}});
    AddMod(e, 200, "Lib", {{300, "Base"}}, "{}", {{"Lib/x.exe", "MZ"}});
    AddMod(e, 300, "Base");
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 100);
    CHECK(Staged(e, "Main"));
    CHECK_FALSE(Staged(e, "Lib"));
    CHECK_FALSE(Staged(e, "Base"));
}

TEST_CASE("a_failed_download_can_be_retried") {
    // A network blip must not turn Download into "Open mod page" until the game restarts.
    Env e("mu_dl_retry");
    AddMod(e, 100, "Main");
    const auto zip = e.http.downloads[FileUrl(100)];
    e.http.downloads.erase(FileUrl(100));
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 100);
    CHECK_FALSE(Staged(e, "Main"));
    auto b = e.MakeBrowser();
    e.Pending(DetailsReq(2, 100));
    REQUIRE(b.RunOnce());
    auto d = e.Slot(mu::kDetailsSlot);
    REQUIRE(d);
    CHECK(Prop<int32_t>(*d, "Action") == 0);
    CHECK(Prop<std::string>(*d, "ActionReason") == "Download failed");

    e.http.downloads[FileUrl(100)] = zip;
    Download(e, agent, 3, 100);
    CHECK(Staged(e, "Main"));
}

TEST_CASE("a_details_request_does_not_drop_a_pending_page") {
    // The player clicks NEXT and then a tile before the worker starts on the page.
    Env e("mu_browse_and_details");
    auto agent = MakeAgent(e);
    WriteRequest(e, {{"RequestId", int32_t(1)}, {"Action", int32_t(10)}, {"Page", int32_t(2)}});
    agent.ProcessRequests();
    WriteRequest(e, {{"RequestId", int32_t(2)}, {"Action", int32_t(11)}, {"ModId", int32_t(47754)}});
    agent.ProcessRequests();
    std::lock_guard lock(e.shared.mu);
    REQUIRE(e.shared.pendingBrowse);
    CHECK(e.shared.pendingBrowse->requestId == 1);
    REQUIRE(e.shared.pendingDetails);
    CHECK(e.shared.pendingDetails->requestId == 2);
}

TEST_CASE("thumbnails_resume_after_details") {
    Env e("mu_thumbs_resume");
    const auto list = ListFixture();
    e.http.responses[mu::ListUrl(kApi, "", 0, 1)] = {200, Mws("list_page.json")};
    e.http.responses[kApi + "/mods/47754"] = {200, Mws("mod_47754.json")};
    for (size_t i = 0; i < 3; ++i) e.http.downloads[ThumbUrl(list.mods[i].thumbFile)] = Mws("thumb.webp");
    bool clicked = false;
    e.http.onDownload = [&](const std::string&) {
        if (!clicked) { clicked = true; e.Pending(DetailsReq(5, 47754)); }  // a tile is clicked mid-thumbnails
    };
    auto b = e.MakeBrowser();
    e.Pending(BrowseReq(4));
    REQUIRE(b.RunOnce());  // the page, stopped after one thumbnail
    REQUIRE(b.RunOnce());  // the details
    b.RefreshFromShared();  // idle again: the rest of the thumbnails
    const auto thumbs = Prop<std::vector<std::string>>(*e.Slot(mu::kCatalogSlot), "ThumbPath");
    REQUIRE(thumbs.size() == 12);
    for (size_t i = 0; i < 3; ++i) CHECK_FALSE(thumbs[i].empty());
}

TEST_CASE("browse_uses_the_chosen_category") {
    Env e("mu_browse_category");
    e.http.responses[mu::ListUrl(kApi, "", 0, 1, 872)] = {200, Mws("list_page.json")};
    auto b = e.MakeBrowser();
    auto req = BrowseReq(9);
    req.category = 872;
    e.Pending(req);
    REQUIRE(b.RunOnce());
    CHECK(Prop<int32_t>(*e.Slot(mu::kCatalogSlot), "Status") == 1);
}

TEST_CASE("dependency_loop_stops") {
    Env e("mu_dl_loop");
    AddMod(e, 1, "A", {{2, "B"}});
    AddMod(e, 2, "B", {{1, "A"}});
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 1);
    CHECK(e.http.downloadCalls == 2);
    CHECK(Staged(e, "A"));
    CHECK(Staged(e, "B"));
}

TEST_CASE("dependency_cap_is_10") {
    Env e("mu_dl_cap");
    for (int i = 1; i <= 12; ++i) {
        std::vector<std::pair<int, std::string>> deps;
        if (i < 12) deps.push_back({i + 1, "M" + std::to_string(i + 1)});
        AddMod(e, i, "M" + std::to_string(i), deps);
    }
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 1);
    CHECK(e.http.downloadCalls == 10);
    CHECK(Staged(e, "M1"));
    std::lock_guard lock(e.shared.mu);
    REQUIRE(e.shared.blocked.count(11));
    CHECK(e.shared.blocked[11] == "Too many dependencies; install the rest from the site");
}

TEST_CASE("program_files_zip_is_discarded") {
    Env e("mu_dl_prog");
    AddMod(e, 5, "Evil", {}, "{}", {{"Evil/Binaries/Win64/hook.dll", "MZ"}});
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 5);
    CHECK_FALSE(fs::exists(e.paths.dataDir / "staging" / "Evil"));
    CHECK_FALSE(fs::exists(e.paths.dataDir / "downloads" / "5.zip"));
    std::lock_guard lock(e.shared.mu);
    CHECK(e.shared.blocked[5] == "Contains program files");
    CHECK_FALSE(e.shared.queued.count(5));
}

TEST_CASE("existing_folder_is_refused_after_download") {
    Env e("mu_dl_exists");
    AddMod(e, 6, "Have");
    fs::create_directories(e.paths.modsDir / "Have");
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 6);
    CHECK_FALSE(Staged(e, "Have"));
    std::lock_guard lock(e.shared.mu);
    CHECK(e.shared.blocked[6] == "You already have a folder with this name");
}

TEST_CASE("opted_out_mod_is_not_downloaded") {
    Env e("mu_dl_optout");
    e.http.responses[kApi + "/mods/7"] = {200, ModJson(7, "Nope", {}, true)};
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 7);
    CHECK(e.http.downloadCalls == 0);
    std::lock_guard lock(e.shared.mu);
    CHECK(e.shared.blocked[7] == "Author asks to download from the site");
}

TEST_CASE("link_request_appends_and_marks_installed") {
    Env e("mu_link");
    {
        std::lock_guard lock(e.shared.mu);
        e.shared.installed = {Installed("Moolah", std::nullopt)};
    }
    auto agent = MakeAgent(e);
    WriteRequest(e, {{"RequestId", int32_t(3)}, {"Action", int32_t(13)}, {"ModId", int32_t(47754)},
                     {"ModFolder", std::string("Moolah")}});
    agent.ProcessRequests();
    CHECK(ReadFile(e.paths.modsDir / "ModUpdater" / "ModLinks.txt").find("Moolah = https://modworkshop.net/mod/47754") !=
          std::string::npos);
    std::lock_guard lock(e.shared.mu);
    CHECK(e.shared.installed[0].mwsId == 47754);
}

TEST_CASE("download_request_survives_a_following_browse") {
    Env e("mu_dl_then_browse");
    AddMod(e, 9, "Nine");
    bool wrote = false;
    e.http.onDownload = [&](const std::string&) {
        if (!wrote) WriteRequest(e, {{"RequestId", int32_t(2)}, {"Action", int32_t(10)}, {"Page", int32_t(2)}});
        wrote = true;
    };
    auto agent = MakeAgent(e);
    Download(e, agent, 1, 9);
    CHECK(Staged(e, "Nine"));
    std::lock_guard lock(e.shared.mu);
    REQUIRE(e.shared.pendingBrowse);
    CHECK(e.shared.pendingBrowse->action == mu::RequestAction::Browse);
    CHECK(e.shared.pendingBrowse->page == 2);
    auto bytes = ReadFile(e.paths.saveGamesDir / "ModUpdater_State.sav");
    auto state = mu::ParseSave(std::vector<uint8_t>(bytes.begin(), bytes.end()));
    REQUIRE(state);
    CHECK(Prop<int32_t>(*state, "LastRequestId") == 2);
}

TEST_CASE("run_check_fills_shared") {
    Env e("mu_check_shared");
    fs::create_directories(e.paths.modsDir / "A");
    std::ofstream(e.paths.modsDir / "A" / "A.uplugin") << R"({"VersionName":"1.0","ModPageURL":"https://modworkshop.net/mod/47754"})";
    e.http.responses[kApi + "/mods/47754"] = {200, R"({"id":47754,"version":"2.0"})"};
    e.http.responses[kApi + "/mods/47754/files"] = {200, R"({"data":[{"id":1,"name":"A","type":"zip","version":"2.0","created_at":"2026-01-01","download_url":"https://storage.modworkshop.net/a.zip"}]})"};
    auto agent = MakeAgent(e);
    agent.RunCheck();
    std::lock_guard lock(e.shared.mu);
    REQUIRE(e.shared.installed.size() == 1);
    CHECK(e.shared.installed[0].mwsId == 47754);
    CHECK(e.shared.updaterStatus[47754] == mu::ModStatus::UpdateAvailable);
}
