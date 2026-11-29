#include "mouse.h"

#include "fb.h"
#include "io.h"

namespace {

constexpr u16 kCommandPort = 0x64;
constexpr u16 kDataPort = 0x60;

u8 g_packet[3];
u32 g_packet_index = 0;

bool wait_write() {
    for (u32 i = 0; i < 100000; ++i) {
        if ((io::inb(kCommandPort) & 0x02) == 0) {
            return true;
        }
    }
    return false;
}

bool wait_read() {
    for (u32 i = 0; i < 100000; ++i) {
        if (io::inb(kCommandPort) & 0x01) {
            return true;
        }
    }
    return false;
}

}  // namespace

namespace mouse {

bool init() {
    if (!fb::available()) {
        return false;
    }

    wait_write();
    io::outb(kCommandPort, 0xA8);  // enable the auxiliary (mouse) port

    wait_write();
    io::outb(kCommandPort, 0x20);  // read controller configuration byte
    if (!wait_read()) {
        return false;
    }
    u8 config = io::inb(kDataPort);
    config |= 0x02;   // enable IRQ12
    config &= ~0x20;  // enable the auxiliary clock
    wait_write();
    io::outb(kCommandPort, 0x60);
    wait_write();
    io::outb(kDataPort, config);

    wait_write();
    io::outb(kCommandPort, 0xD4);  // next byte goes to the mouse
    wait_write();
    io::outb(kDataPort, 0xF4);     // enable data reporting

    // Drain the ACK of 0xF4 (interrupts are still disabled here).
    for (u32 i = 0; i < 5000 && (io::inb(kCommandPort) & 0x01); ++i) {
        io::inb(kDataPort);
    }
    g_packet_index = 0;
    fb::pointer_show();
    return true;
}

void handle() {
    const u8 status = io::inb(kCommandPort);
    if ((status & 0x20) == 0) {
        io::inb(kDataPort);  // not a mouse byte
        return;
    }
    const u8 data = io::inb(kDataPort);

    if (g_packet_index == 0 && (data & 0x08) == 0) {
        return;  // resynchronise on the first packet byte
    }
    g_packet[g_packet_index++] = data;
    if (g_packet_index < 3) {
        return;
    }
    g_packet_index = 0;

    i32 dx = g_packet[1];
    i32 dy = g_packet[2];
    if (g_packet[0] & 0x10) {
        dx -= 256;
    }
    if (g_packet[0] & 0x20) {
        dy -= 256;
    }
    fb::pointer_move(dx, -dy);
}

}  // namespace mouse
