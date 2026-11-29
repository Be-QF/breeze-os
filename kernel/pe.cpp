#include "pe.h"

#include "console.h"
#include "serial.h"
#include "syscall.h"
#include "win32.h"

namespace {

constexpr u32 kImageBaseMin = 0x02000000;  // 32 MiB
constexpr u32 kImageBaseMax = 0x08000000;  // 128 MiB

struct DosHeader {
    u16 magic;
    u16 pad[29];
    u32 lfanew;
} __attribute__((packed));

struct CoffHeader {
    u16 machine;
    u16 sections;
    u32 timestamp;
    u32 symbol_table;
    u32 symbol_count;
    u16 optional_size;
    u16 characteristics;
} __attribute__((packed));

struct OptionalHeader {
    u16 magic;
    u8 major_linker;
    u8 minor_linker;
    u32 code_size;
    u32 initialized_data_size;
    u32 uninitialized_data_size;
    u32 entry_point;
    u32 code_base;
    u32 data_base;
    u32 image_base;
    u32 section_alignment;
    u32 file_alignment;
    u16 os_major;
    u16 os_minor;
    u16 image_major;
    u16 image_minor;
    u16 subsystem_major;
    u16 subsystem_minor;
    u32 win32_version;
    u32 image_size;
    u32 headers_size;
    u32 checksum;
    u16 subsystem;
    u16 dll_characteristics;
    u32 stack_reserve;
    u32 stack_commit;
    u32 heap_reserve;
    u32 heap_commit;
    u32 loader_flags;
    u32 data_directory_count;
    struct {
        u32 address;
        u32 size;
    } directory[16];
} __attribute__((packed));

struct SectionHeader {
    char name[8];
    u32 virtual_size;
    u32 virtual_address;
    u32 raw_size;
    u32 raw_offset;
    u32 relocations;
    u32 line_numbers;
    u16 relocation_count;
    u16 line_number_count;
    u32 characteristics;
} __attribute__((packed));

struct ImportDescriptor {
    u32 original_first_thunk;
    u32 timestamp;
    u32 forwarder_chain;
    u32 name;
    u32 first_thunk;
} __attribute__((packed));

u32 g_jump_buffer[6];

const char* rva_string(u32 image_base, u32 rva) {
    return reinterpret_cast<const char*>(image_base + rva);
}

bool resolve_imports(u32 image_base, const OptionalHeader& optional) {
    const u32 import_rva = optional.directory[1].address;
    if (import_rva == 0) {
        return true;
    }
    ImportDescriptor* descriptor =
        reinterpret_cast<ImportDescriptor*>(image_base + import_rva);
    for (u32 d = 0; d < 32; ++d, ++descriptor) {
        if (descriptor->name == 0 && descriptor->first_thunk == 0) {
            break;
        }
        serial::write("[pe] import dll ");
        serial::write(rva_string(image_base, descriptor->name));
        serial::write("\n");
        u32 lookup_rva = descriptor->original_first_thunk;
        if (lookup_rva == 0) {
            lookup_rva = descriptor->first_thunk;
        }
        const u32* lookup = reinterpret_cast<const u32*>(image_base + lookup_rva);
        u32* address = reinterpret_cast<u32*>(image_base + descriptor->first_thunk);
        for (u32 i = 0; i < 64; ++i) {
            if (lookup[i] == 0) {
                break;
            }
            if ((lookup[i] & 0x80000000u) == 0) {
                const char* name =
                    reinterpret_cast<const char*>(image_base + lookup[i] + 2);
                const u32 target = win32::lookup(name);
                if (target == 0) {
                    console::printf("[pe] missing import: %s\n", name);
                    return false;
                }
                address[i] = target;
                serial::write("[pe]   ");
                serial::write(name);
                serial::write("\n");
            }
        }
    }
    return true;
}

}  // namespace

extern "C" u32 program_save(u32* buffer);

namespace pe {

bool run(const u8* data, u32 size) {
    if (!data || size < 64) {
        return false;
    }
    const DosHeader* dos = reinterpret_cast<const DosHeader*>(data);
    if (dos->magic != 0x5A4D) {  // "MZ"
        return false;
    }
    const u32 pe_offset = dos->lfanew;
    if (pe_offset + sizeof(CoffHeader) + 2 > size) {
        return false;
    }
    if (data[pe_offset] != 'P' || data[pe_offset + 1] != 'E' || data[pe_offset + 2] != 0 ||
        data[pe_offset + 3] != 0) {
        return false;
    }
    const CoffHeader* coff = reinterpret_cast<const CoffHeader*>(data + pe_offset + 4);
    if (coff->machine != 0x014C) {
        console::printf("[pe] unsupported machine %x\n", coff->machine);
        return false;
    }
    if (coff->optional_size < sizeof(OptionalHeader)) {
        return false;
    }
    const OptionalHeader* optional = reinterpret_cast<const OptionalHeader*>(
        data + pe_offset + 4 + sizeof(CoffHeader));
    if (optional->magic != 0x010B) {
        console::printf("[pe] not PE32 (magic %x)\n", optional->magic);
        return false;
    }
    const u32 image_base = optional->image_base;
    if (image_base < kImageBaseMin || image_base + optional->image_size > kImageBaseMax) {
        console::printf("[pe] image base out of range: %p\n", image_base);
        return false;
    }
    if (optional->headers_size > size) {
        return false;
    }

    // Copy headers and sections into the image area.
    u8* image = reinterpret_cast<u8*>(image_base);
    for (u32 i = 0; i < optional->headers_size; ++i) {
        image[i] = data[i];
    }
    const u32 section_table = pe_offset + 4 + sizeof(CoffHeader) + coff->optional_size;
    if (section_table + coff->sections * sizeof(SectionHeader) > size) {
        return false;
    }
    const SectionHeader* sections =
        reinterpret_cast<const SectionHeader*>(data + section_table);
    for (u16 i = 0; i < coff->sections; ++i) {
        const SectionHeader& section = sections[i];
        if (section.raw_size == 0 || section.raw_offset == 0) {
            continue;
        }
        if (static_cast<u64>(section.raw_offset) + section.raw_size > size) {
            return false;
        }
        u8* destination = image + section.virtual_address;
        const u8* source = data + section.raw_offset;
        for (u32 b = 0; b < section.raw_size; ++b) {
            destination[b] = source[b];
        }
        for (u32 b = section.raw_size; b < section.virtual_size; ++b) {
            destination[b] = 0;
        }
    }

    if (!resolve_imports(image_base, *optional)) {
        return false;
    }

    console::printf("[pe] loaded %p, entry %p\n", image_base,
                    image_base + optional->entry_point);
    serial::write("[pe] running\n");

    syscall::set_jump_buffer(g_jump_buffer);
    if (program_save(g_jump_buffer) == 0) {
        void (*entry)() = reinterpret_cast<void (*)()>(image_base + optional->entry_point);
        entry();
        syscall::set_jump_buffer(nullptr);
        return true;
    }
    syscall::set_jump_buffer(nullptr);
    return true;
}

}  // namespace pe
