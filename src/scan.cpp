#include "scan.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace qcu {

namespace {

// enshrouded_server.exe of Steam build 25988414 (Game Version SVN 1269579).
constexpr DWORD kTimeDateStamp = 1792148062;
constexpr DWORD kSizeOfImage = 0x1dcf000;

const IMAGE_NT_HEADERS64* nt_headers(const uint8_t* base) {
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
}

}  // namespace

bool is_known_build(const uint8_t* base, std::string& error) {
    auto nt = nt_headers(base);
    if (nt->FileHeader.TimeDateStamp == kTimeDateStamp &&
        nt->OptionalHeader.SizeOfImage == kSizeOfImage) {
        return true;
    }
    char buf[160];
    std::snprintf(buf, sizeof buf,
                  "unknown server build (TimeDateStamp %lu, SizeOfImage 0x%lx), not hooking",
                  nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    error = buf;
    return false;
}

uintptr_t find_unique(const uint8_t* base, std::span<const uint8_t> pattern, size_t offset,
                      int& count) {
    count = 0;
    auto nt = nt_headers(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sec[i].Name, ".text", 5) != 0) continue;
        const uint8_t* code = base + sec[i].VirtualAddress;
        const size_t size = sec[i].Misc.VirtualSize;
        const size_t n = pattern.size();
        uintptr_t hit = 0;
        for (size_t k = 0; k + n <= size; ++k) {
            if (code[k] == pattern[0] && std::memcmp(code + k, pattern.data(), n) == 0) {
                if (++count == 1) hit = reinterpret_cast<uintptr_t>(code + k) + offset;
            }
        }
        return count == 1 ? hit : 0;
    }
    return 0;
}

}  // namespace qcu
