#include "win32.h"

#include "console.h"
#include "desktop.h"
#include "ramfs.h"
#include "serial.h"
#include "syscall.h"
#include "timer.h"

namespace {

// ---- Win32 GUI state collected from the GDI shim --------------------------
char g_title[40] = "Win32 Application";
char g_lines[10][100];
i32 g_line_count = 0;
bool g_gui_created = false;
bool g_gui_quit = false;

void append_line(const char* text, i32 length) {
    if (g_line_count >= 10) {
        return;
    }
    if (length < 0) {
        length = 0;
    }
    if (length > 99) {
        length = 99;
    }
    char* destination = g_lines[g_line_count];
    for (i32 i = 0; i < length; ++i) {
        destination[i] = text[i];
    }
    destination[length] = '\0';
    ++g_line_count;
}

// ---- Win32 API shims (cdecl, matching the sample programs) ----------------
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
    return timer::ticks() * 10;
}

extern "C" void win32_Sleep(u32 milliseconds) {
    const u32 deadline = timer::ticks() + milliseconds / 10;
    while (timer::ticks() < deadline) {
        __asm__ volatile("hlt");
    }
}

extern "C" u32 win32_GetCurrentThreadId() {
    return 1;
}

extern "C" u32 win32_GetCurrentProcessId() {
    return 1;
}

extern "C" u32 win32_CreateThread(void* attributes, u32 stack_size,
                                  u32 start_address, void* parameter, u32 flags,
                                  u32* thread_id) {
    (void)attributes;
    (void)stack_size;
    (void)parameter;
    (void)flags;
    if (thread_id) {
        *thread_id = 1;
    }
    if (start_address) {
        typedef u32 (*ThreadFunction)(void*);
        ThreadFunction function = reinterpret_cast<ThreadFunction>(start_address);
        function(parameter);
    }
    return 1;
}

extern "C" u32 win32_WaitForSingleObject(u32 handle, u32 milliseconds) {
    (void)handle;
    (void)milliseconds;
    return 0;
}

extern "C" const char* win32_GetCommandLineA() {
    return "breeze.exe";
}

extern "C" void win32_ExitProcess(u32 code) {
    desktop::finish_win32();
    win32::exit_program(code);
}

// user32.dll
extern "C" u32 win32_RegisterClassA(const void* cls) {
    (void)cls;
    return 1;
}

extern "C" u32 win32_CreateWindowExA(u32 ex_style, const char* class_name, const char* title,
                                     u32 style, i32 x, i32 y, i32 width, i32 height,
                                     u32 parent, u32 menu, u32 instance, void* param) {
    (void)ex_style;
    (void)class_name;
    (void)style;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)parent;
    (void)menu;
    (void)instance;
    (void)param;
    i32 i = 0;
    while (title[i] && i < 39) {
        g_title[i] = title[i];
        ++i;
    }
    g_title[i] = '\0';
    g_gui_created = true;
    g_gui_quit = false;
    serial::write("[win32gui] CreateWindowExA ");
    serial::write(g_title);
    serial::write("\n");
    return 1;
}

extern "C" u32 win32_ShowWindow(u32 window, i32 command) {
    (void)window;
    (void)command;
    return 1;
}

extern "C" u32 win32_GetMessageA(void* message, u32 window, u32 first, u32 last) {
    (void)window;
    (void)first;
    (void)last;
    if (!g_gui_created || !message || g_gui_quit) {
        return 0;
    }
    const char* pointers[10];
    for (i32 i = 0; i < g_line_count; ++i) {
        pointers[i] = g_lines[i];
    }
    for (;;) {
        const desktop::Win32Event event =
            desktop::pump_win32(g_title, pointers, g_line_count);
        if (event.kind == desktop::Win32EventKind::Close) {
            u32* fields = static_cast<u32*>(message);
            fields[1] = 0x0010;  // WM_CLOSE
            g_gui_quit = true;
            return 1;
        }
        if (event.kind == desktop::Win32EventKind::Key) {
            u32* fields = static_cast<u32*>(message);
            fields[1] = 0x0100;  // WM_KEYDOWN
            fields[2] = static_cast<u32>(event.key);
            return 1;
        }
    }
}

extern "C" u32 win32_TranslateMessage(const void* message) {
    (void)message;
    return 0;
}

extern "C" u32 win32_DispatchMessageA(const void* message) {
    (void)message;
    return 0;
}

extern "C" u32 win32_DefWindowProcA(u32 window, u32 message, u32 wparam, u32 lparam) {
    (void)window;
    (void)message;
    (void)wparam;
    (void)lparam;
    return 0;
}

extern "C" u32 win32_MessageBoxA(u32 window, const char* text, const char* caption,
                                 u32 type) {
    (void)window;
    (void)caption;
    (void)type;
    i32 length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    append_line(text, length);
    return 1;
}

extern "C" u32 win32_BeginPaint(u32 window, void* paint) {
    (void)window;
    (void)paint;
    g_line_count = 0;
    return 1;
}

extern "C" u32 win32_EndPaint(u32 window, const void* paint) {
    (void)window;
    (void)paint;
    return 1;
}

// gdi32.dll
extern "C" u32 win32_TextOutA(u32 dc, i32 x, i32 y, const char* text, i32 length) {
    (void)dc;
    (void)x;
    (void)y;
    append_line(text, length);
    return 1;
}


// ---- kernel32 file / memory APIs ------------------------------------------
struct FileHandle {
    bool used;
    char name[ramfs::kNameLength];
    u8 data[1024];
    u32 length;
    u32 offset;
};

FileHandle g_handles[8];

u32 g_bump_next = 0x04000000;  // 64 MiB scratch area for VirtualAlloc
u32 g_last_error = 0;

extern "C" u32 win32_CreateFileA(const char* name, u32 access, u32 share, void* security,
                                 u32 creation, u32 flags, u32 template_file) {
    (void)access;
    (void)share;
    (void)security;
    (void)creation;
    (void)flags;
    (void)template_file;
    for (u32 i = 0; i < 8; ++i) {
        if (g_handles[i].used) {
            continue;
        }
        FileHandle& slot = g_handles[i];
        slot.used = true;
        slot.offset = 0;
        u32 n = 0;
        while (name[n] && n + 1 < sizeof(slot.name)) {
            slot.name[n] = name[n];
            ++n;
        }
        slot.name[n] = '\0';
        u32 length = 0;
        const u8* content = ramfs::read_file(slot.name, &length);
        if (!content) {
            slot.used = false;
            g_last_error = 2;  // ERROR_FILE_NOT_FOUND
            return static_cast<u32>(-1);
        }
        if (length > sizeof(slot.data)) {
            length = sizeof(slot.data);
        }
        for (u32 b = 0; b < length; ++b) {
            slot.data[b] = content[b];
        }
        slot.length = length;
        return 0x100 + i;
    }
    g_last_error = 8;  // ERROR_NOT_ENOUGH_MEMORY
    return static_cast<u32>(-1);
}

extern "C" u32 win32_ReadFile(u32 handle, void* buffer, u32 length, u32* read,
                              void* overlapped) {
    (void)overlapped;
    if (handle < 0x100 || handle >= 0x108) {
        g_last_error = 6;  // ERROR_INVALID_HANDLE
        return 0;
    }
    FileHandle& slot = g_handles[handle - 0x100];
    const u32 remaining = slot.length > slot.offset ? slot.length - slot.offset : 0;
    const u32 count = length < remaining ? length : remaining;
    u8* out = static_cast<u8*>(buffer);
    for (u32 i = 0; i < count; ++i) {
        out[i] = slot.data[slot.offset + i];
    }
    slot.offset += count;
    if (read) {
        *read = count;
    }
    return 1;
}

extern "C" u32 win32_CloseHandle(u32 handle) {
    if (handle >= 0x100 && handle < 0x108) {
        g_handles[handle - 0x100].used = false;
    }
    return 1;
}

extern "C" void* win32_VirtualAlloc(void* address, u32 size, u32 type, u32 protect) {
    (void)address;
    (void)type;
    (void)protect;
    const u32 aligned = (size + 0xFFF) & ~0xFFFu;
    void* result = reinterpret_cast<void*>(g_bump_next);
    g_bump_next += aligned;
    return result;
}

extern "C" u32 win32_VirtualFree(void* address, u32 size, u32 type) {
    (void)address;
    (void)size;
    (void)type;
    return 1;
}

extern "C" u32 win32_GetVersion() {
    return 0x0A280105;  // "Windows 10"-ish version numbers
}

extern "C" u32 win32_GetLastError() {
    return g_last_error;
}

extern "C" void win32_SetLastError(u32 error) {
    g_last_error = error;
}

extern "C" u32 win32_GetModuleHandleA(const char* name) {
    (void)name;
    return 1;
}

extern "C" u32 win32_LoadLibraryA(const char* name) {
    (void)name;
    return 1;
}

extern "C" u32 win32_GetProcAddress(u32 module, const char* name) {
    (void)module;
    return win32::lookup(name);
}

extern "C" u32 win32_SetConsoleTitleA(const char* title) {
    (void)title;
    return 1;
}

extern "C" void win32_OutputDebugStringA(const char* text) {
    serial::write("[win32] ");
    serial::write(text);
    serial::write("\n");
}

// ---- export table ---------------------------------------------------------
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
    {"GetCurrentThreadId", reinterpret_cast<u32>(&win32_GetCurrentThreadId)},
    {"GetCurrentProcessId", reinterpret_cast<u32>(&win32_GetCurrentProcessId)},
    {"CreateThread", reinterpret_cast<u32>(&win32_CreateThread)},
    {"WaitForSingleObject", reinterpret_cast<u32>(&win32_WaitForSingleObject)},
    {"RegisterClassA", reinterpret_cast<u32>(&win32_RegisterClassA)},
    {"CreateWindowExA", reinterpret_cast<u32>(&win32_CreateWindowExA)},
    {"ShowWindow", reinterpret_cast<u32>(&win32_ShowWindow)},
    {"GetMessageA", reinterpret_cast<u32>(&win32_GetMessageA)},
    {"TranslateMessage", reinterpret_cast<u32>(&win32_TranslateMessage)},
    {"DispatchMessageA", reinterpret_cast<u32>(&win32_DispatchMessageA)},
    {"DefWindowProcA", reinterpret_cast<u32>(&win32_DefWindowProcA)},
    {"MessageBoxA", reinterpret_cast<u32>(&win32_MessageBoxA)},
    {"BeginPaint", reinterpret_cast<u32>(&win32_BeginPaint)},
    {"EndPaint", reinterpret_cast<u32>(&win32_EndPaint)},
    {"TextOutA", reinterpret_cast<u32>(&win32_TextOutA)},
    {"CreateFileA", reinterpret_cast<u32>(&win32_CreateFileA)},
    {"ReadFile", reinterpret_cast<u32>(&win32_ReadFile)},
    {"CloseHandle", reinterpret_cast<u32>(&win32_CloseHandle)},
    {"VirtualAlloc", reinterpret_cast<u32>(&win32_VirtualAlloc)},
    {"VirtualFree", reinterpret_cast<u32>(&win32_VirtualFree)},
    {"GetVersion", reinterpret_cast<u32>(&win32_GetVersion)},
    {"GetLastError", reinterpret_cast<u32>(&win32_GetLastError)},
    {"SetLastError", reinterpret_cast<u32>(&win32_SetLastError)},
    {"GetModuleHandleA", reinterpret_cast<u32>(&win32_GetModuleHandleA)},
    {"LoadLibraryA", reinterpret_cast<u32>(&win32_LoadLibraryA)},
    {"GetProcAddress", reinterpret_cast<u32>(&win32_GetProcAddress)},
    {"SetConsoleTitleA", reinterpret_cast<u32>(&win32_SetConsoleTitleA)},
    {"OutputDebugStringA", reinterpret_cast<u32>(&win32_OutputDebugStringA)},
};

bool same_name(const char* a, const char* b) {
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
