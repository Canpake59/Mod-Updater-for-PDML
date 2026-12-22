#include <doctest/doctest.h>
#include <mu/browse.h>

#include <fstream>
#include <sstream>

static std::string ReadMws(const char* f) {
    std::ifstream in(std::filesystem::path(MU_TEST_DATA) / "mws" / f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

TEST_CASE("parses_list_page") {
    auto page = mu::ParseListResponse(ReadMws("list_page.json"));
    REQUIRE(page);
    REQUIRE(page->mods.size() == 12);
    const auto& first = page->mods[0];
    CHECK(first.id > 0);
    CHECK(first.name == "[PD3] Custom FOV & Weapon FOV");
    CHECK(first.author == "Chimecho");
    CHECK(first.thumbFile.ends_with(".webp"));
    CHECK(first.downloads > 0);
    CHECK(first.hasDownload);
    CHECK(page->page == 1);
    CHECK(page->lastPage == 16);
    CHECK(page->total == 182);
}

TEST_CASE("parses_mod_details_with_dependency") {
    auto d = mu::ParseModDetails(ReadMws("mod_47754.json"));
    REQUIRE(d);
    CHECK(d->id == 47754);
    CHECK(d->author == "braidy08");
    CHECK(d->version == "2.0");
    CHECK(d->pageUrl == "https://modworkshop.net/mod/47754");
    // "updated" is when the files last changed (bumped_at), not updated_at, which moves with download counts
    CHECK(d->updatedAt == "2026-10-28T19:53:09.000000Z");
    CHECK(!d->thumbFile.empty());
    REQUIRE(d->primary);
    CHECK(d->primary->type == "zip");
    CHECK(!d->disableModManagers);
    REQUIRE(d->deps.size() == 1);
    CHECK(d->deps[0].modId == 48329);
    CHECK(d->deps[0].name == "Jukebox Mod");
    CHECK(!d->deps[0].optional);
    CHECK(!d->deps[0].offsite);
    REQUIRE(d->deps[0].primary);
    CHECK(d->deps[0].primary->downloadUrl.starts_with("https://storage.modworkshop.net/"));
}

TEST_CASE("parses_opt_out_flag") {
    auto d = mu::ParseModDetails(ReadMws("mod_optout.json"));
    REQUIRE(d);
    CHECK(d->disableModManagers);
}

TEST_CASE("list_url_encodes_query") {
    CHECK(mu::ListUrl("https://api.modworkshop.net", "héist & co #1", 1, 2) ==
          "https://api.modworkshop.net/games/853/mods?limit=12&page=2&sort=bumped_at&tags%5B%5D=98"
          "&query=h%C3%A9ist%20%26%20co%20%231");
    CHECK(mu::ListUrl("https://api.modworkshop.net", "", 0, 1) ==
          "https://api.modworkshop.net/games/853/mods?limit=12&page=1&sort=downloads&tags%5B%5D=98");
    CHECK(mu::ListUrl("http://127.0.0.1:8765", "", 4, 3).ends_with("&sort=name&tags%5B%5D=98"));
}

TEST_CASE("list_url_filters_by_category") {
    // ModWorkshop combines category_id with the PDML tag as "both" (tags[] alone would be "either").
    CHECK(mu::ListUrl("https://api.modworkshop.net", "fov", 0, 1, 857) ==
          "https://api.modworkshop.net/games/853/mods?limit=12&page=1&sort=downloads&tags%5B%5D=98&category_id=857"
          "&query=fov");
    CHECK(mu::ListUrl("https://api.modworkshop.net", "", 0, 1, 0).ends_with("&tags%5B%5D=98"));
}

TEST_CASE("formats_counts") {
    CHECK(mu::FormatCount(410) == "410");
    CHECK(mu::FormatCount(999) == "999");
    CHECK(mu::FormatCount(1000) == "1.0k");
    CHECK(mu::FormatCount(12915) == "12.9k");
    CHECK(mu::FormatCount(1250000) == "1.3M");
}

TEST_CASE("tile_name_is_shortened_on_a_word") {
    CHECK(mu::TileName("Beta HUD") == "Beta HUD");
    std::string exact(40, 'a');
    CHECK(mu::TileName(exact) == exact);
    CHECK(mu::TileName("Da Capo Main Menu Track + Addon (Early Version Prototype)") ==
          "Da Capo Main Menu Track + Addon (Early\u2026");
    CHECK(mu::TileName(std::string(50, 'x')) == std::string(39, 'x') + "\u2026");
    // never cuts inside a UTF-8 character
    std::string accents;
    for (int i = 0; i < 45; ++i) accents += "\xc3\xa9";  // 45 characters, 90 bytes, of 'é'
    std::string got = mu::TileName(accents);
    CHECK(got.size() == 39 * 2 + 3);
    CHECK(got.ends_with("\u2026"));
}

TEST_CASE("malformed_list_is_nullopt") {
    CHECK(!mu::ParseListResponse("{"));
    CHECK(!mu::ParseModDetails("[]"));
}

// ---------------------------------------------------------------- Task 2: description to plain text
TEST_CASE("plain_text_strips_markdown") {
    CHECK(mu::DescToPlainText("## Title\n**bold** and [link text](https://x.y)") == "Title\nbold and link text");
    CHECK(mu::DescToPlainText("some `code` and __under__ and *it*") == "some code and under and it");
}

TEST_CASE("plain_text_strips_bbcode") {
    CHECK(mu::DescToPlainText("[b]hi[/b] [url=https://a]there[/url]") == "hi there");
}

TEST_CASE("plain_text_strips_colour_tags") {
    // ModWorkshop colour shorthand, as on Custom Masks (53953)
    CHECK(mu::DescToPlainText("# **{#FF0000}(!!)** Requires:\n# [{#00FFFF}(1.) PDML](https://modworkshop.net/mod/59255)") ==
          "(!!) Requires:\n(1.) PDML");
    CHECK(mu::DescToPlainText("{#abc}short{#12345678} and {not a colour}") == "short and {not a colour}");
}

TEST_CASE("plain_text_keeps_code_and_spoilers") {
    CHECK(mu::DescToPlainText("before\n```\nx=1\n```\nafter") == "before\nx=1\nafter");
    CHECK(mu::DescToPlainText("a\n!!!\nhidden\n!!!\nb") == "a\nhidden\nb");
    // A titled spoiler, as in the changelog of Yolo's Colored UI
    CHECK(mu::DescToPlainText("!!!Mod 2.1.0\n* Fixed icons!!!\n!!!\n\n\n!!! Mod 2.0.0\nx\n!!!") ==
          "Mod 2.1.0\n• Fixed icons!!!\n\nMod 2.0.0\nx");
    CHECK(mu::DescToPlainText("!!!!") == "!!!!");
}

TEST_CASE("plain_text_quotes_and_lists") {
    CHECK(mu::DescToPlainText("> quoted\n- item\n* other") == "quoted\n• item\n• other");
}

TEST_CASE("plain_text_collapses_blank_lines") {
    CHECK(mu::DescToPlainText("a\n\n\n\n\nb") == "a\n\nb");
}

TEST_CASE("plain_text_truncates") {
    const std::string tail = "… (more on the mod page)";
    auto out = mu::DescToPlainText(std::string(5000, 'x'));
    CHECK(out == std::string(4000, 'x') + tail);
    std::string accents;
    for (int i = 0; i < 4001; ++i) accents += "é";  // 2 bytes each
    auto cut = mu::DescToPlainText(accents);
    REQUIRE(cut.ends_with(tail));
    const auto body = cut.substr(0, cut.size() - tail.size());
    CHECK(body.size() % 2 == 0);  // never splits a character
    CHECK(body.size() <= 4000);
    CHECK(mu::DescToPlainText("short") == "short");
}
