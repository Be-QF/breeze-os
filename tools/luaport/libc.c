/* Minimal C library for Breeze OS compatible programs (Lua port).
 * Freestanding: heap lives in a static arena, console output uses int 0x80. */
#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct BreezeFile {
    int unused;
};

static struct BreezeFile g_stdin_file;
static struct BreezeFile g_stdout_file;
static struct BreezeFile g_stderr_file;
FILE* stdin = &g_stdin_file;
FILE* stdout = &g_stdout_file;
FILE* stderr = &g_stderr_file;

int errno;

/* ------------------------------------------------------------- syscalls ---- */
static int sys1(int number, int a) {
    int result;
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a) : "memory");
    return result;
}
static int sys2(int number, int a, int b) {
    int result;
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a), "c"(b)
                     : "memory");
    return result;
}
static int sys3(int number, int a, int b, int c) {
    int result;
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a), "c"(b), "d"(c)
                     : "memory");
    return result;
}

void breeze_console_write(const char* text, unsigned int length) {
    if (length) {
        sys2(1, (int)text, (int)length);
    }
}

void breeze_console_error(const char* text, unsigned int length) {
    breeze_console_write(text, length);
}

/* ------------------------------------------------------------- allocator --- */
#define ARENA_SIZE (6u * 1024u * 1024u)

static unsigned char g_arena[ARENA_SIZE] __attribute__((aligned(16)));
static unsigned int g_arena_used;

typedef struct Block {
    unsigned int size; /* payload size, header excluded */
    int free;
    struct Block* next;
} Block;

static Block* g_blocks;

void* malloc(size_t size) {
    if (size == 0) {
        size = 1;
    }
    size = (size + 7u) & ~7u;
    for (Block* block = g_blocks; block; block = block->next) {
        if (block->free && block->size >= size) {
            if (block->size >= size + 16) {
                Block* rest = (Block*)((unsigned char*)block + sizeof(Block) + size);
                rest->size = block->size - size - sizeof(Block);
                rest->free = 1;
                rest->next = block->next;
                block->size = size;
                block->next = rest;
            }
            block->free = 0;
            return (unsigned char*)block + sizeof(Block);
        }
    }
    unsigned int needed = size + sizeof(Block);
    if (g_arena_used + needed > ARENA_SIZE) {
        errno = ENOMEM;
        return NULL;
    }
    Block* block = (Block*)(g_arena + g_arena_used);
    g_arena_used += needed;
    block->size = size;
    block->free = 0;
    block->next = g_blocks;
    g_blocks = block;
    return (unsigned char*)block + sizeof(Block);
}

void free(void* pointer) {
    if (!pointer) {
        return;
    }
    Block* block = (Block*)((unsigned char*)pointer - sizeof(Block));
    block->free = 1;
}

void* calloc(size_t count, size_t size) {
    size_t total = count * size;
    void* pointer = malloc(total);
    if (pointer) {
        memset(pointer, 0, total);
    }
    return pointer;
}

void* realloc(void* pointer, size_t size) {
    if (!pointer) {
        return malloc(size);
    }
    if (size == 0) {
        free(pointer);
        return NULL;
    }
    Block* block = (Block*)((unsigned char*)pointer - sizeof(Block));
    if (block->size >= size) {
        return pointer;
    }
    void* replacement = malloc(size);
    if (!replacement) {
        return NULL;
    }
    memcpy(replacement, pointer, block->size);
    free(pointer);
    return replacement;
}

/* -------------------------------------------------------------- strings ---- */
void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* to = (unsigned char*)destination;
    const unsigned char* from = (const unsigned char*)source;
    while (count--) {
        *to++ = *from++;
    }
    return destination;
}

void* memmove(void* destination, const void* source, size_t count) {
    unsigned char* to = (unsigned char*)destination;
    const unsigned char* from = (const unsigned char*)source;
    if (to < from) {
        while (count--) {
            *to++ = *from++;
        }
    } else {
        while (count--) {
            to[count] = from[count];
        }
    }
    return destination;
}

void* memset(void* destination, int value, size_t count) {
    unsigned char* to = (unsigned char*)destination;
    while (count--) {
        *to++ = (unsigned char)value;
    }
    return destination;
}

int memcmp(const void* left, const void* right, size_t count) {
    const unsigned char* a = (const unsigned char*)left;
    const unsigned char* b = (const unsigned char*)right;
    while (count--) {
        if (*a != *b) {
            return (int)*a - (int)*b;
        }
        ++a;
        ++b;
    }
    return 0;
}

void* memchr(const void* memory, int character, size_t count) {
    const unsigned char* bytes = (const unsigned char*)memory;
    for (size_t i = 0; i < count; ++i) {
        if (bytes[i] == (unsigned char)character) {
            return (void*)(bytes + i);
        }
    }
    return NULL;
}

size_t strlen(const char* text) {
    size_t length = 0;
    while (text[length]) {
        ++length;
    }
    return length;
}

int strcmp(const char* left, const char* right) {
    while (*left && *left == *right) {
        ++left;
        ++right;
    }
    return (int)(unsigned char)*left - (int)(unsigned char)*right;
}

int strncmp(const char* left, const char* right, size_t count) {
    while (count && *left && *left == *right) {
        ++left;
        ++right;
        --count;
    }
    if (count == 0) {
        return 0;
    }
    return (int)(unsigned char)*left - (int)(unsigned char)*right;
}

char* strcpy(char* destination, const char* source) {
    char* result = destination;
    while ((*destination++ = *source++)) {
    }
    return result;
}

char* strncpy(char* destination, const char* source, size_t count) {
    char* result = destination;
    while (count && *source) {
        *destination++ = *source++;
        --count;
    }
    while (count--) {
        *destination++ = '\0';
    }
    return result;
}

char* strcat(char* destination, const char* source) {
    strcpy(destination + strlen(destination), source);
    return destination;
}

char* strncat(char* destination, const char* source, size_t count) {
    char* end = destination + strlen(destination);
    while (count-- && *source) {
        *end++ = *source++;
    }
    *end = '\0';
    return destination;
}

char* strchr(const char* text, int character) {
    while (*text) {
        if (*text == (char)character) {
            return (char*)text;
        }
        ++text;
    }
    return (character == 0) ? (char*)text : NULL;
}

char* strrchr(const char* text, int character) {
    const char* last = NULL;
    while (*text) {
        if (*text == (char)character) {
            last = text;
        }
        ++text;
    }
    return (char*)last;
}

char* strstr(const char* text, const char* needle) {
    if (!*needle) {
        return (char*)text;
    }
    for (; *text; ++text) {
        const char* a = text;
        const char* b = needle;
        while (*a && *b && *a == *b) {
            ++a;
            ++b;
        }
        if (!*b) {
            return (char*)text;
        }
    }
    return NULL;
}

size_t strcspn(const char* text, const char* reject) {
    size_t count = 0;
    while (text[count] && !strchr(reject, text[count])) {
        ++count;
    }
    return count;
}

size_t strspn(const char* text, const char* accept) {
    size_t count = 0;
    while (text[count] && strchr(accept, text[count])) {
        ++count;
    }
    return count;
}

char* strpbrk(const char* text, const char* accept) {
    while (*text) {
        if (strchr(accept, *text)) {
            return (char*)text;
        }
        ++text;
    }
    return NULL;
}

char* strdup(const char* text) {
    const size_t length = strlen(text) + 1;
    char* copy = (char*)malloc(length);
    if (copy) {
        memcpy(copy, text, length);
    }
    return copy;
}

int strcoll(const char* left, const char* right) { return strcmp(left, right); }

char* strerror(int error) {
    (void)error;
    return (char*)"error";
}

/* ---------------------------------------------------------------- ctype ---- */
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
int isprint(int c) { return c >= 32 && c < 127; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int tolower(int c) { return isupper(c) ? c + 32 : c; }
int toupper(int c) { return islower(c) ? c - 32 : c; }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int iscntrl(int c) { return c < 32 || c == 127; }
int ispunct(int c) { return isprint(c) && !isalnum(c) && c != ' '; }
int isgraph(int c) { return c > 32 && c < 127; }

/* -------------------------------------------------------------- numbers ---- */
static unsigned long long udivmod64(unsigned long long value, unsigned int base,
                                   unsigned int* remainder) {
    unsigned long long quotient = 0;
    unsigned long long rest = 0;
    for (int bit = 63; bit >= 0; --bit) {
        rest = (rest << 1) | ((value >> bit) & 1u);
        if (rest >= base) {
            rest -= base;
            quotient |= (1ull << bit);
        }
    }
    *remainder = (unsigned int)rest;
    return quotient;
}

long long __divdi3(long long a, long long b) {
    int negative = 0;
    unsigned long long ua;
    unsigned long long ub;
    if (a < 0) { negative ^= 1; ua = (unsigned long long)(-(a + 1)) + 1; } else { ua = (unsigned long long)a; }
    if (b < 0) { negative ^= 1; ub = (unsigned long long)(-(b + 1)) + 1; } else { ub = (unsigned long long)b; }
    if (ub == 0) {
        return 0;
    }
    unsigned long long quotient = 0;
    unsigned long long rest = 0;
    for (int bit = 63; bit >= 0; --bit) {
        rest = (rest << 1) | ((ua >> bit) & 1ull);
        if (rest >= ub) {
            rest -= ub;
            quotient |= (1ull << bit);
        }
    }
    return negative ? -(long long)quotient : (long long)quotient;
}

unsigned long long __udivdi3(unsigned long long a, unsigned long long b) {
    if (b == 0) {
        return 0;
    }
    unsigned long long quotient = 0;
    unsigned long long rest = 0;
    for (int bit = 63; bit >= 0; --bit) {
        rest = (rest << 1) | ((a >> bit) & 1ull);
        if (rest >= b) {
            rest -= b;
            quotient |= (1ull << bit);
        }
    }
    return quotient;
}

long long __moddi3(long long a, long long b) {
    const long long quotient = __divdi3(a, b);
    return a - quotient * b;
}

unsigned long long __umoddi3(unsigned long long a, unsigned long long b) {
    const unsigned long long quotient = __udivdi3(a, b);
    return a - quotient * b;
}

long long __divmoddi4(long long a, long long b, long long* remainder) {
    const long long quotient = __divdi3(a, b);
    *remainder = a - quotient * b;
    return quotient;
}

double strtod(const char* text, char** end) {
    const char* p = text;
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    int negative = 0;
    if (*p == '+' || *p == '-') {
        negative = (*p == '-');
        ++p;
    }
    double value = 0.0;
    while (isdigit((unsigned char)*p)) {
        value = value * 10.0 + (*p - '0');
        ++p;
    }
    if (*p == '.') {
        ++p;
        double scale = 0.1;
        while (isdigit((unsigned char)*p)) {
            value += (*p - '0') * scale;
            scale *= 0.1;
            ++p;
        }
    }
    if (*p == 'e' || *p == 'E') {
        ++p;
        int exponent_negative = 0;
        if (*p == '+' || *p == '-') {
            exponent_negative = (*p == '-');
            ++p;
        }
        int exponent = 0;
        while (isdigit((unsigned char)*p)) {
            exponent = exponent * 10 + (*p - '0');
            ++p;
        }
        if (exponent_negative) {
            exponent = -exponent;
        }
        while (exponent > 0) { value *= 10.0; --exponent; }
        while (exponent < 0) { value /= 10.0; ++exponent; }
    }
    if (end) {
        *end = (char*)p;
    }
    return negative ? -value : value;
}

long strtol(const char* text, char** end, int base) {
    const char* p = text;
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    int negative = 0;
    if (*p == '+' || *p == '-') {
        negative = (*p == '-');
        ++p;
    }
    if (base == 0) {
        base = 10;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
            base = 16;
            p += 2;
        } else if (p[0] == '0') {
            base = 8;
        }
    }
    long value = 0;
    for (;;) {
        int digit;
        const unsigned char c = (unsigned char)*p;
        if (isdigit(c)) {
            digit = c - '0';
        } else if (c >= 'a' && c <= 'z') {
            digit = c - 'a' + 10;
        } else if (c >= 'A' && c <= 'Z') {
            digit = c - 'A' + 10;
        } else {
            break;
        }
        if (digit >= base) {
            break;
        }
        value = value * base + digit;
        ++p;
    }
    if (end) {
        *end = (char*)p;
    }
    return negative ? -value : value;
}

unsigned long strtoul(const char* text, char** end, int base) {
    return (unsigned long)strtol(text, end, base);
}

int atoi(const char* text) { return (int)strtol(text, NULL, 10); }
double atof(const char* text) { return strtod(text, NULL); }
int abs(int value) { return value < 0 ? -value : value; }
long labs(long value) { return value < 0 ? -value : value; }
int system(const char* command) { (void)command; return -1; }
char* getenv(const char* name) { (void)name; return NULL; }
int atexit(void (*function)(void)) { (void)function; return 0; }

static unsigned int g_random = 12345;
int rand(void) {
    g_random = g_random * 1103515245u + 12345u;
    return (int)((g_random >> 16) & 0x7FFF);
}
void srand(unsigned int seed) { g_random = seed; }

/* ------------------------------------------------------------------ exit --- */
void abort(void) {
    breeze_console_write("abort()\n", 8);
    for (;;) {
        sys1(4, 0);
    }
}

void exit(int code) {
    sys1(2, code);
    for (;;) {
    }
}

void __assert_fail(const char* expression, const char* file, int line,
                   const char* function) {
    (void)expression;
    (void)file;
    (void)line;
    (void)function;
    abort();
}

/* --------------------------------------------------------------- printf ---- */
typedef struct Sink {
    char* buffer;
    size_t capacity;
    size_t written;
} Sink;

static void sink_putc(Sink* sink, char c) {
    if (sink->written + 1 < sink->capacity) {
        sink->buffer[sink->written] = c;
    }
    ++sink->written;
}

static void sink_repeat(Sink* sink, char c, int count) {
    while (count-- > 0) {
        sink_putc(sink, c);
    }
}

static int format_unsigned(char* buffer, unsigned long long value, unsigned int base,
                           int uppercase) {
    const char* digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    char temp[72];
    int length = 0;
    if (value == 0) {
        temp[length++] = '0';
    }
    while (value) {
        unsigned int remainder = 0;
        value = udivmod64(value, base, &remainder);
        temp[length++] = digits[remainder];
    }
    for (int i = 0; i < length; ++i) {
        buffer[i] = temp[length - 1 - i];
    }
    buffer[length] = '\0';
    return length;
}

static double power_of_ten(int exponent) {
    double value = 1.0;
    while (exponent > 0) { value *= 10.0; --exponent; }
    while (exponent < 0) { value /= 10.0; ++exponent; }
    return value;
}

static int append_unsigned_decimal(char* buffer, unsigned long long value) {
    char digits[24];
    const int count = format_unsigned(digits, value, 10, 0);
    for (int i = 0; i < count; ++i) {
        buffer[i] = digits[i];
    }
    buffer[count] = '\0';
    return count;
}

/* Fixed notation: "123.456". Returns the number of characters written. */
static int format_fixed(char* out, double value, int precision) {
    int length = 0;
    if (value < 0) {
        out[length++] = '-';
        value = -value;
    }
    if (precision < 0) {
        precision = 6;
    }
    if (precision > 17) {
        precision = 17;
    }
    const double scale = power_of_ten(precision);
    unsigned long long scaled = (unsigned long long)(value * scale + 0.5);
    char digits[32];
    int count = append_unsigned_decimal(digits, scaled);
    int point = count - precision;
    if (point <= 0) {
        out[length++] = '0';
        if (precision > 0) {
            out[length++] = '.';
            for (int i = 0; i < -point; ++i) {
                out[length++] = '0';
            }
            for (int i = 0; i < count; ++i) {
                out[length++] = digits[i];
            }
            const int written_fraction = (-point) + count;
            for (int i = written_fraction; i < precision; ++i) {
                out[length++] = '0';
            }
        }
        out[length] = '\0';
        return length;
    }
    if (point >= count) {
        for (int i = 0; i < count; ++i) {
            out[length++] = digits[i];
        }
        for (int i = count; i < point; ++i) {
            out[length++] = '0';
        }
        if (precision > 0) {
            out[length++] = '.';
            for (int i = 0; i < precision; ++i) {
                out[length++] = '0';
            }
        }
    } else {
        for (int i = 0; i < count; ++i) {
            if (i == point) {
                out[length++] = '.';
            }
            out[length++] = digits[i];
        }
    }
    out[length] = '\0';
    return length;
}

/* Scientific notation: "1.234e+03". */
static int format_scientific(char* out, double value, int precision, int uppercase) {
    int length = 0;
    if (value < 0) {
        out[length++] = '-';
        value = -value;
    }
    if (precision < 0) {
        precision = 6;
    }
    int exponent = 0;
    if (value != 0) {
        while (value >= 10.0) { value /= 10.0; ++exponent; }
        while (value < 1.0) { value *= 10.0; --exponent; }
    }
    const double scale = power_of_ten(precision);
    unsigned long long mantissa = (unsigned long long)(value * scale + 0.5);
    if (mantissa >= (unsigned long long)(10.0 * scale)) {
        mantissa /= 10;
        ++exponent;
    }
    char digits[32];
    int count = append_unsigned_decimal(digits, mantissa);
    while (count < precision + 1) {
        memmove(digits + 1, digits, (size_t)count + 1);
        digits[0] = '0';
        ++count;
    }
    for (int i = 0; i < count; ++i) {
        if (i == 1 && precision > 0) {
            out[length++] = '.';
        }
        out[length++] = digits[i];
    }
    out[length++] = uppercase ? 'E' : 'e';
    out[length++] = (exponent < 0) ? '-' : '+';
    int magnitude = (exponent < 0) ? -exponent : exponent;
    if (magnitude >= 100) {
        out[length++] = (char)('0' + magnitude / 100);
        magnitude %= 100;
        out[length++] = (char)('0' + magnitude / 10);
        out[length++] = (char)('0' + magnitude % 10);
    } else {
        out[length++] = (char)('0' + magnitude / 10);
        out[length++] = (char)('0' + magnitude % 10);
    }
    out[length] = '\0';
    return length;
}

static void strip_trailing_zeros(char* text) {
    int length = (int)strlen(text);
    int decimal = -1;
    for (int i = 0; i < length; ++i) {
        if (text[i] == '.') {
            decimal = i;
            break;
        }
    }
    if (decimal < 0) {
        return;
    }
    while (length > decimal + 1 && text[length - 1] == '0') {
        --length;
    }
    if (length == decimal + 1) {
        --length;
    }
    text[length] = '\0';
}

static int format_double(char* buffer, double value, int mode, int precision) {
    if (precision < 0) {
        precision = 6;
    }
    if (precision > 17) {
        precision = 17;
    }
    if (value != value) {
        strcpy(buffer, "nan");
        return 3;
    }
    if (value > 1e308 || value < -1e308) {
        strcpy(buffer, (value < 0) ? "-inf" : "inf");
        return (int)strlen(buffer);
    }
    int exponent = 0;
    double magnitude = value < 0 ? -value : value;
    if (magnitude != 0) {
        while (magnitude >= 10.0) { magnitude /= 10.0; ++exponent; }
        while (magnitude < 1.0) { magnitude *= 10.0; --exponent; }
    }
    if (mode == 'f' || mode == 'F') {
        return format_fixed(buffer, value, precision);
    }
    if (mode == 'e' || mode == 'E') {
        return format_scientific(buffer, value, precision, mode == 'E');
    }
    // %g / %G: shortest of fixed/scientific with 'precision' significant digits.
    if (precision == 0) {
        precision = 1;
    }
    if (exponent < -4 || exponent >= precision) {
        const int length = format_scientific(buffer, value, precision - 1, mode == 'G');
        strip_trailing_zeros(buffer);
        return length;
    }
    int decimals = precision - 1 - exponent;
    if (decimals < 0) {
        decimals = 0;
    }
    const int length = format_fixed(buffer, value, decimals);
    strip_trailing_zeros(buffer);
    return (int)strlen(buffer);
}

int vsnprintf(char* buffer, size_t size, const char* format, va_list arguments) {
    Sink sink;
    sink.buffer = buffer;
    sink.capacity = size;
    sink.written = 0;
    for (const char* p = format; *p; ++p) {
        if (*p != '%') {
            sink_putc(&sink, *p);
            continue;
        }
        ++p;
        int left = 0;
        int zero = 0;
        int plus = 0;
        int space = 0;
        int alternate = 0;
        for (;;) {
            if (*p == '-') { left = 1; ++p; }
            else if (*p == '0') { zero = 1; ++p; }
            else if (*p == '+') { plus = 1; ++p; }
            else if (*p == ' ') { space = 1; ++p; }
            else if (*p == '#') { alternate = 1; ++p; }
            else break;
        }
        int width = 0;
        while (isdigit((unsigned char)*p)) {
            width = width * 10 + (*p++ - '0');
        }
        int precision = -1;
        if (*p == '.') {
            ++p;
            precision = 0;
            while (isdigit((unsigned char)*p)) {
                precision = precision * 10 + (*p++ - '0');
            }
        }
        int length_modifier = 0; /* 0=int, 1=long, 2=long long, 3=size_t */
        if (*p == 'l') {
            ++p;
            length_modifier = 1;
            if (*p == 'l') { ++p; length_modifier = 2; }
        } else if (*p == 'h') {
            ++p;
            if (*p == 'h') ++p;
        } else if (*p == 'z') {
            ++p;
            length_modifier = 3;
        } else if (*p == 'j') {
            ++p;
            length_modifier = 2;
        } else if (*p == 't') {
            ++p;
        }
        char temp[72];
        int length = 0;
        if (*p == 'd' || *p == 'i') {
            long long value = (length_modifier >= 2) ? va_arg(arguments, long long)
                                                     : (long long)va_arg(arguments, int);
            unsigned long long magnitude;
            if (value < 0) {
                temp[length++] = '-';
                magnitude = (unsigned long long)(-(value + 1)) + 1;
            } else {
                if (plus) temp[length++] = '+';
                else if (space) temp[length++] = ' ';
                magnitude = (unsigned long long)value;
            }
            length += format_unsigned(temp + length, magnitude, 10, 0);
        } else if (*p == 'u' || *p == 'o' || *p == 'x' || *p == 'X') {
            unsigned long long value = (length_modifier >= 2)
                                           ? va_arg(arguments, unsigned long long)
                                           : (unsigned long long)va_arg(arguments, unsigned int);
            const unsigned int base = (*p == 'o') ? 8u : ((*p == 'x' || *p == 'X') ? 16u : 10u);
            length = format_unsigned(temp, value, base, *p == 'X');
            if (alternate && (base == 16) && value != 0) {
                memmove(temp + 2, temp, (size_t)length + 1);
                temp[0] = '0';
                temp[1] = (*p == 'X') ? 'X' : 'x';
                length += 2;
            }
        } else if (*p == 'p') {
            unsigned long value = (unsigned long)va_arg(arguments, void*);
            length = format_unsigned(temp, value, 16, 0);
            memmove(temp + 2, temp, (size_t)length + 1);
            temp[0] = '0';
            temp[1] = 'x';
            length += 2;
        } else if (*p == 'c') {
            temp[0] = (char)va_arg(arguments, int);
            length = 1;
        } else if (*p == 's') {
            const char* text = va_arg(arguments, const char*);
            if (!text) {
                text = "(null)";
            }
            int count = (int)strlen(text);
            if (precision >= 0 && count > precision) {
                count = precision;
            }
            for (int i = 0; i < count; ++i) {
                temp[length++] = text[i];
            }
        } else if (*p == 'f' || *p == 'F' || *p == 'e' || *p == 'E' || *p == 'g' ||
                   *p == 'G') {
            length = format_double(temp, va_arg(arguments, double), *p,
                                   precision >= 0 ? precision : 6);
        } else if (*p == '%') {
            temp[length++] = '%';
        } else if (*p == '\0') {
            break;
        } else {
            temp[length++] = *p;
        }
        if (precision >= 0 && (*p == 's')) {
            /* already truncated */
        }
        int padding = width > length ? width - length : 0;
        if (!left && padding) {
            sink_repeat(&sink, zero ? '0' : ' ', padding);
        }
        for (int i = 0; i < length; ++i) {
            sink_putc(&sink, temp[i]);
        }
        if (left && padding) {
            sink_repeat(&sink, ' ', padding);
        }
    }
    if (size) {
        const size_t index = (sink.written < size) ? sink.written : size - 1;
        sink.buffer[index] = '\0';
    }
    return (int)sink.written;
}

int snprintf(char* buffer, size_t size, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int result = vsnprintf(buffer, size, format, arguments);
    va_end(arguments);
    return result;
}

int vsprintf(char* buffer, const char* format, va_list arguments) {
    return vsnprintf(buffer, (size_t)-1, format, arguments);
}

int sprintf(char* buffer, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int result = vsnprintf(buffer, (size_t)-1, format, arguments);
    va_end(arguments);
    return result;
}

int printf(const char* format, ...) {
    char buffer[512];
    va_list arguments;
    va_start(arguments, format);
    const int result = vsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);
    breeze_console_write(buffer, (unsigned int)strlen(buffer));
    return result;
}

int vfprintf(FILE* stream, const char* format, va_list arguments) {
    (void)stream;
    char buffer[512];
    const int result = vsnprintf(buffer, sizeof(buffer), format, arguments);
    breeze_console_write(buffer, (unsigned int)strlen(buffer));
    return result;
}

int fprintf(FILE* stream, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const int result = vfprintf(stream, format, arguments);
    va_end(arguments);
    return result;
}

int fputs(const char* text, FILE* stream) {
    (void)stream;
    breeze_console_write(text, (unsigned int)strlen(text));
    return 0;
}

int puts(const char* text) {
    breeze_console_write(text, (unsigned int)strlen(text));
    breeze_console_write("\n", 1);
    return 0;
}

int putchar(int character) {
    char c = (char)character;
    breeze_console_write(&c, 1);
    return character;
}

int fputc(int character, FILE* stream) {
    (void)stream;
    return putchar(character);
}

void fflush(FILE* stream) { (void)stream; }

size_t fwrite(const void* buffer, size_t size, size_t count, FILE* stream) {
    (void)stream;
    const size_t total = size * count;
    breeze_console_write((const char*)buffer, (unsigned int)total);
    return count;
}

FILE* fopen(const char* path, const char* mode) {
    (void)path;
    (void)mode;
    return NULL;
}
int fclose(FILE* stream) { (void)stream; return 0; }
size_t fread(void* buffer, size_t size, size_t count, FILE* stream) {
    (void)buffer; (void)size; (void)count; (void)stream;
    return 0;
}
int fseek(FILE* stream, long offset, int origin) {
    (void)stream; (void)offset; (void)origin;
    return -1;
}
long ftell(FILE* stream) { (void)stream; return -1; }
int feof(FILE* stream) { (void)stream; return 1; }
int getc(FILE* stream) { (void)stream; return EOF; }
int ungetc(int character, FILE* stream) { (void)stream; return character; }
FILE* freopen(const char* path, const char* mode, FILE* stream) {
    (void)path; (void)mode; (void)stream;
    return NULL;
}
int ferror(FILE* stream) { (void)stream; return 0; }

/* ------------------------------------------------------------- math -------- */
double fabs(double value) { return value < 0 ? -value : value; }

double floor(double value) {
    const double truncated = (double)(long long)value;
    return (truncated > value) ? truncated - 1.0 : truncated;
}

double ceil(double value) {
    const double truncated = (double)(long long)value;
    return (truncated < value) ? truncated + 1.0 : truncated;
}

double trunc(double value) { return (double)(long long)value; }

double fmod(double value, double divisor) {
    if (divisor == 0.0) {
        return 0.0;
    }
    return value - trunc(value / divisor) * divisor;
}

double sqrt(double value) {
    if (value <= 0.0) {
        return 0.0;
    }
    double guess = value > 1.0 ? value : 1.0;
    for (int i = 0; i < 40; ++i) {
        guess = 0.5 * (guess + value / guess);
    }
    return guess;
}

double exp(double value) {
    if (value > 80.0) {
        return 1e308;
    }
    if (value < -80.0) {
        return 0.0;
    }
    const double ln2 = 0.6931471805599453;
    int power = 0;
    while (value > ln2) {
        value -= ln2;
        ++power;
    }
    while (value < -ln2) {
        value += ln2;
        --power;
    }
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i < 24; ++i) {
        term *= value / (double)i;
        sum += term;
    }
    double scale = 1.0;
    for (int i = 0; i < (power < 0 ? -power : power); ++i) {
        scale *= 2.0;
    }
    return power >= 0 ? sum * scale : sum / scale;
}

double log(double value) {
    if (value <= 0.0) {
        return -1e308;
    }
    const double ln2 = 0.6931471805599453;
    int power = 0;
    while (value > 2.0) {
        value /= 2.0;
        ++power;
    }
    while (value < 1.0) {
        value *= 2.0;
        --power;
    }
    const double z = (value - 1.0) / (value + 1.0);
    double term = z;
    double sum = 0.0;
    for (int i = 0; i < 40; ++i) {
        sum += term / (double)(2 * i + 1);
        term *= z * z;
    }
    return 2.0 * sum + power * ln2;
}

double log10(double value) { return log(value) / 2.302585092994046; }

double log2(double value) { return log(value) / 0.6931471805599453; }
double exp2(double value) { return exp(value * 0.6931471805599453); }
double sinh(double value) {
    const double positive = exp(value);
    const double negative = exp(-value);
    return (positive - negative) / 2.0;
}
double cosh(double value) {
    const double positive = exp(value);
    const double negative = exp(-value);
    return (positive + negative) / 2.0;
}
double tanh(double value) {
    const double positive = exp(value);
    const double negative = exp(-value);
    return (positive - negative) / (positive + negative);
}
double copysign(double x, double y) { return (y < 0) ? -fabs(x) : fabs(x); }

static double reduce_angle(double value) {
    const double pi = 3.141592653589793;
    const double two_pi = 6.283185307179586;
    int turns = (int)(value / two_pi);
    value -= turns * two_pi;
    if (value > pi) {
        value -= two_pi;
    }
    return value;
}

double sin(double value) {
    value = reduce_angle(value);
    const double value2 = value * value;
    double term = value;
    double sum = value;
    for (int i = 1; i < 12; ++i) {
        term *= -value2 / ((2.0 * i) * (2.0 * i + 1.0));
        sum += term;
    }
    return sum;
}

double cos(double value) {
    value = reduce_angle(value);
    const double value2 = value * value;
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i < 12; ++i) {
        term *= -value2 / ((2.0 * i - 1.0) * (2.0 * i));
        sum += term;
    }
    return sum;
}

double tan(double value) { return sin(value) / cos(value); }

static double atan_small(double value) {
    const double value2 = value * value;
    double term = value;
    double sum = value;
    for (int i = 1; i < 40; ++i) {
        term *= -value2;
        sum += term / (double)(2 * i + 1);
    }
    return sum;
}

double atan(double value) {
    const double pi = 3.141592653589793;
    if (value < 0) {
        return -atan(-value);
    }
    if (value > 1.0) {
        return pi / 2.0 - atan(1.0 / value);
    }
    if (value > 0.4) {
        return 2.0 * atan_small(value / (1.0 + sqrt(1.0 + value * value)));
    }
    return atan_small(value);
}

double atan2(double y, double x) {
    const double pi = 3.141592653589793;
    if (x > 0) {
        return atan(y / x);
    }
    if (x < 0) {
        return (y >= 0) ? atan(y / x) + pi : atan(y / x) - pi;
    }
    if (y > 0) {
        return pi / 2.0;
    }
    if (y < 0) {
        return -pi / 2.0;
    }
    return 0.0;
}

double asin(double value) {
    if (value >= 1.0) return 1.5707963267948966;
    if (value <= -1.0) return -1.5707963267948966;
    return atan(value / sqrt(1.0 - value * value));
}

double acos(double value) {
    return 1.5707963267948966 - asin(value);
}

double pow(double base, double exponent) {
    if (exponent == 0.0) {
        return 1.0;
    }
    if (base == 0.0) {
        return 0.0;
    }
    if (base > 0.0) {
        return exp(exponent * log(base));
    }
    const long long integer = (long long)exponent;
    if ((double)integer == exponent) {
        double result = 1.0;
        double factor = base;
        long long power = integer < 0 ? -integer : integer;
        while (power > 0) {
            if (power & 1) {
                result *= factor;
            }
            factor *= factor;
            power >>= 1;
        }
        return integer < 0 ? 1.0 / result : result;
    }
    return 0.0;
}

double ldexp(double value, int exponent) {
    while (exponent > 0) {
        value *= 2.0;
        --exponent;
    }
    while (exponent < 0) {
        value /= 2.0;
        ++exponent;
    }
    return value;
}

double frexp(double value, int* exponent) {
    int power = 0;
    if (value == 0.0) {
        *exponent = 0;
        return 0.0;
    }
    while (value >= 1.0) {
        value /= 2.0;
        ++power;
    }
    while (value < 0.5) {
        value *= 2.0;
        --power;
    }
    *exponent = power;
    return value;
}

double modf(double value, double* integer_part) {
    const double whole = trunc(value);
    *integer_part = whole;
    return value - whole;
}

double round(double value) {
    return (value >= 0.0) ? floor(value + 0.5) : ceil(value - 0.5);
}

double fmin(double x, double y) { return x < y ? x : y; }
double fmax(double x, double y) { return x > y ? x : y; }

/* --------------------------------------------------------------- locale ---- */
static struct lconv g_locale;
char* setlocale(int category, const char* locale) {
    (void)category;
    (void)locale;
    g_locale.decimal_point = (char*)".";
    return (char*)"C";
}

struct lconv* localeconv(void) {
    g_locale.decimal_point = (char*)".";
    return &g_locale;
}

/* ----------------------------------------------------------------- time ---- */
time_t time(time_t* result) {
    unsigned int fields[6] = {2000, 1, 1, 0, 0, 0};
    sys3(10, (int)fields, 0, 0);
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    long days = 0;
    for (unsigned int year = 1970; year < fields[0]; ++year) {
        days += ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) ? 366 : 365;
    }
    for (unsigned int month = 1; month < fields[1] && month <= 12; ++month) {
        days += kDays[month - 1];
    }
    days += (long)fields[2] - 1;
    const time_t value = (time_t)days * 86400 + (long)fields[3] * 3600 +
                         (long)fields[4] * 60 + (long)fields[5];
    if (result) {
        *result = value;
    }
    return value;
}

clock_t clock(void) { return (clock_t)sys1(4, 0) * 10; }
double difftime(time_t end, time_t start) { return (double)(end - start); }
struct tm* localtime(const time_t* value) {
    (void)value;
    return NULL;
}
struct tm* gmtime(const time_t* value) {
    (void)value;
    return NULL;
}
size_t strftime(char* buffer, size_t size, const char* format, const struct tm* time) {
    (void)buffer; (void)size; (void)format; (void)time;
    return 0;
}
