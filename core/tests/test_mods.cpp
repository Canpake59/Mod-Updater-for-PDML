#include <doctest/doctest.h>
#include <mu/mods.h>

#include <fstream>

namespace fs = std::filesystem;
static fs::path Data(const char* f) { return fs::path(MU_TEST_DATA) / "uplugin" / f; }

TEST_CASE("parse_id_variants") {
    CHECK(mu::ParseModWorkshopId("https://modworkshop.net/mod/59255") == 59255);
    CHECK(mu::ParseModWorkshopId("http://www.modworkshop.net/mod/59255/") == 59255);
    CHECK(mu::ParseModWorkshopId("https://modworkshop.net/mod/59255?tab=description") == 59255);
    CHECK_FALSE(mu::ParseModWorkshopId("https://nexusmods.com/x").has_value());
    CHECK_FALSE(mu::ParseModWorkshopId("").has_value());
    CHECK_FALSE(mu::ParseModWorkshopId("https://evil.com/modworkshop.net/mod/1").has_value());
}

TEST_CASE("reads_full_uplugin") {
    // A made-up .uplugin laid out like a real PDML mod's.
    const fs::path dir = fs::temp_directory_path() / "mu_full_uplugin" / "SampleMod";
    fs::remove_all(dir.parent_path());
    fs::create_directories(dir);
    std::ofstream(dir / "SampleMod.uplugin") << R"({
	"FileVersion": 3,
	"Version": 1,
	"VersionName": "EA_0.1.7",
	"FriendlyName": "Sample Mod",
	"Description": "A sample mod.",
	"Category": "Other",
	"CreatedBy": "Someone",
	"CanContainContent": true,
	"Plugins": [],
	"ModPageURL": "https://modworkshop.net/mod/59255",
	"SemVersion": "EA_0.1.7"
})";
    auto m = mu::ReadUplugin(dir / "SampleMod.uplugin");
    REQUIRE(m);
    CHECK(m->upluginName == "SampleMod");
    CHECK(m->folder == "SampleMod");
    CHECK(m->displayName == "Sample Mod");
    CHECK(m->version == "EA_0.1.7");
    CHECK(m->mwsId == 59255);
    fs::remove_all(dir.parent_path());
}

TEST_CASE("no_mod_page_url") {
    auto m = mu::ReadUplugin(Data("NoLink.uplugin"));
    REQUIRE(m);
    CHECK(m->displayName == "No Link Mod");
    CHECK_FALSE(m->mwsId.has_value());
}

TEST_CASE("semversion_fallback_and_query_url") {
    auto m = mu::ReadUplugin(Data("QueryUrl.uplugin"));
    REQUIRE(m);
    CHECK(m->version == "2.3.4");
    CHECK(m->displayName == "QueryUrl");
    CHECK(m->mwsId == 12345);
}

TEST_CASE("bom_tolerated") {
    auto m = mu::ReadUplugin(Data("Bom.uplugin"));
    REQUIRE(m);
    CHECK(m->version == "v1.2");
    CHECK(m->mwsId == 777);
}

TEST_CASE("scan_skips_pdml_and_non_mod_dirs") {
    fs::path root = fs::temp_directory_path() / "mu_scan_test";
    fs::remove_all(root);
    fs::create_directories(root / "PDML");
    fs::create_directories(root / "A");
    fs::create_directories(root / "Empty");
    std::ofstream(root / "PDML" / "PDML.uplugin") << "{}";
    std::ofstream(root / "A" / "A.uplugin") << R"({"VersionName":"1.0"})";
    auto mods = mu::ScanMods(root);
    REQUIRE(mods.size() == 1);
    CHECK(mods[0].folder == "A");
    fs::remove_all(root);
}

TEST_CASE("scan_applies_links_file") {
    fs::path root = fs::temp_directory_path() / "mu_links_test";
    fs::remove_all(root);
    fs::create_directories(root / "ModUpdater");
    fs::create_directories(root / "Moolah");
    fs::create_directories(root / "Linked");
    fs::create_directories(root / "Other");
    std::ofstream(root / "Moolah" / "Moolah.uplugin") << R"({"VersionName":"1.0.0"})";
    std::ofstream(root / "Linked" / "Linked.uplugin") << R"({"ModPageURL":"https://modworkshop.net/mod/1"})";
    std::ofstream(root / "Other" / "Other.uplugin") << R"({})";
    std::ofstream(root / "ModUpdater" / "ModLinks.txt") << "\xEF\xBB\xBF# my links\r\n"
                                                           "  moolah =  https://modworkshop.net/mod/47754  \r\n"
                                                           "Linked = https://modworkshop.net/mod/2\n"
                                                           "Other = https://www.nexusmods.com/payday3/mods/52\n"
                                                           "no equals sign here\n";
    auto mods = mu::ScanMods(root);
    auto find = [&](const char* f) {
        for (auto& m : mods) if (m.folder == f) return m;
        FAIL("missing " << f);
        return mu::ModInfo{};
    };
    CHECK(find("Moolah").mwsId == 47754);
    CHECK(find("Moolah").modPageUrl == "https://modworkshop.net/mod/47754");
    CHECK(find("Linked").mwsId == 2);           // the links file wins over the mod's own link
    CHECK_FALSE(find("Other").mwsId.has_value());  // not a ModWorkshop link: ignored
    fs::remove_all(root);
}

TEST_CASE("append_mod_link_adds_line_once") {
    fs::path root = fs::temp_directory_path() / "mu_append_link";
    fs::remove_all(root);
    fs::create_directories(root / "NewMod");
    std::ofstream(root / "NewMod" / "NewMod.uplugin") << R"({})";
    const fs::path links = root / "ModUpdater" / "ModLinks.txt";
    CHECK(mu::AppendModLink(links, "NewMod", "https://modworkshop.net/mod/48329"));
    CHECK_FALSE(mu::AppendModLink(links, "newmod", "https://modworkshop.net/mod/1"));
    auto mods = mu::ScanMods(root);
    REQUIRE(mods.size() == 1);
    CHECK(mods[0].mwsId == 48329);
    fs::remove_all(root);
}

TEST_CASE("append_mod_link_keeps_existing_lines") {
    fs::path root = fs::temp_directory_path() / "mu_append_keep";
    fs::remove_all(root);
    fs::create_directories(root);
    const fs::path links = root / "ModLinks.txt";
    const std::string before = "\xEF\xBB\xBF# mine\r\nMoolah = https://modworkshop.net/mod/47754";  // no final newline
    std::ofstream(links, std::ios::binary) << before;
    CHECK(mu::AppendModLink(links, "Other", "https://modworkshop.net/mod/5"));
    std::ifstream in(links, std::ios::binary);
    std::string after((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(after == before + "\r\nOther = https://modworkshop.net/mod/5\r\n");
    in.close();
    fs::remove_all(root);
}

TEST_CASE("append_mod_link_creates_file_with_header") {
    fs::path root = fs::temp_directory_path() / "mu_append_new";
    fs::remove_all(root);
    const fs::path links = root / "ModUpdater" / "ModLinks.txt";
    CHECK(mu::AppendModLink(links, "A", "https://modworkshop.net/mod/9"));
    std::ifstream in(links, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text == "# Folder = ModWorkshop page\r\nA = https://modworkshop.net/mod/9\r\n");
    in.close();
    fs::remove_all(root);
}
