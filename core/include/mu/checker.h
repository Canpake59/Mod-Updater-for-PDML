#pragma once
#include <mu/http.h>
#include <mu/ignore.h>
#include <mu/mods.h>
#include <mu/state.h>

#include <functional>
#include <string_view>
#include <vector>

namespace mu {
StateDoc CheckForUpdates(const std::vector<ModInfo>& mods, IHttp& http, std::string_view apiBase,
                         const IgnoreList& ignore, std::string sessionId, const std::function<void()>& afterEach = {});
}
