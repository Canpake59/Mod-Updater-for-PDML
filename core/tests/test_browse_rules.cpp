#include <doctest/doctest.h>
#include <mu/browse_rules.h>

#include <miniz.h>

#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {
std::string ReadMws(const char* f) {
    std::ifstream in(fs::path(MU_TEST_DATA) / "mws" / f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

mu::MwsModDetails Details(const char* f) {
    auto d = mu::ParseModDetails(ReadMws(f));
    REQUIRE(d);
    return *d;
}

mu::MwsFile Zip(int64_t id, std::string name, std::string label = "") {
    mu::MwsFile f;
    f.id = id; f.name = std::move(name); f.type = "zip"; f.label = std::move(label); f.version = "1.0";
    f.createdAt = "2026-01-0" + std::to_string(id % 9 + 1) + "T00:00:00.000000Z";
    f.downloadUrl = "https://storage.modworkshop.net/mods/files/" + std::to_string(id) + ".zip";
    return f;
}

void MakeZip(const fs::path& out, const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
    for (const auto& [name, content] : entries)
        REQUIRE(mz_zip_writer_add_mem(&z, name.c_str(), content.data(), content.size(), MZ_DEFAULT_LEVEL));
    void* buf = nullptr;
    size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
    std::ofstream(out, std::ios::binary).write(static_cast<const char*>(buf), static_cast<std::streamsize>(size));
    mz_free(buf);
    mz_zip_writer_end(&z);
}

struct TempDir {
    fs::path p;
    explicit TempDir(const char* name) : p(fs::temp_directory_path() / name) { fs::remove_all(p); fs::create_directories(p); }
    ~TempDir() { std::error_code ec; fs::remove_all(p, ec); }
};

mu::ModInfo Installed(std::string folder, std::string uplugin = "", std::string display = "", std::optional<int> id = {}) {
    mu::ModInfo m;
    m.folder = folder;
    m.upluginName = uplugin.empty() ? folder : uplugin;
    m.displayName = display.empty() ? m.upluginName : display;
    m.mwsId = id;
    return m;
}
}  // namespace

TEST_CASE("opt_out_cannot_install") {
    auto c = mu::ChooseFromDetails(Details("mod_optout.json"));
    CHECK(!c.file);
    CHECK(!c.needsFilesList);
    CHECK(c.reason == "Author asks to download from the site");
}

TEST_CASE("rar_primary_cannot_install") {
    auto c = mu::ChooseFromDetails(Details("mod_rar.json"));
    CHECK(!c.file);
    CHECK(c.reason == "rar archive");
    auto d = Details("mod_rar.json");
    d.primary->type = "7z";
    CHECK(mu::ChooseFromDetails(d).reason == "7z archive");
}

TEST_CASE("zip_primary_is_chosen") {
    auto d = Details("mod_47754.json");
    auto c = mu::ChooseFromDetails(d);
    REQUIRE(c.file);
    CHECK(c.file->id == d.primary->id);
    CHECK(c.reason.empty());
    CHECK(!c.needsFilesList);
}

TEST_CASE("pak_labelled_primary_needs_files_list") {
    auto d = Details("mod_47754.json");
    d.primary->label = "PAK";
    auto c = mu::ChooseFromDetails(d);
    CHECK(!c.file);
    CHECK(c.needsFilesList);
    CHECK(c.reason.empty());
}

TEST_CASE("files_list_picks_pdml_label") {
    auto d = Details("mod_47754.json");
    auto c = mu::ChooseFromFiles(d, {Zip(1, "Something PAK", "PAK"), Zip(2, "Something", "PDML")});
    REQUIRE(c.file);
    CHECK(c.file->id == 2);
    auto several = mu::ChooseFromFiles(d, {Zip(3, "Alpha"), Zip(4, "Beta")});
    CHECK(!several.file);
    CHECK(several.reason == "Several files; pick one on the site");
    auto onlyPak = mu::ChooseFromFiles(d, {Zip(5, "Pak", "PAK")});
    CHECK(onlyPak.reason == "Only PAK files on the mod page; no PDML version to install");
}

TEST_CASE("no_download_cannot_install") {
    auto d = Details("mod_47754.json");
    d.primary.reset();
    auto c = mu::ChooseFromDetails(d);
    CHECK(c.needsFilesList);
    auto none = mu::ChooseFromFiles(d, {});
    CHECK(!none.file);
    CHECK(none.reason == "No download on the mod page");
}

TEST_CASE("offsite_dependency_cannot_install") {
    auto d = Details("mod_47754.json");
    auto dep = d.deps.at(0);
    CHECK(mu::ChooseForDependency(dep).file);
    dep.offsite = true;
    auto c = mu::ChooseForDependency(dep);
    CHECK(!c.file);
    CHECK(!c.reason.empty());
    auto optout = d.deps.at(0);
    optout.disableModManagers = true;
    CHECK(mu::ChooseForDependency(optout).reason == "Author asks to download from the site");
}

TEST_CASE("program_files_detected") {
    TempDir t("mu_browse_rules_prog");
    MakeZip(t.p / "ok.zip", {{"NewMod/NewMod.uplugin", "{}"}, {"NewMod/Content/Paks/Windows/NewMod_P.pak", "PAK"}});
    MakeZip(t.p / "dll.zip", {{"NewMod/NewMod.uplugin", "{}"}, {"NewMod/Binaries/Win64/x.DLL", "MZ"}});
    MakeZip(t.p / "lua.zip", {{"NewMod/NewMod.uplugin", "{}"}, {"NewMod/Scripts/main.lua", "print()"}});
    CHECK(!mu::ArchiveProblem(t.p / "ok.zip"));
    CHECK(mu::ArchiveProblem(t.p / "dll.zip") == std::optional<std::string>("Contains program files"));
    CHECK(mu::ArchiveProblem(t.p / "lua.zip") == std::optional<std::string>("Contains program files"));
}

TEST_CASE("windows_name_tricks_are_unsafe") {
    // Windows drops a trailing dot or space when writing, so "hook.dll." would land as hook.dll.
    TempDir t("mu_browse_rules_tricks");
    const std::vector<std::string> bad = {"NewMod/Binaries/hook.dll.", "NewMod/Binaries/hook.dll ", "NewMod/Sub./x.pak",
                                          "NewMod/CON.txt", "NewMod/nul", "NewMod/a?b.pak", "NewMod/a\x01b.pak"};
    for (const auto& name : bad) {
        MakeZip(t.p / "z.zip", {{"NewMod/NewMod.uplugin", "{}"}, {name, "MZ"}});
        CAPTURE(name);
        CHECK(mu::ArchiveProblem(t.p / "z.zip") == std::optional<std::string>("Archive contains an unsafe path"));
    }
    MakeZip(t.p / "ok.zip", {{"NewMod/NewMod.uplugin", "{}"}, {"NewMod/Content/con_sole.pak", "PAK"}});
    CHECK(!mu::ArchiveProblem(t.p / "ok.zip"));
}

TEST_CASE("two_mods_in_zip_is_a_problem") {
    TempDir t("mu_browse_rules_two");
    MakeZip(t.p / "two.zip", {{"A/A.uplugin", "{}"}, {"B/B.uplugin", "{}"}});
    MakeZip(t.p / "none.zip", {{"readme.txt", "hi"}});
    std::ofstream(t.p / "bad.zip") << "not a zip";
    CHECK(mu::ArchiveProblem(t.p / "two.zip"));
    CHECK(mu::ArchiveProblem(t.p / "none.zip") == std::optional<std::string>("Not a PDML mod (no .uplugin in the download)"));
    CHECK(mu::ArchiveProblem(t.p / "bad.zip"));
}

TEST_CASE("name_match_ignores_tag_and_separators") {
    std::vector<mu::ModInfo> mods{Installed("Custom_FOV"), Installed("SomeFolder", "NoFragBlinding")};
    CHECK(mu::MatchUnlinked(mods, "[PD3] Custom FOV", "") == std::optional<std::string>("Custom_FOV"));
    CHECK(mu::MatchUnlinked(mods, "Totally different", "No-Frag-Blinding.zip") ==
          std::optional<std::string>("SomeFolder"));
    CHECK(mu::NormalizeModName("[PD3] Custom FOV") == "customfov");
}

TEST_CASE("name_match_rejects_different_names") {
    std::vector<mu::ModInfo> mods{Installed("Moolah")};
    CHECK(!mu::MatchUnlinked(mods, "Moolah Plus", "MoolahPlus.zip"));
    CHECK(!mu::MatchUnlinked(mods, "", ""));
}

TEST_CASE("name_match_skips_linked_mods") {
    std::vector<mu::ModInfo> mods{Installed("Custom_FOV", "", "", 12345)};
    CHECK(!mu::MatchUnlinked(mods, "Custom FOV", ""));
}
