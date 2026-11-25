// Research probe (test server only, never shipped): loaded as dinput8.dll, it records how the
// server's knowledge state changes while players complete quests, to find where quest progress,
// "missed" and personal progression live (MODLOG.md, research R2-R4).
//
// Writes questcatchup-probe.log next to the server exe:
//   KSTATE  the knowledge state object, its header and descriptor counts (once)
//   SEEN    an entity the game queried knowledge for (players; found through the lookup calls,
//           so the probe needs no hook in the player table, which Shared XP and the Live Map use)
//   LOGIN / LOGOUT  a character's knowledge record was loaded / unloaded (record +0x76)
//   DUMP    a character's full pair list after a login, in questcatchup-probe-dump-<entity>-<time>.txt
//   GRANT   a test write requested through questcatchup-probe-grant.txt (see grant_requests)
//   W / P   a world / player knowledge pair that changed, with its descriptor bytes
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

// Entry of the knowledge state lookup (FUN_140a1bd50 in 25988414; identical code in 26083076 and
// 26430253): rdx = knowledge state object, 5th argument [rsp+0x28] = entity (0 = world query).
constexpr uint8_t kStateLookup[] = {0x4c, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54, 0x41, 0x57};

// Knowledge state: +0x40 header blob, +0x110 world pairs, +0x160 player records (0x78 each,
// indexed by entity - 1).
constexpr uintptr_t kHeader = 0x40, kWorldPairs = 0x110, kRecords = 0x160, kRecordStride = 0x78;
constexpr size_t kDescSize = 0x30;
constexpr uint32_t kMaxEntity = 0x400;

std::atomic<uintptr_t> g_state{0};
std::atomic<uint64_t> g_seen[kMaxEntity / 64];  // entities the game queried knowledge for
SafetyHookMid g_lookup_hook;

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
    uint32_t entity = 0;
    if (!read_u32(ctx.rsp + 0x28, entity) || entity == 0 || entity > kMaxEntity) return;
    const uint64_t bit = uint64_t{1} << ((entity - 1) % 64);
    auto& word = g_seen[(entity - 1) / 64];
    if ((word.load(std::memory_order_relaxed) & bit) == 0) word.fetch_or(bit, std::memory_order_relaxed);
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
    bool active = false;       // record +0x76: the character's knowledge is loaded
    ULONGLONG dump_at = 0;     // when to write the full list (a few seconds after a login)
};

// Pair flags: 0x02 present, 0x04 value. Byte 0 = what the character sees (world progress while
// not in personal mode), byte 1 = what the character earned itself (rewards read byte 1).
bool value(uint8_t b) {
    return (b & 4) != 0;
}

void count_bits(const std::vector<uint8_t>& pairs, int& b0, int& b1, int& missed) {
    b0 = b1 = missed = 0;
    for (size_t i = 0; i + 1 < pairs.size(); i += 2) {
        b0 += value(pairs[i]) ? 1 : 0;
        b1 += value(pairs[i + 1]) ? 1 : 0;
        missed += (value(pairs[i]) && !value(pairs[i + 1])) ? 1 : 0;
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

// Full list of a character's pairs after a login: questcatchup-probe-dump-<entity>-<time>.txt.
void dump(uint32_t entity, const std::vector<uint8_t>& pairs, const std::vector<uintptr_t>& desc) {
    SYSTEMTIME t;
    GetSystemTime(&t);
    wchar_t name[96];
    swprintf(name, 96, L"\\questcatchup-probe-dump-%u-%02d%02d%02d.txt", entity, t.wHour, t.wMinute, t.wSecond);
    std::wstring path = exe_dir() + name;
    FILE* f = _wfopen(path.c_str(), L"w");
    if (f == nullptr) return;
    int b0, b1, missed;
    count_bits(pairs, b0, b1, missed);
    std::fprintf(f, "# entity %u: %zu pairs, byte0 value %d, byte1 value %d, byte0 without byte1 (missed?) %d\n",
                 entity, pairs.size() / 2, b0, b1, missed);
    std::fprintf(f, "# pair\tbyte0\tbyte1\tstate\tname\n");
    for (size_t i = 0; i + 1 < pairs.size(); i += 2) {
        if (pairs[i] == 0 && pairs[i + 1] == 0) continue;
        const char* st = value(pairs[i]) && !value(pairs[i + 1]) ? "MISSED?"
                         : value(pairs[i + 1])                    ? "earned"
                                                                  : "-";
        std::fprintf(f, "%zu\t%02x\t%02x\t%s\t%s\n", i / 2, pairs[i], pairs[i + 1], st,
                     i / 2 < desc.size() ? desc_name(desc[i / 2]).c_str() : "-");
    }
    std::fclose(f);
    log("DUMP   entity %u: byte0 %d, byte1 %d, missed? %d (%ls)", entity, b0, b1, missed, name + 1);
}

// Test grant (feasibility R6): questcatchup-probe-grant.txt next to the exe, one knowledge name
// per line. For every character online, byte 1 of that pair gets present + value (0x06) unless
// it already has the value; then the file is renamed to .done. The diffs and the XP log show what
// the game does with it.
void grant_requests(uintptr_t records, const Layout& layout, std::map<uint32_t, PlayerSnap>& players) {
    std::wstring path = exe_dir() + L"\\questcatchup-probe-grant.txt";
    FILE* f = _wfopen(path.c_str(), L"r");
    if (f == nullptr) return;
    std::vector<std::string> names;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        std::string n(line);
        while (!n.empty() && (n.back() == '\n' || n.back() == '\r' || n.back() == ' ')) n.pop_back();
        if (!n.empty() && n[0] != '#') names.push_back(n);
    }
    std::fclose(f);
    for (const std::string& n : names) {
        size_t pair = SIZE_MAX;
        for (size_t i = 0; i < layout.player_desc.size(); ++i) {
            if (layout.player_desc[i] && desc_name(layout.player_desc[i]) == n) pair = i;
        }
        if (pair == SIZE_MAX) {
            log("GRANT  '%s': no player knowledge with that name", n.c_str());
            continue;
        }
        for (auto& [entity, snap] : players) {
            if (!snap.active) continue;
            uintptr_t pptr = 0;
            uint8_t b[2];
            if (!read_ptr(records + (entity - 1) * kRecordStride, pptr) || pptr == 0 ||
                !read_bytes(pptr + pair * 2, b, 2)) {
                continue;
            }
            if (value(b[1])) {
                log("GRANT  entity %u pair %zu %s: already earned (%02x %02x)", entity, pair, n.c_str(), b[0], b[1]);
                continue;
            }
            uint8_t nb = static_cast<uint8_t>(b[1] | 0x06);
            bool ok = write_bytes(pptr + pair * 2 + 1, &nb, 1);
            log("GRANT  entity %u pair %zu %s: %02x %02x -> %02x %02x %s", entity, pair, n.c_str(), b[0], b[1], b[0], nb,
                ok ? "written" : "WRITE FAILED");
        }
    }
    std::wstring done = path + L".done";
    DeleteFileW(done.c_str());
    MoveFileW(path.c_str(), done.c_str());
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
                int b0, b1, missed;
                count_bits(world_now, b0, b1, missed);
                log("BASE   world: %u pairs, value bit in byte0 %d, byte1 %d", layout.world_pairs, b0, b1);
            } else {
                diff("W", 0, world, world_now, layout.world_desc);
            }
            world.swap(world_now);
        }
        uintptr_t records = 0;
        if (!read_ptr(state + kRecords, records) || records == 0) continue;
        const ULONGLONG now_ms = GetTickCount64();
        for (uint32_t entity = 1; entity <= kMaxEntity; ++entity) {
            if ((g_seen[(entity - 1) / 64].load(std::memory_order_relaxed) & (uint64_t{1} << ((entity - 1) % 64))) == 0) {
                continue;
            }
            uintptr_t rec = records + (entity - 1) * kRecordStride, pptr = 0;
            const bool first = !players.contains(entity);
            PlayerSnap& snap = players[entity];
            uint8_t active_byte = 0;
            if (!read_u8(rec + 0x76, active_byte)) continue;
            const bool active = active_byte != 0;
            if (first) {
                log("SEEN   entity %u (knowledge queried for it), record %llx: %s", entity,
                    static_cast<unsigned long long>(rec), hex_at(rec, kRecordStride).c_str());
            }
            if (active != snap.active || first) {
                log("%s entity %u", active ? "LOGIN " : "LOGOUT", entity);
                snap.active = active;
                snap.pairs.clear();  // no diff across a load or an unload
                snap.dump_at = active ? now_ms + 4000 : 0;
            }
            if (!active) continue;
            std::vector<uint8_t> pairs(layout.player_pairs * 2, 0);
            if (!read_ptr(rec, pptr) || pptr == 0 || !read_bytes(pptr, pairs.data(), pairs.size())) continue;
            if (snap.dump_at != 0) {
                if (now_ms < snap.dump_at) continue;  // still loading
                dump(entity, pairs, layout.player_desc);
                snap.dump_at = 0;
            } else if (!snap.pairs.empty()) {
                diff("P", entity, snap.pairs, pairs, layout.player_desc);
            }
            snap.pairs.swap(pairs);
        }
        grant_requests(records, layout, players);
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
    if (!hook(g_lookup_hook, base, kStateLookup, on_lookup, "state_lookup")) return 0;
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
