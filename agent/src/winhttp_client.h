#pragma once
#include <mu/http.h>

namespace mu::agent {
// HTTP(S) over WinHTTP, redirects followed. Timeouts per step (resolve/connect/send/receive): 10 s by default.
class WinHttpClient : public IHttp {
public:
    explicit WinHttpClient(int timeoutMs = 10000) : timeoutMs_(timeoutMs) {}
    HttpResponse Get(const std::string& url) override;
    bool Download(const std::string& url, const std::filesystem::path& to, std::function<void(float)> progress,
                  uint64_t maxBytes = 0) override;

private:
    int timeoutMs_;
};
inline constexpr const wchar_t* kUserAgent = L"PD3ModUpdater/0.1.0";
}
