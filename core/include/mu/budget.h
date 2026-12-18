#pragma once
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>

namespace mu {
// Keeps ModWorkshop API use under its rate limit (90 a minute; we allow 60). Not thread-safe: guard it.
class RequestBudget {
public:
    using Clock = std::chrono::steady_clock;
    explicit RequestBudget(int maxPerWindow = 60, std::chrono::seconds window = std::chrono::seconds(60));
    // 0 when a request may go now, else how long to wait.
    std::chrono::milliseconds WaitNeeded(Clock::time_point now) const;
    void Record(Clock::time_point now);
    // After HTTP 429: no requests until then.
    void BlockUntil(Clock::time_point until);

private:
    int max_;
    std::chrono::seconds window_;
    std::deque<Clock::time_point> sent_;
    Clock::time_point blockedUntil_{};
};

// Thumbnail cache upkeep: deletes *.png in dir last written more than maxAge ago, then the oldest until the total is
// at most maxBytes. The agent touches a thumbnail when it reuses it, so "last written" means "last used".
void TrimThumbCache(const std::filesystem::path& dir, std::filesystem::file_time_type now,
                    std::chrono::hours maxAge = std::chrono::hours(24 * 30), uint64_t maxBytes = 100ull << 20);
}
