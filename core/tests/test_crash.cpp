#include <doctest/doctest.h>
#include <mu/crash.h>
#include <mu/ignore.h>
#include <mu/install.h>
#include <mu/installed.h>

#include <ctime>
#include <sstream>

#include <fstream>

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

// Shape of PAYDAY 3's CrashContext.runtime-xml (trimmed): ticks are .NET ticks, the message spans lines.
const char* kSightMessage =
    "LowLevelFatalError [File:D:\\jkws\\payday3\\Engine\\Source\\Runtime\\CoreUObject\\Private\\Serialization\\"
    "AsyncLoading2.cpp] [Line: 2065] \r\nObjectSerializationError: /SightReticle/UI/WBP_SightSizeControls "
    "(0x2313152AD56BF195) /SightReticle/UI/WBP_SightSizeControls (0x2313152AD56BF195) - WBP_InputActionButton_New_C "
    "/SightReticle/UI/WBP_SightSizeControls.WBP_SightSizeControls_C:WidgetTree.OverlaySizeReset: Bad export index "
    "42533389/42.\r\n";

void WriteCrash(const fs::path& crashes, const std::string& id, int64_t unixTime, const std::string& message) {
    const long long ticks = 621355968000000000LL + unixTime * 10000000LL + 5090000LL;
    Write(crashes / id / "CrashContext.runtime-xml",
          "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<FGenericCrashContext>\r\n\t<RuntimeProperties>\r\n"
          "\t\t<CrashGUID>" + id + "</CrashGUID>\r\n\t\t<ErrorMessage>" + message + "</ErrorMessage>\r\n"
          "\t\t<TimeOfCrash>" + std::to_string(ticks) + "</TimeOfCrash>\r\n\t</RuntimeProperties>\r\n"
          "</FGenericCrashContext>\r\n");
}

std::string Read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

mu::ModInfo Mod(const std::string& folder, const std::string& plugin) {
    mu::ModInfo m;
    m.folder = folder;
    m.upluginName = plugin;
    m.displayName = plugin;
    return m;
}
}  // namespace

TEST_CASE("read_crash_report_gets_time_and_message") {
    TempDir t("mu_crash1");
    WriteCrash(t.p, "UECC-Windows-A_0000", 1797368656, std::string(kSightMessage) + "&apos;x&apos; &lt;y&gt; &amp;");
    auto r = mu::ReadCrashReport(t.p / "UECC-Windows-A_0000");
    REQUIRE(r);
    CHECK(r->id == "UECC-Windows-A_0000");
    CHECK(r->time == 1797368656);
    CHECK(r->message.find("ObjectSerializationError: /SightReticle/UI/WBP_SightSizeControls") != std::string::npos);
    CHECK(r->message.find("'x' <y> &") != std::string::npos);
    CHECK_FALSE(mu::ReadCrashReport(t.p / "missing"));
}

TEST_CASE("crash_reports_after_skips_handled_ones") {
    TempDir t("mu_crash2");
    WriteCrash(t.p, "B", 2000, "b");
    WriteCrash(t.p, "A", 1000, "a");
    WriteCrash(t.p, "C", 3000, "c");
    auto all = mu::CrashReportsAfter(t.p, 0);
    REQUIRE(all.size() == 3);
    CHECK(all[0].id == "A");
    CHECK(all[2].id == "C");
    auto later = mu::CrashReportsAfter(t.p, 2000);
    REQUIRE(later.size() == 1);
    CHECK(later[0].id == "C");
    CHECK(mu::CrashReportsAfter(t.p / "none", 0).empty());
}

TEST_CASE("crash_asset_paths_lists_unreal_paths_only") {
    auto paths = mu::CrashAssetPaths(kSightMessage);
    REQUIRE_FALSE(paths.empty());
    CHECK(paths[0] == "/SightReticle/UI/WBP_SightSizeControls");
    for (auto& p : paths) CHECK(p.find('\\') == std::string::npos);
    CHECK(mu::CrashAssetPaths("Assertion failed at C:/jkws/ue4/Engine/Source/Runtime/D3D12RHI/x.cpp").empty());
    CHECK(mu::CrashAssetPaths("bad /Script/Engine.Actor and /Engine/Foo/Bar").empty());
}

TEST_CASE("find_crash_mod_by_plugin_name") {
    TempDir t("mu_crash3");
    std::vector<mu::ModInfo> mods{Mod("Other", "Other"), Mod("Sight Reticle v2", "sightreticle")};
    auto m = mu::FindCrashMod(kSightMessage, mods, t.p);
    REQUIRE(m);
    CHECK(m->folder == "Sight Reticle v2");
    CHECK_FALSE(mu::FindCrashMod("ObjectSerializationError: /PDML/Blueprints/WBP_X (0x1)", mods, t.p));
}

TEST_CASE("find_crash_mod_for_game_path_searches_mod_paks") {
    TempDir t("mu_crash4");
    Write(t.p / "HudMod/Content/Paks/Windows/HudMod_P.utoc", std::string("\x01\x02UI\0WBP_UI_HUD_Overlay.uasset\0", 30));
    Write(t.p / "Clean/Content/Paks/Windows/Clean_P.utoc", "nothing here");
    std::vector<mu::ModInfo> mods{Mod("Clean", "Clean"), Mod("HudMod", "HudMod")};
    const std::string msg = "ObjectSerializationError: /Game/UI/Widgets/HUD/HUDOverlay/WBP_UI_HUD_Overlay (0xDF38) x";
    auto m = mu::FindCrashMod(msg, mods, t.p);
    REQUIRE(m);
    CHECK(m->folder == "HudMod");
    // Two mods replacing the same file: can't tell which, so no answer.
    Write(t.p / "Clean/Content/Paks/Windows/Clean_P.pak", "Game/UI/Widgets/HUD/HUDOverlay/WBP_UI_HUD_Overlay.uasset");
    CHECK_FALSE(mu::FindCrashMod(msg, mods, t.p));
}

TEST_CASE("crash_state_roundtrip_keeps_recent_launches") {
    TempDir t("mu_crash5");
    CHECK_FALSE(mu::CrashState::Load(t.p / "crash.json"));
    mu::CrashState s;
    s.handledUntil = 77;
    for (int64_t i = 1; i <= 25; ++i) s.RecordLaunch(i * 100);
    s.Save(t.p / "crash.json");
    auto back = mu::CrashState::Load(t.p / "crash.json");
    REQUIRE(back);
    CHECK(back->handledUntil == 77);
    REQUIRE(back->launches.size() == mu::CrashState::kMaxLaunches);
    CHECK(back->launches.front() == 600);
    CHECK(back->launches.back() == 2500);
}

TEST_CASE("every_launch_since_update_crashed") {
    // Updated at 1000 (installed at the start of the 1005 launch).
    const std::vector<int64_t> launches{900, 1005, 1100};
    CHECK(mu::EveryLaunchSinceCrashed(1000, launches, {950, 1010, 1150}, 1200));
    CHECK_FALSE(mu::EveryLaunchSinceCrashed(1000, launches, {1150}, 1200));        // the 1005 launch went fine
    CHECK_FALSE(mu::EveryLaunchSinceCrashed(1000, launches, {1010}, 1200));        // the 1100 launch went fine
    CHECK_FALSE(mu::EveryLaunchSinceCrashed(1300, launches, {1310}, 1400));        // no launch since the update
    CHECK(mu::EveryLaunchSinceCrashed(1000, {900, 1005}, {1010}, 1200));
}

TEST_CASE("disable_and_enable_move_the_mod_folder") {
    TempDir t("mu_crash6");
    Write(t.p / "Mods/X/X.uplugin", "{\"VersionName\":\"2.0\"}");
    std::string err;
    REQUIRE_MESSAGE(mu::DisableMod(t.p / "Mods", t.p / "DisabledMods", "X", &err), err);
    CHECK_FALSE(fs::exists(t.p / "Mods/X"));
    auto off = mu::ScanDisabledMods(t.p / "DisabledMods");
    REQUIRE(off.size() == 1);
    CHECK(off[0].folder == "X");
    CHECK(off[0].version == "2.0");
    REQUIRE_MESSAGE(mu::EnableMod(t.p / "Mods", t.p / "DisabledMods", "X", &err), err);
    CHECK(Read(t.p / "Mods/X/X.uplugin").find("2.0") != std::string::npos);
    CHECK(mu::ScanDisabledMods(t.p / "DisabledMods").empty());
    CHECK_FALSE(mu::EnableMod(t.p / "Mods", t.p / "DisabledMods", "X", &err));  // nothing to turn on
    // Turning on never overwrites a mod that was reinstalled meanwhile.
    REQUIRE(mu::DisableMod(t.p / "Mods", t.p / "DisabledMods", "X", &err));
    Write(t.p / "Mods/X/X.uplugin", "{\"VersionName\":\"3.0\"}");
    CHECK_FALSE(mu::EnableMod(t.p / "Mods", t.p / "DisabledMods", "X", &err));
    CHECK(Read(t.p / "Mods/X/X.uplugin").find("3.0") != std::string::npos);
}

TEST_CASE("rollback_restores_backup_and_ignores_crashed_version") {
    TempDir t("mu_crash7");
    const auto data = t.p / "data", mods = t.p / "Mods";
    Write(mods / "X/X.uplugin", "{\"VersionName\":\"1.1\"}");
    Write(mods / "X/Content/new.pak", "NEW");
    Write(data / "backup/X/X.uplugin", "{\"VersionName\":\"1.0\"}");
    Write(data / "backup/X/Content/old.pak", "OLD");
    mu::InstalledVersions rec;
    rec.entries["X"] = {"1.3", "1.1", {"X.uplugin"}, "fp"};
    rec.Save(data / "installed.json");
    std::string err;
    REQUIRE_MESSAGE(mu::StageRollback(data, "X", &err), err);
    CHECK(mu::IgnoreList::Load(data / "ignore.json").folderToVersion.at("X") == "1.3");
    CHECK_FALSE(mu::InstalledVersions::Load(data / "installed.json").entries.count("X"));
    auto results = mu::InstallStaged(mods, data);
    REQUIRE(results.size() == 1);
    REQUIRE_MESSAGE(results[0].ok, results[0].error);
    CHECK(Read(mods / "X/Content/old.pak") == "OLD");
    CHECK_FALSE(fs::exists(mods / "X/Content/new.pak"));
    CHECK(Read(data / "backup/X/Content/new.pak") == "NEW");  // the crashed version is kept as the backup
    CHECK_FALSE(mu::StageRollback(data, "Missing", &err));
}

TEST_CASE("install_records_install_time") {
    TempDir t("mu_crash8");
    const auto data = t.p / "data", mods = t.p / "Mods";
    fs::create_directories(mods);
    Write(data / "staging/X/X.uplugin", "{}");
    Write(data / "staging/X/.version", "2.0");
    Write(data / "staging/X/.complete", "1");
    const auto before = static_cast<int64_t>(std::time(nullptr));
    REQUIRE(mu::InstallStaged(mods, data).at(0).ok);
    auto rec = mu::InstalledVersions::Load(data / "installed.json");
    CHECK(rec.entries.at("X").installedAt >= before);
    rec.Save(data / "installed.json");
    CHECK(mu::InstalledVersions::Load(data / "installed.json").entries.at("X").installedAt >= before);
}

TEST_CASE("find_crash_mod_ignores_mods_that_only_reference_the_game_asset") {
    TempDir t("mu_crash9");
    const std::string msg = "ObjectSerializationError: /Game/UI/Widgets/HUD/HUDOverlay/WBP_UI_HUD_Overlay (0xDF38) x";
    // References inside a .pak (import paths/names, no extension) and longer names must not count.
    Write(t.p / "Uses/Content/Paks/Windows/Uses_P.pak",
          std::string("..\0/Game/UI/Widgets/HUD/HUDOverlay/WBP_UI_HUD_Overlay\0WBP_UI_HUD_Overlay\0WBP_UI_HUD_OverlayExtra.uasset\0", 98));
    std::vector<mu::ModInfo> mods{Mod("Uses", "Uses")};
    CHECK_FALSE(mu::FindCrashMod(msg, mods, t.p));
    // The asset's own entry: an IoStore directory-index name (length-prefixed) or a legacy pak path.
    Write(t.p / "Owns/Content/Paks/Windows/Owns_P.utoc", std::string("\x1a\0\0\0wbp_ui_hud_overlay.uasset\0", 30));
    Write(t.p / "Legacy/Content/Paks/Windows/Legacy_P.pak", "Game/UI/Widgets/HUD/HUDOverlay/WBP_UI_HUD_Overlay.uasset");
    CHECK(mu::FindCrashMod(msg, {Mod("Uses", "Uses"), Mod("Owns", "Owns")}, t.p).value_or(Mod("-", "-")).folder == "Owns");
    CHECK(mu::FindCrashMod(msg, {Mod("Uses", "Uses"), Mod("Legacy", "Legacy")}, t.p).value_or(Mod("-", "-")).folder == "Legacy");
}

TEST_CASE("crash_reports_skip_ensures") {
    // Ensures are logged, non-fatal reports: the game kept running, so they say nothing about a crash.
    TempDir t("mu_crash10");
    Write(t.p / "E/CrashContext.runtime-xml",
          "<FGenericCrashContext><CrashType>Ensure</CrashType><ErrorMessage>/A/X/Y</ErrorMessage>"
          "<TimeOfCrash>621355968010000000</TimeOfCrash></FGenericCrashContext>");
    WriteCrash(t.p, "C", 2000, "c");
    auto all = mu::CrashReportsAfter(t.p, 0);
    REQUIRE(all.size() == 1);
    CHECK(all[0].id == "C");
}

TEST_CASE("find_crash_mod_keeps_looking_after_an_ambiguous_game_path") {
    TempDir t("mu_crash11");
    Write(t.p / "One/Content/Paks/Windows/One_P.utoc", std::string("\x1a\0\0\0WBP_UI_HUD_Overlay.uasset\0", 30));
    Write(t.p / "Two/Content/Paks/Windows/Two_P.utoc", std::string("\x1a\0\0\0WBP_UI_HUD_Overlay.uasset\0", 30));
    std::vector<mu::ModInfo> mods{Mod("One", "One"), Mod("Two", "Two")};
    const std::string msg = "Error: /Game/UI/WBP_UI_HUD_Overlay (0x1) - /Two/UI/WBP_TwoHud.WBP_TwoHud_C:WidgetTree";
    CHECK(mu::FindCrashMod(msg, mods, t.p).value_or(Mod("-", "-")).folder == "Two");
}
