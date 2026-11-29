#pragma once

#include "types.h"

// Minimal Win32 compatibility shims exposed to PE32 programs.
namespace win32 {

// Returns the address of a kernel32 export by name, or 0 when unknown.
u32 lookup(const char* name);

// Terminates the running PE program (never returns).
void exit_program(u32 code);

}  // namespace win32
