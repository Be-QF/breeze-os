#pragma once

#include "types.h"

namespace desktop {

// Runs the Windows 95 style desktop until the shell requests exit.
// Returns false when graphics are unavailable (caller falls back to text shell).
bool run();
bool available();
void debug_dump();

}  // namespace desktop
