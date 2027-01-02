#include "dpi.h"

#include <cstdint>

namespace {

using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(HANDLE);
using SetProcessDpiAwarenessFn = HRESULT(WINAPI*)(int);
using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
using GetDpiForSystemFn = UINT(WINAPI*)();
using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);

// DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (DPI_AWARENESS_CONTEXT)-4
constexpr intptr_t kPerMonitorAwareV2 = -4;
// PROCESS_PER_MONITOR_DPI_AWARE = 2
constexpr int kProcessPerMonitorDpiAware = 2;
// MDT_EFFECTIVE_DPI = 0
constexpr int kMdtEffectiveDpi = 0;

template <typename Fn>
Fn loadProc(HMODULE mod, const char* name) {
    if (!mod) return nullptr;
    return reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(mod, name)));
}

UINT deviceDpi() {
    HDC dc = GetDC(nullptr);
    if (!dc) return 96;
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

}  // namespace

void enablePerMonitorDpiAwareness() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto setCtx = loadProc<SetProcessDpiAwarenessContextFn>(user32, "SetProcessDpiAwarenessContext");
    if (setCtx && setCtx(reinterpret_cast<HANDLE>(kPerMonitorAwareV2))) return;

    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (shcore) {
        auto setAware = loadProc<SetProcessDpiAwarenessFn>(shcore, "SetProcessDpiAwareness");
        if (setAware && SUCCEEDED(setAware(kProcessPerMonitorDpiAware))) return;
    }
    SetProcessDPIAware();
}

UINT windowDpi(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto fn = loadProc<GetDpiForWindowFn>(user32, "GetDpiForWindow");
    if (fn && hwnd) {
        UINT dpi = fn(hwnd);
        if (dpi > 0) return dpi;
    }
    return primaryDpi();
}

UINT primaryDpi() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    auto fn = loadProc<GetDpiForSystemFn>(user32, "GetDpiForSystem");
    if (fn) {
        UINT dpi = fn();
        if (dpi > 0) return dpi;
    }
    return deviceDpi();
}

UINT monitorDpi(HMONITOR hm) {
    if (!hm) return 96;
    HMODULE shcore = LoadLibraryW(L"shcore.dll");
    if (shcore) {
        auto fn = loadProc<GetDpiForMonitorFn>(shcore, "GetDpiForMonitor");
        UINT dpiX = 0, dpiY = 0;
        HRESULT hr = fn ? fn(hm, kMdtEffectiveDpi, &dpiX, &dpiY) : E_FAIL;
        FreeLibrary(shcore);
        if (SUCCEEDED(hr) && dpiX > 0) return dpiX;
    }
    return 96;
}
