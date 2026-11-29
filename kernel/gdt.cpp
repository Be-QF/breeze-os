#include "gdt.h"

namespace {

struct GdtEntry {
    u16 limit_low;
    u16 base_low;
    u8 base_middle;
    u8 access;
    u8 granularity;
    u8 base_high;
} __attribute__((packed));

struct GdtPointer {
    u16 limit;
    u32 base;
} __attribute__((packed));

struct [[gnu::aligned(8)]] GdtTable {
    GdtEntry entries[3];
    GdtPointer pointer;
};

GdtTable g_gdt;

extern "C" void gdt_flush(u32 pointer);

void set_entry(GdtEntry& entry, u32 base, u32 limit, u8 access, u8 granularity) {
    entry.base_low = static_cast<u16>(base & 0xFFFF);
    entry.base_middle = static_cast<u8>((base >> 16) & 0xFF);
    entry.base_high = static_cast<u8>((base >> 24) & 0xFF);
    entry.limit_low = static_cast<u16>(limit & 0xFFFF);
    entry.granularity = static_cast<u8>(((limit >> 16) & 0x0F) | (granularity & 0xF0));
    entry.access = access;
}

}  // namespace

namespace gdt {

void init() {
    set_entry(g_gdt.entries[0], 0, 0, 0x00, 0x00);
    set_entry(g_gdt.entries[1], 0, 0xFFFFF, 0x9A, 0xCF);
    set_entry(g_gdt.entries[2], 0, 0xFFFFF, 0x92, 0xCF);

    g_gdt.pointer.limit = static_cast<u16>(sizeof(GdtEntry) * 3 - 1);
    g_gdt.pointer.base = reinterpret_cast<u32>(&g_gdt.entries[0]);

    gdt_flush(reinterpret_cast<u32>(&g_gdt.pointer));
}

}  // namespace gdt
