#include "acpi.h"

#include "io.h"
#include "string.h"

namespace {

struct SdtHeader {
    char signature[4];
    u32 length;
    u8 revision;
    u8 checksum;
    char oem_id[6];
    char oem_table_id[8];
    u32 oem_revision;
    u32 creator_id;
    u32 creator_revision;
} __attribute__((packed));

bool g_available = false;
u32 g_pm1a_cnt = 0;
u32 g_pm1b_cnt = 0;
u8 g_slp_typa = 0;
u8 g_slp_typb = 0;
u8 g_reset_space = 0;
u32 g_reset_address = 0;
u8 g_reset_value = 0;
bool g_reset_available = false;

u8 checksum8(const u8* data, u32 length) {
    u8 sum = 0;
    for (u32 i = 0; i < length; ++i) {
        sum = static_cast<u8>(sum + data[i]);
    }
    return sum;
}

bool is_rsdp(u32 address) {
    const auto* p = reinterpret_cast<const u8*>(address);
    if (memcmp(p, "RSD PTR ", 8) != 0) {
        return false;
    }
    return checksum8(p, 20) == 0;
}

u32 find_rsdp() {
    const auto* ebda_pointer = reinterpret_cast<const u16*>(0x40E);
    const u32 ebda = static_cast<u32>(*ebda_pointer) << 4;
    if (ebda >= 0x80000 && ebda < 0xA0000) {
        for (u32 address = ebda; address + 20 <= ebda + 1024; address += 16) {
            if (is_rsdp(address)) {
                return address;
            }
        }
    }
    for (u32 address = 0xE0000; address + 20 <= 0x100000; address += 16) {
        if (is_rsdp(address)) {
            return address;
        }
    }
    return 0;
}

bool find_slp_typ(u32 dsdt, u8* typa, u8* typb) {
    const auto* header = reinterpret_cast<const SdtHeader*>(dsdt);
    if (memcmp(header->signature, "DSDT", 4) != 0 || header->length < 36) {
        return false;
    }
    const u8* start = reinterpret_cast<const u8*>(dsdt) + 36;
    const u8* end = reinterpret_cast<const u8*>(dsdt) + header->length;

    for (const u8* p = start; p + 5 < end; ++p) {
        if (p[0] != 0x5F || p[1] != 0x53 || p[2] != 0x35 || p[3] != 0x5F) {
            continue;  // "_S5_"
        }
        for (const u8* q = p + 4; q < p + 16 && q + 4 < end; ++q) {
            if (*q != 0x12) {
                continue;  // PackageOp
            }
            const u8* r = q + 1;
            const u8 package_length = *r++;
            if (package_length & 0xC0) {
                ++r;  // multi-byte package length, skip the extra bytes
                if ((package_length & 0xC0) == 0xC0) {
                    r += 2;
                } else if ((package_length & 0xC0) == 0x80) {
                    ++r;
                }
            }
            const u8 elements = *r++;
            if (elements >= 2) {
                *typa = *r++;
                *typb = *r;
                return true;
            }
        }
    }
    return false;
}

}  // namespace

namespace acpi {

bool init() {
    g_available = false;
    const u32 rsdp = find_rsdp();
    if (!rsdp) {
        return false;
    }

    const auto* rsdp_bytes = reinterpret_cast<const u8*>(rsdp);
    const u8 revision = rsdp_bytes[15];
    u32 rsdt = *reinterpret_cast<const u32*>(rsdp + 16);
    if (revision >= 2) {
        const u32 xsdt_low = *reinterpret_cast<const u32*>(rsdp + 24);
        if (xsdt_low) {
            rsdt = xsdt_low;  // both fit below 4 GiB on PCs
        }
    }
    if (!rsdt) {
        return false;
    }

    const auto* rsdt_header = reinterpret_cast<const SdtHeader*>(rsdt);
    if (memcmp(rsdt_header->signature, "RSDT", 4) != 0 &&
        memcmp(rsdt_header->signature, "XSDT", 4) != 0) {
        return false;
    }
    if (rsdt_header->length < 36 || rsdt_header->length > 1024 * 1024) {
        return false;
    }

    const bool xsdt = memcmp(rsdt_header->signature, "XSDT", 4) == 0;
    const u32 entries = (rsdt_header->length - 36) / (xsdt ? 8 : 4);
    u32 fadt = 0;
    for (u32 i = 0; i < entries; ++i) {
        u32 table;
        if (xsdt) {
            table = *reinterpret_cast<const u32*>(rsdt + 36 + i * 8);
        } else {
            table = *reinterpret_cast<const u32*>(rsdt + 36 + i * 4);
        }
        if (!table) {
            continue;
        }
        const auto* header = reinterpret_cast<const SdtHeader*>(table);
        if (memcmp(header->signature, "FACP", 4) == 0) {
            fadt = table;
            break;
        }
    }
    if (!fadt) {
        return false;
    }

    const auto* fadt_bytes = reinterpret_cast<const u8*>(fadt);
    // FADT offsets: 0x28 DSDT, 0x40 PM1a_CNT_BLK, 0x44 PM1b_CNT_BLK.
    g_pm1a_cnt = *reinterpret_cast<const u32*>(fadt_bytes + 64);
    g_pm1b_cnt = *reinterpret_cast<const u32*>(fadt_bytes + 68);
    const u32 dsdt = *reinterpret_cast<const u32*>(fadt_bytes + 40);

    g_slp_typa = 5;  // sane default for QEMU/PC
    g_slp_typb = 5;
    if (dsdt) {
        u8 typa = 0;
        u8 typb = 0;
        if (find_slp_typ(dsdt, &typa, &typb)) {
            g_slp_typa = typa;
            g_slp_typb = typb;
        }
    }

    // FADT revision >= 2 carries a reset register at offset 116.
    const u8 fadt_revision = fadt_bytes[8];
    if (fadt_revision >= 2) {
        g_reset_space = fadt_bytes[116];
        g_reset_address = *reinterpret_cast<const u32*>(fadt_bytes + 120);
        g_reset_value = fadt_bytes[128];
        g_reset_available = g_reset_space == 1 && g_reset_address != 0;
    }

    g_available = g_pm1a_cnt != 0;
    return g_available;
}

bool available() {
    return g_available;
}

bool shutdown() {
    if (!g_available) {
        return false;
    }
    const u16 value = static_cast<u16>(((g_slp_typa & 0x07) << 10) | (1u << 13));
    io::outw(static_cast<u16>(g_pm1a_cnt), value);
    if (g_pm1b_cnt) {
        io::outw(static_cast<u16>(g_pm1b_cnt),
                 static_cast<u16>(((g_slp_typb & 0x07) << 10) | (1u << 13)));
    }
    return true;
}

void fallback_shutdown() {
    // QEMU/Bochs compatible ACPI PM1a control ports used when the firmware
    // tables could not be parsed.
    io::outw(0x604, 0x3400);
    io::outw(0x604, 0x2000);
    io::outw(0xB004, 0x3400);
    io::outw(0xB004, 0x2000);
}

bool reset() {
    if (g_reset_available) {
        io::outb(static_cast<u16>(g_reset_address), g_reset_value);
        return true;
    }
    return false;
}

}  // namespace acpi
