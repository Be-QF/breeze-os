#include "paging.h"

#include "io.h"

namespace {

constexpr u32 kPageSize = 4u * 1024u * 1024u;  // 4 MiB pages (PSE)
constexpr u32 kMappedMegabytes = 4096;

u32 g_directory[1024] __attribute__((aligned(4096)));

bool g_enabled = false;

}  // namespace

namespace paging {

void init() {
    // Identity map the whole 32-bit address space with 4 MiB pages.  This keeps
    // the BIOS/ACPI tables (often near the top of RAM) reachable.
    for (u32 i = 0; i < 1024; ++i) {
        g_directory[i] = (i * kPageSize) | 0x83;  // present | rw | 4 MiB page
    }

    __asm__ volatile("mov %0, %%cr3" : : "r"(reinterpret_cast<u32>(&g_directory[0]))
                     : "memory");

    u32 cr4;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1u << 4);  // PSE
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4) : "memory");

    io::write_cr0(io::read_cr0() | 0x80000000u);  // CR0.PG
    g_enabled = true;
}

bool enabled() {
    return g_enabled;
}

u32 mapped_megabytes() {
    return kMappedMegabytes;
}

}  // namespace paging
