#include "heap.h"

#include "memory.h"

namespace {

constexpr u32 kAlign = 16;
constexpr u32 kMinSplit = 32;
constexpr u32 kDefaultBase = 0x00200000;  // 2 MiB
constexpr u32 kDefaultSize = 8u * 1024u * 1024;

struct Block {
    u32 size;
    u32 free;
    Block* next;
    u32 padding;
};

Block* g_head = nullptr;
u32 g_base = 0;
u32 g_total = 0;

u32 align_up(u32 value) {
    return (value + (kAlign - 1)) & ~(kAlign - 1);
}

bool range_usable(u32 base, u32 size) {
    const memory::Entry* map = memory::entries();
    for (u32 i = 0; i < memory::count(); ++i) {
        if (map[i].type != 1) {
            continue;
        }
        const u64 start = map[i].base;
        const u64 end = map[i].base + map[i].length;
        if (static_cast<u64>(base) >= start &&
            static_cast<u64>(base) + size <= end) {
            return true;
        }
    }
    return false;
}

u32 pick_size(u32 base, u32 wanted) {
    const memory::Entry* map = memory::entries();
    for (u32 i = 0; i < memory::count(); ++i) {
        if (map[i].type != 1) {
            continue;
        }
        const u64 start = map[i].base;
        const u64 end = map[i].base + map[i].length;
        const u64 lo = start > base ? start : base;
        if (end <= lo) {
            continue;
        }
        const u64 available = end - lo;
        const u32 size = available > wanted ? wanted : static_cast<u32>(available);
        if (size >= 1024 * 1024) {
            return size;
        }
    }
    return 0;
}

}  // namespace

extern "C" u8 __bss_end[];

namespace heap {

bool init() {
    // The kernel BSS holds the compositor back buffer and wallpaper cache, so
    // place the heap after it instead of at a fixed 2 MiB (which would overlap).
    u32 base = kDefaultBase;
    const u32 bss_end = reinterpret_cast<u32>(&__bss_end[0]);
    const u32 after_bss = (bss_end + 0xFFFFu) & ~0xFFFFu;
    if (after_bss > base) {
        base = after_bss;
    }
    u32 size = kDefaultSize;

    if (!range_usable(base, size)) {
        size = pick_size(base, kDefaultSize);
        if (size == 0) {
            // Fall back to the first usable region above 2 MiB.
            const memory::Entry* map = memory::entries();
            for (u32 i = 0; i < memory::count(); ++i) {
                if (map[i].type != 1) {
                    continue;
                }
                const u64 start = map[i].base;
                const u64 end = map[i].base + map[i].length;
                if (end <= 0x00200000) {
                    continue;
                }
                const u64 lo = start < 0x00200000 ? 0x00200000 : start;
                u32 candidate = static_cast<u32>((lo + (kAlign - 1)) & ~(kAlign - 1));
                u32 available = static_cast<u32>(end - candidate);
                if (available >= 1024 * 1024) {
                    base = candidate;
                    size = available > kDefaultSize ? kDefaultSize : available;
                    break;
                }
            }
        }
    }

    if (size < 64 * 1024) {
        return false;
    }

    g_base = base;
    g_total = size;
    g_head = reinterpret_cast<Block*>(base);
    g_head->size = size - sizeof(Block);
    g_head->free = 1;
    g_head->next = nullptr;
    return true;
}

void* alloc(usize bytes) {
    if (!g_head || bytes == 0) {
        return nullptr;
    }
    const u32 need = align_up(bytes);

    for (Block* block = g_head; block; block = block->next) {
        if (!block->free || block->size < need) {
            continue;
        }
        if (block->size - need >= sizeof(Block) + kMinSplit) {
            auto* split =
                reinterpret_cast<Block*>(reinterpret_cast<u8*>(block) + sizeof(Block) + need);
            split->size = block->size - need - sizeof(Block);
            split->free = 1;
            split->next = block->next;
            block->next = split;
            block->size = need;
        }
        block->free = 0;
        return reinterpret_cast<u8*>(block) + sizeof(Block);
    }
    return nullptr;
}

void free(void* pointer) {
    if (!pointer) {
        return;
    }
    auto* target =
        reinterpret_cast<Block*>(reinterpret_cast<u8*>(pointer) - sizeof(Block));
    target->free = 1;

    for (Block* block = g_head; block && block->next;) {
        if (block->free && block->next->free) {
            block->size += sizeof(Block) + block->next->size;
            block->next = block->next->next;
        } else {
            block = block->next;
        }
    }
}

u32 total() {
    return g_total;
}

u32 used() {
    u32 sum = 0;
    for (Block* block = g_head; block; block = block->next) {
        if (!block->free) {
            sum += block->size + sizeof(Block);
        }
    }
    return sum;
}

u32 free_bytes() {
    u32 sum = 0;
    for (Block* block = g_head; block; block = block->next) {
        if (block->free) {
            sum += block->size;
        }
    }
    return sum;
}

u32 block_count() {
    u32 count = 0;
    for (Block* block = g_head; block; block = block->next) {
        ++count;
    }
    return count;
}

u32 base_address() {
    return g_base;
}

}  // namespace heap
