#include <mu/browse_state.h>

namespace mu {
GvasDoc ToGvas(const CatalogDoc& c, const GvasHeader& header) {
    GvasDoc d;
    d.header = header;
    d.saveClass = kCatalogClass;
    std::vector<int32_t> ids, badges;
    std::vector<std::string> names, authors, downloads, thumbs;
    for (const auto& t : c.tiles) {
        ids.push_back(t.modId);
        names.push_back(t.name);
        authors.push_back(t.author);
        downloads.push_back(t.downloads);
        thumbs.push_back(t.thumbPath);
        badges.push_back(t.badge);
    }
    d.props = {{"ForRequestId", c.forRequestId}, {"Status", c.status},       {"ErrorText", c.errorText},
               {"Page", c.page},                 {"TotalPages", c.totalPages}, {"ModId", ids},
               {"Name", names},                  {"Author", authors},        {"Downloads", downloads},
               {"ThumbPath", thumbs},            {"Badge", badges}};
    return d;
}

GvasDoc ToGvas(const DetailsDoc& x, const GvasHeader& header) {
    GvasDoc d;
    d.header = header;
    d.saveClass = kDetailsClass;
    std::vector<std::string> depNames;
    std::vector<int32_t> depStates;
    for (const auto& dep : x.deps) {
        depNames.push_back(dep.name);
        depStates.push_back(dep.state);
    }
    d.props = {{"ForRequestId", x.forRequestId},
               {"Status", x.status},
               {"ErrorText", x.errorText},
               {"ModId", x.modId},
               {"Name", x.name},
               {"Author", x.author},
               {"Version", x.version},
               {"Updated", x.updated},
               {"Downloads", x.downloads},
               {"ShortDesc", x.shortDesc},
               {"Description", x.description},
               {"PageUrl", x.pageUrl},
               {"ImagePath", x.imagePath},
               {"Action", x.action},
               {"ActionReason", x.actionReason},
               {"Progress", static_cast<double>(x.progress)},
               {"LinkFolder", x.linkFolder},
               {"DepName", depNames},
               {"DepState", depStates}};
    return d;
}
}
