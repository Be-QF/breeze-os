#include "cpu.h"

#include "console.h"
#include "io.h"
#include "string.h"

namespace {

void print_brand() {
    u32 max_extended = 0;
    u32 a = 0;
    u32 b = 0;
    u32 c = 0;
    u32 d = 0;
    io::cpuid(0x80000000u, 0, &max_extended, &b, &c, &d);
    if (max_extended < 0x80000004u) {
        return;
    }

    char brand[49];
    brand[48] = '\0';
    for (u32 leaf = 0; leaf < 3; ++leaf) {
        io::cpuid(0x80000002u + leaf, 0, &a, &b, &c, &d);
        char* out = brand + leaf * 16;
        __builtin_memcpy(out + 0, &a, 4);
        __builtin_memcpy(out + 4, &b, 4);
        __builtin_memcpy(out + 8, &c, 4);
        __builtin_memcpy(out + 12, &d, 4);
    }

    char* start = brand;
    while (*start == ' ') {
        ++start;
    }
    console::printf("       CPU brand: %s\n", start);
}

}  // namespace

namespace cpu {

void print_info() {
    u32 max_basic = 0;
    u32 b = 0;
    u32 c = 0;
    u32 d = 0;
    io::cpuid(0, 0, &max_basic, &b, &c, &d);

    char vendor[13];
    vendor[12] = '\0';
    __builtin_memcpy(vendor + 0, &b, 4);
    __builtin_memcpy(vendor + 4, &d, 4);
    __builtin_memcpy(vendor + 8, &c, 4);

    console::printf("       CPU vendor: %s\n", vendor);

    if (max_basic >= 1) {
        u32 eax = 0;
        io::cpuid(1, 0, &eax, &b, &c, &d);
        const bool sse = (d & (1u << 25)) != 0;
        const bool sse2 = (d & (1u << 26)) != 0;
        const bool tsc = (d & (1u << 4)) != 0;
        console::printf("       CPU features: tsc=%s sse=%s sse2=%s\n", tsc ? "yes" : "no",
                        sse ? "yes" : "no", sse2 ? "yes" : "no");
    }

    print_brand();
}

}  // namespace cpu
