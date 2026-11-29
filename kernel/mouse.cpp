#include "mouse.h"

#include "fb.h"
#include "io.h"

namespace {

constexpr u16 kCommandPort = 0x64;
constexpr u16 kDataPort = 0x60;
constexpr u32 kQueueSize = 64;

struct MouseEvent {
    i32 x;
    i32 y;
    u8 buttons;
};

u8 g_packet[3];
u32 g_packet_index = 0;
u8 g_buttons = 0;
u8 g_pressed_edge = 0;   // buttons that went down since the last poll
u8 g_released_edge = 0;  // buttons that went up since the last poll
u32 g_irq_count = 0;
u32 g_event_count = 0;
u32 last_packet0 = 0, last_packet1 = 0, last_packet2 = 0;
u8 g_packet_log[256];
u32 g_packet_log_count = 0;
u32 g_seen_buttons = 0;
u32 g_button_events = 0;
u32 g_poll_false = 0;

MouseEvent g_queue[kQueueSize];
volatile u32 g_head = 0;
volatile u32 g_tail = 0;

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

void push_event() {
    const u32 next = (g_head + 1) % kQueueSize;
    if (next == g_tail) {
        // Queue full: drop the oldest entry so the newest state survives.
        g_tail = (g_tail + 1) % kQueueSize;
    }
    g_queue[g_head].x = fb::pointer_x();
    g_queue[g_head].y = fb::pointer_y();
    g_queue[g_head].buttons = g_buttons;
    g_head = next;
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
    g_buttons = 0;
    g_pressed_edge = 0;
    g_released_edge = 0;
    g_irq_count = 0;
    g_head = 0;
    g_tail = 0;
    fb::pointer_show();
    return true;
}

void handle() {
    g_irq_count = g_irq_count + 1;
    const u8 data = io::inb(kDataPort);

    if (g_packet_index == 0 && (data & 0x08) == 0) {
        return;  // resynchronise on the first packet byte
    }
    g_packet[g_packet_index++] = data;
    if (g_packet_index <= 3 && g_packet_log_count < 256) {
        g_packet_log[g_packet_log_count] = data;
        g_packet_log_count = g_packet_log_count + 1;
    }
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

    u8 buttons = 0;
    if (g_packet[0] & 0x01) {
        buttons |= kButtonLeft;
    }
    if (g_packet[0] & 0x02) {
        buttons |= kButtonRight;
    }
    if (g_packet[0] & 0x04) {
        buttons |= kButtonMiddle;
    }
    g_seen_buttons = buttons;
    const u8 changed = static_cast<u8>(buttons ^ g_buttons);
    g_pressed_edge = static_cast<u8>(g_pressed_edge | (changed & buttons));
    g_released_edge = static_cast<u8>(g_released_edge | (changed & g_buttons));
    if (buttons != g_buttons) {
        g_button_events = g_button_events + 1;
    }
    g_buttons = buttons;
    last_packet0 = g_packet[0];
    last_packet1 = g_packet[1];
    last_packet2 = g_packet[2];

    g_event_count = g_event_count + 1;
    push_event();
}

u32 held() {
    return g_buttons;
}

u32 irq_count() {
    return g_irq_count;
}

u32 poll_calls() {
    return 0;
}

u32 event_count() {
    return g_event_count;
}

u32 poll_false() {
    return g_poll_false;
}

u32 seen_buttons() {
    return g_seen_buttons;
}

u32 packet0() { return last_packet0; }
u32 packet1() { return last_packet1; }
u32 packet2() { return last_packet2; }
u32 packet_log_count() { return g_packet_log_count; }
u32 button_events() { return g_button_events; }
u32 packet_log_at(u32 i) { return i < 256 ? g_packet_log[i] : 0; }

u32 poll_hits() {
    return 0;
}

u32 trace_at(u32 index) {
    (void)index;
    return 0;
}

u32 trace_head() {
    return 0;
}

i32 x() {
    return fb::pointer_x();
}

i32 y() {
    return fb::pointer_y();
}

bool poll(i32* mx, i32* my, u8* buttons, bool* down) {
    if (g_head == g_tail) {
        g_poll_false = g_poll_false + 1;
        return false;
    }
    const MouseEvent event = g_queue[g_tail];
    g_tail = (g_tail + 1) % kQueueSize;

    if (mx) {
        *mx = event.x;
    }
    if (my) {
        *my = event.y;
    }
    if (buttons) {
        *buttons = g_pressed_edge;
    }
    if (down) {
        *down = g_pressed_edge != 0;
    }
    g_pressed_edge = 0;
    return true;
}

bool was_released(u8 button) {
    const bool released = (g_released_edge & button) != 0;
    if (released) {
        g_released_edge = static_cast<u8>(g_released_edge & ~button);
    }
    return released;
}

}  // namespace mouse
