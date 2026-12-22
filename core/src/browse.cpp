#include <mu/browse.h>
#include <mu/version.h>

#include "json_util.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace mu {
namespace {
using nlohmann::json;
using detail::Bool;
using detail::Int;
using detail::Obj;
using detail::Str;

std::string AuthorOf(const json& mod) {
    const json* user = Obj(mod, "user");
    return user ? Str(*user, "name") : std::string{};
}

std::string ThumbOf(const json& mod) {
    const json* t = Obj(mod, "thumbnail");
    return t ? Str(*t, "file") : std::string{};
}

std::optional<MwsFile> PrimaryOf(const json& mod) {
    for (const char* key : {"download", "download_relation"})
        if (const json* f = Obj(mod, key)) return detail::FileFromJson(*f);
    return std::nullopt;
}

void PercentEncode(std::string& out, std::string_view s) {
    static const char* hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
}
}  // namespace

std::optional<MwsListPage> ParseListResponse(std::string_view text) {
    auto j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return std::nullopt;
    auto data = j.find("data");
    if (data == j.end() || !data->is_array()) return std::nullopt;
    MwsListPage page;
    for (const auto& m : *data) {
        if (!m.is_object()) continue;
        MwsListItem item;
        item.id = Int(m, "id");
        item.name = Str(m, "name");
        item.author = AuthorOf(m);
        item.thumbFile = ThumbOf(m);
        item.downloads = Int(m, "downloads");
        item.disableModManagers = Bool(m, "disable_mod_managers");
        item.hasDownload = Bool(m, "has_download", true);
        if (item.id > 0) page.mods.push_back(std::move(item));
    }
    if (const json* meta = Obj(j, "meta")) {
        page.page = static_cast<int>(std::max<int64_t>(1, Int(*meta, "current_page")));
        page.lastPage = static_cast<int>(std::max<int64_t>(1, Int(*meta, "last_page")));
        page.total = Int(*meta, "total");
    }
    return page;
}

std::optional<MwsModDetails> ParseModDetails(std::string_view text) {
    auto j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || Int(j, "id") <= 0) return std::nullopt;
    MwsModDetails d;
    d.id = Int(j, "id");
    d.name = Str(j, "name");
    d.author = AuthorOf(j);
    d.primary = PrimaryOf(j);
    d.version = Str(j, "version");
    if (d.version.empty() && d.primary) d.version = d.primary->version;
    d.updatedAt = Str(j, "bumped_at");  // when the files last changed; updated_at moves with download counts
    if (d.updatedAt.empty()) d.updatedAt = Str(j, "updated_at");
    d.shortDesc = Str(j, "short_desc");
    d.desc = Str(j, "desc");
    d.pageUrl = Str(j, "page_url");
    if (d.pageUrl.empty()) d.pageUrl = "https://modworkshop.net/mod/" + std::to_string(d.id);
    d.thumbFile = ThumbOf(j);
    d.downloads = Int(j, "downloads");
    d.disableModManagers = Bool(j, "disable_mod_managers");
    if (auto deps = j.find("dependencies"); deps != j.end() && deps->is_array()) {
        for (const auto& dep : *deps) {
            if (!dep.is_object()) continue;
            MwsDependency x;
            x.optional = Bool(dep, "optional");
            x.offsite = Bool(dep, "offsite");
            x.url = Str(dep, "url");
            x.name = Str(dep, "name");
            x.modId = Int(dep, "mod_id");
            if (const json* mod = Obj(dep, "mod")) {
                if (x.modId == 0) x.modId = Int(*mod, "id");
                if (auto n = Str(*mod, "name"); !n.empty()) x.name = n;
                x.disableModManagers = Bool(*mod, "disable_mod_managers");
                x.primary = PrimaryOf(*mod);
            }
            d.deps.push_back(std::move(x));
        }
    }
    return d;
}

std::string ListUrl(std::string_view apiBase, std::string_view query, int sort, int page, int category) {
    static const char* sorts[] = {"downloads", "bumped_at", "published_at", "likes", "name"};
    const char* s = (sort >= 0 && sort < 5) ? sorts[sort] : sorts[0];
    std::string url(apiBase);
    url += "/games/853/mods?limit=12&page=" + std::to_string(page < 1 ? 1 : page) + "&sort=" + s + "&tags%5B%5D=98";
    if (category > 0) url += "&category_id=" + std::to_string(category);
    if (!query.empty()) {
        url += "&query=";
        PercentEncode(url, query);
    }
    return url;
}

std::string FormatCount(int64_t n) {
    if (n < 1000) return std::to_string(n < 0 ? 0 : n);
    auto tenths = [](int64_t v, int64_t unit) { return (v * 10 + unit / 2) / unit; };
    int64_t t = tenths(n, 1000);
    const char* suffix = "k";
    if (t >= 10000) {
        t = tenths(n, 1000000);
        suffix = "M";
    }
    return std::to_string(t / 10) + "." + std::to_string(t % 10) + suffix;
}

std::string TileName(std::string_view name) {
    constexpr size_t kMax = 40;
    std::vector<size_t> starts;  // byte offset of each character
    for (size_t i = 0; i < name.size(); ++i)
        if ((static_cast<unsigned char>(name[i]) & 0xC0) != 0x80) starts.push_back(i);
    if (starts.size() <= kMax) return std::string(name);
    std::string_view cut = name.substr(0, starts[kMax - 1]);
    size_t space = cut.rfind(' ');
    if (space != std::string_view::npos && space >= cut.size() / 2) cut = cut.substr(0, space);
    while (!cut.empty() && cut.back() == ' ') cut.remove_suffix(1);
    return std::string(cut) + "\u2026";
}
}

namespace mu {
namespace {
bool StartsWith(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

bool IsBbTag(std::string_view name) {
    static const char* tags[] = {"b", "i", "u", "s", "url", "img", "color", "size", "quote", "code", "spoiler",
                                 "center", "left", "right", "list", "h1", "h2", "h3", "h4", "h5", "h6", "*"};
    std::string lower;
    for (char c : name) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* t : tags)
        if (lower == t) return true;
    return false;
}

// Inline markup of one line: links, images, BBCode tags, emphasis and code markers.
// ModWorkshop's colour shorthand: {#RGB}, {#RRGGBB} or {#RRGGBBAA}. Returns its length, or 0.
size_t ColourTagLength(std::string_view s) {
    if (!StartsWith(s, "{#")) return 0;
    size_t n = 2;
    while (n < s.size() && std::isxdigit(static_cast<unsigned char>(s[n]))) ++n;
    const size_t digits = n - 2;
    if (n < s.size() && s[n] == '}' && (digits == 3 || digits == 6 || digits == 8)) return n + 1;
    return 0;
}

std::string Inline(std::string_view in) {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        if (const size_t tag = ColourTagLength(in.substr(i))) {
            i += tag;
            continue;
        }
        const bool image = in[i] == '!' && i + 1 < in.size() && in[i + 1] == '[';
        if (in[i] == '[' || image) {
            const size_t open = image ? i + 1 : i;
            const size_t close = in.find(']', open);
            if (close != std::string_view::npos) {
                // [text](url) or ![alt](url)
                if (close + 1 < in.size() && in[close + 1] == '(') {
                    const size_t end = in.find(')', close + 2);
                    if (end != std::string_view::npos) {
                        if (!image) out += Inline(in.substr(open + 1, close - open - 1));
                        i = end + 1;
                        continue;
                    }
                }
                // [tag], [/tag], [tag=...]
                std::string_view inner = in.substr(open + 1, close - open - 1);
                if (!image) {
                    std::string_view name = inner;
                    if (!name.empty() && name.front() == '/') name.remove_prefix(1);
                    name = name.substr(0, name.find('='));
                    if (IsBbTag(name)) {
                        i = close + 1;
                        continue;
                    }
                }
            }
        }
        if (StartsWith(in.substr(i), "**") || StartsWith(in.substr(i), "__") || StartsWith(in.substr(i), "~~")) {
            i += 2;
            continue;
        }
        if (in[i] == '*' || in[i] == '`') {
            ++i;
            continue;
        }
        out += in[i++];
    }
    return out;
}
}  // namespace

namespace {
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// Reads "1", "1.2", "1.2.0"... at the start of s; "" when s starts with none or it looks like a date (a part of 4
// digits or more).
std::string_view NumberAt(std::string_view s) {
    size_t n = 0, part = 0;
    while (n < s.size()) {
        if (IsDigit(s[n])) {
            if (++part > 3) return {};
            ++n;
        } else if (s[n] == '.' && part && n + 1 < s.size() && IsDigit(s[n + 1])) {
            part = 0;
            ++n;
        } else {
            break;
        }
    }
    return s.substr(0, n);
}

// "1.1 -> 1.2" is about 1.2.
std::string_view AfterArrow(std::string_view number, std::string_view rest) {
    rest = Trim(rest);
    for (const char* arrow : {"->", "=>", "\u2192"}) {
        if (!StartsWith(rest, arrow)) continue;
        rest = Trim(rest.substr(std::string_view(arrow).size()));
        if (StartsWith(rest, "v")) rest.remove_prefix(1);
        const auto to = NumberAt(rest);
        if (!to.empty()) return to;
    }
    return number;
}

struct VersionHeading {
    std::string version;  // empty: not the heading of a version
    size_t level = 0;     // of a markdown heading (number of #), else 0
};

// Authors write versions as "# v1.2: ...", "## [1.2.0] - date", "**1.2** - ...", "1.2 -", "Version 1.2:", a spoiler
// "!!!My mod 1.2" and so on. A list item or a sentence that mentions a version is not a heading.
VersionHeading ParseHeading(std::string_view line) {
    VersionHeading h;
    line = Trim(line);
    if (line.size() > 1 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ') return h;
    bool marked = false;
    if (StartsWith(line, "!!!")) {
        marked = true;
        line = Trim(line.substr(3));
    }
    const size_t hashes = std::min(line.find_first_not_of('#'), line.size());
    if (hashes && hashes < line.size() && line[hashes] == ' ') {
        marked = true;
        h.level = hashes;
        line = Trim(line.substr(hashes));
    }
    if (line.size() > 4 && StartsWith(line, "**") && line.ends_with("**")) marked = true;

    std::string plain = Inline(line);
    std::string lower;
    for (char c : plain) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string_view text = Trim(lower);

    // The version comes first, perhaps after "v", "Version" or "Update", and is the whole line or followed by a
    // separator.
    std::string_view s = text;
    if (StartsWith(s, "[") || StartsWith(s, "(")) s.remove_prefix(1);
    bool named = false;
    for (bool more = true; more;) {
        more = false;
        for (const char* word : {"version", "update", "release", "patch", "hotfix", "ver.", "ver", "v"}) {
            if (!StartsWith(s, word)) continue;
            s = Trim(s.substr(std::string_view(word).size()));
            named = more = true;
            break;
        }
    }
    const auto first = NumberAt(s);
    if (!first.empty() && (named || first.find('.') != std::string_view::npos)) {
        std::string_view rest = s.substr(first.size());
        if (StartsWith(rest, "]") || StartsWith(rest, ")")) rest.remove_prefix(1);
        rest = Trim(rest);
        bool separated = rest.empty();
        for (const char* sep : {":", "-", "\u2013", "\u2014", "(", "[", "|", "=>", "\u2192"})
            separated = separated || StartsWith(rest, sep);
        if (separated) {
            h.version = AfterArrow(first, rest);
            return h;
        }
    }
    if (!marked) return h;

    // A marked line may name the mod first: "Early Access v0.1.7". "Updated for game version 3.12" names no version
    // of the mod.
    std::string word;
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (IsDigit(c)) {
            const auto number = NumberAt(text.substr(i));
            const bool joined = !word.empty() && word != "v";  // "UE5.5"
            if (!number.empty() && !joined && (word == "v" || number.find('.') != std::string_view::npos)) {
                h.version = AfterArrow(number, text.substr(i + number.size()));
                return h;
            }
            while (i < text.size() && (IsDigit(text[i]) || text[i] == '.')) ++i;
            word = "#";  // whatever follows directly is joined to this number
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c))) {
            word += c;
        } else {
            for (const char* other : {"for", "game", "from", "since", "requires", "required", "with"})
                if (word == other) return h;
            word.clear();
        }
        ++i;
    }
    return h;
}

bool IsSeparator(std::string_view line) {
    line = Trim(line);
    return line == "!!!" || line.find_first_not_of("-*_= ") == std::string_view::npos;  // blank lines too
}
}  // namespace

std::string ChangelogForUpdate(std::string_view changelog, std::string_view installed, std::string_view latest) {
    auto known = [](std::string_view v) {
        return !StartsWith(v, "upload ") && std::any_of(v.begin(), v.end(), IsDigit);
    };
    if (!known(latest)) return std::string(changelog);
    const bool onlyLatest = !known(installed) || CompareVersions(installed, latest) >= 0;

    std::string out;
    bool wanted = false;
    size_t level = 0;
    std::vector<std::string_view> lines;
    auto finish = [&] {
        while (!lines.empty() && IsSeparator(lines.back())) lines.pop_back();
        for (size_t i = 0; i < lines.size(); ++i) {
            if (i) out += '\n';
            else if (!out.empty()) out += "\n\n";
            out += lines[i];
        }
        lines.clear();
    };
    for (size_t pos = 0; pos <= changelog.size();) {
        size_t nl = changelog.find('\n', pos);
        if (nl == std::string_view::npos) nl = changelog.size();
        std::string_view line = changelog.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        pos = nl + 1;
        const auto h = ParseHeading(line);
        if (!h.version.empty()) {
            finish();
            const int toLatest = CompareVersions(h.version, latest);
            wanted = onlyLatest ? toLatest == 0 : toLatest <= 0 && CompareVersions(installed, h.version) < 0;
            level = h.level;
        } else if (h.level && h.level < level) {
            finish();
            wanted = false;  // "# Older versions" ends the "## 1.2" before it
        }
        if (wanted) lines.push_back(line);
    }
    finish();
    return out.empty() ? std::string(changelog) : out;
}

std::string DescToPlainText(std::string_view text, size_t maxChars) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string_view::npos) nl = text.size();
        std::string_view line = Trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (StartsWith(line, "```") || line == "!!!") continue;  // fences go, their content stays
        // "!!!Title" opens a spoiler: keep its title
        if (StartsWith(line, "!!!") && line[3] != '!') line = Trim(line.substr(3));
        while (StartsWith(line, ">")) line = Trim(line.substr(1));
        if (StartsWith(line, "#")) {
            size_t n = line.find_first_not_of('#');
            if (n == std::string_view::npos || line[n] == ' ') line = Trim(line.substr(n == std::string_view::npos ? line.size() : n));
        }
        std::string prefix;
        if (line.size() > 1 && (line[0] == '-' || line[0] == '*' || line[0] == '+') && line[1] == ' ') {
            prefix = "• ";
            line = Trim(line.substr(2));
        }
        std::string s = prefix + Inline(line);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        if (s.empty() && (lines.empty() || lines.back().empty())) continue;  // at most one blank line in a row
        lines.push_back(std::move(s));
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i) out += '\n';
        out += lines[i];
    }
    if (out.size() > maxChars) {
        size_t cut = maxChars;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;  // UTF-8 boundary
        out.resize(cut);
        out += "… (more on the mod page)";
    }
    return out;
}
}
