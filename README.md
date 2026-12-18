# Mod Updater for PDML

An unofficial companion add-on for [PDML](https://modworkshop.net/mod/59255), the PAYDAY 3 mod loader. It checks installed PDML mods against their ModWorkshop pages once per game start, lets players update them from an in-game screen (F7), and installs updates at the next start. Players can also browse ModWorkshop's PDML mods in the game and download new ones (with their required mods), installed at the next start. After a crash, it names the mod the game's crash report points to and offers to update it, roll it back, turn it off, or keep it.

Player instructions are in [tools/README.txt](tools/README.txt), which ships in the release zip.

## How it fits together

- `stub/`: `dsound.dll`, a proxy loaded from `PAYDAY3/Binaries/Win64`. At launch it runs the crash check, installs staged updates before PDML loads any mod, then loads the agent.
- `agent/`: `ModUpdaterAgent.dll` (checks ModWorkshop and downloads updates in the background) and `ModUpdaterCrashCheck.exe` (the crash window).
- `core/`: shared library: version comparison, ModWorkshop API, mod scanning, install and rollback, crash-report reading, UE save-file (GVAS) I/O.
- `menu-mod/`: generator for the Blueprint menu mod built in the PAYDAY 3 modkit with CrimeFactory. The agent and the menu talk through `.sav` files.
- `tools/package.ps1`: builds the release zip.

## Building

Visual Studio 2022 (C++), CMake 3.25+:

```
cmake -S . -B build
cmake --build build --config Release
build/core/Release/mu_core_tests.exe
build/agent/Release/mu_agent_tests.exe
```

The menu mod is forged in the community [PD3-Modkit](https://github.com/PAYDAY3-Modding/PD3-Modkit) with CrimeFactory.

It only contacts ModWorkshop (`api.modworkshop.net`, `storage.modworkshop.net`) and sends no personal data.

## AI disclosure

Most of the code was written by an AI coding assistant (Claude) under the author's direction. The design decisions and in-game testing were the author's.

## License

MIT, see [LICENSE](LICENSE). Bundled libraries: miniz and nlohmann/json (MIT), doctest (MIT, tests only).
