// Pass-through exports for a dsound.dll proxy: every call goes to the real System32 dsound.dll,
// which is loaded on first use (never inside DllMain).
#include <windows.h>

namespace {
HMODULE RealDsound() {
    static HMODULE h = [] {
        wchar_t path[MAX_PATH];
        UINT n = GetSystemDirectoryW(path, MAX_PATH);
        if (n == 0 || n > MAX_PATH - 12) return HMODULE{};
        lstrcatW(path, L"\\dsound.dll");
        return LoadLibraryW(path);
    }();
    return h;
}

template <class Fn> Fn Real(const char* name) {
    HMODULE h = RealDsound();
    return h ? reinterpret_cast<Fn>(GetProcAddress(h, name)) : nullptr;
}

constexpr HRESULT kFail = E_FAIL;
}  // namespace

#define MU_FORWARD(name, params, args)                                         \
    extern "C" HRESULT WINAPI Proxy_##name params {                            \
        using Fn = HRESULT(WINAPI*) params;                                    \
        static Fn fn = Real<Fn>(#name);                                        \
        return fn ? fn args : kFail;                                           \
    }

MU_FORWARD(DirectSoundCreate, (const GUID* g, void** out, void* outer), (g, out, outer))
MU_FORWARD(DirectSoundCreate8, (const GUID* g, void** out, void* outer), (g, out, outer))
MU_FORWARD(DirectSoundCaptureCreate, (const GUID* g, void** out, void* outer), (g, out, outer))
MU_FORWARD(DirectSoundCaptureCreate8, (const GUID* g, void** out, void* outer), (g, out, outer))
MU_FORWARD(DirectSoundEnumerateA, (void* cb, void* ctx), (cb, ctx))
MU_FORWARD(DirectSoundEnumerateW, (void* cb, void* ctx), (cb, ctx))
MU_FORWARD(DirectSoundCaptureEnumerateA, (void* cb, void* ctx), (cb, ctx))
MU_FORWARD(DirectSoundCaptureEnumerateW, (void* cb, void* ctx), (cb, ctx))
MU_FORWARD(DirectSoundFullDuplexCreate,
           (const GUID* cap, const GUID* ren, const void* capDesc, const void* renDesc, HWND wnd, DWORD level,
            void** duplex, void** capBuf, void** renBuf, void* outer),
           (cap, ren, capDesc, renDesc, wnd, level, duplex, capBuf, renBuf, outer))
MU_FORWARD(GetDeviceID, (const GUID* src, GUID* dest), (src, dest))
MU_FORWARD(DllCanUnloadNow, (), ())
MU_FORWARD(DllGetClassObject, (const IID* clsid, const IID* iid, void** out), (clsid, iid, out))
