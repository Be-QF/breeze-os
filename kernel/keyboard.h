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
};

void init();
void handle();
bool has_input();
u16 read_key();

}  // namespace keyboard
