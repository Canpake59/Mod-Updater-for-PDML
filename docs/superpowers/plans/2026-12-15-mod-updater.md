# PDML Mod Updater Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An in-game mod updater for PAYDAY 3 PDML mods: a native agent checks ModWorkshop once per launch and downloads updates on request; a PDML Blueprint mod shows the Mod Updates screen; a tiny loader stub installs downloaded updates at the next launch.

**Architecture:** Three pieces. (1) `ModUpdaterStub` — a proxy system DLL in `Binaries/Win64` that installs staged updates (file moves only) and loads the agent from `Mods/ModUpdater/`. (2) `ModUpdaterAgent.dll` in `Mods/ModUpdater/Binaries/Win64/` — checks ModWorkshop on a background thread, writes the state `.sav`, watches the request `.sav`, downloads to staging. (3) `ModUpdater` PDML logic mod (Blueprint, CrimeFactory) — reads state, shows toast + screen, writes requests. Pieces (1) and (2) share a static library `core` that holds all testable logic.

**Tech Stack:** C++20, MSVC (Visual Studio 2022, v143, x64, static CRT `/MT`), CMake ≥ 3.25, doctest (tests), nlohmann/json (JSON), miniz (zip), WinHTTP (HTTP). Python 3 for the spike probe and the fake ModWorkshop server. CrimeFactory (UE 5.5.4) for the Blueprint mod.

**Spec:** `docs/superpowers/specs/2026-12-15-mod-updater-design.md`

## Global Constraints

- Project root: `F:\PD3ModUpdater\` (own git repo, created in Task 1). Game: `D:\SteamLibrary\steamapps\common\PAYDAY3\`; exe `PAYDAY3\Binaries\Win64\PAYDAY3-Win64-Shipping.exe`; mods `PAYDAY3\Mods\`.
- Mod folder name: `ModUpdater`. Agent path: `Mods/ModUpdater/Binaries/Win64/ModUpdaterAgent.dll`.
- Proxy name must NOT be `version.dll`, `winmm.dll`, `dxgi.dll`, `d3d11.dll`, `d3d12.dll`; must not be in KnownDLLs; must be imported by the shipping exe (chosen in Task 0).
- Save folder: `%LOCALAPPDATA%\PAYDAY3\Saved\SaveGames\`. Format: UE GVAS, every byte XOR 0xFF, header SaveGameFileVersion 3 / UE4 522 / UE5 1013 / engine 5.5.4 CL 0 branch `UE5`, uncompressed.
- Slots: `ModUpdater_State` (agent writes, game reads), `ModUpdater_Request` (game writes, agent reads).
- Updater data folder: `%LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater\` with `staging\<ModFolder>\`, `backup\<ModFolder>\` (last previous version only), `ignore.json`, `ModUpdater.log`. Nothing of the updater's working data goes in `Mods/`.
- Skip the mod folder `PDML`. Check ModWorkshop **once per game launch**; no cache, no re-check, no "Check now".
- API: `GET {base}/mods/{id}` and `GET {base}/mods/{id}/files`; release base `https://api.modworkshop.net`; User-Agent `PD3ModUpdater/<version>`. Download only `download_url` values on host `storage.modworkshop.net` (dev override also allows the configured fake host).
- Status codes: 0 up to date, 1 update available, 2 downloading, 3 downloaded/restart to apply, 4 error, 5 cannot auto-update, 6 ignored. Request actions: 1 update, 2 ignore version, 3 un-ignore.
- Never execute or load downloaded files. Never leave a mod folder missing. Launch never waits on network.

## Review Focus

- A game exit mid-download leaves a partial staging folder: it must never be installed; only staging folders containing the completion marker `.complete` are installed, others are deleted. (Task 6 test `install_skips_incomplete_staging`.)
- Installed `0.1.7` vs ModWorkshop `EA_0.1.7` / `v0.1.7` must read as up to date, not nag forever. (Task 1 test `prefix_only_difference_is_equal`.)
- A mod whose ModWorkshop page is deleted, private or returns 404/500/garbage JSON gets status 4 with a message; other mods still check. (Task 7 test `one_failing_mod_does_not_stop_others`.)
- Zips nested oddly (`ModName/ModName/...`, files at root with `.uplugin`, extra readme next to the folder): the folder holding the `.uplugin` is what gets installed. (Task 6 test `extract_finds_nested_uplugin_dir`.)
- Non-ASCII mod names or update notes (accents, CJK, emoji) survive the GVAS round trip (UE writes these as UTF-16 with a negative length). (Task 4 test `fstring_utf16_roundtrip`.)

---

### Task 0: Spike — prove the risky assumptions (gate for everything else)

Manual/exploratory; throwaway code lives in `F:\PD3ModUpdater\spike\` and is not shipped. Record every result in `F:\PD3ModUpdater\docs\superpowers\specs\2026-12-15-spike-results.md`.

**Files:**
- Create: `spike/gvas_probe.py` (decode XOR, dump header + properties, write a modified copy)
- Create: `spike/LoadProbe/` (tiny proxy DLL that only logs `GetTickCount64` + time to `%LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater\probe.log` from DllMain and forwards exports)
- Create (in CrimeFactory, by the author): `ModUpdaterSpike` PDML logic mod

- [ ] **Step 1: Pick the proxy name.** Run `dumpbin /imports "D:\SteamLibrary\steamapps\common\PAYDAY3\PAYDAY3\Binaries\Win64\PAYDAY3-Win64-Shipping.exe"` from a VS Developer prompt; list imported system DLLs; drop excluded names and anything listed under `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\KnownDLLs`. Prefer, in order, whichever is present: `xinput1_3.dll`, `dinput8.dll`, `dsound.dll`, `winhttp.dll`, `hid.dll`. Record the choice.
- [ ] **Step 2: Load timing.** Build `LoadProbe` under that name, copy to `Binaries\Win64`, launch via Steam, reach main menu, quit. Expected: `probe.log` has a line, and its time is before the first `Mods` pak mount line in `%LOCALAPPDATA%\PAYDAY3\Saved\Logs\PAYDAY3.log`. Record both times. Remove the probe afterwards.
- [ ] **Step 3: File lock.** With the game at the main menu, try `Rename-Item` on any `Mods\<mod>\Content\Paks\Windows\*.pak`. Expected: "being used by another process". Record.
- [ ] **Step 4: Blueprint spike mod (author, in CrimeFactory).** SaveGame class `SaveGame_ModUpdaterSpike` with: `S` String, `B` Bool, `I` Integer, `SA` String array, `IA` Integer array, `FA` Float array. Mod Actor, when `IsInMenu`: `SaveGameToSlot` (slot `ModUpdater_Spike_Game`, user 0) with `S="héllo 世界"`, `B=true`, `I=42`, `SA=["a","b"]`, `IA=[1,2]`, `FA=[0.5]`; then a PDML Keybind setting `OpenSpike` that, when pressed, `LoadGameFromSlot("ModUpdater_Spike_Agent")`, casts to the class and shows all values in a widget added to the viewport. Install, launch, press the key once (expect "load failed" message, file absent).
- [ ] **Step 5: Round trip.** `python -I spike/gvas_probe.py dump ModUpdater_Spike_Game.sav` — expected: magic `GVAS` after XOR, the header from Global Constraints, class path ending `SaveGame_ModUpdaterSpike_C`, all six properties with the values above. Then `python -I spike/gvas_probe.py write ModUpdater_Spike_Game.sav ModUpdater_Spike_Agent.sav --S "from agent ✓" --I 7 --SA x,y,z`. Press the key in game. Expected: widget shows the new values. **Copy both `.sav` files to `core/tests/data/`** — they are the golden files for Task 4.
- [ ] **Step 6: Gate.** If Step 2 or 5 fails, stop and report to the author (spec fallback: launch window / exit-time install). If all pass, commit `spike/` and the results doc (`docs/superpowers/specs/2026-12-15-spike-results.md`).

```bash
git add spike docs/superpowers/specs/2026-12-15-spike-results.md
git commit -m "spike: proxy name, load timing, file lock, GVAS round trip"
```

---

### Task 1: Project scaffold + version comparison

**Files:**
- Create: `CMakeLists.txt`, `core/CMakeLists.txt`, `core/include/mu/version.h`, `core/src/version.cpp`, `core/tests/test_version.cpp`, `core/tests/main.cpp`, `third_party/` (doctest.h, nlohmann/json.hpp, miniz.c/h — pinned release versions, ask the author before downloading), `.gitignore` (`build/`)

**Interfaces:**
- Produces: `namespace mu { std::string NormalizeVersion(std::string_view v); int CompareVersions(std::string_view installed, std::string_view latest); /* <0 latest newer, 0 same, >0 installed newer */ bool IsUpdateAvailable(std::string_view installed, std::string_view latest); }`

- [ ] **Step 1:** `git init` in `F:\PDML\ModUpdater`; root CMake: C++20, `/MT` (`CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded$<$<CONFIG:Debug>:Debug>`), targets `mu_core` (static), `mu_core_tests` (exe, registered with `add_test`).
- [ ] **Step 2: Write failing tests** in `test_version.cpp`:

```cpp
TEST_CASE("numeric_compare") { CHECK(mu::IsUpdateAvailable("0.1.7","0.1.10")); CHECK_FALSE(mu::IsUpdateAvailable("0.1.10","0.1.7")); }
TEST_CASE("prefix_only_difference_is_equal") { CHECK(mu::CompareVersions("EA_0.1.7","0.1.7")==0); CHECK(mu::CompareVersions("v0.1.7","V0.1.7")==0); CHECK_FALSE(mu::IsUpdateAvailable("0.1.7","EA_0.1.7")); }
TEST_CASE("missing_parts_are_zero") { CHECK(mu::CompareVersions("1.2","1.2.0")==0); CHECK(mu::IsUpdateAvailable("1.2","1.2.1")); }
TEST_CASE("unparseable_differs_means_update") { CHECK(mu::IsUpdateAvailable("beta","gamma")); CHECK_FALSE(mu::IsUpdateAvailable("beta","beta")); }
TEST_CASE("empty_installed_is_update") { CHECK(mu::IsUpdateAvailable("","1.0")); }
```

- [ ] **Step 3:** Run `cmake -S . -B build -G "Visual Studio 17 2022" -A x64 && cmake --build build --config Debug && ctest --test-dir build -C Debug` → FAIL (unresolved symbols).
- [ ] **Step 4:** Implement in `version.cpp`. Normalize: trim, strip leading run of non-digits (`EA_`, `v`, `V`, `Version `), keep the leading `[0-9]+(\.[0-9]+)*`; anything unparseable → compare raw trimmed strings case-insensitively (different = update).
- [ ] **Step 5:** Run tests → PASS.
- [ ] **Step 6: Commit** `git add -A && git commit -m "scaffold + version comparison"`

### Task 2: Read installed mods (`.uplugin`) and ModWorkshop IDs

**Files:** Create `core/include/mu/mods.h`, `core/src/mods.cpp`, `core/tests/test_mods.cpp`, `core/tests/data/uplugin/*` (one without `ModPageURL`, one with `https://modworkshop.net/mod/12345?tab=files`, one with a UTF-8 BOM)

**Interfaces:**
- Produces: `struct ModInfo { std::string folder; std::string upluginName; std::string displayName; std::string version; std::string modPageUrl; std::optional<int> mwsId; };` `std::optional<int> ParseModWorkshopId(std::string_view url);` `std::optional<ModInfo> ReadUplugin(const std::filesystem::path& upluginFile);` `std::vector<ModInfo> ScanMods(const std::filesystem::path& modsDir); // skips "PDML"`
- `displayName` = `FriendlyName`, else uplugin stem. `version` = `VersionName`, else `SemVersion`, else `""`.

- [ ] **Step 1: Failing tests:** `parse_id_variants` (`https://modworkshop.net/mod/59255` → 59255; `http://www.modworkshop.net/mod/59255/` → 59255; `...?tab=description` → 59255; `https://nexusmods.com/x` → nullopt; `""` → nullopt); `reads_pdml_fixture` (folder/upluginName `PDML`, version `EA_0.1.7`, id 59255); `no_mod_page_url` (mwsId nullopt, still returned); `bom_tolerated`; `scan_skips_pdml_and_non_mod_dirs` (temp dir with `PDML/PDML.uplugin`, `A/A.uplugin`, `Empty/` → only `A`).
- [ ] **Step 2:** Run → FAIL. **Step 3:** Implement with nlohmann/json (`json::parse(..., nullptr, false)` and treat discarded as nullopt). **Step 4:** Run → PASS. **Step 5:** Commit `"read installed mods"`.

### Task 3: ModWorkshop responses and file selection

**Files:** Create `core/include/mu/mws.h`, `core/src/mws.cpp`, `core/tests/test_mws.cpp`, `core/tests/data/mws/files_59255.json` (save the real response of `/mods/59255/files`), `mod_59255.json`.

**Interfaces:**
- Produces: `struct MwsFile { int64_t id; std::string name, version, desc, type, createdAt, downloadUrl; int64_t size; };` `std::optional<std::vector<MwsFile>> ParseFilesResponse(std::string_view json);` `std::optional<std::string> ParseModVersion(std::string_view json);` `enum class SelectOutcome { Selected, CannotAutoUpdate }; struct Selection { SelectOutcome outcome; std::optional<MwsFile> file; std::string reason; };` `Selection SelectFile(const std::vector<MwsFile>& files, const ModInfo& mod);` `bool IsAllowedDownloadUrl(std::string_view url, std::string_view extraAllowedHost);`

- [ ] **Step 1: Failing tests:** `parses_real_files_response` (first file name `PDML`, version `0.1.7`, type `zip`, URL host `storage.modworkshop.net`); `selects_newest_matching_name` (PDML fixture → file id 107010, not `PDMLAutoUpdater` 107011); `single_file_page_selected_regardless_of_name`; `no_match_multiple_files_cannot_auto_update`; `non_zip_cannot_auto_update` (type `7z` → CannotAutoUpdate, reason mentions archive type); `garbage_json_is_nullopt`; `url_allowlist` (`https://storage.modworkshop.net/...` true, `https://evil.com/...` false, `http://127.0.0.1:8765/x` true only when extra host `127.0.0.1:8765`).
- [ ] **Step 2:** Run → FAIL. **Step 3:** Implement; "newest" = latest `createdAt`; name match is case-insensitive against `folder` or `upluginName`. **Step 4:** PASS. **Step 5:** Commit `"modworkshop parsing and file selection"`.

### Task 4: GVAS reader/writer

**Files:** Create `core/include/mu/gvas.h`, `core/src/gvas.cpp`, `core/tests/test_gvas.cpp`; data: the two spike `.sav` files + one PDML settings `.sav` copied from the author's SaveGames.

**Interfaces:**
- Produces:
  - `std::vector<uint8_t> XorBytes(std::span<const uint8_t>);`
  - `struct GvasHeader { std::vector<uint8_t> raw; };` — header bytes kept verbatim from a game-written template (everything before the save class name), so custom versions always match the game.
  - `using PropValue = std::variant<bool, int32_t, float, std::string, std::vector<std::string>, std::vector<int32_t>, std::vector<float>>;`
  - `struct GvasDoc { GvasHeader header; std::string saveClass; std::vector<std::pair<std::string, PropValue>> props; };`
  - `std::optional<GvasDoc> ParseSave(std::span<const uint8_t> fileBytes); // input is the XORed file`
  - `std::vector<uint8_t> WriteSave(const GvasDoc&); // output is XORed, ready to write`
- Note for implementer: package UE5 version 1013 ≥ 1012 means property tags use the UE 5.4+ "complete type name" format (FPropertyTypeName + flags byte), not the old UE4 tag layout. The golden files are the source of truth; strings are FString (positive length = ANSI/Latin-1 with NUL, negative = UTF-16 with NUL).

- [ ] **Step 1: Failing tests:** `parses_spike_game_save` (class ends `SaveGame_ModUpdaterSpike_C`; `S=="héllo 世界"`, `B`, `I==42`, `SA=={"a","b"}`, `IA=={1,2}`, `FA=={0.5f}`); `parses_pdml_settings_save` (class `/PDML/Blueprints/SaveGame/SaveGame_PDML_Settings.SaveGame_PDML_Settings_C`, no throw); `write_reproduces_game_bytes` (`WriteSave(ParseSave(game))` == original bytes); `fstring_utf16_roundtrip` (set `S` to `"Ünïcødé 🎉 更新"`, write, parse → equal); `matches_spike_agent_save` (modify like spike Step 5 → bytes equal `ModUpdater_Spike_Agent.sav`, which the game accepted); `truncated_file_is_nullopt`.
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit `"GVAS read/write"`.

### Task 5: State and request documents

**Files:** Create `core/include/mu/state.h`, `core/src/state.cpp`, `core/tests/test_state.cpp`.

**Interfaces:**
- Consumes: `GvasDoc`, `WriteSave`, `ParseSave` (Task 4); status codes (Global Constraints).
- Produces: `enum class ModStatus : int32_t { UpToDate=0, UpdateAvailable=1, Downloading=2, Downloaded=3, Error=4, CannotAutoUpdate=5, Ignored=6 };` `struct ModEntry { std::string folder, displayName, installedVersion, latestVersion, updateNote, modPageUrl, errorText; ModStatus status; float progress; };` `struct StateDoc { std::string sessionId; bool checkComplete; std::vector<ModEntry> mods; };` `GvasDoc ToGvas(const StateDoc&, const GvasHeader&, std::string_view saveClass);` `enum class RequestAction : int32_t { Update=1, Ignore=2, Unignore=3 };` `struct RequestDoc { int32_t requestId; RequestAction action; std::vector<std::string> modFolders; };` `std::optional<RequestDoc> FromGvas(const GvasDoc&);`
- Property names (must match the Blueprint classes in Task 10 exactly): state — `SessionId`, `CheckComplete`, `ModFolder`, `DisplayName`, `InstalledVersion`, `LatestVersion`, `UpdateNote`, `ModPageUrl`, `Status` (int array), `Progress` (float array), `ErrorText`; request — `RequestId`, `Action`, `ModFolders`. Class paths: `/ModUpdater/SaveGame_ModUpdater_State.SaveGame_ModUpdater_State_C`, `/ModUpdater/SaveGame_ModUpdater_Request.SaveGame_ModUpdater_Request_C`.

- [ ] **Step 1: Failing tests:** `state_to_gvas_parallel_arrays` (2 mods → every array length 2, `Status=={1,5}`); `state_roundtrips_through_bytes`; `request_from_gvas` (built doc with RequestId 3, Action 1, `{"A","B"}`); `request_missing_props_is_nullopt`. **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit `"state and request docs"`.

### Task 6: Archive extraction and staged install

**Files:** Create `core/include/mu/install.h`, `core/src/install.cpp`, `core/tests/test_install.cpp` (zips built in the test with miniz into a temp dir).

**Interfaces:**
- Produces: `struct ExtractResult { bool ok; std::string error; };` `ExtractResult ExtractModArchive(const std::filesystem::path& zip, const ModInfo& mod, const std::filesystem::path& stagingModDir); // on success writes stagingModDir/.complete` `struct InstallResult { std::string folder; bool ok; std::string error; };` `std::vector<InstallResult> InstallStaged(const std::filesystem::path& modsDir, const std::filesystem::path& updaterDataDir);` — uses only `<filesystem>` and Win32 file APIs (it runs inside the stub's DllMain), no networking, no threads.

- [ ] **Step 1: Failing tests:** `extract_finds_nested_uplugin_dir` (zip `X/X/X.uplugin` + `X/readme.txt` → staging contains `X.uplugin` at its root); `extract_root_level_uplugin`; `extract_rejects_zip_slip` (`../evil.txt` → ok=false, nothing written outside); `extract_rejects_name_mismatch` (zip has `Other.uplugin` for mod `X` → ok=false); `install_replaces_and_backs_up` (old `Mods/X` → `backup/X`, staged → `Mods/X`, staging removed); `install_keeps_only_last_backup`; `install_rollback_on_failure` (simulate move failure by holding an open handle in `Mods/X` → `Mods/X` intact, `ok=false`); `install_skips_incomplete_staging` (no `.complete` → deleted, `Mods/X` untouched).
- [ ] **Step 2:** FAIL. **Step 3:** Implement; installs per mod: rename `Mods/X` → `backup/X.new-tmp`, move staged → `Mods/X`, on failure move back; then replace `backup/X`. **Step 4:** PASS. **Step 5:** Commit `"extract and staged install"`.

### Task 7: Update checker (with fake HTTP)

**Files:** Create `core/include/mu/http.h` (interface only), `core/include/mu/checker.h`, `core/src/checker.cpp`, `core/include/mu/ignore.h`, `core/src/ignore.cpp`, `core/tests/test_checker.cpp`.

**Interfaces:**
- Produces: `struct HttpResponse { int status; std::string body; };` `class IHttp { public: virtual ~IHttp()=default; virtual HttpResponse Get(const std::string& url)=0; virtual bool Download(const std::string& url, const std::filesystem::path& to, std::function<void(float)> progress)=0; };` `struct IgnoreList { std::map<std::string,std::string> folderToVersion; static IgnoreList Load(const std::filesystem::path&); void Save(const std::filesystem::path&) const; bool IsIgnored(const std::string& folder, const std::string& version) const; };` `StateDoc CheckForUpdates(const std::vector<ModInfo>& mods, IHttp& http, std::string_view apiBase, const IgnoreList& ignore, std::string sessionId);`
- Each entry: no `mwsId` → `CannotAutoUpdate`, error "No ModWorkshop link"; `updateNote` = selected file's `desc`; `latestVersion` = selected file's `version` (fallback mod `version`).

- [ ] **Step 1: Failing tests** with a `FakeHttp` map of URL → response: `reports_update_available`; `up_to_date_when_equal`; `one_failing_mod_does_not_stop_others` (mod A → 404, mod B ok → A `Error` with text containing `404`, B `UpdateAvailable`, `checkComplete` true); `ignored_version_reports_ignored` (newer version ignored → `Ignored`; an even newer one → `UpdateAvailable`); `no_link_cannot_auto_update`; `network_exception_is_error` (FakeHttp returns status 0).
- [ ] **Step 2:** FAIL. **Step 3:** Implement. **Step 4:** PASS. **Step 5:** Commit `"update checker"`.

### Task 8: Agent DLL

**Files:** Create `agent/CMakeLists.txt`, `agent/src/agent.cpp`, `agent/src/winhttp_client.{h,cpp}`, `agent/src/paths.{h,cpp}`, `agent/src/log.{h,cpp}`, `agent/src/config.{h,cpp}`, `agent/tests/test_agent_flow.cpp`.

**Interfaces:**
- Consumes: Tasks 2–7.
- Produces: exported `extern "C" __declspec(dllexport) void ModUpdaterAgentStart(const wchar_t* gameRoot);` — starts one background thread and returns immediately. `class WinHttpClient : public mu::IHttp`. `struct AgentConfig { std::string apiBase = "https://api.modworkshop.net"; std::string extraAllowedHost; }; AgentConfig LoadConfig(const std::filesystem::path& iniNextToAgent); // ModUpdater.ini [dev] api_base_url=` `struct Paths { std::filesystem::path modsDir, saveGamesDir, dataDir; static Paths Resolve(const std::wstring& gameRoot); };`
- Flow on the thread: write a state with `CheckComplete=false` and new `SessionId` (GUID string) → `ScanMods` → `CheckForUpdates` → write state. Then poll `ModUpdater_Request.sav` every 1 s; handle a `RequestId` only once (remember last id); Update → status `Downloading` with progress written at most every 250 ms → download to `dataDir/downloads/<folder>.zip` → `ExtractModArchive` → `Downloaded` or `Error`; Ignore/Unignore → update `ignore.json` and state. State written via temp file + `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`. The GVAS header template is the header of the spike game save, embedded as a byte array. Log every step to `ModUpdater.log`.

- [ ] **Step 1: Failing test** `agent_flow_end_to_end` (calls an internal `RunAgentOnce(Paths, AgentConfig, IHttp&)` with FakeHttp + temp dirs: after check, state `.sav` parses with 1 `UpdateAvailable`; write a request `.sav` (Update, `{"A"}`) → after `ProcessRequests` the state shows `Downloaded` and `staging/A/.complete` exists; a second identical `RequestId` does nothing).
- [ ] **Step 2:** FAIL. **Step 3:** Implement; WinHTTP with 10 s connect/receive timeouts. **Step 4:** PASS. **Step 5:** Commit `"agent dll"`.

### Task 9: Loader stub (proxy DLL)

**Files:** Create `stub/CMakeLists.txt`, `stub/src/stub.cpp`, `stub/src/<proxyname>.def` (exports forwarded to `C:\Windows\System32\<proxyname>` via a loaded handle, generated from `dumpbin /exports` of the system DLL).

**Interfaces:**
- Consumes: `InstallStaged` (Task 6); `ModUpdaterAgentStart` (Task 8).
- Behavior in `DllMain(DLL_PROCESS_ATTACH)`: load the real system DLL from System32 by full path; resolve game root from the exe path (`.../PAYDAY3/Binaries/Win64/x.exe` → `.../PAYDAY3`); call `InstallStaged`; create a thread that `LoadLibraryW(Mods/ModUpdater/Binaries/Win64/ModUpdaterAgent.dll)` and calls `ModUpdaterAgentStart`. If the agent DLL is missing, do nothing more. Never throw out of DllMain.

- [ ] **Step 1:** Build; copy stub (as the Task 0 name) to `Binaries\Win64` and the agent to `Mods\ModUpdater\Binaries\Win64\`.
- [ ] **Step 2: Verify** with a hand-made staging folder for a test mod: launch via Steam → `ModUpdater.log` shows install before the game's first Mods pak mount in `PAYDAY3.log`, the game reaches the main menu, other proxy (`winmm.dll`) mods still work (Gyro4All).
- [ ] **Step 3:** Remove the agent DLL → game still launches normally. Commit `"loader stub"`.

### Task 10: Menu mod (Blueprint, done by the author in CrimeFactory)

Claude writes step-by-step editor instructions in `menu-mod/README.md`; the author builds it.

**Interfaces:**
- Consumes: slot names, property names, types and class paths from Task 5 — exact.
- Contents: `SaveGame_ModUpdater_State`, `SaveGame_ModUpdater_Request` (properties exactly as Task 5); `PDA_ModMeta` with settings group `ModUpdater`: Keybind `OpenModUpdates` (default F7), Toggle `ShowNotification` (default on); Mod Actor `BP_ModUpdater`; widgets `WBP_UpdateToast`, `WBP_ModUpdates`, `WBP_ModUpdateRow`.
- Behavior: in main menu, poll state every 1 s; if `CheckComplete` and any `Status==1` and notification on → toast "N mod updates available — press [key]" for 8 s. Key opens screen; screen re-loads state every 0.5 s while open; row shows name, installed → latest, note, status text/progress, buttons Update (Status 1), Ignore (1), Open mod page (always; `LaunchURL`); top: Update all, Close. Request writes increment a `RequestId` kept in the Mod Actor (seed from current time seconds). If no state with current session within 15 s of reaching the menu: show "Updater component not installed". When any `Status==3`: banner "Restart PAYDAY 3 to apply updates".

- [ ] **Step 1:** Write `menu-mod/README.md`. **Step 2:** Author builds and installs. **Step 3: Verify** against the fake server (Task 11). Commit README.

### Task 11: Fake ModWorkshop + end-to-end test, packaging

**Files:** Create `tools/fake_mws/server.py` (serves `/mods/{id}`, `/mods/{id}/files`, `/files/*.zip` from `tools/fake_mws/data/`, port 8765), `tools/fake_mws/data/` (a test mod `UpdaterTestMod` v1.0.0 installed locally, v1.1.0 zip served), `tools/package.ps1` (builds Release and produces `dist/ModUpdater.zip` laid out as `PAYDAY3/Binaries/Win64/<stub>` + `PAYDAY3/Binaries/WinGDK/<stub>` + `PAYDAY3/Mods/ModUpdater/...` (incl. agent under both `Binaries/Win64` and `Binaries/WinGDK`), plus a `README.txt` with install steps and the Wine/Proton DLL-override line; dev `ModUpdater.ini` excluded).

- [ ] **Step 1:** Run `python -I tools/fake_mws/server.py`; put `ModUpdater.ini` with `[dev] api_base_url=http://127.0.0.1:8765` next to the agent.
- [ ] **Step 2: Acceptance (spec "Acceptance"), each recorded pass/fail:** toast + screen show `UpdaterTestMod 1.0.0 → 1.1.0` with note; Update shows progress then "Restart to apply"; after restart `UpdaterTestMod.uplugin` says 1.1.0 and the mod loads; server stopped → game launches normally, screen shows error; server serves a corrupt zip → mod untouched; with PDML's AutoUpdater `version.dll` installed too → both work.
- [ ] **Step 3:** `powershell -File tools/package.ps1` → `dist/ModUpdater.zip`; extract into a clean copy of the layout and confirm paths.
- [ ] **Step 4:** Final real-ModWorkshop test once the author has a test page (remove dev ini). Commit `"fake server, e2e, packaging"`.
