#include <doctest/doctest.h>
#include <mu/mws.h>

#include <fstream>
#include <sstream>

static std::string ReadData(const char* f) {
    std::ifstream in(std::filesystem::path(MU_TEST_DATA) / "mws" / f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static mu::MwsFile File(int64_t id, std::string name, std::string type, std::string created) {
    mu::MwsFile f;
    f.id = id; f.name = std::move(name); f.type = std::move(type); f.createdAt = std::move(created);
    f.version = "1.0"; f.downloadUrl = "https://storage.modworkshop.net/x.zip";
    return f;
}

static mu::ModInfo Mod(std::string folder) {
    mu::ModInfo m;
    m.folder = folder; m.upluginName = folder; m.displayName = folder;
    return m;
}

TEST_CASE("parses_real_files_response") {
    auto files = mu::ParseFilesResponse(ReadData("files_59255.json"));
    REQUIRE(files);
    REQUIRE(!files->empty());
    CHECK((*files)[0].name == "PDML");
    CHECK((*files)[0].version == "0.1.7");
    CHECK((*files)[0].type == "zip");
    CHECK((*files)[0].downloadUrl.rfind("https://storage.modworkshop.net/", 0) == 0);
    CHECK(mu::ParseModVersion(ReadData("mod_59255.json")) == std::optional<std::string>("0.1.7"));
}

TEST_CASE("selects_newest_matching_name") {
    auto files = mu::ParseFilesResponse(ReadData("files_59255.json"));
    REQUIRE(files);
    auto s = mu::SelectFile(*files, Mod("PDML"));
    REQUIRE(s.outcome == mu::SelectOutcome::Selected);
    CHECK(s.file->id == 107010);
}

TEST_CASE("single_file_page_selected_regardless_of_name") {
    auto s = mu::SelectFile({File(1, "Totally Different", "zip", "2026-01-01")}, Mod("A"));
    REQUIRE(s.outcome == mu::SelectOutcome::Selected);
    CHECK(s.file->id == 1);
}

TEST_CASE("no_match_multiple_files_cannot_auto_update") {
    auto s = mu::SelectFile({File(1, "X", "zip", "2026-01-01"), File(2, "Y", "zip", "2026-01-02")}, Mod("A"));
    CHECK(s.outcome == mu::SelectOutcome::CannotAutoUpdate);
    CHECK(!s.reason.empty());
}

TEST_CASE("non_zip_cannot_auto_update") {
    auto s = mu::SelectFile({File(1, "A", "7z", "2026-01-01")}, Mod("A"));
    CHECK(s.outcome == mu::SelectOutcome::CannotAutoUpdate);
    CHECK(s.reason.find("7z") != std::string::npos);
}

static mu::MwsFile Labelled(int64_t id, std::string name, std::string type, std::string created, std::string label) {
    auto f = File(id, std::move(name), std::move(type), std::move(created));
    f.label = std::move(label);
    return f;
}

TEST_CASE("pak_labelled_file_is_never_chosen") {
    // Same name as the mod, newer, but labelled PAK: the PDML file is the one to install.
    auto s = mu::SelectFile({Labelled(1, "A", "zip", "2026-01-01", "PDML"), Labelled(2, "A", "zip", "2026-02-01", "PAK")},
                            Mod("A"));
    REQUIRE(s.outcome == mu::SelectOutcome::Selected);
    CHECK(s.file->id == 1);
}

TEST_CASE("pdml_label_chosen_when_no_name_matches") {
    auto s = mu::SelectFile(
        {Labelled(1, "Something", "zip", "2026-01-01", "Uncooked files"), Labelled(2, "Other", "zip", "2026-01-01", "pdml")},
        Mod("A"));
    REQUIRE(s.outcome == mu::SelectOutcome::Selected);
    CHECK(s.file->id == 2);
}

TEST_CASE("pak_type_file_is_left_out") {
    // Moolah-style page: the mod zip under another name, plus a legacy .pak.
    auto s = mu::SelectFile({File(1, "Mod v2", "zip", "2026-01-01"), File(2, "Mod.pak", "pak", "2026-02-01")}, Mod("A"));
    REQUIRE(s.outcome == mu::SelectOutcome::Selected);
    CHECK(s.file->id == 1);
}

TEST_CASE("only_pak_files_cannot_auto_update") {
    auto s = mu::SelectFile({Labelled(1, "A", "zip", "2026-01-01", "PAK")}, Mod("A"));
    CHECK(s.outcome == mu::SelectOutcome::CannotAutoUpdate);
    CHECK(s.reason.find("PAK") != std::string::npos);
}

TEST_CASE("parses_file_label") {
    auto files = mu::ParseFilesResponse(R"({"data":[{"id":1,"name":"A","label":"PDML","type":"zip"}]})");
    REQUIRE(files);
    CHECK((*files)[0].label == "PDML");
}

TEST_CASE("garbage_json_is_nullopt") {
    CHECK_FALSE(mu::ParseFilesResponse("<html>oops</html>").has_value());
    CHECK_FALSE(mu::ParseFilesResponse(R"({"nodata":1})").has_value());
    CHECK_FALSE(mu::ParseModVersion("nope").has_value());
}

TEST_CASE("parses_mod_changelog") {
    CHECK(mu::ParseModChangelog(ReadData("mod_47754.json")) == "2.0\nue5 fix\n1.1\nminor fixes\n1.0\nuploaded");
    CHECK(mu::ParseModChangelog(R"({"id":1,"changelog":null})") == "");  // the author wrote none
    CHECK(mu::ParseModChangelog(R"({"id":1})") == "");
    CHECK_FALSE(mu::ParseModChangelog("<html>"));
    CHECK_FALSE(mu::ParseModChangelog("[]"));
}

TEST_CASE("url_allowlist") {
    CHECK(mu::IsAllowedDownloadUrl("https://storage.modworkshop.net/mods/files/a.zip?filename=A.zip", ""));
    CHECK_FALSE(mu::IsAllowedDownloadUrl("https://evil.com/a.zip", ""));
    CHECK_FALSE(mu::IsAllowedDownloadUrl("https://storage.modworkshop.net.evil.com/a.zip", ""));
    CHECK_FALSE(mu::IsAllowedDownloadUrl("http://storage.modworkshop.net/a.zip", ""));
    CHECK_FALSE(mu::IsAllowedDownloadUrl("http://127.0.0.1:8765/x", ""));
    CHECK(mu::IsAllowedDownloadUrl("http://127.0.0.1:8765/x", "127.0.0.1:8765"));
}

TEST_CASE("parses_file_updated_at") {
    auto files = mu::ParseFilesResponse(
        R"({"data":[{"id":1,"name":"A","version":"","type":"zip","created_at":"2026-11-16T06:32:29.000000Z","updated_at":"2026-11-16T06:34:18.000000Z","download_url":"u","size":393238}]})");
    REQUIRE(files);
    CHECK((*files)[0].updatedAt == "2026-11-16T06:34:18.000000Z");
}

TEST_CASE("upload_label_names_the_upload_by_its_time") {
    mu::MwsFile f;
    f.updatedAt = "2026-11-16T06:34:18.000000Z";
    CHECK(mu::UploadLabel(f) == "upload 2026-11-16 06:34");
    f.updatedAt = "";
    CHECK(mu::UploadLabel(f).empty());
    f.updatedAt = "2026-11-16";  // too short to say when
    CHECK(mu::UploadLabel(f).empty());
}
