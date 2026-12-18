#include <doctest/doctest.h>
#include <mu/install.h>
#include <mu/installed.h>
#include <mu/ignore.h>
#include <mu/fileio.h>

#include <miniz.h>

#include <fstream>
#include <sstream>
#include <windows.h>

namespace fs = std::filesystem;

namespace {
struct TempDir {
    fs::path p;
    explicit TempDir(const char* name) : p(fs::temp_directory_path() / name) { fs::remove_all(p); fs::create_directories(p); }
    ~TempDir() { std::error_code ec; fs::remove_all(p, ec); }
};

void MakeZip(const fs::path& out, const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive z{};
    REQUIRE(mz_zip_writer_init_heap(&z, 0, 0));
    for (auto& [name, content] : entries)
        REQUIRE(mz_zip_writer_add_mem(&z, name.c_str(), content.data(), content.size(), MZ_DEFAULT_COMPRESSION));
    void* buf = nullptr;
    size_t size = 0;
    REQUIRE(mz_zip_writer_finalize_heap_archive(&z, &buf, &size));
    std::ofstream(out, std::ios::binary).write(static_cast<const char*>(buf), static_cast<std::streamsize>(size));
    mz_zip_writer_end(&z);
}

std::string Read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void Write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

mu::ModInfo Mod(const char* name) {
    mu::ModInfo m;
    m.folder = name; m.upluginName = name; m.displayName = name;
    return m;
}
}  // namespace

TEST_CASE("extract_finds_nested_uplugin_dir") {
    TempDir t("mu_ex1");
    MakeZip(t.p / "a.zip", {{"X/X/X.uplugin", "{\"VersionName\":\"2\"}"}, {"X/X/Content/Paks/Windows/X.pak", "PAK"}, {"X/readme.txt", "hi"}});
    auto r = mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X");
    REQUIRE_MESSAGE(r.ok, r.error);
    CHECK(Read(t.p / "staging/X/X.uplugin") == "{\"VersionName\":\"2\"}");
    CHECK(Read(t.p / "staging/X/Content/Paks/Windows/X.pak") == "PAK");
    CHECK_FALSE(fs::exists(t.p / "staging/X/readme.txt"));
    CHECK(fs::exists(t.p / "staging/X/.complete"));
}

TEST_CASE("extract_root_level_uplugin") {
    TempDir t("mu_ex2");
    MakeZip(t.p / "a.zip", {{"X.uplugin", "{}"}, {"Content/a.txt", "a"}});
    auto r = mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X");
    REQUIRE_MESSAGE(r.ok, r.error);
    CHECK(Read(t.p / "staging/X/Content/a.txt") == "a");
}

TEST_CASE("extract_rejects_zip_slip") {
    TempDir t("mu_ex3");
    MakeZip(t.p / "a.zip", {{"X/X.uplugin", "{}"}, {"X/../../evil.txt", "evil"}});
    auto r = mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(fs::exists(t.p / "evil.txt"));
    CHECK_FALSE(fs::exists(t.p / "staging/X/.complete"));
}

TEST_CASE("extract_rejects_name_mismatch") {
    TempDir t("mu_ex4");
    MakeZip(t.p / "a.zip", {{"Other/Other.uplugin", "{}"}});
    auto r = mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X");
    CHECK_FALSE(r.ok);
    CHECK_FALSE(fs::exists(t.p / "staging/X/.complete"));
}

TEST_CASE("extract_rejects_corrupt_zip") {
    TempDir t("mu_ex5");
    Write(t.p / "a.zip", "this is not a zip");
    CHECK_FALSE(mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X").ok);
}

TEST_CASE("install_replaces_and_backs_up") {
    TempDir t("mu_in1");
    Write(t.p / "Mods/X/X.uplugin", "old");
    Write(t.p / "data/staging/X/X.uplugin", "new");
    Write(t.p / "data/staging/X/.complete", "");
    auto r = mu::InstallStaged(t.p / "Mods", t.p / "data");
    REQUIRE(r.size() == 1);
    CHECK_MESSAGE(r[0].ok, r[0].error);
    CHECK(Read(t.p / "Mods/X/X.uplugin") == "new");
    CHECK_FALSE(fs::exists(t.p / "Mods/X/.complete"));
    CHECK(Read(t.p / "data/backup/X/X.uplugin") == "old");
    CHECK_FALSE(fs::exists(t.p / "data/staging/X"));
    for (auto& e : fs::directory_iterator(t.p / "Mods")) CHECK(e.path().filename() == "X");
}

TEST_CASE("install_keeps_only_last_backup") {
    TempDir t("mu_in2");
    Write(t.p / "Mods/X/X.uplugin", "v2");
    Write(t.p / "data/backup/X/X.uplugin", "v1");
    Write(t.p / "data/backup/X/only_in_v1.txt", "x");
    Write(t.p / "data/staging/X/X.uplugin", "v3");
    Write(t.p / "data/staging/X/.complete", "");
    mu::InstallStaged(t.p / "Mods", t.p / "data");
    CHECK(Read(t.p / "data/backup/X/X.uplugin") == "v2");
    CHECK_FALSE(fs::exists(t.p / "data/backup/X/only_in_v1.txt"));
}

TEST_CASE("install_rollback_on_failure") {
    TempDir t("mu_in3");
    Write(t.p / "Mods/X/X.uplugin", "old");
    Write(t.p / "data/staging/X/X.uplugin", "new");
    Write(t.p / "data/staging/X/.complete", "");
    // Hold a file open without delete sharing so the mod folder cannot be moved, like a running game.
    HANDLE h = CreateFileW((t.p / "Mods/X/X.uplugin").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    auto r = mu::InstallStaged(t.p / "Mods", t.p / "data");
    CloseHandle(h);
    REQUIRE(r.size() == 1);
    CHECK_FALSE(r[0].ok);
    CHECK(Read(t.p / "Mods/X/X.uplugin") == "old");
    CHECK(fs::exists(t.p / "data/staging/X/.complete"));  // kept for retry next launch
    for (auto& e : fs::directory_iterator(t.p / "Mods")) CHECK(e.path().filename() == "X");
}

TEST_CASE("install_skips_incomplete_staging") {
    TempDir t("mu_in4");
    Write(t.p / "Mods/X/X.uplugin", "old");
    Write(t.p / "data/staging/X/X.uplugin", "partial");
    auto r = mu::InstallStaged(t.p / "Mods", t.p / "data");
    CHECK(r.empty());
    CHECK(Read(t.p / "Mods/X/X.uplugin") == "old");
    CHECK_FALSE(fs::exists(t.p / "data/staging/X"));
}

TEST_CASE("install_new_mod_without_existing_folder") {
    TempDir t("mu_in5");
    fs::create_directories(t.p / "Mods");
    Write(t.p / "data/staging/X/X.uplugin", "new");
    Write(t.p / "data/staging/X/.complete", "");
    auto r = mu::InstallStaged(t.p / "Mods", t.p / "data");
    REQUIRE(r.size() == 1);
    CHECK(r[0].ok);
    CHECK(Read(t.p / "Mods/X/X.uplugin") == "new");
}

TEST_CASE("install_recovers_interrupted_swap") {
    TempDir t("mu_in6");
    // Crash happened after moving the old folder aside but before the new one was moved in.
    Write(t.p / "Mods/.mu-old-X/X.uplugin", "old");
    Write(t.p / "Mods/.mu-new-X/X.uplugin", "half");
    fs::create_directories(t.p / "data");
    mu::InstallStaged(t.p / "Mods", t.p / "data");
    CHECK(Read(t.p / "Mods/X/X.uplugin") == "old");
    CHECK_FALSE(fs::exists(t.p / "Mods/.mu-old-X"));
    CHECK_FALSE(fs::exists(t.p / "Mods/.mu-new-X"));
}

TEST_CASE("extract_real_crimefactory_zip") {
    // A zip exactly as CrimeFactory's Forge writes it: plugin files at the archive root, paks for Windows and WinGDK.
    TempDir t("mu_ex_real");
    auto r = mu::ExtractModArchive(fs::path(MU_TEST_DATA) / "zips" / "ModUpdaterSpike_forged.zip", Mod("ModUpdaterSpike"),
                                   t.p / "staging" / "ModUpdaterSpike");
    REQUIRE_MESSAGE(r.ok, r.error);
    const auto dir = t.p / "staging" / "ModUpdaterSpike";
    CHECK(fs::exists(dir / "ModUpdaterSpike.uplugin"));
    CHECK(fs::file_size(dir / "Content/Paks/Windows/ModUpdaterSpike_P.ucas") == 5424);
    CHECK(fs::file_size(dir / "Content/Paks/WinGDK/ModUpdaterSpike_P.utoc") == 732);
    CHECK(fs::exists(dir / ".complete"));
}

#include <mu/installed.h>

TEST_CASE("install_records_installed_version") {
    // FireTypes 1.3 on ModWorkshop ships a .uplugin that still says 1.1.2.
    TempDir t("mu_in6");
    Write(t.p / "Mods/X/X.uplugin", R"({"VersionName":"1.1.2"})");
    Write(t.p / "data/staging/X/X.uplugin", R"({"VersionName":"1.1.2"})");
    mu::WriteStagedVersion(t.p / "data/staging/X", "1.3");
    Write(t.p / "data/staging/X/.complete", "");
    auto r = mu::InstallStaged(t.p / "Mods", t.p / "data");
    REQUIRE(r.size() == 1);
    CHECK_MESSAGE(r[0].ok, r[0].error);
    CHECK_FALSE(fs::exists(t.p / "Mods/X/.version"));
    auto rec = mu::InstalledVersions::Load(t.p / "data/installed.json");
    REQUIRE(rec.entries.count("X") == 1);
    CHECK(rec.entries.at("X").version == "1.3");
    CHECK(rec.entries.at("X").upluginVersion == "1.1.2");
}

TEST_CASE("install_without_staged_version_records_nothing") {
    TempDir t("mu_in7");
    Write(t.p / "data/staging/X/X.uplugin", R"({"VersionName":"2.0"})");
    Write(t.p / "data/staging/X/.complete", "");
    REQUIRE(mu::InstallStaged(t.p / "Mods", t.p / "data").size() == 1);
    CHECK(mu::InstalledVersions::Load(t.p / "data/installed.json").entries.empty());
}

TEST_CASE("apply_installed_versions") {
    mu::InstalledVersions rec;
    rec.entries["X"] = {"1.3", "1.1.2"};
    rec.entries["Y"] = {"2.0", "1.0"};
    std::vector<mu::ModInfo> mods(3);
    mods[0].folder = "X"; mods[0].version = "1.1.2";  // untouched since we installed it: trust the record
    mods[1].folder = "Y"; mods[1].version = "1.5";    // changed by hand since: trust the .uplugin
    mods[2].folder = "Z"; mods[2].version = "4.0";    // no record
    mu::ApplyInstalledVersions(mods, rec);
    CHECK(mods[0].version == "1.3");
    CHECK(mods[1].version == "1.5");
    CHECK(mods[2].version == "4.0");
}

TEST_CASE("installed_versions_save_load_roundtrip") {
    TempDir t("mu_in8");
    mu::InstalledVersions rec;
    rec.entries["X"] = {"1.3", "1.1.2"};
    rec.Save(t.p / "sub/installed.json");
    auto back = mu::InstalledVersions::Load(t.p / "sub/installed.json");
    CHECK(back.entries.at("X").version == "1.3");
    CHECK(back.entries.at("X").upluginVersion == "1.1.2");
    CHECK(mu::InstalledVersions::Load(t.p / "missing.json").entries.empty());
}

TEST_CASE("mod_contents_match_when_every_file_is_identical") {
    TempDir t("mu_cmp1");
    Write(t.p / "new/A.uplugin", "U");
    Write(t.p / "new/Content/Paks/a.pak", "PAK");
    Write(t.p / "new/.complete", "");  // staging markers are not mod files
    Write(t.p / "old/A.uplugin", "U");
    Write(t.p / "old/Content/Paks/a.pak", "PAK");
    Write(t.p / "old/Saved/config.ini", "user settings");  // files only the installed copy has don't count
    CHECK(mu::ModContentMatches(t.p / "new", t.p / "old"));
}

TEST_CASE("mod_contents_differ_on_changed_or_missing_file") {
    TempDir t("mu_cmp2");
    Write(t.p / "new/A.uplugin", "U");
    Write(t.p / "new/Content/Paks/a.pak", "PAK2");
    Write(t.p / "old/A.uplugin", "U");
    Write(t.p / "old/Content/Paks/a.pak", "PAK");
    CHECK_FALSE(mu::ModContentMatches(t.p / "new", t.p / "old"));
    Write(t.p / "old/Content/Paks/a.pak", "PAK2");
    CHECK(mu::ModContentMatches(t.p / "new", t.p / "old"));
    Write(t.p / "new/Content/Paks/b.pak", "B");  // new file the installed copy lacks
    CHECK_FALSE(mu::ModContentMatches(t.p / "new", t.p / "old"));
    CHECK_FALSE(mu::ModContentMatches(t.p / "new", t.p / "missing"));
}

TEST_CASE("mod_fingerprint_changes_when_the_mods_own_files_change") {
    TempDir t("mu_fp1");
    Write(t.p / "A/A.uplugin", "U");
    Write(t.p / "A/Content/a.pak", "PAK");
    Write(t.p / "A/.complete", "");
    const auto files = mu::ModFiles(t.p / "A");
    CHECK(files == std::vector<std::string>{"A.uplugin", "Content/a.pak"});  // markers are not mod files
    const auto fp = mu::ModFingerprint(t.p / "A", files);
    CHECK_FALSE(fp.empty());
    CHECK(mu::ModFingerprint(t.p / "A", files) == fp);  // stable while nothing changes
    Write(t.p / "A/Saved/log.txt", "the mod writes logs");  // not one of the mod's files: no change
    CHECK(mu::ModFingerprint(t.p / "A", files) == fp);
    Write(t.p / "A/Content/a.pak", "PAK2");
    CHECK(mu::ModFingerprint(t.p / "A", files) != fp);
    const auto fp2 = mu::ModFingerprint(t.p / "A", files);
    fs::remove(t.p / "A/Content/a.pak");
    CHECK(mu::ModFingerprint(t.p / "A", files) != fp2);
}

TEST_CASE("differing_uploads_save_load_roundtrip") {
    TempDir t("mu_diff1");
    mu::DifferingUploads d;
    d.entries["A"] = {"upload 2026-11-16 06:34", "fp1", {"A.uplugin"}};
    d.Save(t.p / "differs.json");
    auto back = mu::DifferingUploads::Load(t.p / "differs.json");
    REQUIRE(back.entries.count("A") == 1);
    CHECK(back.entries["A"].upload == "upload 2026-11-16 06:34");
    CHECK(back.entries["A"].fingerprint == "fp1");
    CHECK(back.entries["A"].files == std::vector<std::string>{"A.uplugin"});
    CHECK(mu::DifferingUploads::Load(t.p / "missing.json").entries.empty());
}

TEST_CASE("install_records_fingerprint_of_installed_files") {
    TempDir t("mu_in9");
    Write(t.p / "Mods/X/X.uplugin", R"({"VersionName":"1.0"})");  // the older copy being replaced
    Write(t.p / "data/staging/X/X.uplugin", R"({"VersionName":"1.0"})");
    Write(t.p / "data/staging/X/Content/x.pak", "PAK");
    Write(t.p / "data/staging/X/.version", "1.1");
    Write(t.p / "data/staging/X/.complete", "");
    REQUIRE(mu::InstallStaged(t.p / "Mods", t.p / "data").size() == 1);
    auto rec = mu::InstalledVersions::Load(t.p / "data/installed.json");
    REQUIRE(rec.entries.count("X") == 1);
    CHECK(rec.entries["X"].files == std::vector<std::string>{"Content/x.pak", "X.uplugin"});
    CHECK(rec.entries["X"].fingerprint == mu::ModFingerprint(t.p / "Mods/X", rec.entries["X"].files));
}

TEST_CASE("apply_installed_versions_flags_files_changed_by_hand") {
    TempDir t("mu_in10");
    Write(t.p / "Mods/X/Content/x.pak", "PAK");
    mu::InstalledVersions rec;
    rec.entries["X"] = {"1.3", "1.1.2", {"Content/x.pak"}, mu::ModFingerprint(t.p / "Mods/X", {"Content/x.pak"})};
    std::vector<mu::ModInfo> mods(1);
    mods[0].folder = "X"; mods[0].version = "1.1.2";
    mu::ApplyInstalledVersions(mods, rec, t.p / "Mods");
    CHECK(mods[0].version == "1.3");
    CHECK_FALSE(mods[0].changedByHand);
    Write(t.p / "Mods/X/Content/x.pak", "PAK 1.4");  // the player installs a newer upload by hand; .uplugin unchanged
    mods[0].version = "1.1.2";
    mu::ApplyInstalledVersions(mods, rec, t.p / "Mods");
    CHECK(mods[0].changedByHand);
}

TEST_CASE("extract_writes_the_version_with_the_staged_files") {
    // The version marker must exist whenever .complete does: a staged update must never look ready without it.
    TempDir t("mu_ex9");
    MakeZip(t.p / "a.zip", {{"X/X.uplugin", "{}"}});
    auto r = mu::ExtractModArchive(t.p / "a.zip", Mod("X"), t.p / "staging" / "X", "1.4");
    REQUIRE_MESSAGE(r.ok, r.error);
    CHECK(Read(t.p / "staging/X/.version") == "1.4");
    CHECK(fs::exists(t.p / "staging/X/.complete"));
}

TEST_CASE("write_file_atomic_replaces_whole_file") {
    TempDir t("mu_atomic1");
    REQUIRE(mu::WriteFileAtomic(t.p / "sub/a.json", "first version, longer"));
    REQUIRE(mu::WriteFileAtomic(t.p / "sub/a.json", "second"));
    CHECK(Read(t.p / "sub/a.json") == "second");
    int files = 0;
    for (auto& e : fs::directory_iterator(t.p / "sub")) { (void)e; ++files; }
    CHECK(files == 1);  // no temp file left behind
}

TEST_CASE("record_files_are_written_atomically") {
    // Saves go through a temp file; a leftover temp from a killed write must not break loading.
    TempDir t("mu_atomic2");
    mu::IgnoreList ig;
    ig.folderToVersion["A"] = "1.0";
    ig.Save(t.p / "ignore.json");
    Write(t.p / "ignore.json.tmp", "{ half writ");
    CHECK(mu::IgnoreList::Load(t.p / "ignore.json").folderToVersion.at("A") == "1.0");
}

TEST_CASE("install_staged_drops_leftover_temp_folders") {
    TempDir t("mu_install_temp");
    fs::create_directories(t.p / "Mods");
    Write(t.p / "data/staging/.crash-X/X.uplugin", "{}");
    Write(t.p / "data/staging/.crash-X/.complete", "1");
    auto results = mu::InstallStaged(t.p / "Mods", t.p / "data");
    CHECK(results.empty());
    CHECK_FALSE(fs::exists(t.p / "Mods/.crash-X"));
    CHECK_FALSE(fs::exists(t.p / "data/staging/.crash-X"));
}

// ---------------------------------------------------------------- new mods from the in-game browser
TEST_CASE("new_mod_extract_stages_folder") {
    TempDir t("mu_newmod_stage");
    MakeZip(t.p / "n.zip", {{"NewMod/NewMod.uplugin", "{}"}, {"NewMod/Content/Paks/Windows/NewMod_P.pak", "PAK"},
                            {"readme.txt", "hi"}});
    auto r = mu::ExtractNewModArchive(t.p / "n.zip", t.p / "data/staging", t.p / "Mods", t.p / "DisabledMods", "2.0");
    REQUIRE(r.ok);
    CHECK(r.folder == "NewMod");
    CHECK(fs::exists(t.p / "data/staging/NewMod/.complete"));
    CHECK(fs::exists(t.p / "data/staging/NewMod/NewMod.uplugin"));
    CHECK(fs::exists(t.p / "data/staging/NewMod/Content/Paks/Windows/NewMod_P.pak"));
    CHECK_FALSE(fs::exists(t.p / "data/staging/NewMod/readme.txt"));
}

TEST_CASE("new_mod_extract_refuses_existing_folder") {
    TempDir t("mu_newmod_exists");
    MakeZip(t.p / "n.zip", {{"NewMod/NewMod.uplugin", "{}"}});
    const char* kExists = "You already have a folder with this name";
    for (const char* where : {"Mods/NewMod", "DisabledMods/newmod", "data/staging/NewMod"}) {
        fs::remove_all(t.p / "Mods");
        fs::remove_all(t.p / "DisabledMods");
        fs::remove_all(t.p / "data");
        fs::create_directories(t.p / where);
        auto r = mu::ExtractNewModArchive(t.p / "n.zip", t.p / "data/staging", t.p / "Mods", t.p / "DisabledMods", "1");
        CHECK_FALSE(r.ok);
        CHECK(r.error == kExists);
        CHECK_FALSE(fs::exists(t.p / "data/staging/NewMod/.complete"));
    }
}

TEST_CASE("new_mod_folder_name_tricks_are_refused") {
    TempDir t("mu_newmod_tricks");
    fs::create_directories(t.p / "Mods/Foo");
    fs::create_directories(t.p / "data/staging/Foo");  // a queued update for Foo
    std::ofstream(t.p / "data/staging/Foo/.complete").put('1');
    for (const char* entry : {"Foo./Foo..uplugin", "Foo /Foo .uplugin", "X/..uplugin"}) {
        CAPTURE(entry);
        MakeZip(t.p / "n.zip", {{entry, "{}"}});
        auto r = mu::ExtractNewModArchive(t.p / "n.zip", t.p / "data/staging", t.p / "Mods", t.p / "DisabledMods", "1");
        CHECK_FALSE(r.ok);
        CHECK(fs::exists(t.p / "data/staging/Foo/.complete"));
    }
}

TEST_CASE("new_mod_folder_check_ignores_non_ascii_case") {
    TempDir t("mu_newmod_unicase");
    fs::create_directories(t.p / fs::path(u8"Mods/Ärger"));
    MakeZip(t.p / "n.zip", {{"\xc3\xa4rger/\xc3\xa4rger.uplugin", "{}"}});  // "ärger"
    auto r = mu::ExtractNewModArchive(t.p / "n.zip", t.p / "data/staging", t.p / "Mods", t.p / "DisabledMods", "1");
    CHECK_FALSE(r.ok);
    CHECK(r.error == "You already have a folder with this name");
}

TEST_CASE("new_mod_then_install_staged_installs_it") {
    TempDir t("mu_newmod_install");
    fs::create_directories(t.p / "Mods");
    MakeZip(t.p / "n.zip", {{"NewMod/NewMod.uplugin", "{\"VersionName\":\"2.0\"}"}, {"NewMod/Content/a.pak", "A"}});
    REQUIRE(mu::ExtractNewModArchive(t.p / "n.zip", t.p / "data/staging", t.p / "Mods", t.p / "DisabledMods", "2.0").ok);
    auto results = mu::InstallStaged(t.p / "Mods", t.p / "data");
    REQUIRE(results.size() == 1);
    CHECK(results[0].ok);
    CHECK(fs::exists(t.p / "Mods/NewMod/NewMod.uplugin"));
    CHECK(Read(t.p / "data/installed.json").find("\"2.0\"") != std::string::npos);
}
