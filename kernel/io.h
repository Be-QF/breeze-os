#pragma once

#include "types.h"

namespace io {

inline void outb(u16 port, u8 value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

inline void outw(u16 port, u16 value) {
    __asm__ volatile("outw %0, %1" : : "a"(value), "Nd"(port));
}

inline u8 inb(u16 port) {
    u8 value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

inline u16 inw(u16 port) {
    u16 value;
    __asm__ volatile("inw %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

inline void outl(u16 port, u32 value) {
    __asm__ volatile("outl %0, %1" : : "a"(value), "Nd"(port));
}

inline u32 inl(u16 port) {
    u32 value;
    __asm__ volatile("inl %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

inline void io_wait() {
    outb(0x80, 0);
}

inline void cli() {
    __asm__ volatile("cli" : : : "memory");
}

inline void sti() {
    __asm__ volatile("sti" : : : "memory");
}

inline void hlt() {
    __asm__ volatile("hlt");
}

inline void halt_forever() {
    for (;;) {
        cli();
        hlt();
    }
}

inline u32 read_cr0() {
    u32 value;
    __asm__ volatile("mov %%cr0, %0" : "=r"(value));
    return value;
}

inline void write_cr0(u32 value) {
    __asm__ volatile("mov %0, %%cr0" : : "r"(value) : "memory");
}

inline u32 read_cr2() {
    u32 value;
    __asm__ volatile("mov %%cr2, %0" : "=r"(value));
    return value;
}

inline void cpuid(u32 leaf, u32 subleaf, u32* a, u32* b, u32* c, u32* d) {
    __asm__ volatile("cpuid"
                     : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
                     : "a"(leaf), "c"(subleaf));
}

inline void reboot() {
    while (inb(0x64) & 0x02) {
    }
    outb(0x64, 0xFE);
}

}  // namespace io
