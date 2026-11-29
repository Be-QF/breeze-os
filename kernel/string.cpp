#include "string.h"

extern "C" void* memcpy(void* dest, const void* src, usize count) {
    auto* d = static_cast<u8*>(dest);
    const auto* s = static_cast<const u8*>(src);
    for (usize i = 0; i < count; ++i) {
        d[i] = s[i];
    }
    return dest;
}

extern "C" void* memset(void* dest, int value, usize count) {
    auto* d = static_cast<u8*>(dest);
    for (usize i = 0; i < count; ++i) {
        d[i] = static_cast<u8>(value);
    }
    return dest;
}

extern "C" void* memmove(void* dest, const void* src, usize count) {
    auto* d = static_cast<u8*>(dest);
    const auto* s = static_cast<const u8*>(src);
    if (d < s) {
        for (usize i = 0; i < count; ++i) {
            d[i] = s[i];
        }
    } else if (d > s) {
        for (usize i = count; i > 0; --i) {
            d[i - 1] = s[i - 1];
        }
    }
    return dest;
}

extern "C" int memcmp(const void* lhs, const void* rhs, usize count) {
    const auto* a = static_cast<const u8*>(lhs);
    const auto* b = static_cast<const u8*>(rhs);
    for (usize i = 0; i < count; ++i) {
        if (a[i] != b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }
    return 0;
}

extern "C" usize strlen(const char* text) {
    usize length = 0;
    while (text[length]) {
        ++length;
    }
    return length;
}

extern "C" int strcmp(const char* lhs, const char* rhs) {
    while (*lhs && *lhs == *rhs) {
        ++lhs;
        ++rhs;
    }
    return static_cast<u8>(*lhs) - static_cast<u8>(*rhs);
}

extern "C" int strncmp(const char* lhs, const char* rhs, usize count) {
    for (usize i = 0; i < count; ++i) {
        if (lhs[i] != rhs[i] || !lhs[i]) {
            return static_cast<u8>(lhs[i]) - static_cast<u8>(rhs[i]);
        }
    }
    return 0;
}

extern "C" char* strcpy(char* dest, const char* src) {
    char* out = dest;
    while ((*dest++ = *src++)) {
    }
    return out;
}

extern "C" char* strncpy(char* dest, const char* src, usize count) {
    usize i = 0;
    for (; i < count && src[i]; ++i) {
        dest[i] = src[i];
    }
    for (; i < count; ++i) {
        dest[i] = '\0';
    }
    return dest;
}

namespace str {

char to_lower(char c) {
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

bool equals(const char* lhs, const char* rhs) {
    return strcmp(lhs, rhs) == 0;
}

bool starts_with(const char* text, const char* prefix) {
    while (*prefix) {
        if (*text++ != *prefix++) {
            return false;
        }
    }
    return true;
}

void trim(char* text) {
    char* start = text;
    while (*start == ' ' || *start == '\t') {
        ++start;
    }
    if (start != text) {
        char* out = text;
        while ((*out++ = *start++)) {
        }
    }
    usize length = strlen(text);
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t' ||
                          text[length - 1] == '\r' || text[length - 1] == '\n')) {
        text[--length] = '\0';
    }
}

u32 parse_u32(const char* text) {
    u32 value = 0;
    while (*text >= '0' && *text <= '9') {
        value = value * 10 + static_cast<u32>(*text - '0');
        ++text;
    }
    return value;
}

}  // namespace str
