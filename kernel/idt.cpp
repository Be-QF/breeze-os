#include "idt.h"

#include "console.h"
#include "io.h"
#include "keyboard.h"
#include "mouse.h"
#include "pic.h"
#include "syscall.h"
#include "timer.h"

namespace {

struct IdtEntry {
    u16 offset_low;
    u16 selector;
    u8 zero;
    u8 flags;
    u16 offset_high;
} __attribute__((packed));

struct IdtPointer {
    u16 limit;
    u32 base;
} __attribute__((packed));

struct Registers {
    u32 gs;
    u32 fs;
    u32 es;
    u32 ds;
    u32 edi;
    u32 esi;
    u32 ebp;
    u32 esp;
    u32 ebx;
    u32 edx;
    u32 ecx;
    u32 eax;
    u32 int_no;
    u32 error_code;
    u32 eip;
    u32 cs;
    u32 eflags;
    u32 user_esp;
    u32 user_ss;
};

IdtEntry g_idt[256];
IdtPointer g_pointer;

const char* const kExceptionNames[32] = {
    "divide error",
    "debug",
    "non-maskable interrupt",
    "breakpoint",
    "overflow",
    "bound range exceeded",
    "invalid opcode",
    "device not available",
    "double fault",
    "coprocessor segment overrun",
    "invalid TSS",
    "segment not present",
    "stack segment fault",
    "general protection fault",
    "page fault",
    "reserved",
    "x87 floating point",
    "alignment check",
    "machine check",
    "SIMD floating point",
    "virtualization",
    "control protection",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
};

void set_gate(u8 vector, u32 handler, u8 flags) {
    g_idt[vector].offset_low = static_cast<u16>(handler & 0xFFFF);
    g_idt[vector].selector = 0x08;
    g_idt[vector].zero = 0;
    g_idt[vector].flags = flags;
    g_idt[vector].offset_high = static_cast<u16>((handler >> 16) & 0xFFFF);
}

extern "C" u32 isr_stub_table[48];
extern "C" void isr_128();

}  // namespace

extern "C" void isr_dispatch(Registers* regs) {
    if (regs->int_no == 0x80) {
        syscall::dispatch(regs);
        return;
    }
    if (regs->int_no < 32) {
        console::printf("\n");
        console::printf("[PANIC] CPU exception %u: %s\n", regs->int_no,
                        kExceptionNames[regs->int_no]);
        console::printf("[PANIC] error=%x eip=%p cs=%x eflags=%x\n", regs->error_code,
                        regs->eip, regs->cs, regs->eflags);
        if (regs->int_no == 14) {
            console::printf("[PANIC] faulting address (cr2) = %p\n", io::read_cr2());
        }
        console::printf("[PANIC] system halted.\n");
        io::halt_forever();
    }

    u32 irq = regs->int_no - 32;
    switch (irq) {
        case 0:
            timer::handle();
            break;
        case 1:
            keyboard::handle();
            break;
        case 12:
            mouse::handle();
            break;
        default:
            break;
    }
    pic::eoi(irq);
}

namespace idt {

void init() {
    for (u32 i = 0; i < 256; ++i) {
        set_gate(static_cast<u8>(i), 0, 0);
    }
    for (u32 i = 0; i < 48; ++i) {
        set_gate(static_cast<u8>(i), isr_stub_table[i], 0x8E);
    }
    // Compatibility layer: int 0x80 system calls.
    set_gate(0x80, reinterpret_cast<u32>(&isr_128), 0x8E);
    g_pointer.limit = static_cast<u16>(sizeof(g_idt) - 1);
    g_pointer.base = reinterpret_cast<u32>(&g_idt[0]);
    __asm__ volatile("lidt %0" : : "m"(g_pointer));
}

}  // namespace idt
