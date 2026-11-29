#pragma once

#include "types.h"

extern "C" {
void* memcpy(void* dest, const void* src, usize count);
void* memset(void* dest, int value, usize count);
void* memmove(void* dest, const void* src, usize count);
int memcmp(const void* lhs, const void* rhs, usize count);
usize strlen(const char* text);
int strcmp(const char* lhs, const char* rhs);
int strncmp(const char* lhs, const char* rhs, usize count);
char* strcpy(char* dest, const char* src);
char* strncpy(char* dest, const char* src, usize count);
}

namespace str {
char to_lower(char c);
bool equals(const char* lhs, const char* rhs);
bool starts_with(const char* text, const char* prefix);
void trim(char* text);
u32 parse_u32(const char* text);
}
