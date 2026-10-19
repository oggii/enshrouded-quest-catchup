#pragma once

#include <string>

namespace qcu {

// Opens `file` (e.g. L"questcatchup.log") in `dir`. Logging is a no-op until this ran with
// enabled=true.
void log_open(const std::wstring& dir, const wchar_t* file, bool enabled);

// printf-style line with a UTC timestamp. Thread-safe.
void log(const char* fmt, ...);

}  // namespace qcu
