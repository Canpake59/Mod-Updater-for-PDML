#include "thumbs.h"

#include <wincodec.h>
#include <windows.h>

namespace fs = std::filesystem;

namespace mu::agent {
namespace {
template <class T>
struct Com {
    T* p = nullptr;
    ~Com() {
        if (p) p->Release();
    }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

bool Convert(const fs::path& in, const fs::path& tmp, unsigned maxWidth) {
    Com<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        return false;
    Com<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(in.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                  &decoder)))
        return false;
    Com<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return false;
    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0) return false;

    IWICBitmapSource* source = frame.p;
    Com<IWICBitmapScaler> scaler;
    if (maxWidth > 0 && w > maxWidth) {
        const UINT nh = std::max<UINT>(1, static_cast<UINT>((static_cast<unsigned long long>(h) * maxWidth + w / 2) / w));
        if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(frame.p, maxWidth, nh, WICBitmapInterpolationModeFant)))
            return false;
        source = scaler.p;
        w = maxWidth;
        h = nh;
    }
    Com<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(source, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        return false;

    Com<IWICStream> stream;
    if (FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE)))
        return false;
    Com<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.p, WICBitmapEncoderNoCache)))
        return false;
    Com<IWICBitmapFrameEncode> out;
    if (FAILED(encoder->CreateNewFrame(&out, nullptr)) || FAILED(out->Initialize(nullptr)) ||
        FAILED(out->SetSize(w, h)))
        return false;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(out->SetPixelFormat(&fmt)) || FAILED(out->WriteSource(converter.p, nullptr)) || FAILED(out->Commit()) ||
        FAILED(encoder->Commit()))
        return false;
    return true;
}
}  // namespace

bool ConvertImageToPng(const fs::path& in, const fs::path& out, unsigned maxWidth) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool balance = SUCCEEDED(init);  // S_FALSE (already initialized) also needs a matching CoUninitialize
    fs::path tmp = out;
    tmp += ".tmp";
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    bool ok = Convert(in, tmp, maxWidth);  // every COM object is released before CoUninitialize
    if (ok) {
        fs::rename(tmp, out, ec);
        ok = !ec;
    }
    if (!ok) fs::remove(tmp, ec);
    if (balance) CoUninitialize();
    return ok;
}
}
