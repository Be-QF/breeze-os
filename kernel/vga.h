#pragma once

#include "types.h"

namespace vga {

enum Color : u8 {
    Black = 0,
    Blue = 1,
    Green = 2,
    Cyan = 3,
    Red = 4,
    Magenta = 5,
    Brown = 6,
    LightGray = 7,
    DarkGray = 8,
    LightBlue = 9,
    LightGreen = 10,
    LightCyan = 11,
    LightRed = 12,
    LightMagenta = 13,
    Yellow = 14,
    White = 15,
};

constexpr u8 kWidth = 80;
constexpr u8 kHeight = 25;

void init();
void clear();
void set_color(u8 fg, u8 bg);
void putc(char c);
void update_cursor();
u8 row();
u8 col();

}  // namespace vga
