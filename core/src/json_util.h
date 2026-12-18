#pragma once
// JSON helpers shared by the ModWorkshop parsers (mws.cpp, browse.cpp). Internal to mu_core.
#include <mu/mws.h>

#include <nlohmann/json.hpp>

namespace mu::detail {
using nlohmann::json;

inline std::string Str(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end()) return {};
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number()) return it->dump();
    return {};
}

inline int64_t Int(const json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_number_integer()) ? it->get<int64_t>() : 0;
}

inline bool Bool(const json& j, const char* key, bool fallback = false) {
    auto it = j.find(key);
    return (it != j.end() && it->is_boolean()) ? it->get<bool>() : fallback;
}

inline const json* Obj(const json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_object()) ? &*it : nullptr;
}

// One file record as in GET /mods/{id}/files, a mod's "download" or a dependency's "download_relation".
inline MwsFile FileFromJson(const json& f) {
    MwsFile m;
    m.id = Int(f, "id");
    m.name = Str(f, "name");
    m.version = Str(f, "version");
    m.desc = Str(f, "desc");
    m.type = Str(f, "type");
    m.createdAt = Str(f, "created_at");
    m.updatedAt = Str(f, "updated_at");
    m.downloadUrl = Str(f, "download_url");
    m.label = Str(f, "label");
    m.size = Int(f, "size");
    return m;
}
}
