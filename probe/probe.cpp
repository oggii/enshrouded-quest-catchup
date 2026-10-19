// Research probe (test server only, never shipped): loaded as dinput8.dll, it records how the
// server's knowledge state changes while players complete quests, to find where quest progress,
// "missed" and personal progression live (MODLOG.md, research R2-R4).
//
// Writes questcatchup-probe.log next to the server exe:
//   KSTATE  the knowledge state object, its header and descriptor counts (once)
//   LOGIN   a player slot (entity id, name, raw bytes for the stable id)
//   BASE    per player: how many knowledge pairs have the value bit set in byte 0 / byte 1
//   W / P   a world / player knowledge pair that changed, with its descriptor bytes
//   REC     a change in a player record's flag bytes (+0x70..+0x77)
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "proxy.h"
#include "scan.h"

namespace {

using namespace qcu;

// Entry of FUN_140a1bd50 (knowledge state lookup): rdx = knowledge state object.
constexpr uint8_t kStateLookup[] = {0x4c, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54, 0x41, 0x57};
// Login (FUN_1407b34c0, after "logged in with Permissions"): r14 = player slot, rsi = manager.
constexpr uint8_t kLogin[] = {0x41, 0xf6, 0x46, 0x10, 0x01, 0x74, 0x76, 0x4c, 0x8d, 0x0d, 0xc5, 0xc3, 0xb5, 0x00};

// Player table: 16 slots of 0x148 bytes at manager+0x1e0; +0xA state (3 = in game), +0x18 entity.
constexpr uintptr_t kSlots = 0x1e0, kSlotStride = 0x148;
// Knowledge state: +0x40 header blob, +0x110 world pairs, +0x160 player records (0x78 each).
constexpr uintptr_t kHeader = 0x40, kWorldPairs = 0x110, kRecords = 0x160, kRecordStride = 0x78;
constexpr size_t kDescSize = 0x30;

std::atomic<uintptr_t> g_state{0};
std::atomic<uintptr_t> g_manager{0};
SafetyHookMid g_lookup_hook, g_login_hook;

std::wstring exe_dir();

std::string hex(const uint8_t* p, size_t n) {
    std::string s;
    char b[4];
    for (size_t i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, "%02x", p[i]);
        s += b;
        if (i % 4 == 3 && i + 1 < n) s += ' ';
    }
    return s;
}

// Name of a knowledge descriptor: blob string {int32 offset from the field, uint32 length}.
std::string desc_name(uintptr_t desc) {
    int32_t off = 0;
    uint32_t len = 0;
    if (desc == 0 || !read_bytes(desc, &off, 4) || !read_u32(desc + 4, len) || len == 0 || len > 200) return "?";
    std::string name(len, ' ');
    if (!read_bytes(desc + off, name.data(), len)) return "?";
    for (char& c : name) if (c < 0x20 || c > 0x7e) c = '?';
    return name;
}

std::string hex_at(uintptr_t address, size_t n) {
    std::vector<uint8_t> buf(n);
    return read_bytes(address, buf.data(), n) ? hex(buf.data(), n) : std::string("<unreadable>");
}

void on_lookup(SafetyHookContext& ctx) {
    uintptr_t expected = 0;
    g_state.compare_exchange_strong(expected, ctx.rdx, std::memory_order_relaxed);
}

void on_login(SafetyHookContext& ctx) {
    g_manager.store(ctx.rsi, std::memory_order_relaxed);
    uint32_t entity = 0;
    read_u32(ctx.r14 + 0x18, entity);
    char name[33] = {};
    read_bytes(ctx.r14 + 0x20, name, 32);
    for (char& c : name) if (c != 0 && (c < 0x20 || c > 0x7e)) c = '?';
    log("LOGIN  entity %u name '%s'", entity, name);
    for (uintptr_t off = 0; off < kSlotStride; off += 0x20) {
        log("LOGIN  slot+%03llx %s", static_cast<unsigned long long>(off),
            hex_at(ctx.r14 + off, std::min<uintptr_t>(0x20, kSlotStride - off)).c_str());
    }
}

struct Layout {
    uint32_t world_pairs = 0;   // header+4
    uint32_t player_pairs = 0;  // highest player-scoped index + 1, from the descriptors
    std::vector<uintptr_t> world_desc, player_desc;  // descriptor address per pair index
};

bool read_layout(uintptr_t state, Layout& out) {
    uintptr_t hdr = 0;
    uint32_t n_world = 0, n_counters = 0, count = 0;
    int32_t off = 0;
    if (!read_ptr(state + kHeader, hdr) || hdr == 0 || !read_u32(hdr + 4, n_world) ||
        !read_u32(hdr + 8, n_counters) || !read_bytes(hdr + 0x10, &off, 4) || !read_u32(hdr + 0x14, count)) {
        return false;
    }
    log("KSTATE state %llx header %llx: %s", static_cast<unsigned long long>(state),
        static_cast<unsigned long long>(hdr), hex_at(hdr, 0x40).c_str());
    log("KSTATE world pairs %u, world counters %u, descriptors %u at offset %d", n_world, n_counters, count, off);
    if (count == 0 || count > 500'000 || n_world > 500'000) return false;
    out.world_pairs = n_world;
    out.world_desc.assign(n_world, 0);
    const uintptr_t first = hdr + 0x10 + off;
    std::map<int, int> types;
    uint32_t player_max = 0, players = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t d[kDescSize];
        if (!read_bytes(first + i * kDescSize, d, kDescSize)) return false;
        uint32_t idx = *reinterpret_cast<uint32_t*>(d + 0xc);
        uint8_t type = d[0x10], player = d[0x11];
        ++types[type * 2 + (player ? 1 : 0)];
        if (type > 5) continue;  // counters
        if (!player) {
            if (idx < n_world && out.world_desc[idx] == 0) out.world_desc[idx] = first + i * kDescSize;
        } else if (idx >= n_world) {
            ++players;
            uint32_t p = idx - n_world;
            if (p + 1 > player_max) player_max = p + 1;
            if (out.player_desc.size() < player_max) out.player_desc.resize(player_max, 0);
            if (out.player_desc[p] == 0) out.player_desc[p] = first + i * kDescSize;
        }
    }
    out.player_pairs = player_max;
    for (auto [k, n] : types) log("KSTATE descriptor type %d %s: %d", k / 2, (k & 1) ? "player" : "world", n);
    log("KSTATE player-scoped booleans %u, player pairs %u", players, player_max);
    // Full list once, for offline mapping: index, type, scope, id, name, raw bytes.
    std::wstring path = exe_dir() + L"\\questcatchup-probe-knowledge.txt";
    if (FILE* f = _wfopen(path.c_str(), L"w")) {
        for (uint32_t i = 0; i < count; ++i) {
            uintptr_t d = first + i * kDescSize;
            uint8_t b[kDescSize];
            if (!read_bytes(d, b, kDescSize)) break;
            std::fprintf(f, "%u\tidx %u\ttype %u\t%s\tid %08x\t%s\t%s\n", i, *reinterpret_cast<uint32_t*>(b + 0xc),
                         b[0x10], b[0x11] ? "player" : "world", *reinterpret_cast<uint32_t*>(b + 8),
                         desc_name(d).c_str(), hex(b, kDescSize).c_str());
        }
        std::fclose(f);
        log("KSTATE wrote questcatchup-probe-knowledge.txt (%u descriptors)", count);
    }
    return true;
}

struct PlayerSnap {
    std::vector<uint8_t> pairs;
    uint8_t flags[8] = {};
    bool based = false;
};

void count_bits(const std::vector<uint8_t>& pairs, int& b0, int& b1) {
    b0 = b1 = 0;
    for (size_t i = 0; i + 1 < pairs.size(); i += 2) {
        b0 += (pairs[i] & 4) ? 1 : 0;
        b1 += (pairs[i + 1] & 4) ? 1 : 0;
    }
}

void diff(const char* tag, uint32_t entity, const std::vector<uint8_t>& before, const std::vector<uint8_t>& now,
          const std::vector<uintptr_t>& desc) {
    int lines = 0;
    for (size_t i = 0; i + 1 < now.size() && i + 1 < before.size(); i += 2) {
        if (before[i] == now[i] && before[i + 1] == now[i + 1]) continue;
        if (++lines > 200) {
            log("%s     ... more changes cut", tag);
            return;
        }
        size_t idx = i / 2;
        log("%s      entity %u pair %zu: %02x %02x -> %02x %02x %s", tag, entity, idx, before[i],
            before[i + 1], now[i], now[i + 1], idx < desc.size() ? desc_name(desc[idx]).c_str() : "-");
    }
}

DWORD WINAPI watch(LPVOID) {
    Layout layout;
    bool have_layout = false;
    std::vector<uint8_t> world, world_now;
    std::map<uint32_t, PlayerSnap> players;
    for (;;) {
        Sleep(500);
        uintptr_t state = g_state.load(std::memory_order_relaxed);
        if (state == 0) continue;
        if (!have_layout) {
            have_layout = read_layout(state, layout);
            if (!have_layout) {
                log("KSTATE layout not readable yet");
                Sleep(5000);
                continue;
            }
        }
        uintptr_t wptr = 0;
        world_now.assign(layout.world_pairs * 2, 0);
        if (read_ptr(state + kWorldPairs, wptr) && read_bytes(wptr, world_now.data(), world_now.size())) {
            if (world.empty()) {
                int b0, b1;
                count_bits(world_now, b0, b1);
                log("BASE   world: %u pairs, value bit in byte0 %d, byte1 %d", layout.world_pairs, b0, b1);
            } else {
                diff("W", 0, world, world_now, layout.world_desc);
            }
            world.swap(world_now);
        }
        uintptr_t manager = g_manager.load(std::memory_order_relaxed), records = 0;
        if (manager == 0 || !read_ptr(state + kRecords, records) || records == 0) continue;
        for (int s = 0; s < 16; ++s) {
            uintptr_t slot = manager + kSlots + s * kSlotStride;
            uint8_t st = 0;
            uint32_t entity = 0;
            if (!read_u8(slot + 0xA, st) || st != 3 || !read_u32(slot + 0x18, entity) || entity == 0 ||
                entity > 0x400) {
                continue;
            }
            uintptr_t rec = records + (entity - 1) * kRecordStride, pptr = 0;
            PlayerSnap& snap = players[entity];
            uint8_t flags[8];
            if (!read_bytes(rec + 0x70, flags, 8)) continue;
            std::vector<uint8_t> now(layout.player_pairs * 2, 0);
            bool ok = read_ptr(rec, pptr) && pptr != 0 && read_bytes(pptr, now.data(), now.size());
            if (!snap.based) {
                log("BASE   entity %u record %llx: %s", entity, static_cast<unsigned long long>(rec),
                    hex_at(rec, kRecordStride).c_str());
                if (ok) {
                    int b0, b1;
                    count_bits(now, b0, b1);
                    log("BASE   entity %u: %u player pairs, value bit in byte0 %d, byte1 %d", entity,
                        layout.player_pairs, b0, b1);
                }
                snap.based = true;
            } else {
                if (memcmp(flags, snap.flags, 8) != 0) {
                    log("REC    entity %u flags +0x70: %s -> %s", entity, hex(snap.flags, 8).c_str(), hex(flags, 8).c_str());
                }
                if (ok) diff("P", entity, snap.pairs, now, layout.player_desc);
            }
            memcpy(snap.flags, flags, 8);
            if (ok) snap.pairs.swap(now);
        }
    }
}

std::wstring exe_dir() {
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path, len);
    return dir.substr(0, dir.find_last_of(L"\\/"));
}

bool hook(SafetyHookMid& slot, const uint8_t* base, std::span<const uint8_t> pattern, safetyhook::MidHookFn fn,
          const char* name) {
    int count = 0;
    uintptr_t at = find_unique(base, pattern, 0, count);
    if (at == 0) {
        log("pattern '%s' matched %d times (need exactly 1)", name, count);
        return false;
    }
    auto h = safetyhook::MidHook::create(reinterpret_cast<void*>(at), fn);
    if (!h) {
        log("could not hook %s", name);
        return false;
    }
    slot = std::move(*h);
    log("hooked %-12s at %llx", name, static_cast<unsigned long long>(at));
    return true;
}

bool g_real_loaded = false;

DWORD WINAPI start(LPVOID) {
    log_open(exe_dir(), L"questcatchup-probe.log", true);
    log("questcatchup probe starting, real dinput8 %s", g_real_loaded ? "loaded" : "MISSING");
    auto base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    std::string error;
    if (!is_known_build(base, error)) {
        log("%s", error.c_str());
        return 0;
    }
    if (!hook(g_login_hook, base, kLogin, on_login, "login") ||
        !hook(g_lookup_hook, base, kStateLookup, on_lookup, "state_lookup")) {
        g_login_hook = {};
        g_lookup_hook = {};
        return 0;
    }
    if (HANDLE t = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr)) CloseHandle(t);
    return 0;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        g_real_loaded = qcu::load_real_dinput8(self);
        if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
