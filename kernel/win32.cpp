#include "win32.h"

#include "console.h"
#include "syscall.h"
#include "timer.h"

namespace {

// PE programs use the cdecl convention for these imports.
extern "C" u32 win32_GetStdHandle(i32 which) {
    (void)which;
    return 1;
}

extern "C" u32 win32_WriteFile(u32 file, const void* buffer, u32 length, u32* written,
                               void* overlapped) {
    (void)file;
    (void)overlapped;
    const char* text = static_cast<const char*>(buffer);
    for (u32 i = 0; i < length; ++i) {
        console::putc(text[i]);
    }
    if (written) {
        *written = length;
    }
    return 1;
}

extern "C" u32 win32_WriteConsoleA(u32 file, const void* buffer, u32 length, u32* written,
                                   void* reserved) {
    return win32_WriteFile(file, buffer, length, written, reserved);
}

extern "C" u32 win32_GetTickCount() {
    return timer::ticks() * 10;  // PIT runs at 100 Hz, Win32 ticks are milliseconds
}

extern "C" void win32_Sleep(u32 milliseconds) {
    const u32 deadline = timer::ticks() + milliseconds / 10;
    while (timer::ticks() < deadline) {
        __asm__ volatile("hlt");
    }
}

extern "C" const char* win32_GetCommandLineA() {
    return "breeze.exe";
}

extern "C" void win32_ExitProcess(u32 code) {
    win32::exit_program(code);
}

struct Export {
    const char* name;
    u32 address;
};

const Export kExports[] = {
    {"ExitProcess", reinterpret_cast<u32>(&win32_ExitProcess)},
    {"GetStdHandle", reinterpret_cast<u32>(&win32_GetStdHandle)},
    {"WriteFile", reinterpret_cast<u32>(&win32_WriteFile)},
    {"WriteConsoleA", reinterpret_cast<u32>(&win32_WriteConsoleA)},
    {"GetTickCount", reinterpret_cast<u32>(&win32_GetTickCount)},
    {"Sleep", reinterpret_cast<u32>(&win32_Sleep)},
    {"GetCommandLineA", reinterpret_cast<u32>(&win32_GetCommandLineA)},
};

bool same_name(const char* a, const char* b) {
    // Import names may carry a leading underscore or "stdcall @bytes" suffix.
    if (*a == '_') {
        ++a;
    }
    if (*b == '_') {
        ++b;
    }
    while (*a && *b) {
        if (*a != *b) {
            return false;
        }
        ++a;
        ++b;
    }
    if (*a == '@') {
        ++a;
    }
    if (*b == '@') {
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

}  // namespace

namespace win32 {

u32 lookup(const char* name) {
    for (const Export& entry : kExports) {
        if (same_name(entry.name, name)) {
            return entry.address;
        }
    }
    return 0;
}

void exit_program(u32 code) {
    syscall::exit_with(code);
}

}  // namespace win32
