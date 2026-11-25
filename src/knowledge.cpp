#include "knowledge.h"

#include "memory.h"

namespace qcu {

namespace {
constexpr size_t kDescSize = 0x30;
}  // namespace

bool read_layout(uintptr_t state, Layout& out) {
    uintptr_t hdr = 0;
    uint32_t n_world = 0, count = 0;
    int32_t off = 0;
    if (!read_ptr(state + kHeader, hdr) || hdr == 0 || !read_u32(hdr + 4, n_world) ||
        !read_bytes(hdr + 0x10, &off, 4) || !read_u32(hdr + 0x14, count) || count == 0 || count > 500'000 ||
        n_world > 500'000) {
        return false;
    }
    // Descriptors: 0x30 bytes, +0xc index, +0x10 type (> 5 = counter), +0x11 player-scoped.
    const uintptr_t first = hdr + 0x10 + off;
    std::vector<uintptr_t> desc;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t d[kDescSize];
        if (!read_bytes(first + i * kDescSize, d, kDescSize)) return false;
        uint32_t idx = *reinterpret_cast<uint32_t*>(d + 0xc);
        if (d[0x10] > 5 || !d[0x11] || idx < n_world) continue;
        uint32_t p = idx - n_world;
        if (p >= desc.size()) desc.resize(p + 1, 0);
        if (desc[p] == 0) desc[p] = first + i * kDescSize;
    }
    if (desc.empty()) return false;
    out.world_pairs = n_world;
    out.player_pairs = static_cast<uint32_t>(desc.size());
    out.player_desc = std::move(desc);
    return true;
}

std::string desc_name(uintptr_t desc) {
    int32_t off = 0;
    uint32_t len = 0;
    if (desc == 0 || !read_bytes(desc, &off, 4) || !read_u32(desc + 4, len) || len == 0 || len > 200) return "?";
    std::string name(len, ' ');
    if (!read_bytes(desc + off, name.data(), len)) return "?";
    for (char& c : name) {
        if (c < 0x20 || c > 0x7e) c = '?';
    }
    return name;
}

std::vector<size_t> missed_pairs(const std::vector<uint8_t>& pairs, size_t max) {
    std::vector<size_t> out;
    for (size_t i = 0; i + 1 < pairs.size() && out.size() < max; i += 2) {
        if ((pairs[i] & 0x04) != 0 && (pairs[i + 1] & 0x04) == 0) out.push_back(i / 2);
    }
    return out;
}

}  // namespace qcu
