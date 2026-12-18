#pragma once
#include <filesystem>

namespace mu::agent {
// Decodes any image Windows can read (webp, png, jpeg...) and writes it as PNG, scaled down proportionally when wider
// than maxWidth. Writes out atomically; false and no out on any failure. Safe on any thread (initializes COM itself).
bool ConvertImageToPng(const std::filesystem::path& in, const std::filesystem::path& out, unsigned maxWidth);
}
