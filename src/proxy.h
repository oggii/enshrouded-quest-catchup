#pragma once

#include <windows.h>

namespace qcu {

// Loads the real dinput8.dll from the system directory and points every stub at it.
// Runs inside DllMain; returns false if the real library could not be loaded.
bool load_real_dinput8(HMODULE self);

}  // namespace qcu
