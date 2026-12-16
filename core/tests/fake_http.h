#pragma once
#include <mu/http.h>

#include <fstream>
#include <map>

struct FakeHttp : mu::IHttp {
    std::map<std::string, mu::HttpResponse> responses;     // url -> response
    std::map<std::string, std::string> downloads;          // url -> file bytes
    int downloadCalls = 0;
    std::function<void(const std::string&)> onGet, onDownload;  // run before answering
    mu::HttpResponse Get(const std::string& url) override {
        if (onGet) onGet(url);
        auto it = responses.find(url);
        return it == responses.end() ? mu::HttpResponse{404, "{}"} : it->second;
    }
    bool Download(const std::string& url, const std::filesystem::path& to, std::function<void(float)> progress,
                  uint64_t maxBytes = 0) override {
        ++downloadCalls;
        if (onDownload) onDownload(url);
        auto it = downloads.find(url);
        if (it == downloads.end()) return false;
        if (maxBytes && it->second.size() > maxBytes) return false;
        std::ofstream(to, std::ios::binary) << it->second;
        if (progress) { progress(0.5f); progress(1.f); }
        return true;
    }
};
