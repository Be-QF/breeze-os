#include "acpi.h"
#include "console.h"
#include "cpu.h"
#include "desktop.h"
#include "fb.h"
#include "gdt.h"
#include "heap.h"
#include "idt.h"
#include "io.h"
#include "keyboard.h"
#include "memory.h"
#include "mouse.h"
#include "paging.h"
#include "pic.h"
#include "ramfs.h"
#include "shell.h"
#include "timer.h"
#include "types.h"
#include "vga.h"

namespace {

constexpr const char* kVersion = "3.5";

void print_header() {
    console::set_color(vga::LightCyan, vga::Black);
    console::printf("Breeze OS %s\n", kVersion);
    console::set_color(vga::LightGray, vga::Black);
    console::printf("A tiny operating system written in C++\n");
    console::printf("========================================\n\n");
}

}  // namespace

extern "C" void kmain(u32 e820_info) {
    console::init();

    print_header();
    if (fb::available()) {
        console::printf("[ ok ] video: %ux%u framebuffer at 0x%08x, %u bpp\n", fb::width(),
                        fb::height(), fb::framebuffer(), fb::bpp());
        console::printf("[ ok ] console: bitmap font %ux%u cells + COM1 serial\n",
                        fb::columns(), fb::rows());
    } else {
        console::printf("[ ok ] console: VGA text 80x25 + COM1 serial\n");
    }

    gdt::init();
    console::printf("[ ok ] GDT: flat kernel code and data segments\n");

    idt::init();
    pic::init();
    console::printf("[ ok ] IDT + PIC: exceptions and IRQs ready\n");

    timer::init();
    console::printf("[ ok ] PIT: 100 Hz system timer\n");

    keyboard::init();
    console::printf("[ ok ] PS/2 keyboard: scancode set 1 on IRQ1\n");

    if (mouse::init()) {
        console::printf("[ ok ] PS/2 mouse: IRQ12 stream, software pointer\n");
    } else {
        console::printf("[warn] PS/2 mouse: unavailable\n");
    }

    memory::init(e820_info);
    console::printf("[ ok ] memory: %u E820 entries, %u MB usable\n", memory::count(),
                    static_cast<u32>(memory::usable_bytes() >> 20));

    paging::init();
    console::printf("[ ok ] paging: %u MB identity map, 4 MB pages\n",
                    paging::mapped_megabytes());

    if (heap::init()) {
        console::printf("[ ok ] heap: %u KB at 0x%08x\n", heap::total() >> 10,
                        heap::base_address());
    } else {
        console::printf("[warn] heap: not initialized\n");
    }

    ramfs::init();
    console::printf("[ ok ] ramfs: %u file slots\n", ramfs::kMaxFiles);

    if (acpi::init()) {
        console::printf("[ ok ] acpi: shutdown table parsed\n");
    } else {
        console::printf("[warn] acpi: tables not found, poweroff uses fallback\n");
    }

    cpu::print_info();
    console::printf("[ ok ] interrupts enabled\n\n");

    io::sti();

    if (desktop::available()) {
        console::printf("[ ok ] desktop: starting Breeze OS XP\n");
        desktop::run();
        console::printf("[ ok ] desktop: closed, command line ready (type 'ui' to return)\n");
    }
    shell::run();

    io::halt_forever();
}
