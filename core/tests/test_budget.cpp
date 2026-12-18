#include <doctest/doctest.h>
#include <mu/budget.h>

#include <fstream>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

TEST_CASE("budget_allows_60_then_waits") {
    mu::RequestBudget b;
    const auto t0 = mu::RequestBudget::Clock::time_point{} + 1000s;
    for (int i = 0; i < 59; ++i) {
        CHECK(b.WaitNeeded(t0) == 0ms);
        b.Record(t0);
    }
    CHECK(b.WaitNeeded(t0) == 0ms);
    b.Record(t0);
    CHECK(b.WaitNeeded(t0) == 60000ms);
    CHECK(b.WaitNeeded(t0 + 30s) == 30000ms);
    CHECK(b.WaitNeeded(t0 + 60s) == 0ms);
}

TEST_CASE("budget_block_until") {
    mu::RequestBudget b;
    const auto t0 = mu::RequestBudget::Clock::time_point{} + 1000s;
    b.BlockUntil(t0 + 60s);
    CHECK(b.WaitNeeded(t0) == 60000ms);
    CHECK(b.WaitNeeded(t0 + 59s) == 1000ms);
    CHECK(b.WaitNeeded(t0 + 61s) == 0ms);
}

namespace {
void File(const fs::path& p, size_t bytes, fs::file_time_type when) {
    std::ofstream(p, std::ios::binary) << std::string(bytes, 'x');
    fs::last_write_time(p, when);
}
}  // namespace

TEST_CASE("trim_removes_old_files") {
    const fs::path dir = fs::temp_directory_path() / "mu_trim_old";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto now = fs::file_time_type::clock::now();
    File(dir / "old.png", 10, now - 31 * 24h);
    File(dir / "new.png", 10, now - 24h);
    File(dir / "keep.txt", 10, now - 100 * 24h);  // not a thumbnail
    mu::TrimThumbCache(dir, now);
    CHECK_FALSE(fs::exists(dir / "old.png"));
    CHECK(fs::exists(dir / "new.png"));
    CHECK(fs::exists(dir / "keep.txt"));
    fs::remove_all(dir);
}

TEST_CASE("trim_caps_size_oldest_first") {
    const fs::path dir = fs::temp_directory_path() / "mu_trim_size";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto now = fs::file_time_type::clock::now();
    File(dir / "a.png", 600, now - 3h);
    File(dir / "b.png", 600, now - 2h);
    File(dir / "c.png", 600, now - 1h);
    mu::TrimThumbCache(dir, now, 24h * 30, 1000);
    CHECK_FALSE(fs::exists(dir / "a.png"));
    CHECK_FALSE(fs::exists(dir / "b.png"));
    CHECK(fs::exists(dir / "c.png"));
    mu::TrimThumbCache(dir / "missing", now);  // no folder yet: nothing happens
    fs::remove_all(dir);
}
