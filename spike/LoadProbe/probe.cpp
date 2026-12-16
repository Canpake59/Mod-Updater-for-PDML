// Spike only: records the moment the game loads this dsound.dll proxy.
#include <windows.h>

namespace {
void AppendLine(const char* text, DWORD len) {
    wchar_t dir[MAX_PATH];
    if (!ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\PAYDAY3\\Saved\\ModUpdater", dir, MAX_PATH)) return;
    CreateDirectoryW(dir, nullptr);
    wchar_t file[MAX_PATH];
    lstrcpyW(file, dir);
    lstrcatW(file, L"\\probe.log");
    HANDLE h = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, text, len, &written, nullptr);
    CloseHandle(h);
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        SYSTEMTIME local, utc;
        GetLocalTime(&local);
        GetSystemTime(&utc);
        char buf[160];
        int n = wsprintfA(buf, "loaded local=%04d.%02d.%02d-%02d.%02d.%02d:%03d utc=%04d.%02d.%02d-%02d.%02d.%02d:%03d pid=%lu\r\n",
                          local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond, local.wMilliseconds,
                          utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond, utc.wMilliseconds,
                          GetCurrentProcessId());
        AppendLine(buf, static_cast<DWORD>(n));
    }
    return TRUE;
}
