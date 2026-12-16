# PDML Mod Updater — Design

*Date: 2026-12-15 · Status: draft for approval · Working title: "PDML Mod Updater" (final name is the author's call; it must not present itself as part of PDML or as made by PDML's author)*

## Intent

PAYDAY 3 mods loaded by PDML (the community mod loader, https://modworkshop.net/mod/59255) must be updated by hand: players re-download from ModWorkshop and replace folders. Players skip this, and after game patches they end up with broken or outdated mods.

This project is a **companion add-on** to PDML, written from scratch, that lets players see and install mod updates **from inside the game**, in the spirit of PAYDAY 2's in-game BLT mod manager. It does not modify PDML, use PDML's source, or depend on UE4SS (the community is moving away from UE4SS toward PDML-only setups).

## Goals

- In the main menu, players are told when mods have updates and can open a **Mod Updates** screen listing each outdated mod (name, installed → latest version, update note) with **Update** and **Update all** buttons.
- Downloads happen in the background while the game runs; the screen shows progress, then **"Restart to apply"**.
- On the next launch, downloaded updates are installed automatically before the game loads any mod files.
- Players launch the game normally (Steam / Epic / Xbox PC). No separate program to run.
- Works for every PDML mod whose `.uplugin` has a ModWorkshop `ModPageURL`.

## Non-goals

- Updating PDML itself (PDML's author ships "PDMLAutoUpdater" for that). The updater skips the `PDML` mod.
- Hot-reloading mods without a restart (not possible in a shipped UE5 game: mod files are held open and loaded assets cannot be swapped).
- Browsing or installing *new* mods; Nexus Mods or other sites; mods without a `ModPageURL`.
- A standalone launcher or separate window.

## Anti-goals (failure even if it "works")

- Slowing or blocking game launch noticeably, or the game failing to start because ModWorkshop is down/slow.
- Leaving a mod half-installed or deleted. Every install is all-or-nothing, with a backup of the previous version.
- Conflicting with PDML's own AutoUpdater (which is a `version.dll`).
- Running or loading any downloaded code; writing files outside the mod's own folder.
- Requiring UE4SS or hooking engine internals (fragile across game patches).

## Facts established (checked 2026-12-15 on the author's machine)

- **Engine:** PAYDAY 3 runs Unreal Engine **5.5.4** (read from save-file header). PDML mods are authored in **CrimeFactory**, the community's custom UE 5.5.4 editor (PDML docs: https://payday3-modding.github.io/Documentation/payday3-modding/index.html).
- **Mods layout:** `PAYDAY3/Mods/<ModName>/<ModName>.uplugin` plus `Content/Paks/{Windows,WinGDK}/*.pak|ucas|utoc`. `.uplugin` holds `VersionName`/`SemVersion` (e.g. `EA_0.1.7`) and `ModPageURL` (e.g. `https://modworkshop.net/mod/59255`).
- **ModWorkshop API (public, no auth):**
  - `GET https://api.modworkshop.net/mods/{id}` → includes `version`, `updated_at`.
  - `GET https://api.modworkshop.net/mods/{id}/files` → list of files with `name`, `version`, `desc`, `type` (e.g. `zip`), `size`, `created_at`, `download_url` (on `storage.modworkshop.net`). A mod page can have several files (PDML's page has both `PDML` and `PDMLAutoUpdater`).
- **Save files:** `%LOCALAPPDATA%\PAYDAY3\Saved\SaveGames\*.sav`. PDML stores each mod's settings there (`Settings_<Mod>_Category.sav`, class `/PDML/Blueprints/SaveGame/SaveGame_PDML_Settings.SaveGame_PDML_Settings_C`). Format: **standard UE GVAS with every byte XOR 0xFF**. Header after decoding: SaveGameFileVersion 3, UE4 package version 522, UE5 package version 1013, engine 5.5.4 changelist 0 branch `UE5`. Not compressed.
- **PDML capabilities (docs):** logic mods get a Mod Actor and can reach `BP_ModLoader` via `BPFL_ModLoader.GetModLoaderManager`; `BPFL_General.IsInMenu` detects the main menu. PDML's settings menu supports Toggle, Float, Color, Keybind, String, Multiple choice — **no button type**. PDML's "UI injector" for mod widgets is still in development.
- PDML's AutoUpdater uses the name `version.dll` in `Binaries/Win64` (and `WinGDK`).
- **Author's install (Steam):** `D:\SteamLibrary\steamapps\common\PAYDAY3\`; exe `PAYDAY3\Binaries\Win64\PAYDAY3-Win64-Shipping.exe`; mods in `PAYDAY3\Mods\` (16 mods incl. PDML). A **`winmm.dll` proxy is already present** in `Binaries\Win64` (from another mod, likely Gyro4All), so `winmm` is also off-limits as a proxy name.
- **Policy:** per the author, PAYDAY 3 flags modded clients as "modded" but does not ban; a DLL is acceptable on that basis.

## Approaches considered

1. **Launch-time window** (native window shown by a proxy DLL at startup). Robust, no UE work. Rejected as the primary UI: the author wants the update UI inside the game.
2. **In-game manager via UE4SS** (Lua/C++ hooks bridge an in-game button to download code). Rejected: UE4SS is being abandoned by the PD3 community, adds a dependency, breaks with game patches, may flag players as modded.
3. **Chosen: proxy DLL + PDML logic mod, bridged by save files.** The DLL does networking and file work; the in-game Blueprint mod shows the UI. They communicate only through `.sav` files using the engine's standard `SaveGameToSlot` / `LoadGameFromSlot`, so no engine hooking is needed. Installation of updates happens at next launch.

## Design

### Components

**A. Native proxy DLL ("the agent")** — C++, Visual Studio 2022, x64.
- Shipped for both `PAYDAY3/Binaries/Win64/` and `.../WinGDK/`.
- Uses a proxy name **other than `version.dll`**, so it coexists with PDML's AutoUpdater. It forwards all exports to the real system DLL. *(Builder's call which name, with these criteria: imported by the PAYDAY 3 shipping exe or loaded early from the exe's folder; not in KnownDLLs; not `dxgi`/`d3d11`/`d3d12` (ReShade and overlays use those); verify against the exe's import table.)*
- Must also work under Wine/Proton with a DLL override (document like PDML's AutoUpdater does).

**B. In-game mod ("the menu mod")** — a PDML logic mod built in CrimeFactory (UE 5.5.4), installed in `PAYDAY3/Mods/<UpdaterModName>/`.
- Defines two SaveGame Blueprint classes (state and request, below).
- Mod Actor: in the main menu (`IsInMenu`), loads the state slot. If updates exist, shows a small non-blocking toast ("3 mod updates available — press [key]"). The key is a PDML **Keybind setting**.
- **Mod Updates screen** (UMG widget, added to viewport): one row per mod — name, installed → latest version, update note, status / progress, **Update** button; plus **Update all**, **Ignore this version**, **Open mod page**, **Close**. Shows "Checking for updates…" until the state for the current launch arrives. After a download finishes: **"Restart to apply"**.
- PDML settings: keybind to open the screen; toggle "show update notification".

### Data flow (all files in `%LOCALAPPDATA%\PAYDAY3\Saved\SaveGames\`, GVAS + XOR 0xFF)

**State slot** (`ModUpdater_State.sav`), written only by the agent, read by the menu mod. Flat properties so the agent's GVAS writer stays simple (no nested structs):
- `SessionId` (String) — new value each launch; the menu ignores state from older sessions.
- `CheckComplete` (Bool)
- Parallel arrays, one index per mod: `ModFolder`, `DisplayName`, `InstalledVersion`, `LatestVersion`, `UpdateNote`, `ModPageUrl` (String arrays); `Status` (Int array: 0 up to date, 1 update available, 2 downloading, 3 downloaded/restart to apply, 4 error, 5 cannot auto-update, 6 ignored); `Progress` (Float array, 0–1); `ErrorText` (String array).

**Request slot** (`ModUpdater_Request.sav`), written only by the menu mod, read by the agent:
- `RequestId` (Int, increments on every request), `Action` (Int: 1 update, 2 ignore version, 3 un-ignore), `ModFolders` (String array).

The agent writes the state file to a temp name and atomically replaces it (`MoveFileEx` with replace) so the game never reads a partial file. The menu mod re-loads the state slot on a timer (about every 0.5–1 s) while the screen is open.

### Agent behavior

1. **On load (synchronous, before the engine mounts mods):** install staged updates from the previous session (file moves only, no network). Must finish before PDML enumerates `Mods/`. *(Builder's call how to do this safely relative to DllMain loader-lock rules, e.g. a minimal synchronous step or an early hook point; requirement: done before mod paks are opened, never blocks on network.)*
2. **Background thread (once per launch):** scan `Mods/*/*.uplugin`; skip `PDML`; for mods with a ModWorkshop `ModPageURL`, query the API (one mod and one files request per mod per launch; identify with a plain User-Agent such as `PD3ModUpdater/<version>`), compare versions, write the state slot with `CheckComplete = true`.
3. **Watch the request slot** (poll about every 1 s or use a directory change notification). On "update": download the chosen file to staging, report progress in the state slot, verify it extracts, mark status 3.
4. Exit cleanly with the game; an interrupted download leaves only staging debris, which is cleaned up next launch.

### Rules

- **Version comparison:** normalize both sides by stripping non-numeric prefixes such as `EA_`, `v`, `V`, then compare dotted numeric parts (`0.1.7` < `0.1.10`). If either side can't be parsed, treat *different strings* as "update available" (the player can ignore that version).
- **Which file to install from a mod page:** the newest file whose `name` matches the installed mod's folder or `.uplugin` name (case-insensitive); otherwise, if the page has exactly one file, that file; otherwise status 5 "cannot auto-update — open mod page".
- **Archive handling:** zip only. Other types (7z, rar) → status 5. Inside the zip, locate the folder containing a `.uplugin`; that folder's contents become the mod folder. Reject entries with absolute paths or `..` (zip slip). The `.uplugin` in the archive should match the installed mod's name; otherwise status 4.
- **Staging and backups** live outside `Mods/` so PDML never sees them: `%LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater\staging\<ModFolder>\` and `...\backup\<ModFolder>\` (keep only the last previous version). Ignore list and log (`ModUpdater.log`) also live there.
- **Install at launch:** move the current mod folder to backup, move staged folder into `Mods/`. If any step fails, restore the backup and record an error. Never leave the mod folder missing.
- **Downloads** only from `download_url` values returned by the API on `storage.modworkshop.net`. No downloaded file is ever executed or loaded by the agent.
- **Network failure** → status 4 with a short message; the game is unaffected.

### Install for players

Unzip into the game folder: DLL into `Binaries/Win64` (and `WinGDK`), mod folder into `Mods/`. Requires PDML. If the DLL is missing, the menu mod shows "updater component not installed" rather than "Checking…" forever (it detects this by no state file appearing for the current session within ~15 s).

## Risks and first build step

The design hinges on unverified points. The first build step is a spike that proves all of them, before anything else is built:

1. **Save-file round trip:** a `.sav` written outside the game by the agent loads correctly via `LoadGameFromSlot` in the menu mod, and a `.sav` the menu mod writes with `SaveGameToSlot` is readable by the agent (this also confirms the XOR 0xFF format is what vanilla `SaveGameToSlot` produces, not something PDML adds).
2. **In-game UI:** a PDML logic mod's Mod Actor can create a UMG widget, add it to the viewport in the main menu, and receive a keybind press (PDML Keybind setting).
3. **Proxy DLL name and timing:** pick the name (criteria above) from the shipping exe's import table; confirm it loads before the engine mounts anything. *Note: PDML itself is not a DLL; it is a cooked Blueprint plugin mounted by the engine. A DLL imported by the exe loads before engine initialization, so it runs before any mod pak is opened.* If no proxy name loads early enough, the fallback is installing staged updates when the game exits (after the engine shuts down), verified in the spike.
4. **File locks:** confirm mod paks are locked while the game runs (expected; confirms install-at-launch).

If (1) or (2) cannot be made to work, fall back to approach 1 (launch-time native window) for the UI, reusing all of the agent's check/download/install logic. If (3) has no working name and exit-time install also fails, stop and report.

## Calls made during review (builder may revisit)

- **Check timing (author's decision):** check ModWorkshop **once per game launch**, at startup only. Results are reused for the whole session; no periodic re-checks, no cache between launches, no "Check now" button.
- **Install location (author's decision, as far as possible):** everything lives in the updater's own `Mods/<UpdaterModName>/` folder **except one small loader stub** in `Binaries/Win64` (and `WinGDK`), which is unavoidable: the game does not load DLLs from `Mods/`, and Blueprint mods cannot download or move files. The stub only finds and loads the real agent DLL from `Mods/<UpdaterModName>/Binaries/` (and installs staged updates first, so this step has no network code). The stub is meant never to need updating; the agent and menu mod live in `Mods/`, so the updater can update itself through its own ModWorkshop page like any other mod. The release zip is laid out to the game's root folder (`Mods/...` and `PAYDAY3/Binaries/Win64/...`) so one extract installs both pieces, as with PDML's AutoUpdater.
- **Pre-install validation:** only check the archive contains a `.uplugin` whose name matches the installed mod. No engine-version or dependency checks.
- **WinGDK (Xbox PC):** build and ship the DLL for `WinGDK` too, but the spike and acceptance testing happen on the store(s) the author owns; WinGDK is best-effort until someone tests it.

## Acceptance ("done")

- With one outdated mod installed, launching the game normally shows the toast in the main menu; the keybind opens the screen listing it with correct versions and note.
- Clicking Update downloads with visible progress and shows "Restart to apply"; after restart the mod's `.uplugin` shows the new version and the mod loads in PDML.
- With ModWorkshop unreachable, the game launches as normal and the screen shows an error, not a hang.
- A corrupted or mismatched download never removes the working mod; the backup restores it.
- Installed alongside PDML's AutoUpdater, both work.
- Test platform: Steam (the author's store).
- Test target during development: a **dev override** in the agent (e.g. an `api_base_url` in a config file next to the DLL, absent in release builds' default config) pointing at a small local HTTP server that serves fake `/mods/{id}` and `/mods/{id}/files` JSON and zip files. This lets every flow be tested without a real ModWorkshop page. Before release, a final test against a real ModWorkshop test page (author is learning how to create one) with two uploaded versions.

## Tools needed

- **CrimeFactory** modkit (UE 5.5.4) — to build the menu mod.
- **Visual Studio 2022 Community** with "Desktop development with C++" — to build the agent DLL.
- **FModel** (optional) — to inspect PDML's cooked assets if needed.

## Left to the builder

Proxy DLL name (criteria above); HTTP and zip libraries (WinHTTP + a small zip library such as miniz are fine); GVAS writer/reader implementation; exact widget layout and styling (should match PAYDAY 3's menu look); polling intervals; log format; mod folder/display name.
