#pragma once

#include "types.h"

namespace console {

void init();
void putc(char c);
void write(const char* text);
void clear();
void set_color(u8 fg, u8 bg);
void printf(const char* format, ...);

}  // namespace console
