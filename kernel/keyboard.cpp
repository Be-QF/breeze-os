#include "keyboard.h"

#include "io.h"

namespace {

constexpr u32 kBufferSize = 256;
constexpr u8 kShiftLeft = 0x2A;
constexpr u8 kShiftRight = 0x36;
constexpr u8 kCapsLock = 0x3A;

u16 g_buffer[kBufferSize];
volatile u32 g_head = 0;
volatile u32 g_tail = 0;

bool g_shift = false;
bool g_caps = false;
bool g_extended = false;

const char kLower[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4', [0x06] = '5',
    [0x07] = '6', [0x08] = '7', [0x09] = '8', [0x0A] = '9', [0x0B] = '0',
    [0x0C] = '-', [0x0D] = '=', [0x10] = 'q', [0x11] = 'w', [0x12] = 'e',
    [0x13] = 'r', [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']', [0x1E] = 'a',
    [0x1F] = 's', [0x20] = 'd', [0x21] = 'f', [0x22] = 'g', [0x23] = 'h',
    [0x24] = 'j', [0x25] = 'k', [0x26] = 'l', [0x27] = ';', [0x28] = '\'',
    [0x29] = '`', [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c',
    [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/', [0x39] = ' ', [0x47] = '7', [0x48] = '8',
    [0x49] = '9', [0x4A] = '-', [0x4B] = '4', [0x4C] = '5', [0x4D] = '6',
    [0x4E] = '+', [0x4F] = '1', [0x50] = '2', [0x51] = '3', [0x52] = '0',
    [0x53] = '.',
};

const char kUpper[128] = {
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$', [0x06] = '%',
    [0x07] = '^', [0x08] = '&', [0x09] = '*', [0x0A] = '(', [0x0B] = ')',
    [0x0C] = '_', [0x0D] = '+', [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E',
    [0x13] = 'R', [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}', [0x1E] = 'A',
    [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F', [0x22] = 'G', [0x23] = 'H',
    [0x24] = 'J', [0x25] = 'K', [0x26] = 'L', [0x27] = ':', [0x28] = '"',
    [0x29] = '~', [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
    [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = '<',
    [0x34] = '>', [0x35] = '?', [0x39] = ' ', [0x47] = '7', [0x48] = '8',
    [0x49] = '9', [0x4A] = '-', [0x4B] = '4', [0x4C] = '5', [0x4D] = '6',
    [0x4E] = '+', [0x4F] = '1', [0x50] = '2', [0x51] = '3', [0x52] = '0',
    [0x53] = '.',
};

bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

void push(u16 key) {
    const u32 next = (g_head + 1) % kBufferSize;
    if (next == g_tail) {
        return;  // buffer full, drop the key
    }
    g_buffer[g_head] = key;
    g_head = next;
}

}  // namespace

namespace keyboard {

void init() {
    g_head = 0;
    g_tail = 0;
    g_shift = false;
    g_caps = false;
    g_extended = false;
    while (io::inb(0x64) & 0x01) {
        io::inb(0x60);  // drain stale bytes
    }
}

void handle() {
    const u8 scancode = io::inb(0x60);

    if (scancode == 0xE0) {
        g_extended = true;
        return;
    }

    if (g_extended) {
        g_extended = false;
        if (scancode & 0x80) {
            return;
        }
        switch (scancode) {
            case 0x48:
                push(KeyUp);
                break;
            case 0x50:
                push(KeyDown);
                break;
            case 0x4B:
                push(KeyLeft);
                break;
            case 0x4D:
                push(KeyRight);
                break;
            case 0x53:
                push(KeyDelete);
                break;
            case 0x47:
                push(KeyHome);
                break;
            case 0x4F:
                push(KeyEnd);
                break;
            default:
                break;
        }
        return;
    }

    if (scancode & 0x80) {
        const u8 released = scancode & 0x7F;
        if (released == kShiftLeft || released == kShiftRight) {
            g_shift = false;
        }
        return;
    }

    switch (scancode) {
        case kShiftLeft:
        case kShiftRight:
            g_shift = true;
            return;
        case kCapsLock:
            g_caps = !g_caps;
            return;
        case 0x1C:
            push('\n');
            return;
        case 0x0E:
            push('\b');
            return;
        case 0x0F:
            push('\t');
            return;
        case 0x01:
            push(KeyEscape);
            return;
        case 0x3B: case 0x3C: case 0x3D: case 0x3E: case 0x3F:
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44:
            push(static_cast<u16>(KeyF1 + (scancode - 0x3B)));
            return;
        case 0x57:  // F11
            push(KeyF11);
            return;
        case 0x58:  // F12
            push(KeyF12);
            return;
        default:
            break;
    }

    char c = g_shift ? kUpper[scancode] : kLower[scancode];
    if (g_caps && is_letter(c)) {
        c = g_shift ? static_cast<char>(c + 32) : static_cast<char>(c - 32);
    }
    if (c) {
        push(static_cast<u16>(static_cast<u8>(c)));
    }
}

bool has_input() {
    return g_head != g_tail;
}

u16 read_key() {
    while (g_head == g_tail) {
        io::hlt();
    }
    const u16 key = g_buffer[g_tail];
    g_tail = (g_tail + 1) % kBufferSize;
    return key;
}

}  // namespace keyboard
