#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace mu {
struct HttpResponse {
    int status = 0;  // 0 = network failure
    std::string body;
};

class IHttp {
public:
    virtual ~IHttp() = default;
    virtual HttpResponse Get(const std::string& url) = 0;
    // maxBytes > 0: fail (and stop reading) once the file is larger than that.
    virtual bool Download(const std::string& url, const std::filesystem::path& to, std::function<void(float)> progress,
                          uint64_t maxBytes = 0) = 0;
};
}
