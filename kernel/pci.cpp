#include "pci.h"

#include "io.h"

namespace {

u32 config_address(u8 bus, u8 slot, u8 function, u8 offset) {
    return 0x80000000u | (static_cast<u32>(bus) << 16) |
           (static_cast<u32>(slot) << 11) | (static_cast<u32>(function) << 8) |
           (offset & 0xFC);
}

u32 read_raw(u8 bus, u8 slot, u8 function, u8 offset) {
    io::outl(0xCF8, config_address(bus, slot, function, offset));
    return io::inl(0xCFC);
}

void write_raw(u8 bus, u8 slot, u8 function, u8 offset, u32 value) {
    io::outl(0xCF8, config_address(bus, slot, function, offset));
    io::outl(0xCFC, value);
}

}  // namespace

namespace pci {

bool find(u16 vendor, u16 device, Device* out) {
    for (u32 bus = 0; bus < 8; ++bus) {
        for (u32 slot = 0; slot < 32; ++slot) {
            for (u32 function = 0; function < 8; ++function) {
                const u32 id = read_raw(static_cast<u8>(bus), static_cast<u8>(slot),
                                        static_cast<u8>(function), 0);
                if ((id & 0xFFFF) == 0xFFFF) {
                    continue;
                }
                if ((id & 0xFFFF) == vendor && ((id >> 16) & 0xFFFF) == device) {
                    out->bus = static_cast<u8>(bus);
                    out->slot = static_cast<u8>(slot);
                    out->function = static_cast<u8>(function);
                    out->vendor = vendor;
                    out->device = device;
                    out->irq = static_cast<u8>(read_raw(out->bus, out->slot, out->function,
                                                       0x3C) & 0xFF);
                    for (u8 i = 0; i < 6; ++i) {
                        out->bar[i] =
                            read_raw(out->bus, out->slot, out->function,
                                     static_cast<u8>(0x10 + i * 4));
                    }
                    return true;
                }
            }
        }
    }
    return false;
}

u32 read_config(const Device& device, u8 offset, u8 size) {
    const u32 value = read_raw(device.bus, device.slot, device.function, offset);
    const u32 shift = (offset & 3) * 8;
    if (size == 1) {
        return (value >> shift) & 0xFF;
    }
    if (size == 2) {
        return (value >> shift) & 0xFFFF;
    }
    return value;
}

void write_config(const Device& device, u8 offset, u32 value, u8 size) {
    const u32 shift = (offset & 3) * 8;
    u32 current = read_raw(device.bus, device.slot, device.function, offset);
    if (size == 1) {
        current = (current & ~(0xFFu << shift)) | ((value & 0xFF) << shift);
    } else if (size == 2) {
        current = (current & ~(0xFFFFu << shift)) | ((value & 0xFFFF) << shift);
    } else {
        current = value;
    }
    write_raw(device.bus, device.slot, device.function, offset, current);
}

void enable(const Device& device) {
    u32 command = read_config(device, 0x04, 2);
    command |= 0x0002;  // memory space
    command |= 0x0004;  // bus master
    write_config(device, 0x04, command, 2);
}

}  // namespace pci
