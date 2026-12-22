Mod Updater for PDML (PAYDAY 3)
================================

Checks your PDML mods for updates on ModWorkshop once each time the game starts. A notice
appears in the main menu when updates are available; press F7 to open the Mod Updates screen.
Click Update (or Update all), then restart PAYDAY 3: downloaded updates are installed as the
game starts. You can also browse ModWorkshop's PDML mods in the game and download new ones.

Requires PDML.

INSTALL
-------
1. Find the game's install folder: in Steam, right-click PAYDAY 3 > Manage > Browse local files.
   It contains a folder named PAYDAY3.
2. Extract this zip into that folder, so the zip's PAYDAY3 folder merges with the game's.
   This adds:
     PAYDAY3\Binaries\Win64\dsound.dll        (small loader; also WinGDK for Xbox PC)
     PAYDAY3\Mods\ModUpdater\                 (the updater itself)
3. Start the game.

Settings (PDML's mod settings, "Mod Updater"):
  - turn the main-menu update notice on or off (on by default)
  - the key that opens Mod Updates (F7 by default)

WHICH MODS CAN BE UPDATED
-------------------------
A mod is updated automatically when its .uplugin has a ModPageURL pointing at its ModWorkshop
page (https://modworkshop.net/mod/<id>) and the page's latest file is a zip of the mod folder.
Other mods are listed as "Can't update automatically". Ignore hides an update until you
Unignore it.

To read what changed, click a mod that has an update anywhere but its buttons: what its ModWorkshop
changelog says about the versions newer than yours opens below it. Click again to close it. When the
updater can't tell the versions in a changelog apart, it shows all of it.

If a mod has a ModWorkshop page but its .uplugin has no ModPageURL, add the link yourself in
PAYDAY3\Mods\ModUpdater\ModLinks.txt (create it with Notepad if it isn't there), one line per mod:
  Moolah = https://modworkshop.net/mod/47754
The name on the left is the mod's folder name in PAYDAY3\Mods. Lines starting with # are ignored.
The file is read when the game starts, and it isn't replaced when you install a new version of the
updater or of the mod. When a mod page has several files, the updater installs the one named like
the mod or labelled PDML, never one labelled PAK.

BROWSING MODWORKSHOP
--------------------
In Mod Updates (F7), BROWSE MODWORKSHOP shows the PDML mods for PAYDAY 3 on ModWorkshop, 12 a
page: search (type, then press Enter), pick an order (most downloaded, recently updated, newest,
most liked, name) or a category (music, interface, audio, weapons and more) from the boxes that
open under those buttons, and page through them. Click a mod for its details, then DOWNLOAD.
Its required mods are downloaded with it. Everything downloaded is installed the next time
PAYDAY 3 starts, and the updater keeps it up to date from then on.

Nothing is fetched from ModWorkshop for browsing until you open the tab.

Some mods say SITE ONLY and offer OPEN MOD PAGE instead of DOWNLOAD. The reason is shown under
the button:
  - the author asks for downloads from the site only
  - the download is a rar or 7z archive, or a PAK mod rather than a PDML mod
  - the page has several files and none is clearly the PDML version
  - the download contains program files (.dll, .exe and the like); the updater never installs those
  - you already have a folder with that name in Mods
If a required mod can't be installed this way, the details say which one; get it from its page.

INSTALLED (UNLINKED) means a mod with that name is in your Mods folder but the updater doesn't
know its page: LINK TO THIS PAGE in its details adds it to ModLinks.txt so it gets updates.

Pictures are cached in %LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater\thumbs (pictures unused for 30
days are deleted, and the folder is kept under 100 MB).

IF A MOD CRASHES THE GAME
-------------------------
After a crash, the game's crash report usually names the mod that caused it (most often a mod
made for an older game version, after a game update). At the next start, before any mod is
loaded, a window names that mod and offers:
  - Update to the newest version   when ModWorkshop has one (usually the fix)
  - Roll back                      only when the updater just updated that mod and every start
                                   since has crashed
  - Turn the mod off               moves it to PAYDAY3\DisabledMods; turn it back on with
                                   TURN ON in the Mod Updates screen (F7)
  - Keep it and start              changes nothing
Each crash is asked about once. Crashes that name no mod (graphics drivers, the game itself, PDML)
are only logged. If nobody answers within 15 minutes, the game starts with nothing changed.

LINUX / STEAM DECK (PROTON)
---------------------------
Add this to PAYDAY 3's launch options so the loader is used:
  WINEDLLOVERRIDES="dsound=n,b" %command%

UNINSTALL
---------
Delete PAYDAY3\Binaries\Win64\dsound.dll (and WinGDK\dsound.dll) and PAYDAY3\Mods\ModUpdater.
Mods turned off after a crash are in PAYDAY3\DisabledMods (move them back into Mods to keep them).
Logs and downloads live in %LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater (safe to delete).

TROUBLESHOOTING
---------------
"The updater component is not installed": dsound.dll is missing from PAYDAY3\Binaries\Win64,
or another tool replaced it. Logs: %LOCALAPPDATA%\PAYDAY3\Saved\ModUpdater\ModUpdater.log
and ModUpdater.install.log (which also records each crash-dialog answer).

LICENSE
-------
Mod Updater for PDML is released under the MIT License. Source: see the mod page.
It includes these open-source libraries, both under the MIT License:
  miniz           Copyright 2013-2014 RAD Game Tools and Valve Software,
                  Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC
  JSON for Modern C++ (nlohmann/json)   Copyright 2013-2023 Niels Lohmann
