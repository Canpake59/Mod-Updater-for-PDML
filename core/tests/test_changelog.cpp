#include <doctest/doctest.h>
#include <mu/browse.h>

#include <fstream>
#include <iterator>

using mu::ChangelogForUpdate;

namespace {
std::string RealChangelog(const char* file) {
    std::ifstream f(std::string(MU_TEST_DATA) + "/mws/" + file, std::ios::binary);
    return mu::ParseModChangelog(std::string(std::istreambuf_iterator<char>(f), {})).value();
}
const std::string kLog = "# 1.2\n- c\n\n# 1.1\n- b\n\n# 1.0\n- a";
}  // namespace

TEST_CASE("changelog_one_step_update") {
    CHECK(ChangelogForUpdate(kLog, "1.1", "1.2") == "# 1.2\n- c");
    CHECK(ChangelogForUpdate(kLog, "v1.1.0", "1.2.0") == "# 1.2\n- c");  // 1.2 is 1.2.0 is v1.2
}

TEST_CASE("changelog_includes_skipped_versions") {
    CHECK(ChangelogForUpdate(kLog, "1.0", "1.2") == "# 1.2\n- c\n\n# 1.1\n- b");
    // a version newer than the update (not released for this mod's download yet) stays out
    CHECK(ChangelogForUpdate(kLog, "1.0", "1.1") == "# 1.1\n- b");
}

TEST_CASE("changelog_oldest_first") {
    CHECK(ChangelogForUpdate("0.9 - Released\n\n1.0 - Remade\n\n1.5 - ue5\n", "1.0", "1.5.0") == "1.5 - ue5");
    // Change Fire Mode (59756)
    CHECK(ChangelogForUpdate("**1.0** - Initial\n\n**1.1** - Cycle\n**1.1.1** - M7\n\n**1.2** - Audio", "1.1", "1.2") ==
          "**1.1.1** - M7\n\n**1.2** - Audio");
    CHECK(ChangelogForUpdate("1.9\nnine\n1.10\nten", "1.9", "1.10") == "1.10\nten");
}

TEST_CASE("changelog_without_version_headings_is_shown_whole") {
    CHECK(ChangelogForUpdate("Fixed the door", "1.0", "1.1") == "Fixed the door");
    CHECK(ChangelogForUpdate("", "1.0", "1.1").empty());
    const std::string dates = "# 2026-12-01\nx\n# 16.11.2026\ny";
    CHECK(ChangelogForUpdate(dates, "1.0", "1.1") == dates);
}

TEST_CASE("changelog_without_the_updates_versions_is_shown_whole") {
    CHECK(ChangelogForUpdate(kLog, "1.2", "1.3") == kLog);
    CHECK(ChangelogForUpdate(kLog, "", "1.3") == kLog);
    CHECK(ChangelogForUpdate(kLog, "1.1", "upload 2026-11-16 06:34") == kLog);
}

TEST_CASE("changelog_with_unknown_installed_version_shows_the_latest") {
    CHECK(ChangelogForUpdate(kLog, "", "1.2") == "# 1.2\n- c");
    CHECK(ChangelogForUpdate(kLog, "upload 2026-11-16 06:34", "1.2") == "# 1.2\n- c");
    CHECK(ChangelogForUpdate(kLog, "Early Access", "1.1") == "# 1.1\n- b");
}

TEST_CASE("changelog_mentions_of_versions_are_not_headings") {
    const std::string s =
        "1.2\n- fixed crash from 1.1\n* 1.1 - was broken\nVersion 1.1 is no longer needed\n1.1 saves still load\n"
        "# Updated for game version 1.1\n2 new masks";
    CHECK(ChangelogForUpdate(s + "\n\n1.1\nold", "1.1", "1.2") == s);
}

TEST_CASE("changelog_heading_styles") {
    for (const char* h : {"## [1.2.0] - 2026-12-01", "**v1.2**", "Version 1.2:", "v1.2", "1.2", "1.2 -", "[1.2]",
                          "# v1.2: Hides helmets", "## 1.2 - Somebody", "### 1.2 Blueprint Update", "Update v1.2 (hotfix)",
                          "!!!Some_Mod_P 1.2", "!!!Mod UI Version 1.2", "**My Mod 1.2**", "# 1.1 -> 1.2",
                          "# [1.2](https://x.test)", "[b]1.2[/b]", "# UE5.5 build 1.2"}) {
        CAPTURE(h);
        const std::string wanted = std::string(h) + "\nnew";
        CHECK(ChangelogForUpdate("Intro\n\n" + wanted + "\n\n1.1\nold", "1.1", "1.2") == wanted);
        CHECK(ChangelogForUpdate("1.1\nold\n\n" + wanted + "\n", "1.1", "1.2") == wanted);
    }
    CHECK(ChangelogForUpdate("Update 3 - PDML\r\n\r\nUpdate 2 - UE5\r\n", "2", "3") == "Update 3 - PDML");
}

TEST_CASE("changelog_drops_separators_and_the_next_group") {
    CHECK(ChangelogForUpdate("# 1.2\nc\n\n-----\n\n# 1.1\nb\n\n***\n", "1.1", "1.2") == "# 1.2\nc");
    CHECK(ChangelogForUpdate("!!!Mod 1.2\n* c\n!!!\n\n\n!!!Mod 1.1\n* b\n!!!", "1.1", "1.2") == "!!!Mod 1.2\n* c");
    // a heading above the versions' own level starts another group; one below it belongs to the version
    CHECK(ChangelogForUpdate("# New\n## 1.2\n### Fixes\nc\n# Old\n## 1.1\nb", "1.1", "1.2") == "## 1.2\n### Fixes\nc");
}

TEST_CASE("changelog_real_mods") {
    CHECK(ChangelogForUpdate(RealChangelog("mod_59255.json"), "EA_0.1.6", "0.1.7") ==
          "# Early Access v0.1.7\n\n-  hotfix for December 2026 game update");
    const auto two = ChangelogForUpdate(RealChangelog("mod_59255.json"), "0.1.5", "0.1.7");
    CHECK(two.find("v0.1.6") != std::string::npos);
    CHECK(two.find("v0.1.5") == std::string::npos);
    CHECK_FALSE(two.ends_with("-"));
    CHECK(ChangelogForUpdate(RealChangelog("mod_47754.json"), "1.1", "2.0") == "2.0\nue5 fix");
    CHECK(ChangelogForUpdate(RealChangelog("mod_47754.json"), "1.0", "2.0") == "2.0\nue5 fix\n\n1.1\nminor fixes");
}
