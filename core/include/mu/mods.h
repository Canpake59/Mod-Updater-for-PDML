#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mu {
struct ModInfo {
    std::string folder;       // folder name under Mods/
    std::string upluginName;  // .uplugin file stem
    std::string displayName;  // FriendlyName, else upluginName
    std::string version;      // VersionName, else SemVersion, else ""
    std::string modPageUrl;
    std::optional<int> mwsId;
    // Set by ApplyInstalledVersions when files the updater installed have changed since (likely updated by hand).
    bool changedByHand = false;
};

std::optional<int> ParseModWorkshopId(std::string_view url);
std::optional<ModInfo> ReadUplugin(const std::filesystem::path& upluginFile);
// Returns every mod folder under modsDir that contains a .uplugin, except "PDML". Links in
// modsDir/ModUpdater/ModLinks.txt ("Folder = https://modworkshop.net/mod/<id>" per line, # comments) are applied.
std::vector<ModInfo> ScanMods(const std::filesystem::path& modsDir);
// Appends "<folder> = <url>" to the links file (created with a "# Folder = ModWorkshop page" line if missing).
// False, file unchanged, when a line for that folder already exists (case-insensitive).
bool AppendModLink(const std::filesystem::path& linksFile, std::string_view folder, std::string_view url);
}
