#include "shell.h"

#include "acpi.h"
#include "console.h"
#include "cpu.h"
#include "desktop.h"
#include "elf.h"
#include "pe.h"
#include "net.h"
#include "syscall.h"
#include "fb.h"
#include "heap.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "paging.h"
#include "ramfs.h"
#include "string.h"
#include "timer.h"
#include "vga.h"

extern "C" {
extern const u8 _binary_breeze_bmp_start[];
extern const u8 _binary_breeze_bmp_end[];
}

namespace {

constexpr usize kLineLength = 128;
constexpr u32 kHistorySize = 16;
constexpr const char* kVersion = "12.0";

struct Command {
    const char* name;
    const char* help;
    void (*run)(char* args);
};

void cmd_help(char* args);
void cmd_about(char* args);
void cmd_banner(char* args);
void cmd_logo(char* args);

extern "C" {
extern const u8 _binary_hello_elf_start[];
extern const u8 _binary_hello_elf_end[];
extern const u8 _binary_demo_elf_start[];
extern const u8 _binary_demo_elf_end[];
extern const u8 _binary_fileio_elf_start[];
extern const u8 _binary_fileio_elf_end[];
extern const u8 _binary_winhello_exe_start[];
extern const u8 _binary_winhello_exe_end[];
extern const u8 _binary_winguess_exe_start[];
extern const u8 _binary_winguess_exe_end[];
extern const u8 _binary_winguess2_exe_start[];
extern const u8 _binary_winguess2_exe_end[];
extern const u8 _binary_lua_elf_start[];
extern const u8 _binary_lua_elf_end[];
}


u32 parse_ipv4(const char* text) {
    u32 parts[4] = {0, 0, 0, 0};
    i32 index = 0;
    for (const char* p = text; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            parts[index] = parts[index] * 10 + static_cast<u32>(*p - '0');
        } else if (*p == '.') {
            ++index;
            if (index > 3) {
                break;
            }
        } else {
            break;
        }
    }
    return (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
}

void print_ipv4(u32 value) {
    console::printf("%u.%u.%u.%u", (value >> 24) & 0xFF, (value >> 16) & 0xFF,
                    (value >> 8) & 0xFF, value & 0xFF);
}

void cmd_net(char*) {
    if (!net::available()) {
        console::printf("network: no supported card (expected Intel e1000)\n");
        return;
    }
    const u8* mac = net::mac();
    console::printf("network: Intel e1000\n");
    console::printf("  MAC     : %02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2],
                    mac[3], mac[4], mac[5]);
    console::printf("  IP      : ");
    print_ipv4(net::address());
    console::printf("\n  gateway : ");
    print_ipv4(net::gateway());
    console::printf("\n");
}

void cmd_ping(char* args) {
    while (*args == ' ') {
        ++args;
    }
    if (*args == '\0') {
        console::printf("usage: ping <ipv4>  (QEMU user-net gateway is 10.0.2.2)\n");
        return;
    }
    if (!net::available()) {
        console::printf("ping: network is not available\n");
        return;
    }
    const u32 destination = parse_ipv4(args);
    // First probe warms up the ARP entry (QEMU slirp drops it).
    {
        u32 warmup = 0;
        net::ping(destination, &warmup);
    }
    console::printf("PING ");
    print_ipv4(destination);
    console::printf("\n");
    u32 successes = 0;
    for (u32 i = 0; i < 3; ++i) {
        // Give the NIC a moment between probes (QEMU slirp is slow to answer).
        {
            const u32 quiet_until = timer::ticks() + 100;
            while (timer::ticks() < quiet_until) {
                net::poll();
                __asm__ volatile("hlt");
            }
        }
        u32 rtt = 0;
        if (net::ping(destination, &rtt)) {
            console::printf("  reply from ");
            print_ipv4(destination);
            console::printf(": seq=%u time=%u ms\n", i + 1, rtt);
            ++successes;
        } else {
            console::printf("  request timeout (seq=%u)\n", i + 1);
        }
    }
    console::printf("ping: %u/3 replies\n", successes);
}


void cmd_nslookup(char* args) {
    while (*args == ' ') {
        ++args;
    }
    if (*args == '\0') {
        console::printf("usage: nslookup <hostname>\n");
        return;
    }
    if (!net::available()) {
        console::printf("nslookup: network is not available\n");
        return;
    }
    u32 address = 0;
    if (net::dns_resolve(args, &address)) {
        console::printf("%s resolves to ", args);
        print_ipv4(address);
        console::printf("\n");
    } else {
        console::printf("nslookup: DNS resolution failed\n");
    }
}

void cmd_http(char* args) {
    while (*args == ' ') {
        ++args;
    }
    if (*args == '\0') {
        console::printf("usage: http <host[:port]> [path]\n");
        console::printf("  e.g. http 10.0.2.2:8000 /index.html\n");
        return;
    }
    if (!net::available()) {
        console::printf("http: network is not available\n");
        return;
    }
    char host[64];
    u32 host_length = 0;
    while (*args && *args != ' ' && host_length + 1 < sizeof(host)) {
        host[host_length++] = *args++;
    }
    host[host_length] = '\0';
    while (*args == ' ') {
        ++args;
    }
    const char* path = (*args != '\0') ? args : "/";
    u16 port = 80;
    for (u32 i = 0; i < host_length; ++i) {
        if (host[i] == ':') {
            port = 0;
            for (u32 j = i + 1; host[j] >= '0' && host[j] <= '9'; ++j) {
                port = static_cast<u16>(port * 10 + (host[j] - '0'));
            }
            host[i] = '\0';
            break;
        }
    }
    static char response[8192];
    u32 length = 0;
    if (!net::http_get(host, path, port, response, sizeof(response), &length)) {
        console::printf("http: request failed\n");
        return;
    }
    // Status line.
    u32 offset = 0;
    while (offset < length && response[offset] != '\r' && response[offset] != '\n') {
        ++offset;
    }
    console::printf("http: ");
    for (u32 i = 0; i < offset && i < 60; ++i) {
        console::putc(response[i]);
    }
    console::printf("\n");
    // Body after the first blank line.
    u32 body = 0;
    for (u32 i = 0; i + 3 < length; ++i) {
        if (response[i] == '\r' && response[i + 1] == '\n' && response[i + 2] == '\r' &&
            response[i + 3] == '\n') {
            body = i + 4;
            break;
        }
    }
    u32 body_length = length - body;
    if (body_length > 0) {
        ramfs::write_file("download.txt", reinterpret_cast<const u8*>(response + body),
                          body_length);
        console::printf("http: %u bytes received, saved to download.txt\n", body_length);
        console::printf("---- preview ----\n");
        for (u32 i = 0; i < body_length && i < 320; ++i) {
            console::putc(response[body + i]);
        }
        console::printf("\n-----------------\n");
    }
    console::printf("[http] body bytes=%u\n", body_length);
}

void cmd_theme(char* args) {
    while (*args == ' ') {
        ++args;
    }
    if (*args == '\0') {
        console::printf("current theme: %s\n", desktop::theme_name());
        console::printf("usage: theme <win7|win10|win11>\n");
        return;
    }
    if (!desktop::set_theme(args)) {
        console::printf("unknown theme: %s\n", args);
        return;
    }
    console::printf("theme switched to %s\n", desktop::theme_name());
}

void cmd_progs(char*) {
    console::printf("bundled ELF32 programs:\n");
    console::printf("  hello  writes a greeting through int 0x80\n");
    console::printf("  demo   prints an ASCII banner and timer ticks\n");
    console::printf("  fileio writes and reads a RAMFS file through syscalls\n");
    console::printf("  winhello runs a PE32 image built for Windows (kernel32 shim)\n");
    console::printf("  winguess opens a Win32 GUI window through user32/gdi32 shims\n");
    console::printf("  winguess2 runs a Win32 message loop (WM_KEYDOWN / WM_CLOSE)\n");
    console::printf("  lua runs the embedded Lua 5.4 interpreter (real third-party program)\n");
}

void cmd_run(char* args) {
    while (*args == ' ') {
        ++args;
    }
    if (*args == '\0') {
        console::printf("usage: run <hello|demo>\n");
        return;
    }
    const u8* data = nullptr;
    u32 size = 0;
    const char* name = "";
    if (str::equals(args, "hello")) {
        data = _binary_hello_elf_start;
        size = static_cast<u32>(_binary_hello_elf_end - _binary_hello_elf_start);
        name = "hello";
    } else if (str::equals(args, "demo")) {
        data = _binary_demo_elf_start;
        size = static_cast<u32>(_binary_demo_elf_end - _binary_demo_elf_start);
        name = "demo";
    } else if (str::equals(args, "fileio")) {
        data = _binary_fileio_elf_start;
        size = static_cast<u32>(_binary_fileio_elf_end - _binary_fileio_elf_start);
        name = "fileio";
    } else if (str::equals(args, "winhello")) {
        data = _binary_winhello_exe_start;
        size = static_cast<u32>(_binary_winhello_exe_end - _binary_winhello_exe_start);
        name = "winhello";
    } else if (str::equals(args, "winguess")) {
        data = _binary_winguess_exe_start;
        size = static_cast<u32>(_binary_winguess_exe_end - _binary_winguess_exe_start);
        name = "winguess";
    } else if (str::equals(args, "winguess2")) {
        data = _binary_winguess2_exe_start;
        size = static_cast<u32>(_binary_winguess2_exe_end - _binary_winguess2_exe_start);
        name = "winguess2";
    } else if (str::equals(args, "lua")) {
        data = _binary_lua_elf_start;
        size = static_cast<u32>(_binary_lua_elf_end - _binary_lua_elf_start);
        name = "lua";
    } else {
        console::printf("unknown program: %s (try 'progs')\n", args);
        return;
    }
    const bool is_pe = size >= 2 && data[0] == 'M' && data[1] == 'Z';
    console::printf("[compat] loading %s (%u bytes, %s)\n", name, size,
                    is_pe ? "PE32" : "ELF32");
    bool ok = false;
    u32 exit_code = 0;
    if (is_pe) {
        ok = pe::run(data, size);
        exit_code = syscall::last_exit();
    } else {
        ok = elf::run(data, size);
        exit_code = elf::last_exit_code();
    }
    if (!ok) {
        console::printf("[compat] load failed: unsupported executable format\n");
        return;
    }
    console::printf("[compat] %s exited with code %u\n", name, exit_code);
}

void cmd_mode(char* args);
void cmd_run(char* args);
void cmd_theme(char* args);
void cmd_net(char* args);
void cmd_ping(char* args);
void cmd_nslookup(char* args);
void cmd_http(char* args);
void cmd_progs(char* args);
void cmd_ui(char* args);
void cmd_windump(char* args);
void cmd_clear(char* args);
void cmd_echo(char* args);
void cmd_ls(char* args);
void cmd_cat(char* args);
void cmd_write(char* args);
void cmd_touch(char* args);
void cmd_rm(char* args);
void cmd_sysinfo(char* args);
void cmd_mem(char* args);
void cmd_uptime(char* args);
void cmd_ticks(char* args);
void cmd_cpuid(char* args);
void cmd_time(char* args);
void cmd_sleep(char* args);
void cmd_beep(char* args);
void cmd_reboot(char* args);
void cmd_poweroff(char* args);
void cmd_halt(char* args);

const Command kCommands[] = {
    {"help", "show this list", cmd_help},
    {"about", "about Breeze OS", cmd_about},
    {"banner", "print the boot logo", cmd_banner},
    {"logo", "draw the bitmap splash on screen", cmd_logo},
    {"mode", "framebuffer and pointer status", cmd_mode},
    {"run", "run a compatible program (hello, demo, fileio, winhello, winguess, lua)", cmd_run},
    {"theme", "switch desktop theme (win7, win10, win11)", cmd_theme},
    {"net", "network status (MAC / IP / gateway)", cmd_net},
    {"ping", "ping an IPv4 address (e.g. ping 10.0.2.2)", cmd_ping},
    {"nslookup", "resolve a host name with DNS", cmd_nslookup},
    {"http", "HTTP/1.0 GET (e.g. http 10.0.2.2:8000 /index.html)", cmd_http},
    {"progs", "list bundled compatible programs", cmd_progs},
    {"ui", "enter the Breeze 95 desktop", cmd_ui},
    {"windump", "dump window manager state", cmd_windump},
    {"clear", "clear the screen", cmd_clear},
    {"echo", "print the arguments", cmd_echo},
    {"ls", "list files in the RAM filesystem", cmd_ls},
    {"cat", "cat <file> print a file", cmd_cat},
    {"write", "write <file> <text> create or replace a file", cmd_write},
    {"touch", "touch <file> create an empty file", cmd_touch},
    {"rm", "rm <file> delete a file", cmd_rm},
    {"sysinfo", "paging / heap / ramfs summary", cmd_sysinfo},
    {"mem", "show the BIOS E820 memory map", cmd_mem},
    {"uptime", "time since boot", cmd_uptime},
    {"ticks", "raw timer interrupt count", cmd_ticks},
    {"cpuid", "show CPU vendor and features", cmd_cpuid},
    {"time", "read the CMOS real time clock", cmd_time},
    {"sleep", "sleep <ms> wait for some milliseconds", cmd_sleep},
    {"beep", "play a short PC speaker tone", cmd_beep},
    {"reboot", "restart the machine", cmd_reboot},
    {"poweroff", "shut the machine down via ACPI", cmd_poweroff},
    {"halt", "stop the CPU", cmd_halt},
};

constexpr usize kCommandCount = sizeof(kCommands) / sizeof(kCommands[0]);

const char* const kHelpGroups[][2] = {
    {"files", "ls, cat, write, touch, rm"},
    {"system", "sysinfo, mem, uptime, ticks, cpuid, time"},
    {"graphics", "logo, mode, banner"},
    {"shell", "help, about, clear, echo, sleep"},
    {"power", "reboot, poweroff, halt, beep"},
};

char g_history[kHistorySize][kLineLength];
u32 g_history_count = 0;
u32 g_history_next = 0;

void print_padded(const char* text, usize width) {
    const usize length = strlen(text);
    console::write(text);
    for (usize i = length; i < width; ++i) {
        console::putc(' ');
    }
}

void history_add(const char* line) {
    if (*line == '\0') {
        return;
    }
    if (g_history_count > 0) {
        const u32 last = (g_history_next + kHistorySize - 1) % kHistorySize;
        if (str::equals(g_history[last], line)) {
            return;
        }
    }
    strncpy(g_history[g_history_next], line, kLineLength - 1);
    g_history[g_history_next][kLineLength - 1] = '\0';
    g_history_next = (g_history_next + 1) % kHistorySize;
    if (g_history_count < kHistorySize) {
        ++g_history_count;
    }
}

const char* history_at(u32 index) {
    const u32 slot = (g_history_next + kHistorySize - g_history_count + index) % kHistorySize;
    return g_history[slot];
}

void cursor_home(char* buffer, usize* length, usize* cursor) {
    while (*cursor > 0) {
        console::putc('\b');
        --(*cursor);
    }
}

void cursor_end(char* buffer, usize* length, usize* cursor) {
    while (*cursor < *length) {
        console::putc(buffer[*cursor]);
        ++(*cursor);
    }
}

void edit_insert(char* buffer, usize* length, usize* cursor, char c) {
    if (*length + 1 >= kLineLength) {
        return;
    }
    for (usize i = *length; i > *cursor; --i) {
        buffer[i] = buffer[i - 1];
    }
    buffer[*cursor] = c;
    ++(*length);
    ++(*cursor);
    buffer[*length] = '\0';
    console::write(buffer + (*cursor - 1));
    for (usize i = *cursor; i < *length; ++i) {
        console::putc('\b');
    }
}

void edit_backspace(char* buffer, usize* length, usize* cursor) {
    if (*cursor == 0) {
        return;
    }
    for (usize i = *cursor - 1; i + 1 < *length; ++i) {
        buffer[i] = buffer[i + 1];
    }
    --(*length);
    --(*cursor);
    buffer[*length] = '\0';
    console::putc('\b');
    console::write(buffer + *cursor);
    console::putc(' ');
    for (usize i = *cursor; i <= *length; ++i) {
        console::putc('\b');
    }
}

void edit_delete(char* buffer, usize* length, usize* cursor) {
    if (*cursor >= *length) {
        return;
    }
    for (usize i = *cursor; i + 1 < *length; ++i) {
        buffer[i] = buffer[i + 1];
    }
    --(*length);
    buffer[*length] = '\0';
    console::write(buffer + *cursor);
    console::putc(' ');
    for (usize i = *cursor; i <= *length; ++i) {
        console::putc('\b');
    }
}

void replace_line(char* buffer, usize* length, usize* cursor, const char* text) {
    cursor_home(buffer, length, cursor);
    for (usize i = 0; i < *length; ++i) {
        console::putc(' ');
    }
    for (usize i = 0; i < *length; ++i) {
        console::putc('\b');
    }
    *length = 0;
    *cursor = 0;
    const usize text_length = strlen(text);
    for (usize i = 0; i < text_length && *length + 1 < kLineLength; ++i) {
        buffer[(*length)++] = text[i];
        console::putc(text[i]);
    }
    buffer[*length] = '\0';
    *cursor = *length;
}

void read_line(char* out) {
    usize length = 0;
    usize cursor = 0;
    int history_position = -1;
    char saved[kLineLength];
    saved[0] = '\0';
    memset(out, 0, kLineLength);

    for (;;) {
        const u16 key = keyboard::read_key();
        if (key == '\n') {
            cursor_end(out, &length, &cursor);
            out[length] = '\0';
            console::putc('\n');
            return;
        }
        if (key == '\b') {
            edit_backspace(out, &length, &cursor);
            continue;
        }
        if (key == keyboard::KeyDelete) {
            edit_delete(out, &length, &cursor);
            continue;
        }
        if (key == keyboard::KeyLeft) {
            if (cursor > 0) {
                console::putc('\b');
                --cursor;
            }
            continue;
        }
        if (key == keyboard::KeyRight) {
            if (cursor < length) {
                console::putc(out[cursor]);
                ++cursor;
            }
            continue;
        }
        if (key == keyboard::KeyHome) {
            cursor_home(out, &length, &cursor);
            continue;
        }
        if (key == keyboard::KeyEnd) {
            cursor_end(out, &length, &cursor);
            continue;
        }
        if (key == keyboard::KeyUp) {
            if (g_history_count == 0) {
                continue;
            }
            cursor_end(out, &length, &cursor);
            if (history_position < 0) {
                strncpy(saved, out, kLineLength - 1);
                saved[kLineLength - 1] = '\0';
                history_position = static_cast<int>(g_history_count) - 1;
            } else if (history_position > 0) {
                --history_position;
            }
            replace_line(out, &length, &cursor,
                         history_at(static_cast<u32>(history_position)));
            continue;
        }
        if (key == keyboard::KeyDown) {
            if (history_position < 0) {
                continue;
            }
            cursor_end(out, &length, &cursor);
            if (static_cast<u32>(history_position) + 1 < g_history_count) {
                ++history_position;
                replace_line(out, &length, &cursor,
                             history_at(static_cast<u32>(history_position)));
            } else {
                history_position = -1;
                replace_line(out, &length, &cursor, saved);
            }
            continue;
        }
        if (key == keyboard::KeyEscape || key == '\t') {
            continue;
        }
        if (key >= 32 && key < 127) {
            edit_insert(out, &length, &cursor, static_cast<char>(key));
        }
    }
}

void execute(char* line) {
    str::trim(line);
    if (*line == '\0') {
        return;
    }

    char* args = line;
    while (*args && *args != ' ') {
        *args = str::to_lower(*args);
        ++args;
    }
    if (*args) {
        *args++ = '\0';
        while (*args == ' ') {
            ++args;
        }
    }

    for (usize i = 0; i < kCommandCount; ++i) {
        if (str::equals(kCommands[i].name, line)) {
            kCommands[i].run(args);
            return;
        }
    }
    console::printf("Unknown command: %s (try 'help')\n", line);
}

u8 cmos_read(u8 reg) {
    io::outb(0x70, reg);
    return io::inb(0x71);
}

u8 bcd_to_binary(u8 value) {
    return static_cast<u8>((value & 0x0F) + ((value >> 4) * 10));
}

void print_banner() {
    console::set_color(vga::LightCyan, vga::Black);
    console::printf("  ____  ____  _____ _____ _____ _____\n");
    console::printf(" | __ )|  _ \\| ____| ____|  ___| ____|\n");
    console::printf(" |  _ \\| |_) |  _| |  _| | |_  |  _|\n");
    console::printf(" | |_) |  _ <| |___| |___|  _| | |___\n");
    console::printf(" |____/|_| \\_\\_____|_____|_|   |_____|\n");
    console::set_color(vga::LightGray, vga::Black);
}

void split_name_args(char* args, char** name, char** rest) {
    *name = args;
    char* cursor = args;
    while (*cursor && *cursor != ' ') {
        ++cursor;
    }
    if (*cursor) {
        *cursor++ = '\0';
        while (*cursor == ' ') {
            ++cursor;
        }
    }
    *rest = cursor;
}

void beep(u32 frequency, u32 milliseconds) {
    if (frequency < 20) {
        frequency = 20;
    }
    const u32 divisor = 1193182u / frequency;
    io::outb(0x43, 0xB6);
    io::outb(0x42, static_cast<u8>(divisor & 0xFF));
    io::outb(0x42, static_cast<u8>((divisor >> 8) & 0xFF));
    const u8 state = io::inb(0x61);
    io::outb(0x61, static_cast<u8>(state | 0x03));
    const u32 target = timer::ticks() + (milliseconds / 10) + 1;
    while (timer::ticks() < target) {
        io::hlt();
    }
    io::outb(0x61, state);
}

void cmd_help(char*) {
    console::printf("Available commands:\n");
    for (usize i = 0; i < kCommandCount; ++i) {
        console::write("  ");
        print_padded(kCommands[i].name, 10);
        console::printf("%s\n", kCommands[i].help);
    }
    console::printf("\nQuick groups:\n");
    for (usize i = 0; i < sizeof(kHelpGroups) / sizeof(kHelpGroups[0]); ++i) {
        console::write("  ");
        print_padded(kHelpGroups[i][0], 8);
        console::printf("%s\n", kHelpGroups[i][1]);
    }
}

void cmd_about(char*) {
    print_banner();
    console::printf("\nBreeze OS %s - a tiny x86 operating system written in C++.\n", kVersion);
    console::printf("  kernel : freestanding C++20, 32-bit protected mode\n");
    console::printf("  boot   : El Torito CD, custom 16-bit stage 1 loader\n");
    console::printf("  video  : VBE linear framebuffer + bitmap font\n");
    console::printf("  input  : PS/2 keyboard + PS/2 mouse, software pointer\n");
    console::printf("  memory : 4 MiB paging + first-fit kernel heap\n");
    console::printf("  shell  : RAM filesystem, history, line editing\n");
    console::printf("  built  : %s %s\n", __DATE__, __TIME__);
}

void cmd_banner(char*) {
    print_banner();
}

void cmd_logo(char*) {
    if (!fb::available()) {
        console::printf("logo: no VBE framebuffer (text mode)\n");
        return;
    }
    const u32 size = static_cast<u32>(_binary_breeze_bmp_end - _binary_breeze_bmp_start);
    console::clear();
    console::printf("Breeze OS %s - bitmap splash. Press any key to return.\n", kVersion);
    if (!fb::draw_bmp_centered(_binary_breeze_bmp_start, size)) {
        console::printf("logo: cannot decode splash bitmap\n");
        return;
    }
    keyboard::read_key();
    console::clear();
}

void cmd_mode(char*) {
    if (!fb::available()) {
        console::printf("video  : VGA text mode 80x25 (no framebuffer)\n");
        return;
    }
    console::printf("video  : %ux%u x32, pitch %u, framebuffer 0x%08x\n", fb::width(),
                    fb::height(), fb::pitch(), fb::framebuffer());
    console::printf("grid   : %u columns x %u rows, 8x16 bitmap font\n", fb::columns(),
                    fb::rows());
    console::printf("pointer: (%d, %d)\n", fb::pointer_x(), fb::pointer_y());
}

void cmd_clear(char*) {
    console::clear();
}

void cmd_echo(char* args) {
    console::printf("%s\n", args);
}

void cmd_ls(char*) {
    ramfs::list();
}

void cmd_cat(char* args) {
    char* name = nullptr;
    char* rest = nullptr;
    split_name_args(args, &name, &rest);
    if (!*name) {
        console::printf("usage: cat <file>\n");
        return;
    }
    u32 length = 0;
    if (!ramfs::exists(name)) {
        console::printf("cat: %s: no such file\n", name);
        return;
    }
    const u8* data = ramfs::read_file(name, &length);
    for (u32 i = 0; i < length && data; ++i) {
        console::putc(static_cast<char>(data[i]));
    }
    console::putc('\n');
}

void cmd_write(char* args) {
    char* name = nullptr;
    char* text = nullptr;
    split_name_args(args, &name, &text);
    if (!*name) {
        console::printf("usage: write <file> <text>\n");
        return;
    }
    const u32 length = static_cast<u32>(strlen(text));
    if (!ramfs::write_file(name, reinterpret_cast<const u8*>(text), length)) {
        console::printf("write: %s: cannot create file (16 file limit)\n", name);
        return;
    }
    console::printf("%s: %u byte(s) written\n", name, length);
}

void cmd_touch(char* args) {
    char* name = nullptr;
    char* rest = nullptr;
    split_name_args(args, &name, &rest);
    if (!*name) {
        console::printf("usage: touch <file>\n");
        return;
    }
    if (ramfs::create(name)) {
        console::printf("created %s\n", name);
    } else if (ramfs::exists(name)) {
        console::printf("%s already exists\n", name);
    } else {
        console::printf("touch: %s: no free slot (16 file limit)\n", name);
    }
}

void cmd_rm(char* args) {
    char* name = nullptr;
    char* rest = nullptr;
    split_name_args(args, &name, &rest);
    if (!*name) {
        console::printf("usage: rm <file>\n");
        return;
    }
    if (ramfs::remove(name)) {
        console::printf("removed %s\n", name);
    } else {
        console::printf("rm: %s: no such file\n", name);
    }
}

void cmd_sysinfo(char*) {
    console::printf("Breeze OS %s\n", kVersion);
    console::printf("  uptime : %u s (%u ticks)\n", timer::seconds(), timer::ticks());
    console::printf("  memory : %u MB usable, %u E820 entries\n",
                    static_cast<u32>(memory::usable_bytes() >> 20), memory::count());
    console::printf("  paging : %s, %u MB identity mapped\n",
                    paging::enabled() ? "on" : "off", paging::mapped_megabytes());
    const u32 used = heap::used();
    const u32 total = heap::total();
    console::printf("  heap   : %u KB at 0x%08x, used %u B, free %u B, %u blocks\n",
                    total >> 10, heap::base_address(), used, heap::free_bytes(),
                    heap::block_count());
    console::printf("  ramfs  : %u file(s), %u byte(s)\n", ramfs::file_count(),
                    ramfs::bytes_used());
    if (fb::available()) {
        console::printf("  video  : %ux%u framebuffer, pointer (%d, %d)\n", fb::width(),
                        fb::height(), fb::pointer_x(), fb::pointer_y());
    } else {
        console::printf("  video  : VGA text 80x25\n");
    }
    console::printf("  acpi   : %s\n", acpi::available() ? "tables parsed" : "fallback mode");
}

void cmd_mem(char*) {
    const u64 usable = memory::usable_bytes();
    console::printf("BIOS E820 map (%u entries), %u MB usable RAM:\n", memory::count(),
                    static_cast<u32>(usable >> 20));
    memory::print_map();
}

void cmd_uptime(char*) {
    console::printf("Uptime: %u s (%u timer ticks at 100 Hz)\n", timer::seconds(),
                    timer::ticks());
}

void cmd_ticks(char*) {
    console::printf("Timer ticks: %u\n", timer::ticks());
}

void cmd_cpuid(char*) {
    cpu::print_info();
}

void cmd_time(char*) {
    while (cmos_read(0x0A) & 0x80) {
        // wait for the RTC update to finish
    }
    u8 second = cmos_read(0x00);
    u8 minute = cmos_read(0x02);
    u8 hour = cmos_read(0x04);
    u8 day = cmos_read(0x07);
    u8 month = cmos_read(0x08);
    u8 year = cmos_read(0x09);
    const u8 register_b = cmos_read(0x0B);

    if (!(register_b & 0x04)) {
        second = bcd_to_binary(second);
        minute = bcd_to_binary(minute);
        hour = bcd_to_binary(static_cast<u8>(hour & 0x7F));
        day = bcd_to_binary(day);
        month = bcd_to_binary(month);
        year = bcd_to_binary(year);
    }
    if (!(register_b & 0x02)) {
        const bool pm = (hour & 0x80) != 0;
        hour &= 0x7F;
        if (pm && hour != 12) {
            hour = static_cast<u8>(hour + 12);
        } else if (!pm && hour == 12) {
            hour = 0;
        }
    }

    console::printf("CMOS RTC: 20%02u-%02u-%02u %02u:%02u:%02u (UTC)\n", year, month, day,
                    hour, minute, second);
}

void cmd_sleep(char* args) {
    u32 milliseconds = str::parse_u32(args);
    if (milliseconds == 0) {
        milliseconds = 100;
    }
    const u32 target = timer::ticks() + (milliseconds / 10) + 1;
    while (static_cast<i32>(timer::ticks() - target) < 0) {
        io::hlt();
    }
}

void cmd_beep(char*) {
    console::printf("beep\n");
    beep(880, 120);
}

void cmd_ui(char*) {
    if (!desktop::available()) {
        console::printf("ui: no framebuffer available\n");
        return;
    }
    desktop::run();
    console::clear();
}

void cmd_windump(char*) {
    desktop::debug_dump();
}

void cmd_reboot(char*) {
    console::printf("Rebooting...\n");
    for (u32 i = 0; i < 2000000; ++i) {
        __asm__ volatile("pause");
    }
    if (acpi::reset()) {
        for (;;) {
            io::hlt();
        }
    }
    io::reboot();
}

void cmd_poweroff(char*) {
    console::printf("Powering off...\n");
    // Let the UART drain the message before the machine goes away.
    const u32 drain_until = timer::ticks() + 5;
    while (static_cast<i32>(timer::ticks() - drain_until) < 0) {
        io::hlt();
    }
    if (!acpi::shutdown()) {
        acpi::fallback_shutdown();
    }
    for (u32 i = 0; i < 2000000; ++i) {
        __asm__ volatile("pause");
    }
    io::cli();
    for (;;) {
        io::hlt();
    }
}

void cmd_halt(char*) {
    console::printf("System halted. Close the QEMU window to exit.\n");
    io::halt_forever();
}

}  // namespace

namespace shell {

void run() {
    console::printf("Breeze shell ready. Type 'help' for commands.\n\n");
    char line[kLineLength];
    for (;;) {
        console::set_color(vga::LightGreen, vga::Black);
        console::write("breeze> ");
        console::set_color(vga::LightGray, vga::Black);
        read_line(line);
        history_add(line);
        execute(line);
    }
}

}  // namespace shell
