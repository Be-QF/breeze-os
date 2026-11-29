#pragma once

#include "types.h"

namespace keyboard {

enum Key : u16 {
    KeyEscape = 0x1B,
    KeyDelete = 0x100,
    KeyHome,
    KeyEnd,
    KeyUp,
    KeyDown,
    KeyLeft,
    KeyRight,
    KeyF1 = 0x110,
    KeyF2,
    KeyF3,
    KeyF4,
    KeyF5,
    KeyF6,
    KeyF7,
    KeyF8,
    KeyF9,
    KeyF10,
    KeyF11,
    KeyF12,
};

void init();
void handle();
bool has_input();
u16 read_key();

}  // namespace keyboard
