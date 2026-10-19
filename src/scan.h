#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace qcu {

// True if the image mapped at `base` is the analysed server build; otherwise `error` says why.
bool is_known_build(const uint8_t* base, std::string& error);

// Address of the single match of `pattern` in the image's .text section plus `offset`; 0 if
// there is none or more than one (`count` says how many).
uintptr_t find_unique(const uint8_t* base, std::span<const uint8_t> pattern, size_t offset,
                      int& count);

}  // namespace qcu
