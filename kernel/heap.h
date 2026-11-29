#pragma once

#include "types.h"

namespace heap {

bool init();
void* alloc(usize bytes);
void free(void* pointer);

u32 total();
u32 used();
u32 free_bytes();
u32 block_count();
u32 base_address();

}  // namespace heap
