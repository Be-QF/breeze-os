#pragma once

#include "types.h"

namespace mouse {

constexpr u8 kButtonLeft = 0x01;
constexpr u8 kButtonRight = 0x02;
constexpr u8 kButtonMiddle = 0x04;

bool init();
void handle();

// Number of IRQ12 interrupts serviced so far (diagnostics).
u32 irq_count();
u32 held();
u32 event_count();
u32 poll_false();
u32 seen_buttons();
u32 packet0();
u32 packet1();
u32 packet2();
u32 packet_log_count();
u32 button_events();
u32 packet_log_at(u32 index);
u32 poll_calls();
u32 poll_hits();
u32 trace_at(u32 index);
u32 trace_head();

// Current position in pixels.
i32 x();
i32 y();

// Consume the next queued mouse event.  Returns false when the queue is empty.
// `buttons` reports the buttons pressed since the previous poll,
// `down` is true when that press happened.
bool poll(i32* mx, i32* my, u8* buttons, bool* down);

// True when the given button was released since the last poll.
bool was_released(u8 button);

}  // namespace mouse
