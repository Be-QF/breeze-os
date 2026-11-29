#include "memory.h"

#include "console.h"

namespace {

u32 g_info = 0;
u32 g_count = 0;

}  // namespace

namespace memory {

void init(u32 info_address) {
    g_info = info_address;
    g_count = *reinterpret_cast<u32*>(info_address);
    if (g_count > 32) {
        g_count = 32;
    }
}

u32 count() {
    return g_count;
}

const Entry* entries() {
    return reinterpret_cast<const Entry*>(g_info + 8);
}

u64 usable_bytes() {
    u64 total = 0;
    const Entry* map = entries();
    for (u32 i = 0; i < g_count; ++i) {
        if (map[i].type == 1) {
            total += map[i].length;
        }
    }
    return total;
}

const char* type_name(u32 type) {
    switch (type) {
        case 1:
            return "usable";
        case 2:
            return "reserved";
        case 3:
            return "ACPI reclaimable";
        case 4:
            return "ACPI NVS";
        case 5:
            return "bad memory";
        default:
            return "unknown";
    }
}

void print_map() {
    console::printf("  #  base                length              type\n");
    const Entry* map = entries();
    for (u32 i = 0; i < g_count; ++i) {
        console::printf("  %u  0x%08x%08x  0x%08x%08x  %s\n", i,
                        static_cast<u32>(map[i].base >> 32), static_cast<u32>(map[i].base),
                        static_cast<u32>(map[i].length >> 32),
                        static_cast<u32>(map[i].length), type_name(map[i].type));
    }
}

}  // namespace memory
