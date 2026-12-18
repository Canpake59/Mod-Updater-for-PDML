#include <doctest/doctest.h>

#include "../src/thumbs.h"

#include <wincodec.h>
#include <windows.h>

#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace {
fs::path Webp() { return fs::path(MU_TEST_DATA) / "mws" / "thumb.webp"; }

struct Dir {
    fs::path p;
    explicit Dir(const char* n) : p(fs::temp_directory_path() / n) { fs::remove_all(p); fs::create_directories(p); }
    ~Dir() { std::error_code ec; fs::remove_all(p, ec); }
};

std::string Bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Width and height of an image file, read with WIC.
std::pair<UINT, UINT> SizeOf(const fs::path& p) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* f = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    UINT w = 0, h = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frame)))
        frame->GetSize(&w, &h);
    if (frame) frame->Release();
    if (dec) dec->Release();
    if (f) f->Release();
    CoUninitialize();
    return {w, h};
}
}  // namespace

TEST_CASE("webp_converts_to_png") {
    Dir d("mu_thumbs_png");
    REQUIRE(mu::agent::ConvertImageToPng(Webp(), d.p / "t.png", 512));
    CHECK(Bytes(d.p / "t.png").rfind("\x89PNG", 0) == 0);
    auto [w, h] = SizeOf(d.p / "t.png");
    auto [ow, oh] = SizeOf(Webp());
    CHECK(w == std::min<UINT>(ow, 512));
    CHECK_FALSE(fs::exists(d.p / "t.png.tmp"));
}

TEST_CASE("wide_image_is_scaled") {
    Dir d("mu_thumbs_scale");
    auto [ow, oh] = SizeOf(Webp());
    REQUIRE(ow > 64);
    REQUIRE(mu::agent::ConvertImageToPng(Webp(), d.p / "s.png", 64));
    auto [w, h] = SizeOf(d.p / "s.png");
    CHECK(w == 64);
    const double expected = 64.0 * oh / ow;
    CHECK(static_cast<double>(h) >= expected - 1.0);
    CHECK(static_cast<double>(h) <= expected + 1.0);
}

TEST_CASE("garbage_fails_cleanly") {
    Dir d("mu_thumbs_bad");
    std::ofstream(d.p / "bad.webp") << "this is not an image";
    CHECK_FALSE(mu::agent::ConvertImageToPng(d.p / "bad.webp", d.p / "bad.png", 64));
    CHECK_FALSE(fs::exists(d.p / "bad.png"));
    CHECK_FALSE(fs::exists(d.p / "bad.png.tmp"));
}
