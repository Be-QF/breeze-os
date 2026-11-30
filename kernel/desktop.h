#pragma once

#include "types.h"

namespace desktop {

// Runs the Windows 95 style desktop until the shell requests exit.
// Returns false when graphics are unavailable (caller falls back to text shell).
bool run();
bool available();
bool set_theme(const char* name);
const char* theme_name();
void run_win32_window(const char* const* lines, i32 count, const char* title);
void debug_dump();

}  // namespace desktop
