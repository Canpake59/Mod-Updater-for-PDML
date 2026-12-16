#include <mu/version.h>

#include <algorithm>
#include <cctype>
#include <optional>
#include <vector>

namespace mu {
namespace {
std::string_view Trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

// Returns the dotted numeric part after any leading non-digit prefix, or nullopt.
std::optional<std::string> NumericPart(std::string_view s) {
    s = Trim(s);
    size_t i = 0;
    while (i < s.size() && !std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
    if (i == s.size()) return std::nullopt;
    size_t j = i;
    while (j < s.size()) {
        if (std::isdigit(static_cast<unsigned char>(s[j]))) { ++j; continue; }
        if (s[j] == '.' && j + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[j + 1]))) { ++j; continue; }
        break;
    }
    return std::string(s.substr(i, j - i));
}

std::vector<long long> Parts(const std::string& v) {
    std::vector<long long> out;
    long long cur = 0;
    for (char c : v) {
        if (c == '.') { out.push_back(cur); cur = 0; }
        else cur = cur * 10 + (c - '0');
    }
    out.push_back(cur);
    return out;
}

std::string Lower(std::string_view s) {
    std::string r(s);
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return r;
}
}  // namespace

std::string NormalizeVersion(std::string_view v) {
    if (auto n = NumericPart(v)) return *n;
    return std::string(Trim(v));
}

int CompareVersions(std::string_view installed, std::string_view latest) {
    auto a = NumericPart(installed), b = NumericPart(latest);
    if (a && b) {
        auto pa = Parts(*a), pb = Parts(*b);
        size_t n = std::max(pa.size(), pb.size());
        pa.resize(n, 0);
        pb.resize(n, 0);
        for (size_t i = 0; i < n; ++i)
            if (pa[i] != pb[i]) return pa[i] < pb[i] ? -1 : 1;
        return 0;
    }
    // Unparseable: equal strings are the same version; anything else counts as "latest is newer".
    return Lower(Trim(installed)) == Lower(Trim(latest)) ? 0 : -1;
}

bool IsUpdateAvailable(std::string_view installed, std::string_view latest) {
    return CompareVersions(installed, latest) < 0;
}
}  // namespace mu
