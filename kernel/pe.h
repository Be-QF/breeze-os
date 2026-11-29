#pragma once

#include "types.h"

// Minimal PE32 (i386) executable loader for the Win32 compatibility layer.
namespace pe {

bool run(const u8* data, u32 size);

}  // namespace pe
