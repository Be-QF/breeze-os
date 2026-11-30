#include "ramfs.h"

#include "console.h"
#include "heap.h"
#include "string.h"

namespace {

struct File {
    char name[ramfs::kNameLength];
    u8* data;
    u32 size;
    u32 capacity;
    bool used;
};

File g_files[ramfs::kMaxFiles];

File* find(const char* name) {
    for (u32 i = 0; i < ramfs::kMaxFiles; ++i) {
        if (g_files[i].used && str::equals(g_files[i].name, name)) {
            return &g_files[i];
        }
    }
    return nullptr;
}

File* allocate_slot(const char* name) {
    if (!name || !*name || strlen(name) >= ramfs::kNameLength) {
        return nullptr;
    }
    for (u32 i = 0; i < ramfs::kMaxFiles; ++i) {
        File& file = g_files[i];
        if (!file.used) {
            file.used = true;
            file.data = nullptr;
            file.size = 0;
            file.capacity = 0;
            strcpy(file.name, name);
            return &file;
        }
    }
    return nullptr;
}

void print_padded(const char* text, u32 width) {
    const usize length = strlen(text);
    console::write(text);
    for (usize i = static_cast<usize>(length); i < width; ++i) {
        console::putc(' ');
    }
}

}  // namespace

namespace ramfs {

void init() {
    for (u32 i = 0; i < kMaxFiles; ++i) {
        g_files[i].used = false;
        g_files[i].data = nullptr;
        g_files[i].size = 0;
        g_files[i].capacity = 0;
        g_files[i].name[0] = '\0';
    }
}

bool create(const char* name) {
    if (find(name)) {
        return false;
    }
    return allocate_slot(name) != nullptr;
}

bool exists(const char* name) {
    return find(name) != nullptr;
}

bool write_file(const char* name, const u8* data, u32 length) {
    File* file = find(name);
    if (!file) {
        file = allocate_slot(name);
    }
    if (!file) {
        return false;
    }

    if (length > file->capacity) {
        void* buffer = heap::alloc(length ? length : 1);
        if (!buffer) {
            return false;
        }
        if (file->data && file->size) {
            memcpy(buffer, file->data, file->size);
        }
        if (file->data) {
            heap::free(file->data);
        }
        file->data = static_cast<u8*>(buffer);
        file->capacity = length;
    }
    if (length) {
        memcpy(file->data, data, length);
    }
    file->size = length;
    return true;
}

bool remove(const char* name) {
    File* file = find(name);
    if (!file) {
        return false;
    }
    if (file->data) {
        heap::free(file->data);
    }
    file->used = false;
    file->data = nullptr;
    file->size = 0;
    file->capacity = 0;
    file->name[0] = '\0';
    return true;
}

const u8* read_file(const char* name, u32* length) {
    File* file = find(name);
    if (!file) {
        return nullptr;
    }
    if (length) {
        *length = file->size;
    }
    return file->data;
}

const char* name_at(u32 index) {
    u32 seen = 0;
    for (u32 i = 0; i < kMaxFiles; ++i) {
        if (!g_files[i].used) {
            continue;
        }
        if (seen == index) {
            return g_files[i].name;
        }
        ++seen;
    }
    return nullptr;
}

u32 size_at(u32 index) {
    u32 seen = 0;
    for (u32 i = 0; i < kMaxFiles; ++i) {
        if (!g_files[i].used) {
            continue;
        }
        if (seen == index) {
            return g_files[i].size;
        }
        ++seen;
    }
    return 0;
}

u32 file_count() {
    u32 count = 0;
    for (u32 i = 0; i < kMaxFiles; ++i) {
        if (g_files[i].used) {
            ++count;
        }
    }
    return count;
}

u32 bytes_used() {
    u32 sum = 0;
    for (u32 i = 0; i < kMaxFiles; ++i) {
        if (g_files[i].used) {
            sum += g_files[i].size;
        }
    }
    return sum;
}

void list() {
    console::printf("  NAME                             SIZE\n");
    u32 shown = 0;
    for (u32 i = 0; i < kMaxFiles; ++i) {
        if (!g_files[i].used) {
            continue;
        }
        console::write("  ");
        print_padded(g_files[i].name, 32);
        console::printf("%u\n", g_files[i].size);
        ++shown;
    }
    if (shown == 0) {
        console::printf("  (empty)\n");
    }
    console::printf("%u file(s), %u byte(s)\n", file_count(), bytes_used());
}

}  // namespace ramfs
