// The server's knowledge state (MODLOG.md, measured on builds 25988414, 26083076, 26430253;
// the lookup that uses these offsets is unchanged in 27054986).
//
// Every knowledge has a pair of bytes per player: byte 0 = what the character sees (follows the
// world's progress), byte 1 = what the character earned itself. Flags: 0x02 present, 0x04
// value. A quest step done by someone out of range or while the character was offline stays at
// byte 0 = value, byte 1 = no value: "missed". The game pays quest XP and rewards for byte 1.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qcu {

// Offsets in the knowledge state object (rdx at the entry of the knowledge lookup).
constexpr uintptr_t kHeader = 0x40;    // descriptor blob
constexpr uintptr_t kRecords = 0x160;  // player records, kRecordStride each, index entity - 1
constexpr uintptr_t kRecordStride = 0x78;
constexpr uintptr_t kRecordPersonal = 0x74;  // personal progression mode
constexpr uintptr_t kRecordActive = 0x76;    // the character's knowledge is loaded
constexpr uint32_t kMaxEntity = 0x400;

struct Layout {
    uint32_t world_pairs = 0;
    uint32_t player_pairs = 0;            // pairs in a player record's array
    std::vector<uintptr_t> player_desc;   // descriptor per player pair (for names in the log)
};

// Reads the descriptor blob; false if it is not readable yet.
bool read_layout(uintptr_t state, Layout& out);

// Name of a knowledge descriptor, "?" if unreadable.
std::string desc_name(uintptr_t desc);

// Pairs whose byte 0 has the value and byte 1 does not, at most `max` (pure logic, tested).
std::vector<size_t> missed_pairs(const std::vector<uint8_t>& pairs, size_t max);

}  // namespace qcu
