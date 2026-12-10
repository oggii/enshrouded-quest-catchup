#include "scan.h"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace qcu {

namespace {

// Builds of enshrouded_server.exe that were checked (same knowledge code in all four).
struct Build {
    DWORD time_date_stamp;
    DWORD size_of_image;
};
constexpr Build kBuilds[] = {
    {1792148062, 0x1dcf000},  // 25988414, 16 Oct 2026
    {1792507668, 0x1dd1000},  // 26083076, 20 Oct 2026
    {1793791038, 0x1dde000},  // 26430253, early November 2026
    {1796113531, 0x1dfd000},  // 27054986, 1 December 2026
    {1796228137, 0x1dfc000},  // 27094742, 3 December 2026
    {1796740909, 0x1dfd000},  // 27235125, 9 December 2026
};

const IMAGE_NT_HEADERS64* nt_headers(const uint8_t* base) {
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
}

}  // namespace

bool is_known_build(const uint8_t* base, std::string& error) {
    auto nt = nt_headers(base);
    for (const Build& b : kBuilds) {
        if (nt->FileHeader.TimeDateStamp == b.time_date_stamp && nt->OptionalHeader.SizeOfImage == b.size_of_image) {
            return true;
        }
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
