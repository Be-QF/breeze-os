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

// Resolves a host name with the QEMU/VMware DNS server (10.0.2.3).
bool dns_resolve(const char* name, u32* out_address);

// HTTP/1.0 GET. Returns the raw response in |out| (NUL terminated when room).
bool http_get(const char* host, const char* path, u16 port, char* out, u32 capacity,
              u32* out_length);

// Parses "1.2.3.4" into an address; returns 0 when the string is not IPv4.
u32 parse_ipv4(const char* text);

}  // namespace net
