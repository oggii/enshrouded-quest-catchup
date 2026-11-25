#include "config.h"

#include <windows.h>

#include <cstring>

namespace qcu {

namespace {

// package/questcatchup.ini ships the same text; keep both in sync.
constexpr const char* kDefaults =
    "; Quest Catch-Up for Enshrouded dedicated servers.\n"
    "; Players who were offline or far away when a quest was done get it when they are online:\n"
    "; quest XP, rewards and the journal entry. Changes take effect after a server restart.\n"
    "[questcatchup]\n"
    "Enabled=1\n"
    "; 1 = only write to the log what would be caught up, change nothing.\n"
    "DryRun=0\n"
    "; Seconds between two checks of the players online.\n"
    "IntervalSeconds=2\n"
    "; At most this many entries per player and check (a big catch-up is spread out).\n"
    "MaxPerScan=25\n"
    "Log=1\n"
    "; 1 = one log line per caught-up entry.\n"
    "LogEveryGrant=0\n";

int clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace

Config load_config(const std::wstring& dir) {
    std::wstring path = dir + L"\\questcatchup.ini";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(f, kDefaults, static_cast<DWORD>(strlen(kDefaults)), &written, nullptr);
            CloseHandle(f);
        }
    }
    const wchar_t* s = L"questcatchup";
    Config c;
    c.enabled = GetPrivateProfileIntW(s, L"Enabled", 1, path.c_str()) != 0;
    c.dry_run = GetPrivateProfileIntW(s, L"DryRun", 0, path.c_str()) != 0;
    c.interval_seconds = clamp(static_cast<int>(GetPrivateProfileIntW(s, L"IntervalSeconds", 2, path.c_str())), 1, 60);
    c.max_per_scan = clamp(static_cast<int>(GetPrivateProfileIntW(s, L"MaxPerScan", 25, path.c_str())), 1, 1000);
    c.log = GetPrivateProfileIntW(s, L"Log", 1, path.c_str()) != 0;
    c.log_every_grant = GetPrivateProfileIntW(s, L"LogEveryGrant", 0, path.c_str()) != 0;
    return c;
}

}  // namespace qcu
