#include "vga.h"

#include "io.h"
#include "string.h"

namespace vga {

namespace {

u16* const kBuffer = reinterpret_cast<u16*>(0xB8000);
u8 g_row = 0;
u8 g_col = 0;
u8 g_attr = 0x0F;

u16 make_entry(char c) {
    return static_cast<u16>(static_cast<u8>(c)) | (static_cast<u16>(g_attr) << 8);
}

void scroll() {
    if (g_row < kHeight) {
        return;
    }
    for (u32 i = 0; i < static_cast<u32>(kWidth) * (kHeight - 1); ++i) {
        kBuffer[i] = kBuffer[i + kWidth];
    }
    for (u32 i = static_cast<u32>(kWidth) * (kHeight - 1); i < static_cast<u32>(kWidth) * kHeight; ++i) {
        kBuffer[i] = make_entry(' ');
    }
    g_row = kHeight - 1;
}

void newline() {
    g_col = 0;
    ++g_row;
    scroll();
}

}  // namespace

void init() {
    g_row = 0;
    g_col = 0;
    g_attr = (Color::Black << 4) | Color::LightGray;
    clear();
    update_cursor();
}

void clear() {
    for (u32 i = 0; i < static_cast<u32>(kWidth) * kHeight; ++i) {
        kBuffer[i] = make_entry(' ');
    }
    g_row = 0;
    g_col = 0;
    update_cursor();
}

void set_color(u8 fg, u8 bg) {
    g_attr = static_cast<u8>((bg << 4) | (fg & 0x0F));
}

void putc(char c) {
    if (c == '\n') {
        newline();
    } else if (c == '\r') {
        g_col = 0;
    } else if (c == '\t') {
        u8 next = static_cast<u8>((g_col + 4) & ~3);
        while (g_col < next && g_col < kWidth) {
            putc(' ');
        }
    } else if (c == '\b') {
        if (g_col > 0) {
            --g_col;
            kBuffer[static_cast<u32>(g_row) * kWidth + g_col] = make_entry(' ');
        }
    } else {
        kBuffer[static_cast<u32>(g_row) * kWidth + g_col] = make_entry(c);
        ++g_col;
        if (g_col >= kWidth) {
            newline();
        }
    }
    update_cursor();
}

void update_cursor() {
    u16 position = static_cast<u16>(static_cast<u32>(g_row) * kWidth + g_col);
    io::outb(0x3D4, 0x0F);
    io::outb(0x3D5, static_cast<u8>(position & 0xFF));
    io::outb(0x3D4, 0x0E);
    io::outb(0x3D5, static_cast<u8>((position >> 8) & 0xFF));
}

u8 row() {
    return g_row;
}

u8 col() {
    return g_col;
}

}  // namespace vga
