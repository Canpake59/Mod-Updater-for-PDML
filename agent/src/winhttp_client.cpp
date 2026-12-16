#include "winhttp_client.h"

#include <fstream>
#include <memory>
#include <windows.h>
#include <winhttp.h>

namespace mu::agent {
namespace {
struct HandleCloser {
    void operator()(HINTERNET h) const { if (h) WinHttpCloseHandle(h); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

std::wstring Widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

struct Request {
    Handle session, connect, request;
    int status = 0;
    uint64_t contentLength = 0;
};

// Opens the request and reads the response headers; status stays 0 on network failure.
Request Open(const std::string& url, int timeoutMs) {
    Request r;
    std::wstring wurl = Widen(url);
    URL_COMPONENTS uc{sizeof(uc)};
    wchar_t host[256]{}, path[4096]{};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
    wchar_t extra[4096]{};
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return r;
    r.session.reset(WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!r.session) return r;
    WinHttpSetTimeouts(r.session.get(), timeoutMs, timeoutMs, timeoutMs, timeoutMs);
    r.connect.reset(WinHttpConnect(r.session.get(), host, uc.nPort, 0));
    if (!r.connect) return r;
    std::wstring object = std::wstring(path) + extra;
    DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    r.request.reset(WinHttpOpenRequest(r.connect.get(), L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!r.request) return r;
    if (!WinHttpSendRequest(r.request.get(), L"Accept: application/json\r\n", static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(r.request.get(), nullptr))
        return r;
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(r.request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    wchar_t len[32]{};
    DWORD lenSize = sizeof(len);
    if (WinHttpQueryHeaders(r.request.get(), WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, len, &lenSize,
                            WINHTTP_NO_HEADER_INDEX))
        r.contentLength = _wcstoui64(len, nullptr, 10);
    r.status = static_cast<int>(status);
    return r;
}

// Streams the body to sink; false on a read error.
template <class Sink>
bool ReadBody(HINTERNET req, Sink&& sink) {
    char buf[64 * 1024];
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(req, buf, sizeof(buf), &got)) return false;
        if (got == 0) return true;
        if (!sink(buf, got)) return false;
    }
}
}  // namespace

HttpResponse WinHttpClient::Get(const std::string& url) {
    auto r = Open(url, timeoutMs_);
    if (r.status == 0) return {};
    HttpResponse res{r.status, {}};
    constexpr size_t kMax = 8 * 1024 * 1024;
    if (!ReadBody(r.request.get(), [&](const char* p, DWORD n) {
            res.body.append(p, n);
            return res.body.size() <= kMax;
        }))
        return {};
    return res;
}

bool WinHttpClient::Download(const std::string& url, const std::filesystem::path& to, std::function<void(float)> progress,
                             uint64_t maxBytes) {
    auto r = Open(url, timeoutMs_);
    if (r.status != 200) return false;
    if (maxBytes && r.contentLength > maxBytes) return false;
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    uint64_t total = 0;
    bool ok = ReadBody(r.request.get(), [&](const char* p, DWORD n) {
        total += n;
        if (maxBytes && total > maxBytes) return false;  // stop reading
        out.write(p, n);
        if (progress && r.contentLength > 0) progress(static_cast<float>(static_cast<double>(total) / static_cast<double>(r.contentLength)));
        return static_cast<bool>(out);
    });
    out.close();
    if (!ok) { std::error_code ec; std::filesystem::remove(to, ec); return false; }
    if (!ok || (r.contentLength > 0 && total != r.contentLength)) return false;
    if (progress) progress(1.f);
    return true;
}
}  // namespace mu::agent
