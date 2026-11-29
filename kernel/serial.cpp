#include "serial.h"

#include "io.h"

namespace serial {

void init() {
    io::outb(kCom1 + 1, 0x00);  // disable interrupts
    io::outb(kCom1 + 3, 0x80);  // enable DLAB
    io::outb(kCom1 + 0, 0x01);  // divisor low: 1 -> 115200 baud
    io::outb(kCom1 + 1, 0x00);  // divisor high
    io::outb(kCom1 + 3, 0x03);  // 8 bits, no parity, one stop bit
    io::outb(kCom1 + 2, 0xC7);  // FIFO enable, clear, 14 byte threshold
    io::outb(kCom1 + 4, 0x0B);  // IRQs enabled, RTS/DSR set
}

void putc(char c) {
    if (c == '\n') {
        putc('\r');
    }
    while (!(io::inb(kCom1 + 5) & 0x20)) {
    }
    io::outb(kCom1, static_cast<u8>(c));
}

void write(const char* text) {
    while (*text) {
        putc(*text++);
    }
}

}  // namespace serial
