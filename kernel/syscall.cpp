#include "syscall.h"

#include "console.h"
#include "fb.h"
#include "io.h"
#include "memory.h"
#include "ramfs.h"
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

struct OpenFile {
    bool used;
    bool writable;
    char name[ramfs::kNameLength];
    u8 data[1024];
    u32 length;
    u32 offset;
};

constexpr u32 kMaxOpenFiles = 8;

OpenFile g_files[kMaxOpenFiles];
u32* g_jump_buffer = nullptr;
u32 g_exit_code = 0;

u8 cmos_read(u8 reg) {
    io::outb(0x70, reg);
    return io::inb(0x71);
}

u8 from_bcd(u8 value) {
    return static_cast<u8>((value & 0x0F) + ((value >> 4) * 10));
}

void copy_string(char* destination, const char* source, usize size) {
    usize i = 0;
    while (source[i] && i + 1 < size) {
        destination[i] = source[i];
        ++i;
    }
    destination[i] = '\0';
}

u32 open_file(const char* name, u32 mode) {
    for (u32 i = 0; i < kMaxOpenFiles; ++i) {
        if (g_files[i].used) {
            continue;
        }
        OpenFile& file = g_files[i];
        file.used = true;
        file.writable = (mode & 1) != 0;
        file.length = 0;
        file.offset = 0;
        copy_string(file.name, name, sizeof(file.name));
        if (!file.writable) {
            u32 length = 0;
            const u8* content = ramfs::read_file(name, &length);
            if (!content) {
                file.used = false;
                return static_cast<u32>(-1);
            }
            if (length > sizeof(file.data)) {
                length = sizeof(file.data);
            }
            for (u32 b = 0; b < length; ++b) {
                file.data[b] = content[b];
            }
            file.length = length;
        }
        return i + 3;  // fd 0..2 are the standard streams
    }
    return static_cast<u32>(-1);
}

OpenFile* file_for(u32 fd) {
    if (fd < 3) {
        return nullptr;
    }
    const u32 index = fd - 3;
    if (index >= kMaxOpenFiles || !g_files[index].used) {
        return nullptr;
    }
    return &g_files[index];
}

}  // namespace

extern "C" void program_exit_to(u32* buffer) __attribute__((noreturn));

namespace syscall {

void set_jump_buffer(u32* buffer) {
    g_jump_buffer = buffer;
}

u32 exit_code() {
    return g_exit_code;
}

u32 last_exit() {
    return g_exit_code;
}

void exit_with(u32 code) {
    g_exit_code = code;
    if (g_jump_buffer) {
        program_exit_to(g_jump_buffer);
    }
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
        case 5:  // open(name, mode) -> fd or -1
            regs->eax = open_file(reinterpret_cast<const char*>(regs->ebx), regs->ecx);
            return;
        case 6: {  // read(fd, buffer, length)
            OpenFile* file = file_for(regs->ebx);
            if (!file) {
                regs->eax = static_cast<u32>(-1);
                return;
            }
            u8* buffer = reinterpret_cast<u8*>(regs->ecx);
            u32 remaining = file->length > file->offset ? file->length - file->offset : 0;
            u32 count = regs->edx < remaining ? regs->edx : remaining;
            for (u32 i = 0; i < count; ++i) {
                buffer[i] = file->data[file->offset + i];
            }
            file->offset += count;
            regs->eax = count;
            return;
        }
        case 7: {  // write_file(fd, buffer, length)
            OpenFile* file = file_for(regs->ebx);
            if (!file || !file->writable) {
                regs->eax = static_cast<u32>(-1);
                return;
            }
            const u8* buffer = reinterpret_cast<const u8*>(regs->ecx);
            u32 count = regs->edx;
            if (file->offset + count > sizeof(file->data)) {
                count = sizeof(file->data) - file->offset;
            }
            for (u32 i = 0; i < count; ++i) {
                file->data[file->offset + i] = buffer[i];
            }
            file->offset += count;
            if (file->offset > file->length) {
                file->length = file->offset;
            }
            ramfs::write_file(file->name, file->data, file->length);
            regs->eax = count;
            return;
        }
        case 8: {  // close(fd)
            OpenFile* file = file_for(regs->ebx);
            if (file) {
                file->used = false;
            }
            regs->eax = 0;
            return;
        }
        case 9: {  // sleep(milliseconds)
            const u32 deadline = timer::ticks() + regs->ebx / 10;
            while (timer::ticks() < deadline) {
                __asm__ volatile("hlt");
            }
            regs->eax = 0;
            return;
        }
        case 10: {  // time(u32[6] = year, month, day, hour, minute, second)
            u32* out = reinterpret_cast<u32*>(regs->ebx);
            while (cmos_read(0x0A) & 0x80) {
            }
            const u8 second = cmos_read(0x00);
            const u8 minute = cmos_read(0x02);
            const u8 hour = cmos_read(0x04);
            const u8 day = cmos_read(0x07);
            const u8 month = cmos_read(0x08);
            const u8 year = cmos_read(0x09);
            const u8 reg_b = cmos_read(0x0B);
            if (!(reg_b & 0x04)) {
                out[0] = 2000 + from_bcd(year);
                out[1] = from_bcd(month);
                out[2] = from_bcd(day);
                out[3] = from_bcd(static_cast<u8>(hour & 0x7F));
                out[4] = from_bcd(minute);
                out[5] = from_bcd(second);
            } else {
                out[0] = 2000 + year;
                out[1] = month;
                out[2] = day;
                out[3] = static_cast<u8>(hour & 0x7F);
                out[4] = minute;
                out[5] = second;
            }
            regs->eax = 0;
            return;
        }
        case 11: {  // sysinfo(u32[6])
            u32* out = reinterpret_cast<u32*>(regs->ebx);
            out[0] = memory::usable_bytes() >> 20;
            out[1] = fb::width();
            out[2] = fb::height();
            out[3] = timer::ticks();
            out[4] = ramfs::file_count();
            out[5] = 0;
            regs->eax = 0;
            return;
        }
        default:
            regs->eax = static_cast<u32>(-1);
            return;
    }
}

}  // namespace syscall
