#pragma once
#include <filesystem>
#include <string_view>

namespace mu {
// Writes to <file>.tmp, flushes, then swaps it in, so a crash or kill mid-write never leaves a half-written file.
bool WriteFileAtomic(const std::filesystem::path& file, std::string_view content);
}
