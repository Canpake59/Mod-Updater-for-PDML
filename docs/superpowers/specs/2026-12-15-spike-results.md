# Spike results (Task 0)

*Date: 2026-12-15 · Machine: author's PC, Steam, PAYDAY 3 at `D:\SteamLibrary\steamapps\common\PAYDAY3`*

## 1. Proxy DLL name — `dsound.dll`

`dumpbin /dependents PAYDAY3-Win64-Shipping.exe` lists, among others: `DSOUND.dll`, `HID.DLL`, `WINHTTP.dll`, `WINMM.dll`, `VERSION.dll`, `XINPUT1_4.dll`, `dxgi.dll`, `d3d11.dll`, `d3d12.dll`. None of `dsound`, `hid`, `winhttp` is in KnownDLLs.

Chosen: **`dsound.dll`** — 12 exports (all forwarded in `proxy/dsound_forward.cpp` + `proxy/dsound.def`, same ordinals as System32). Rejected: `winhttp` (the agent itself uses WinHTTP), `hid` (controller/gyro mods read input through it), `winmm` (Gyro4All), `version` (PDML AutoUpdater), `dxgi`/`d3d*` (ReShade/overlays). `xinput1_3`/`dinput8` are not imported.

## 2. Load timing — PASS

`spike/LoadProbe` (dsound.dll that only logs from DllMain) installed in `Binaries\Win64`, game launched from Steam to main menu:

- Game process start: 21:44:01.720 local
- Probe DllMain: 21:44:01.735 local (`probe.log`), same PID 14004
- Process modules: both `...\Binaries\Win64\DSOUND.dll` (probe) and `C:\WINDOWS\system32\dsound.dll` (real, loaded by the forwarder) present; game reached the main menu normally with mods active.

Because the exe imports dsound.dll statically, its DllMain runs before the exe entry point, i.e. before engine init and before any pak/IoStore mount. Installing staged updates from the stub's DllMain therefore happens before mod files are opened.

Note: the shipping build writes no `PAYDAY3.log`, so mount times could not be read from a game log; the ordering above follows from static import loading.

## 3. File locks — CONFIRMED (install must happen at launch)

With the game at the main menu, on `Mods\NoCameraShake`:

- `NoCameraShake_P.ucas`: rename **fails** ("being used by another process")
- Mod folder: rename **fails** (access denied)
- `.pak` and `.utoc`: rename succeeds (reverted immediately) — irrelevant, the `.ucas` and folder are locked.

## 4–5. In-game save round trip — PASS (byte-identical)

Test mod `ModUpdaterSpike` (CrimeFactory Logic Mod template, source in the modkit at `Mods/ModUpdaterSpike`):

- `SaveGame_ModUpdaterSpike` (made by `spike/editor/make_spike_savegame.py`): S string, B bool, I int, SA string array, IA int array, FA "Float" array.
- `BP_ModUpdaterSpike` BeginPlay: Print to Mod Loader → Load Game from Slot `ModUpdater_Spike_Agent` → Save Game to Slot `ModUpdater_Spike_Echo`.

`gvas_probe spike-agent` (our writer, header taken from a PDML save) wrote `ModUpdater_Spike_Agent.sav` with
non-default values for every property. At the main menu the game loaded it and saved it as `ModUpdater_Spike_Echo.sav`.
The echo is **byte-identical** to our file, so the game reads what we write and writes exactly what we parse.
Both files are golden test data (`core/tests/data/gvas/spike_agent.sav`, `spike_game_echo.sav`).

Findings that change the plan:

- **Blueprint "Float" is a double in UE 5.5.** It serializes as `ArrayProperty<DoubleProperty>`. GVAS now models
  `double` and `std::vector<double>`; State `Progress` must be written as doubles.
- **Default-valued properties are omitted.** UE delta-serializes against the class defaults, so a property still at its
  default (0, false, empty string or array) is absent from a game-written save (PDML's empty settings save has no
  properties at all). Reading a Request save must treat a missing property as its default, never as an error.
- **Forge output is a release zip.** CrimeFactory writes `<modkit>/Saved/ArchivedPlugins/Windows/<Mod>.zip` with the
  plugin files at the archive root (no top folder) and paks under both `Content/Paks/Windows` and `WinGDK`. Kept as
  `core/tests/data/zips/ModUpdaterSpike_forged.zip`; extraction is tested against it.
- The mod actor's BeginPlay runs at the main menu with "Copy Mods To Game" off, by installing the zip into `Mods/` by hand.
