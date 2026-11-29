#pragma once

#include "types.h"

// Compatible-program system call interface.
//
// External programs compiled for i686-elf call `int $0x80` with:
//   eax = call number, ebx/ecx/edx = arguments 1..3
// Available calls:
//   1 write(buffer, length) -> bytes written (to console + COM1)
//   2 exit(code)            -> does not return
//   3 clear()               -> clears the console
//   4 ticks()               -> PIT ticks since boot (100 Hz)
namespace syscall {

void dispatch(void* registers);
void set_jump_buffer(u32* buffer);
u32 exit_code();
void exit_with(u32 code);
u32 last_exit();

}  // namespace syscall
