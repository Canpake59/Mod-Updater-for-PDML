#include <doctest/doctest.h>
#include <mu/browse_state.h>
#include <mu/gvas.h>
#include <mu/state.h>

namespace {
template <class T>
T Get(const mu::GvasDoc& d, const char* name) {
    const auto* v = d.Find(name);
    REQUIRE_MESSAGE(v, name);
    const auto* p = std::get_if<T>(v);
    REQUIRE_MESSAGE(p, name);
    return *p;
}

mu::GvasDoc Reparse(const mu::GvasDoc& doc) {
    auto back = mu::ParseSave(mu::WriteSave(doc));
    REQUIRE(back);
    return *back;
}

mu::GvasDoc Request(std::vector<std::pair<std::string, mu::PropValue>> props) {
    mu::GvasDoc d;
    d.header = mu::GameSaveHeader();
    d.saveClass = "/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C";
    d.props = std::move(props);
    return Reparse(d);
}
}  // namespace

TEST_CASE("catalog_roundtrip") {
    mu::CatalogDoc c;
    c.forRequestId = 7;
    c.status = 1;
    c.page = 2;
    c.totalPages = 16;
    c.tiles = {{48329, "Héist ✓", "braidy08", "12.9k", "C:/t/a.png", 1}, {5, "B", "x", "3", "", 6}};
    auto d = Reparse(mu::ToGvas(c, mu::GameSaveHeader()));
    CHECK(d.saveClass == mu::kCatalogClass);
    CHECK(Get<int32_t>(d, "ForRequestId") == 7);
    CHECK(Get<int32_t>(d, "Status") == 1);
    CHECK(Get<int32_t>(d, "Page") == 2);
    CHECK(Get<int32_t>(d, "TotalPages") == 16);
    CHECK(Get<std::vector<int32_t>>(d, "ModId") == std::vector<int32_t>{48329, 5});
    CHECK(Get<std::vector<std::string>>(d, "Name") == std::vector<std::string>{"Héist ✓", "B"});
    CHECK(Get<std::vector<std::string>>(d, "Author") == std::vector<std::string>{"braidy08", "x"});
    CHECK(Get<std::vector<std::string>>(d, "Downloads") == std::vector<std::string>{"12.9k", "3"});
    CHECK(Get<std::vector<std::string>>(d, "ThumbPath") == std::vector<std::string>{"C:/t/a.png", ""});
    CHECK(Get<std::vector<int32_t>>(d, "Badge") == std::vector<int32_t>{1, 6});
    CHECK(Get<std::string>(d, "ErrorText").empty());
}

TEST_CASE("details_roundtrip") {
    mu::DetailsDoc x;
    x.forRequestId = 9;
    x.status = 1;
    x.modId = 47754;
    x.name = "Moolah";
    x.author = "braidy08";
    x.version = "2.0";
    x.updated = "2026-12-17";
    x.downloads = "410";
    x.shortDesc = "short";
    x.description = "long\nlines";
    x.pageUrl = "https://modworkshop.net/mod/47754";
    x.imagePath = "C:/t/b_full.png";
    x.action = 6;
    x.actionReason = "why";
    x.progress = 0.5f;
    x.linkFolder = "Moolah";
    x.deps = {{"Jukebox Mod", 1}, {"Lib", 3}};
    auto d = Reparse(mu::ToGvas(x, mu::GameSaveHeader()));
    CHECK(d.saveClass == mu::kDetailsClass);
    CHECK(Get<int32_t>(d, "ForRequestId") == 9);
    CHECK(Get<int32_t>(d, "Status") == 1);
    CHECK(Get<int32_t>(d, "ModId") == 47754);
    for (auto [k, v] : std::vector<std::pair<const char*, std::string>>{
             {"Name", "Moolah"}, {"Author", "braidy08"}, {"Version", "2.0"}, {"Updated", "2026-12-17"},
             {"Downloads", "410"}, {"ShortDesc", "short"}, {"Description", "long\nlines"},
             {"PageUrl", "https://modworkshop.net/mod/47754"}, {"ImagePath", "C:/t/b_full.png"},
             {"ActionReason", "why"}, {"LinkFolder", "Moolah"}, {"ErrorText", ""}})
        CHECK_MESSAGE(Get<std::string>(d, k) == v, k);
    CHECK(Get<int32_t>(d, "Action") == 6);
    CHECK(Get<double>(d, "Progress") == doctest::Approx(0.5));
    CHECK(Get<std::vector<std::string>>(d, "DepName") == std::vector<std::string>{"Jukebox Mod", "Lib"});
    CHECK(Get<std::vector<int32_t>>(d, "DepState") == std::vector<int32_t>{1, 3});
}

TEST_CASE("request_reads_browse_fields") {
    auto r = mu::FromGvas(Request({{"RequestId", int32_t(3)}, {"Action", int32_t(10)}, {"Query", std::string("fov")},
                                   {"Sort", int32_t(3)}, {"Page", int32_t(2)}, {"Category", int32_t(872)}}));
    REQUIRE(r);
    CHECK(r->category == 872);
    CHECK(r->action == mu::RequestAction::Browse);
    CHECK(r->query == "fov");
    CHECK(r->sort == 3);
    CHECK(r->page == 2);
    // The engine leaves default values out: no Query, Sort or Page means "", 0 and page 1.
    auto bare = mu::FromGvas(Request({{"RequestId", int32_t(4)}, {"Action", int32_t(10)}}));
    REQUIRE(bare);
    CHECK(bare->query.empty());
    CHECK(bare->sort == 0);
    CHECK(bare->page == 1);
    CHECK(bare->category == 0);
    auto details = mu::FromGvas(Request({{"RequestId", int32_t(5)}, {"Action", int32_t(11)}, {"ModId", int32_t(47754)}}));
    REQUIRE(details);
    CHECK(details->action == mu::RequestAction::Details);
    CHECK(details->modId == 47754);
}

TEST_CASE("request_download_needs_mod_id") {
    CHECK_FALSE(mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(12)}})));
    CHECK_FALSE(mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(11)}})));
    auto dl = mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(12)}, {"ModId", int32_t(48329)}}));
    REQUIRE(dl);
    CHECK(dl->action == mu::RequestAction::Download);
    CHECK_FALSE(mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(13)}, {"ModId", int32_t(9)}})));
    auto link = mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(13)}, {"ModId", int32_t(9)},
                                      {"ModFolder", std::string("Moolah")}}));
    REQUIRE(link);
    CHECK(link->modFolder == "Moolah");
    CHECK_FALSE(mu::FromGvas(Request({{"RequestId", int32_t(1)}, {"Action", int32_t(14)}, {"ModId", int32_t(9)}})));
}

TEST_CASE("request_old_actions_unchanged") {
    auto up = mu::FromGvas(Request({{"RequestId", int32_t(2)}, {"Action", int32_t(1)},
                                    {"ModFolders", std::vector<std::string>{"FireTypes"}}}));
    REQUIRE(up);
    CHECK(up->action == mu::RequestAction::Update);
    CHECK(up->modFolders == std::vector<std::string>{"FireTypes"});
    CHECK_FALSE(mu::FromGvas(Request({{"RequestId", int32_t(2)}, {"Action", int32_t(1)}})));
    CHECK(mu::FromGvas(Request({{"RequestId", int32_t(2)}, {"Action", int32_t(4)}})));
}
