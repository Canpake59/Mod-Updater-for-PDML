# Crash helper: launch prompt and rollback

**Why.** A mod built for an older game version can crash PAYDAY 3 before the menu, every launch. The player then has
to find the culprit by hand. PAYDAY 3 already writes a crash report (`Saved/Crashes/*/CrashContext.runtime-xml`) whose
error message usually names the asset that failed, e.g. `/SightReticle/UI/WBP_SightSizeControls ... Bad export index`.
The first part of that path is the mod's plugin name.

**What the player sees.** At the launch after a crash that names a mod, before the game loads any mod, a Windows
dialog says which mod crashed the game and offers:

- **Update to the newest version** — first and default whenever ModWorkshop has a newer version (ignored versions
  included). A crash after a game update is usually an outdated mod, and the newer upload is the fix. The helper
  checks that one mod, then downloads it with a progress window and stages it; the loader installs it right after.
  If it fails, the dialog comes back without it. With no newer version, the dialog says so.
- **Roll back to the previous version** — only when the updater updated that mod and no launch since that update
  finished without a crash. The previous version comes back from the updater's backup, and the version that
  crashed is ignored (it is not offered again until the author uploads a newer one).
- **Turn the mod off** — the mod folder moves to `DisabledMods/` next to `Mods/` (same drive, one rename).
- **Keep it and start** — nothing changes.

Each crash report is asked about once. Crashes that name no mod (drivers, the game itself) and crashes of PDML
itself give no dialog; they are only logged. The updater screen lists turned-off mods with a TURN ON button, which
moves the folder back (loaded at the next launch).

**Approach chosen (user picked "launch prompt plus automatic rollback").** Considered: report only (doesn't help a
crash before the menu), prompt only, prompt plus rollback (picked).

**Calls made while designing (builder's):**
- The dialog runs in a small helper program (`ModUpdaterCrashCheck.exe`, next to the agent) that the loader starts
  and waits for. Showing a dialog inside the loader's start-up code can deadlock; a separate process cannot. The
  loader starts it only when a crash report newer than the last one handled exists, so a normal launch costs one
  folder listing.
- Finding the mod: the path's first part matched against each mod's .uplugin name. For `/Game/...` paths (a mod
  replacing a game file) each mod's .utoc is searched for the asset's file name; exactly one hit names the mod,
  otherwise no dialog.
- "No launch finished without a crash since the update": the loader keeps the last 20 launch times; a launch counts
  as crashed if a crash report is dated between it and the next launch. Install time is recorded per mod in
  installed.json (`installedAt`).
- On first use the crash marker starts at "now", so old crash reports never trigger a dialog.

**Non-goals.** Reading call stacks (no game symbols), uploading reports, crashes during gameplay that name no asset.
