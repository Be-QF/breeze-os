#pragma once

#include "types.h"

// Minimal ELF32 (i386) program loader used by the compatibility layer.
// Programs are linked at >= 32 MiB, run in kernel context and talk to the
// kernel through the int 0x80 ABI (see syscall.h).
namespace elf {

// Loads and runs a statically linked ELF32 executable. Returns false if the
// image is not a supported ELF file.
bool run(const u8* data, u32 size);

// Exit code of the most recent program.
u32 last_exit_code();

}  // namespace elf
