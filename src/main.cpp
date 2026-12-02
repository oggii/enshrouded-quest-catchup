// Quest Catch-Up: on an Enshrouded dedicated server, players who were offline or out of range
// when a quest step was done get it as soon as they are online: quest XP, rewards, journal.
// Loaded by the server as dinput8.dll (Wine: WINEDLLOVERRIDES="dinput8=n,b").
//
// How: every knowledge has a byte pair per character (knowledge.h). For each character online
// and not in personal progression mode, every "missed" pair (byte 0 has the value, byte 1 not)
// gets the value in byte 1. The game then pays the quest like a completion of its own.
// Not saved with the character: after the next login the game marks it missed again and the
// mod sets it again; the game remembers the payout, so XP and rewards come once.
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "knowledge.h"
#include "log.h"
#include "memory.h"
#include "proxy.h"
#include "scan.h"

namespace {

using namespace qcu;

constexpr const char* kVersion = QCU_VERSION;

// Entry of the knowledge state lookup (FUN_140a1bd50 in 25988414, same code in 26083076,
// 26430253 and 27054986): rdx = knowledge state object, 5th argument [rsp+0x28] = entity (0 = world query).
// The game asks it for every player, so it also tells which entities are players.
constexpr uint8_t kStateLookup[] = {0x4c, 0x89, 0x44, 0x24, 0x18, 0x53, 0x55, 0x56, 0x41, 0x54, 0x41, 0x57};

std::atomic<uintptr_t> g_state{0};
std::atomic<uint64_t> g_seen[kMaxEntity / 64];
SafetyHookMid g_lookup_hook;
Config g_config;
bool g_real_loaded = false;

void on_lookup(SafetyHookContext& ctx) {
    uintptr_t expected = 0;
    g_state.compare_exchange_strong(expected, ctx.rdx, std::memory_order_relaxed);
    uint32_t entity = 0;
    if (!read_u32(ctx.rsp + 0x28, entity) || entity == 0 || entity > kMaxEntity) return;
    const uint64_t bit = uint64_t{1} << ((entity - 1) % 64);
    auto& word = g_seen[(entity - 1) / 64];
    if ((word.load(std::memory_order_relaxed) & bit) == 0) word.fetch_or(bit, std::memory_order_relaxed);
}

struct Player {
    bool active = false;
    ULONGLONG ready_at = 0;  // the character's knowledge is filled a few seconds after the flag
    bool reported = false;   // first count after the login was logged
    uint32_t granted = 0;    // entries caught up since the login
};

void scan(const Layout& layout, uintptr_t records, std::map<uint32_t, Player>& players) {
    const ULONGLONG now = GetTickCount64();
    for (uint32_t entity = 1; entity <= kMaxEntity; ++entity) {
        if ((g_seen[(entity - 1) / 64].load(std::memory_order_relaxed) & (uint64_t{1} << ((entity - 1) % 64))) == 0) {
            continue;
        }
        const uintptr_t rec = records + (entity - 1) * kRecordStride;
        uint8_t active = 0, personal = 0;
        if (!read_u8(rec + kRecordActive, active) || !read_u8(rec + kRecordPersonal, personal)) continue;
        Player& p = players[entity];
        if (!active) {
            if (p.active && g_config.log && p.granted > 0) log("player %u left, %u entries caught up", entity, p.granted);
            p = Player{};
            continue;
        }
        if (!p.active) {
            p.active = true;
            p.ready_at = now + 5000;
            continue;
        }
        if (now < p.ready_at) continue;
        if (personal) {
            if (!p.reported && g_config.log) log("player %u is in personal progression mode, left alone", entity);
            p.reported = true;
            continue;
        }
        uintptr_t array = 0;
        std::vector<uint8_t> pairs(layout.player_pairs * 2, 0);
        if (!read_ptr(rec, array) || array == 0 || !read_bytes(array, pairs.data(), pairs.size())) continue;
        // All zero while the character is still being created or loaded: wait, so the count
        // logged below is the real one.
        if (std::all_of(pairs.begin(), pairs.end(), [](uint8_t b) { return b == 0; })) continue;
        if (!p.reported) {
            p.reported = true;
            size_t all = missed_pairs(pairs, SIZE_MAX).size();
            if (g_config.log) {
                log("player %u online: %zu entries to catch up%s", entity, all, g_config.dry_run ? " (DryRun, nothing changed)" : "");
            }
            if (g_config.dry_run && g_config.log_every_grant) {
                for (size_t i : missed_pairs(pairs, SIZE_MAX)) log("  would catch up %s", desc_name(layout.player_desc[i]).c_str());
            }
        }
        if (g_config.dry_run) continue;
        uint32_t done = 0;
        for (size_t i : missed_pairs(pairs, static_cast<size_t>(g_config.max_per_scan))) {
            uint8_t b = static_cast<uint8_t>(pairs[i * 2 + 1] | 0x06);
            if (!write_bytes(array + i * 2 + 1, &b, 1)) continue;
            ++done;
            if (g_config.log_every_grant) log("  player %u caught up %s", entity, desc_name(layout.player_desc[i]).c_str());
        }
        p.granted += done;
        if (done > 0 && g_config.log && !g_config.log_every_grant) log("player %u: %u entries caught up", entity, done);
    }
}

DWORD WINAPI run(LPVOID) {
    Layout layout;
    std::map<uint32_t, Player> players;
    for (;;) {
        Sleep(static_cast<DWORD>(g_config.interval_seconds) * 1000);
        uintptr_t state = g_state.load(std::memory_order_relaxed), records = 0;
        if (state == 0) continue;
        if (layout.player_pairs == 0) {
            if (!read_layout(state, layout)) continue;
            log("knowledge table: %u world entries, %u per player", layout.world_pairs, layout.player_pairs);
        }
        if (!read_ptr(state + kRecords, records) || records == 0) continue;
        scan(layout, records, players);
    }
}

std::wstring exe_dir() {
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path, len);
    return dir.substr(0, dir.find_last_of(L"\\/"));
}

DWORD WINAPI start(LPVOID) {
    std::wstring dir = exe_dir();
    g_config = load_config(dir);
    log_open(dir, L"questcatchup.log", g_config.log);
    log("questcatchup %s starting: Enabled=%d DryRun=%d IntervalSeconds=%d MaxPerScan=%d real dinput8 %s", kVersion,
        g_config.enabled, g_config.dry_run, g_config.interval_seconds, g_config.max_per_scan,
        g_real_loaded ? "loaded" : "MISSING");
    if (!g_config.enabled) {
        log("disabled in questcatchup.ini");
        return 0;
    }
    auto base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    std::string error;
    if (!is_known_build(base, error)) {
        log("%s; server runs without catch-up", error.c_str());
        return 0;
    }
    int count = 0;
    uintptr_t at = find_unique(base, kStateLookup, 0, count);
    if (at == 0) {
        log("knowledge lookup pattern matched %d times (need exactly 1), not hooking", count);
        return 0;
    }
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void*>(at), on_lookup);
    if (!hook) {
        log("could not hook the knowledge lookup");
        return 0;
    }
    g_lookup_hook = std::move(*hook);
    log("active: missed quests are caught up for every player online");
    if (HANDLE t = CreateThread(nullptr, 0, run, nullptr, 0, nullptr)) CloseHandle(t);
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
