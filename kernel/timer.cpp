#include "timer.h"

#include "io.h"

namespace {

constexpr u32 kFrequency = 100;                     // timer interrupts per second
constexpr u32 kPitBase = 1193182;
constexpr u16 kChannel0 = 0x40;
constexpr u16 kCommand = 0x43;

volatile u32 g_ticks = 0;

}  // namespace

namespace timer {

void init() {
    u32 divisor = kPitBase / kFrequency;
    io::outb(kCommand, 0x36);  // channel 0, lobyte/hibyte, mode 3, binary
    io::outb(kChannel0, static_cast<u8>(divisor & 0xFF));
    io::outb(kChannel0, static_cast<u8>((divisor >> 8) & 0xFF));
}

void handle() {
    g_ticks = g_ticks + 1;
}

u32 ticks() {
    return g_ticks;
}

u32 seconds() {
    return g_ticks / kFrequency;
}

u32 milliseconds() {
    return g_ticks * (1000 / kFrequency);
}

}  // namespace timer
