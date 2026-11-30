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

// Cooperative Win32 message pump: renders one frame of the guest window and
// returns an input event (or None). The guest program loops inside GetMessageA.
enum class Win32EventKind { None = 0, Close, Key };
struct Win32Event {
    Win32EventKind kind;
    i32 key;
};
Win32Event pump_win32(const char* title, const char* const* lines, i32 count);
void finish_win32();
void debug_dump();

}  // namespace desktop
