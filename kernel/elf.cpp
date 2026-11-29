#include "elf.h"

#include "console.h"
#include "syscall.h"

namespace {

constexpr u32 kProgramBase = 0x02000000;  // 32 MiB
constexpr u32 kProgramLimit = 0x08000000;  // 128 MiB

struct ElfHeader {
    u8 ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u32 entry;
    u32 ph_offset;
    u32 sh_offset;
    u32 flags;
    u16 header_size;
    u16 ph_entry_size;
    u16 ph_count;
    u16 sh_entry_size;
    u16 sh_count;
    u16 sh_string_index;
} __attribute__((packed));

struct ProgramHeader {
    u32 type;
    u32 offset;
    u32 vaddr;
    u32 paddr;
    u32 file_size;
    u32 memory_size;
    u32 flags;
    u32 align;
} __attribute__((packed));

u32 g_jump_buffer[6];
u32 g_last_exit = 0;

}  // namespace

extern "C" u32 program_save(u32* buffer);

namespace elf {

bool run(const u8* data, u32 size) {
    if (!data || size < sizeof(ElfHeader)) {
        return false;
    }
    const ElfHeader* header = reinterpret_cast<const ElfHeader*>(data);
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' || header->ident[2] != 'L' ||
        header->ident[3] != 'F' || header->ident[4] != 1) {
        return false;
    }
    if (header->machine != 3 || header->type != 2) {  // i386, ET_EXEC
        return false;
    }
    if (header->ph_entry_size != sizeof(ProgramHeader) || header->ph_count == 0) {
        return false;
    }
    if (static_cast<u64>(header->ph_offset) +
            static_cast<u64>(header->ph_entry_size) * header->ph_count >
        size) {
        return false;
    }

    // Copy every PT_LOAD segment into identity-mapped memory.
    for (u16 i = 0; i < header->ph_count; ++i) {
        const ProgramHeader* ph = reinterpret_cast<const ProgramHeader*>(
            data + header->ph_offset + static_cast<u32>(i) * header->ph_entry_size);
        if (ph->type != 1) {  // PT_LOAD
            continue;
        }
        if (ph->vaddr < kProgramBase || ph->vaddr + ph->memory_size > kProgramLimit) {
            console::printf("[compat] segment rejected: vaddr=%p size=%u\n", ph->vaddr,
                            ph->memory_size);
            return false;
        }
        if (static_cast<u64>(ph->offset) + ph->file_size > size) {
            return false;
        }
        u8* destination = reinterpret_cast<u8*>(ph->vaddr);
        const u8* source = data + ph->offset;
        for (u32 b = 0; b < ph->file_size; ++b) {
            destination[b] = source[b];
        }
        for (u32 b = ph->file_size; b < ph->memory_size; ++b) {
            destination[b] = 0;
        }
    }

    if (header->entry < kProgramBase || header->entry >= kProgramLimit) {
        console::printf("[compat] entry point out of range: %p\n", header->entry);
        return false;
    }

    syscall::set_jump_buffer(g_jump_buffer);
    if (program_save(g_jump_buffer) == 0) {
        void (*entry)() = reinterpret_cast<void (*)()>(header->entry);
        entry();
        // A program that returns without exit(2) is treated as exit code 0.
        syscall::set_jump_buffer(nullptr);
        g_last_exit = 0;
        return true;
    }
    syscall::set_jump_buffer(nullptr);
    g_last_exit = syscall::exit_code();
    return true;
}

u32 last_exit_code() {
    return g_last_exit;
}

}  // namespace elf
