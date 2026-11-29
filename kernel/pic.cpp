#include "pic.h"

#include "io.h"

namespace {

constexpr u16 kMasterCommand = 0x20;
constexpr u16 kMasterData = 0x21;
constexpr u16 kSlaveCommand = 0xA0;
constexpr u16 kSlaveData = 0xA1;

}  // namespace

namespace pic {

void init() {
    io::outb(kMasterCommand, 0x11);  // start initialization sequence
    io::io_wait();
    io::outb(kSlaveCommand, 0x11);
    io::io_wait();

    io::outb(kMasterData, 0x20);  // master vector offset
    io::io_wait();
    io::outb(kSlaveData, 0x28);  // slave vector offset
    io::io_wait();

    io::outb(kMasterData, 0x04);  // slave is on IRQ2
    io::io_wait();
    io::outb(kSlaveData, 0x02);
    io::io_wait();

    io::outb(kMasterData, 0x01);  // 8086 mode
    io::io_wait();
    io::outb(kSlaveData, 0x01);
    io::io_wait();

    io::outb(kMasterData, 0xF8);  // unmask IRQ0 (timer), IRQ1 (keyboard), IRQ2 (cascade)
    io::outb(kSlaveData, 0xEF);   // unmask IRQ12 (PS/2 mouse)
}

void eoi(u32 irq) {
    if (irq >= 8) {
        io::outb(kSlaveCommand, 0x20);
    }
    io::outb(kMasterCommand, 0x20);
}

}  // namespace pic
