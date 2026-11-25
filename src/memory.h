#pragma once

#include <cstddef>
#include <cstdint>

namespace qcu {

// Reads game memory under a structured-exception guard: a bad address returns false
// instead of crashing the server.
bool read_u8(uintptr_t address, uint8_t& out);
bool read_u32(uintptr_t address, uint32_t& out);
bool read_ptr(uintptr_t address, uintptr_t& out);
bool write_u32(uintptr_t address, uint32_t value);
// Copies `size` bytes; false (and nothing guaranteed in `out`) if any byte is unreadable.
bool read_bytes(uintptr_t address, void* out, size_t size);
bool write_bytes(uintptr_t address, const void* in, size_t size);

}  // namespace qcu
