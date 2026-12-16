#define _CRT_SECURE_NO_WARNINGS  // getenv in a dev tool
// Dev tool: runs the updater's real check against ModWorkshop (or a [dev] api_base_url) and prints each decision.
// Downloads nothing and writes nothing. Usage: mu_check <Mods folder> [api base]
#include <mu/checker.h>
#include <mu/ignore.h>
#include <mu/installed.h>
#include <cstdlib>
#include <mu/mods.h>
#include <cstdio>
#include "winhttp_client.h"

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: mu_check <Mods folder> [api base]"); return 2; }
    const std::string api = argc > 2 ? argv[2] : "https://api.modworkshop.net";
    mu::agent::WinHttpClient http;
    auto mods = mu::ScanMods(argv[1]);
    if (const char* la = std::getenv("LOCALAPPDATA"))  // same records the in-game updater uses
        mu::ApplyInstalledVersions(mods, mu::InstalledVersions::Load(std::filesystem::path(la) / "PAYDAY3/Saved/ModUpdater/installed.json"));
    auto state = mu::CheckForUpdates(mods, http, api, mu::IgnoreList{}, "dry-run");
    for (const auto& m : state.mods)
        std::printf("%-34s status %d  installed '%s'  latest '%s'  %s\n", m.folder.c_str(), static_cast<int>(m.status),
                    m.installedVersion.c_str(), m.latestVersion.c_str(), m.errorText.c_str());
    return 0;
}
