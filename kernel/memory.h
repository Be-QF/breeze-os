#pragma once

#include "types.h"

namespace memory {

struct Entry {
    u64 base;
    u64 length;
    u32 type;
    u32 acpi;
} __attribute__((packed));

void init(u32 info_address);
u32 count();
const Entry* entries();
u64 usable_bytes();
const char* type_name(u32 type);
void print_map();

}  // namespace memory
