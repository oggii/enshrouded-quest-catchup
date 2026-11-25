#pragma once

#include <string>

namespace qcu {

struct Config {
    bool enabled = true;
    // Log what would be granted, grant nothing.
    bool dry_run = false;
    // Seconds between two scans of the online characters.
    int interval_seconds = 2;
    // At most this many entries per character and scan, so a big catch-up is spread out.
    int max_per_scan = 25;
    bool log = true;
    // One log line per granted entry (with its name).
    bool log_every_grant = false;
};

// Reads questcatchup.ini from `dir`; writes it with the defaults if it does not exist.
Config load_config(const std::wstring& dir);

}  // namespace qcu
