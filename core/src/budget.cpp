#include <mu/budget.h>

#include <algorithm>
#include <vector>

namespace fs = std::filesystem;

namespace mu {
RequestBudget::RequestBudget(int maxPerWindow, std::chrono::seconds window) : max_(maxPerWindow), window_(window) {}

std::chrono::milliseconds RequestBudget::WaitNeeded(Clock::time_point now) const {
    using std::chrono::duration_cast;
    using std::chrono::milliseconds;
    milliseconds wait{0};
    if (now < blockedUntil_) wait = duration_cast<milliseconds>(blockedUntil_ - now);
    // Requests still inside the window ending now.
    size_t inWindow = 0;
    for (auto t : sent_)
        if (t > now - window_) ++inWindow;
    if (static_cast<int>(inWindow) >= max_) {
        // The oldest request that must leave the window before one more may go.
        const auto oldest = sent_[sent_.size() - static_cast<size_t>(max_)];
        wait = std::max(wait, duration_cast<milliseconds>(oldest + window_ - now));
    }
    return wait;
}

void RequestBudget::Record(Clock::time_point now) {
    sent_.push_back(now);
    while (!sent_.empty() && sent_.front() <= now - window_) sent_.pop_front();
}

void RequestBudget::BlockUntil(Clock::time_point until) { blockedUntil_ = std::max(blockedUntil_, until); }

void TrimThumbCache(const fs::path& dir, fs::file_time_type now, std::chrono::hours maxAge, uint64_t maxBytes) {
    struct Entry {
        fs::path path;
        fs::file_time_type when;
        uint64_t size;
    };
    std::vector<Entry> kept;
    std::error_code ec;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2) || it->path().extension() != ".png") continue;
        const auto when = it->last_write_time(e2);
        if (e2) continue;
        if (now - when > maxAge) {
            fs::remove(it->path(), e2);
            continue;
        }
        kept.push_back({it->path(), when, static_cast<uint64_t>(it->file_size(e2))});
    }
    uint64_t total = 0;
    for (const auto& e : kept) total += e.size;
    std::sort(kept.begin(), kept.end(), [](const Entry& a, const Entry& b) { return a.when < b.when; });
    for (const auto& e : kept) {
        if (total <= maxBytes) break;
        std::error_code e2;
        if (fs::remove(e.path, e2)) total -= e.size;
    }
}
}
