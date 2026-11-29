#pragma once

#include "types.h"

namespace timer {

void init();
void handle();
u32 ticks();
u32 seconds();
u32 milliseconds();

}  // namespace timer
