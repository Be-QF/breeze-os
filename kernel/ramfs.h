#pragma once

#include "types.h"

namespace ramfs {

constexpr u32 kMaxFiles = 16;
constexpr u32 kNameLength = 32;

void init();
bool create(const char* name);
bool exists(const char* name);
bool write_file(const char* name, const u8* data, u32 length);
bool remove(const char* name);
const u8* read_file(const char* name, u32* length);
u32 file_count();
const char* name_at(u32 index);
u32 size_at(u32 index);
u32 bytes_used();
void list();

}  // namespace ramfs
