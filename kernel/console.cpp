#include "console.h"

#include "fb.h"
#include "serial.h"
#include "vga.h"

namespace console {

namespace {

bool g_framebuffer = false;

void print_uint(u32 value, u32 base, bool uppercase, int width, char pad) {
    const char* digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    char buffer[32];
    int length = 0;
    if (value == 0) {
        buffer[length++] = '0';
    }
    while (value != 0) {
        buffer[length++] = digits[value % base];
        value /= base;
    }
    for (int i = length; i < width; ++i) {
        putc(pad);
    }
    while (length > 0) {
        putc(buffer[--length]);
    }
}

void print_int(i32 value, int width, char pad) {
    if (value < 0) {
        putc('-');
        if (width > 0) {
            --width;
        }
        print_uint(static_cast<u32>(-value), 10, false, width, pad);
    } else {
        print_uint(static_cast<u32>(value), 10, false, width, pad);
    }
}

}  // namespace

void init() {
    g_framebuffer = fb::init();
    if (!g_framebuffer) {
        vga::init();
    }
    serial::init();
    serial::write("\r\n");
}

void putc(char c) {
    if (g_framebuffer) {
        fb::putc(c);
    } else {
        vga::putc(c);
    }
    serial::putc(c);
}

void write(const char* text) {
    while (*text) {
        putc(*text++);
    }
}

void clear() {
    if (g_framebuffer) {
        fb::clear();
    } else {
        vga::clear();
    }
}

void set_color(u8 fg, u8 bg) {
    if (g_framebuffer) {
        fb::set_color(fg, bg);
    } else {
        vga::set_color(fg, bg);
    }
}

void printf(const char* format, ...) {
    __builtin_va_list args;
    __builtin_va_start(args, format);

    for (const char* p = format; *p; ++p) {
        if (*p != '%') {
            putc(*p);
            continue;
        }
        ++p;
        if (*p == '\0') {
            break;
        }

        char pad = ' ';
        if (*p == '0') {
            pad = '0';
            ++p;
        }
        int width = 0;
        while (*p >= '0' && *p <= '9') {
            width = width * 10 + (*p - '0');
            ++p;
        }
        if (*p == 'l' || *p == 'z') {
            ++p;  // 32-bit target: long is the same width
        }

        switch (*p) {
            case 's': {
                const char* text = __builtin_va_arg(args, const char*);
                write(text ? text : "(null)");
                break;
            }
            case 'c':
                putc(static_cast<char>(__builtin_va_arg(args, int)));
                break;
            case 'd':
            case 'i':
                print_int(__builtin_va_arg(args, int), width, pad);
                break;
            case 'u':
                print_uint(__builtin_va_arg(args, unsigned int), 10, false, width, pad);
                break;
            case 'x':
                print_uint(__builtin_va_arg(args, unsigned int), 16, false, width, pad);
                break;
            case 'X':
                print_uint(__builtin_va_arg(args, unsigned int), 16, true, width, pad);
                break;
            case 'p':
                write("0x");
                print_uint(__builtin_va_arg(args, unsigned int), 16, false, 8, '0');
                break;
            case '%':
                putc('%');
                break;
            default:
                putc('%');
                putc(*p);
                break;
        }
    }

    __builtin_va_end(args);
}

}  // namespace console
