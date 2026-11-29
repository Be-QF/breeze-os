#pragma once

#include "types.h"

namespace serial {

constexpr u16 kCom1 = 0x3F8;

void init();
void putc(char c);
void write(const char* text);

}  // namespace serial
