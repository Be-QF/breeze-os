#pragma once

#include "types.h"

namespace pci {

struct Device {
    u8 bus;
    u8 slot;
    u8 function;
    u16 vendor;
    u16 device;
    u8 irq;
    u32 bar[6];
};

// Enumerates the PCI bus looking for a vendor/device pair.
bool find(u16 vendor, u16 device, Device* out);

u32 read_config(const Device& device, u8 offset, u8 size);
void write_config(const Device& device, u8 offset, u32 value, u8 size);

// Enables memory decoding and bus-master DMA for the device.
void enable(const Device& device);

}  // namespace pci
