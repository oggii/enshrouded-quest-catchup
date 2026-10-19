// dinput8.dll proxy: resolves the real system library and fills the stub jump table.
#include "proxy.h"

#include <windows.h>

#include <array>

namespace {

constexpr std::array kNames = {
#include "proxy_names.inc"
};

// Every export we do not find in the real library returns "not implemented".
HRESULT WINAPI missing_export() {
    return E_NOTIMPL;
}

}  // namespace

extern "C" uintptr_t g_proxy_real[kNames.size()] = {};

namespace qcu {

bool load_real_dinput8(HMODULE self) {
    for (auto& slot : g_proxy_real) {
        slot = reinterpret_cast<uintptr_t>(&missing_export);
    }
    wchar_t path[MAX_PATH];
    UINT len = GetSystemDirectoryW(path, MAX_PATH);
    if (len == 0 || len + 14 >= MAX_PATH) {
        return false;
    }
    lstrcatW(path, L"\\dinput8.dll");
    HMODULE real = LoadLibraryW(path);
    if (real == nullptr || real == self) {
        return false;
    }
    for (size_t i = 0; i < kNames.size(); ++i) {
        if (FARPROC fn = GetProcAddress(real, kNames[i])) {
            g_proxy_real[i] = reinterpret_cast<uintptr_t>(fn);
        }
    }
    return true;
}

}  // namespace qcu
