#pragma once

#include "types.h"

// Minimal IPv4 network stack with an Intel e1000 driver.
namespace net {

bool init();
bool available();

const u8* mac();
u32 address();
u32 gateway();

// Drains received descriptors and handles ARP / ICMP frames.
void poll();

// Sends an ICMP echo request and waits for the reply (up to 1 second).
bool ping(u32 address, u32* round_trip_ms);

}  // namespace net
