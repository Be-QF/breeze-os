#include "syscall.h"

#include "console.h"
#include "serial.h"
#include "timer.h"

namespace {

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
};

u32* g_jump_buffer = nullptr;
u32 g_exit_code = 0;

}  // namespace

extern "C" void program_exit_to(u32* buffer) __attribute__((noreturn));

namespace syscall {

void set_jump_buffer(u32* buffer) {
    g_jump_buffer = buffer;
}

u32 exit_code() {
    return g_exit_code;
}

void dispatch(void* registers) {
    Registers* regs = static_cast<Registers*>(registers);
    switch (regs->eax) {
        case 1: {  // write(buffer, length)
            const char* text = reinterpret_cast<const char*>(regs->ebx);
            const u32 length = regs->ecx;
            for (u32 i = 0; i < length; ++i) {
                console::putc(text[i]);
            }
            regs->eax = length;
            return;
        }
        case 2: {  // exit(code)
            g_exit_code = regs->ebx;
            if (g_jump_buffer) {
                program_exit_to(g_jump_buffer);
            }
            return;
        }
        case 3:  // clear()
            console::clear();
            regs->eax = 0;
            return;
        case 4:  // ticks()
            regs->eax = timer::ticks();
            return;
        default:
            regs->eax = static_cast<u32>(-1);
            return;
    }
}

}  // namespace syscall
