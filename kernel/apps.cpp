#include "apps.h"

#include "browser.h"

#include "ramfs.h"
#include "serial.h"

#include "acpi.h"
#include "fb.h"
#include "heap.h"
#include "io.h"
#include "memory.h"
#include "ramfs.h"
#include "string.h"
#include "timer.h"

namespace {

[[maybe_unused]] constexpr u32 kFace = 0xC0C0C0;
[[maybe_unused]] constexpr u32 kWhite = 0xFFFFFF;
[[maybe_unused]] constexpr u32 kBlack = 0x000000;
[[maybe_unused]] constexpr u32 kNavy = 0x000080;
[[maybe_unused]] constexpr u32 kMaroon = 0x800000;

// ------------------------------------------------------------ primitives ---
void fill(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height, u32 color) {
    fb::rect(w.target, w.x + x, w.y + y, width, height, color);
}

[[maybe_unused]] void text_bg(const apphost::Window& w, i32 x, i32 y, const char* s, u32 color, u32 background) {
    fb::text(w.target, w.x + x, w.y + y, s, color, background);
}

void text_t(const apphost::Window& w, i32 x, i32 y, const char* s, u32 color) {
    fb::text_transparent(w.target, w.x + x, w.y + y, s, color);
}

void glyph(const apphost::Window& w, i32 x, i32 y, char c, u32 color, u32 background) {
    fb::glyph(w.target, w.x + x, w.y + y, c, color, background);
}

[[maybe_unused]] void raised(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height) {
    fb::bevel_raised(w.target, w.x + x, w.y + y, width, height);
}

[[maybe_unused]] void sunken(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height) {
    fb::bevel_sunken(w.target, w.x + x, w.y + y, width, height);
}

void line(const apphost::Window& w, i32 x0, i32 y0, i32 x1, i32 y1, u32 color) {
    fb::line(w.target, w.x + x0, w.y + y0, w.x + x1, w.y + y1, color);
}

void format_int(i32 value, char* out, usize size) {
    char tmp[16];
    u32 length = 0;
    const bool negative = value < 0;
    u32 magnitude = negative ? static_cast<u32>(-value) : static_cast<u32>(value);
    if (magnitude == 0) {
        tmp[length++] = '0';
    }
    while (magnitude && length < sizeof(tmp) - 1) {
        tmp[length++] = static_cast<char>('0' + magnitude % 10);
        magnitude /= 10;
    }
    if (negative && length < sizeof(tmp) - 1) {
        tmp[length++] = '-';
    }
    u32 i = 0;
    while (length > 0 && i + 1 < size) {
        out[i++] = tmp[--length];
    }
    out[i] = '\0';
}

void append(char* buffer, usize size, const char* text) {
    const usize used = strlen(buffer);
    usize i = 0;
    while (text[i] && used + i + 1 < size) {
        buffer[used + i] = text[i];
        ++i;
    }
    buffer[used + i] = '\0';
}

// ------------------------------------------------------ XP widget helpers --
void xp_key(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height, bool accent) {
    const u32 top = accent ? 0xE8F2FC : 0xFFFFFF;
    const u32 bottom = accent ? 0xC7DEF4 : 0xE6EDF6;
    fb::rounded_rect(w.target, w.x + x, w.y + y, width, height, 4, 0x9FB6CE);
    fb::rounded_top_vgradient(w.target, w.x + x + 1, w.y + y + 1, width - 2, height - 2, 3,
                              top, bottom);
}

[[maybe_unused]] void xp_panel(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height) {
    fb::rounded_rect(w.target, w.x + x, w.y + y, width, height, 3, 0x7F9DB9);
    fb::rect(w.target, w.x + x + 1, w.y + y + 1, width - 2, height - 2, 0xFFFFFF);
}

void xp_header(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height,
               const char* title, const char* subtitle) {
    fb::rounded_top_vgradient(w.target, w.x + x, w.y + y, width, height, 5, 0xFFFFFF,
                              0xD9E7F6);
    fill(w, x, y + height - 1, width, 1, 0xAFC4D8);
    text_t(w, x + 10, y + 6, title, 0x16273A);
    if (subtitle) {
        text_t(w, x + 10, y + 22, subtitle, 0x5A6B7E);
    }
}

// ----------------------------------------------------------------- clock ---
const i32 kSinTable[91] = {
    0,    175,  349,  523,  698,  872,  1045, 1219, 1392, 1564, 1736, 1908, 2079, 2250,
    2419, 2588, 2756, 2924, 3090, 3256, 3420, 3584, 3746, 3907, 4067, 4226, 4384, 4540,
    4695, 4848, 5000, 5150, 5299, 5446, 5592, 5736, 5878, 6018, 6157, 6293, 6428, 6561,
    6691, 6820, 6947, 7071, 7193, 7314, 7431, 7547, 7660, 7771, 7880, 7986, 8090, 8192,
    8290, 8387, 8480, 8572, 8660, 8746, 8829, 8910, 8988, 9063, 9135, 9205, 9272, 9336,
    9397, 9455, 9511, 9563, 9613, 9659, 9703, 9744, 9781, 9816, 9848, 9877, 9903, 9925,
    9945, 9962, 9976, 9986, 9994, 9998, 10000,
};

i32 sin10k(i32 degrees) {
    degrees %= 360;
    if (degrees < 0) {
        degrees += 360;
    }
    if (degrees <= 90) {
        return kSinTable[degrees];
    }
    if (degrees <= 180) {
        return kSinTable[180 - degrees];
    }
    if (degrees <= 270) {
        return -kSinTable[degrees - 180];
    }
    return -kSinTable[360 - degrees];
}

i32 cos10k(i32 degrees) {
    return sin10k(degrees + 90);
}

u8 cmos_read(u8 reg) {
    io::outb(0x70, reg);
    return io::inb(0x71);
}

u8 from_bcd(u8 value) {
    return static_cast<u8>((value & 0x0F) + ((value >> 4) * 10));
}

struct TimeNow {
    u32 hour;
    u32 minute;
    u32 second;
};

TimeNow read_time() {
    while (cmos_read(0x0A) & 0x80) {
    }
    u8 second = cmos_read(0x00);
    u8 minute = cmos_read(0x02);
    u8 hour = cmos_read(0x04);
    const u8 reg_b = cmos_read(0x0B);
    if (!(reg_b & 0x04)) {
        second = from_bcd(second);
        minute = from_bcd(minute);
        hour = from_bcd(static_cast<u8>(hour & 0x7F));
    }
    if (!(reg_b & 0x02)) {
        const bool pm = (hour & 0x80) != 0;
        hour &= 0x7F;
        if (pm && hour != 12) {
            hour = static_cast<u8>(hour + 12);
        } else if (!pm && hour == 12) {
            hour = 0;
        }
    }
    return TimeNow{hour, minute, second};
}

void paint_clock(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    const i32 radius_base = (w.width < w.height ? w.width : w.height);
    const i32 radius = radius_base / 2 - 8;
    const i32 cx = w.width / 2;
    const i32 cy = w.height / 2 - 4;

    // White dial with a Luna blue rim.
    for (i32 y = -radius; y <= radius; ++y) {
        const i32 rr = radius * radius - y * y;
        if (rr < 0) {
            continue;
        }
        i32 s = 0;
        while ((s + 1) * (s + 1) <= rr) {
            ++s;
        }
        fill(w, cx - s, cy + y, s * 2 + 1, 1, 0xFFFFFF);
        // Rim pixels at both ends.
        fill(w, cx - s, cy + y, 2, 1, 0x0054E3);
        fill(w, cx + s - 1, cy + y, 2, 1, 0x0054E3);
    }
    // Hour ticks.
    for (i32 hour = 0; hour < 12; ++hour) {
        const i32 angle = hour * 30;
        const i32 sx = sin10k(angle);
        const i32 cc = cos10k(angle);
        const i32 x1 = cx + (sx * (radius - 4)) / 10000;
        const i32 y1 = cy - (cc * (radius - 4)) / 10000;
        const i32 x2 = cx + (sx * (radius - 9)) / 10000;
        const i32 y2 = cy - (cc * (radius - 9)) / 10000;
        line(w, x1, y1, x2, y2, 0x0A246A);
    }
    const TimeNow now = read_time();
    const i32 hour_angle = static_cast<i32>((now.hour % 12) * 30 + now.minute / 2);
    const i32 minute_angle = static_cast<i32>(now.minute * 6);
    const i32 second_angle = static_cast<i32>(now.second * 6);
    const i32 hour_len = radius * 50 / 100;
    const i32 minute_len = radius * 75 / 100;
    const i32 second_len = radius * 86 / 100;
    line(w, cx, cy, cx + (sin10k(hour_angle) * hour_len) / 10000,
         cy - (cos10k(hour_angle) * hour_len) / 10000, 0x0A246A);
    line(w, cx, cy, cx + (sin10k(minute_angle) * minute_len) / 10000,
         cy - (cos10k(minute_angle) * minute_len) / 10000, 0x0A246A);
    line(w, cx, cy, cx + (sin10k(second_angle) * second_len) / 10000,
         cy - (cos10k(second_angle) * second_len) / 10000, 0xC75050);
    fill(w, cx - 2, cy - 2, 5, 5, 0x0A246A);

    char buffer[12];
    buffer[0] = static_cast<char>('0' + now.hour / 10);
    buffer[1] = static_cast<char>('0' + now.hour % 10);
    buffer[2] = ':';
    buffer[3] = static_cast<char>('0' + now.minute / 10);
    buffer[4] = static_cast<char>('0' + now.minute % 10);
    buffer[5] = ':';
    buffer[6] = static_cast<char>('0' + now.second / 10);
    buffer[7] = static_cast<char>('0' + now.second % 10);
    buffer[8] = '\0';
    text_t(w, cx - 34, w.height - 20, buffer, 0x0A246A);
}

// ------------------------------------------------------------ calculator ---
constexpr i32 kKeyW = 40;
constexpr i32 kKeyH = 26;
constexpr i32 kKeyStepX = 44;
constexpr i32 kKeyStepY = 30;

struct CalcState {
    i32 accumulator;
    i32 current;
    char op;
    bool entering;
    char display[16];
};

CalcState* calc_state(apphost::AppState& state) {
    return reinterpret_cast<CalcState*>(&state.data[0]);
}

void calc_refresh(apphost::AppState& state) {
    CalcState* calc = calc_state(state);
    char buffer[16];
    format_int(calc->entering ? calc->current : calc->accumulator, buffer, sizeof(buffer));
    strncpy(calc->display, buffer, sizeof(calc->display) - 1);
    calc->display[sizeof(calc->display) - 1] = '\0';
}

void calc_reset(apphost::AppState& state) {
    CalcState* calc = calc_state(state);
    calc->accumulator = 0;
    calc->current = 0;
    calc->op = 0;
    calc->entering = true;
    strcpy(calc->display, "0");
}

void calc_digit(apphost::AppState& state, i32 digit) {
    CalcState* calc = calc_state(state);
    if (!calc->entering) {
        calc->current = 0;
        calc->entering = true;
    }
    if (calc->current > -100000000 && calc->current < 100000000) {
        calc->current = calc->current * 10 + digit;
    }
    calc_refresh(state);
}

void calc_operator(apphost::AppState& state, char op) {
    CalcState* calc = calc_state(state);
    if (calc->entering) {
        if (calc->op) {
            switch (calc->op) {
                case '+': calc->accumulator += calc->current; break;
                case '-': calc->accumulator -= calc->current; break;
                case '*': calc->accumulator *= calc->current; break;
                case '/':
                    calc->accumulator = calc->current ? calc->accumulator / calc->current : 0;
                    break;
                default: break;
            }
        } else {
            calc->accumulator = calc->current;
        }
        calc->entering = false;
    }
    calc->op = op;
    calc_refresh(state);
}

void calc_equals(apphost::AppState& state) {
    CalcState* calc = calc_state(state);
    if (calc->op) {
        const i32 rhs = calc->current;
        switch (calc->op) {
            case '+': calc->accumulator += rhs; break;
            case '-': calc->accumulator -= rhs; break;
            case '*': calc->accumulator *= rhs; break;
            case '/': calc->accumulator = rhs ? calc->accumulator / rhs : 0; break;
            default: break;
        }
        calc->op = 0;
        calc->current = calc->accumulator;
        calc->entering = true;
        calc_refresh(state);
    }
}

void paint_calculator(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    // Display panel.
    fb::rounded_rect(w.target, w.x + 8, w.y + 6, w.width - 16, 28, 3, 0x7F9DB9);
    fb::rect(w.target, w.x + 9, w.y + 7, w.width - 18, 26, 0xFFFFFF);
    char display[16];
    if (w.state) {
        CalcState* calc = calc_state(*w.state);
        strncpy(display, calc->display, sizeof(display) - 1);
    } else {
        strcpy(display, "0");
    }
    const u32 dw = fb::text_width(display);
    text_t(w, w.width - 16 - static_cast<i32>(dw), w.y == 0 ? 0 : 12, display, 0x0A246A);

    const char* labels[16] = {"C", "<", "%", "/", "7", "8", "9", "*",
                              "4", "5", "6", "-", "1", "2", "3", "+"};
    for (i32 i = 0; i < 16; ++i) {
        const i32 col = i % 4;
        const i32 row = i / 4;
        const i32 x = 8 + col * kKeyStepX;
        const i32 y = 38 + row * kKeyStepY;
        xp_key(w, x, y, kKeyW, kKeyH, (i % 4) == 3);
        const u32 lw = fb::text_width(labels[i]);
        text_t(w, x + (kKeyW - static_cast<i32>(lw)) / 2, y + 6, labels[i], 0x0A246A);
    }
    const i32 bottom_y = 38 + 4 * kKeyStepY;
    xp_key(w, 8, bottom_y, kKeyW, kKeyH, false);
    text_t(w, 8 + 16, bottom_y + 6, "0", 0x0A246A);
    xp_key(w, 8 + kKeyStepX, bottom_y, kKeyW, kKeyH, false);
    text_t(w, 8 + kKeyStepX + 16, bottom_y + 6, ".", 0x0A246A);
    xp_key(w, 8 + 2 * kKeyStepX, bottom_y, kKeyW * 2, kKeyH, true);
    text_t(w, 8 + 2 * kKeyStepX + 38, bottom_y + 6, "=", 0x0A246A);
}

// --------------------------------------------------------------- notepad ---
void paint_notepad(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    // XP menu bar.
    fill(w, 0, 0, w.width, 20, 0xECE9D8);
    text_t(w, 6, 2, "File", 0x000000);
    text_t(w, 46, 2, "Edit", 0x000000);
    text_t(w, 86, 2, "Format", 0x000000);
    text_t(w, 142, 2, "View", 0x000000);
    text_t(w, 182, 2, "Help", 0x000000);
    fill(w, 0, 20, w.width, 1, 0xB8C4D8);

    const i32 ex = 4;
    const i32 ey = 24;
    const i32 ew = w.width - 8;
    const i32 eh = w.height - ey - 4;
    fb::rounded_rect(w.target, w.x + ex, w.y + ey, ew, eh, 3, 0x7F9DB9);
    fb::rect(w.target, w.x + ex + 1, w.y + ey + 1, ew - 2, eh - 2, 0xFFFFFF);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    i32 line_no = 0;
    i32 col = 0;
    const i32 max_lines = (eh - 10) / 16;
    for (u32 i = 0; i < state.text_length && line_no < max_lines; ++i) {
        const char c = state.text[i];
        if (c == '\n') {
            ++line_no;
            col = 0;
            continue;
        }
        if (6 + col * 8 + 8 > ew - 10) {
            continue;
        }
        glyph(w, ex + 6 + col * 8, ey + 5 + line_no * 16, c, 0x000000, 0xFFFFFF);
        ++col;
    }
    if (line_no < max_lines) {
        fill(w, ex + 6 + col * 8, ey + 5 + line_no * 16, 1, 15, 0x000000);
    }
}

// ---------------------------------------------------------------- paint ----
constexpr i32 kCell = 8;
constexpr i32 kCanvasColumns = 32;
constexpr i32 kCanvasRows = 20;

u32 palette_color(u32 index) {
    static const u32 palette[8] = {0x000000, 0x800000, 0x008000, 0x808000,
                                   0x000080, 0x800080, 0x008080, 0xC0C0C0};
    return palette[index & 7];
}

void paint_paint(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    // Colour palette.
    for (i32 i = 0; i < 8; ++i) {
        const i32 x = 6 + i * 22;
        fb::rounded_rect(w.target, w.x + x, w.y + 4, 20, 20, 3, 0x7F9DB9);
        fill(w, x + 2, 6, 16, 16, palette_color(static_cast<u32>(i)));
    }
    // Canvas.
    const i32 cx = 4;
    const i32 cy = 28;
    const i32 cw = w.width - 8;
    const i32 ch = w.height - cy - 4;
    fb::rounded_rect(w.target, w.x + cx, w.y + cy, cw, ch, 3, 0x7F9DB9);
    fill(w, cx + 1, cy + 1, cw - 2, ch - 2, 0xFFFFFF);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    for (i32 row = 0; row < kCanvasRows; ++row) {
        for (i32 col = 0; col < kCanvasColumns; ++col) {
            const u8 value = state.canvas[row * kCanvasColumns + col];
            if (value == 0) {
                continue;
            }
            const i32 px = cx + 2 + col * kCell;
            const i32 py = cy + 2 + row * kCell;
            if (px + kCell > cx + cw - 2 || py + kCell > cy + ch - 2) {
                continue;
            }
            fill(w, px, py, kCell, kCell, palette_color(value - 1));
        }
    }
}

void paint_click(apphost::AppState& state, i32 x, i32 y) {
    if (y < 24) {
        return;  // colour palette: not implemented yet
    }
    const i32 col = (x - 6) / kCell;
    const i32 row = (y - 28) / kCell;
    if (col < 0 || col >= kCanvasColumns || row < 0 || row >= kCanvasRows) {
        state.last_canvas_x = -1;
        state.last_canvas_y = -1;
        return;
    }
    const u8 color = 1;  // black brush
    state.canvas[row * kCanvasColumns + col] = color;
    if (state.last_canvas_x >= 0 && state.last_canvas_y >= 0) {
        i32 dx = col - state.last_canvas_x;
        i32 dy = row - state.last_canvas_y;
        i32 steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx)
                                                              : (dy < 0 ? -dy : dy);
        if (steps < 1) {
            steps = 1;
        }
        for (i32 i = 1; i <= steps; ++i) {
            const i32 px = state.last_canvas_x + dx * i / steps;
            const i32 py = state.last_canvas_y + dy * i / steps;
            if (px >= 0 && px < kCanvasColumns && py >= 0 && py < kCanvasRows) {
                state.canvas[py * kCanvasColumns + px] = color;
            }
        }
    }
    state.last_canvas_x = col;
    state.last_canvas_y = row;
}

// ------------------------------------------------------------ system info --
void paint_win32(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xFFFFFF);
    // Light strip showing that a Win32 program owns this window.
    fill(w, 0, 0, w.width, 24, 0xEDF1F7);
    fill(w, 0, 24, w.width, 1, 0xC8D4E4);
    text_t(w, 8, 4, "user32.dll / gdi32.dll compatibility shim", 0x5A6B7E);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    i32 line = 0;
    i32 column = 0;
    const i32 start_y = 36;
    for (u32 i = 0; i < state.text_length && line < 12; ++i) {
        const char c = state.text[i];
        if (c == '\n') {
            ++line;
            column = 0;
            continue;
        }
        if (column >= (w.width - 24) / 8) {
            continue;
        }
        glyph(w, 12 + column * 8, start_y + line * 20, c, 0x16273A, 0xFFFFFF);
        ++column;
    }
}

// ------------------------------------------------------------ file explorer -
void files_refresh_selection(apphost::AppState& state) {
    const u32 count = ramfs::file_count();
    if (count == 0) {
        state.data[0] = 0;
        return;
    }
    if (state.data[0] >= count) {
        state.data[0] = count - 1;
    }
}

void files_new(apphost::AppState& state) {
    char name[24];
    for (i32 i = 1; i < 20; ++i) {
        if (i == 1) {
            strcpy(name, "new.txt");
        } else {
            name[0] = 'n';
            name[1] = 'e';
            name[2] = 'w';
            name[3] = static_cast<char>('0' + i % 10);
            name[4] = '.';
            name[5] = 't';
            name[6] = 'x';
            name[7] = 't';
            name[8] = '\0';
        }
        if (!ramfs::exists(name)) {
            ramfs::create(name);
            serial::write("[files] new ");
            serial::write(name);
            serial::write("\n");
            state.data[0] = ramfs::file_count() - 1;
            return;
        }
    }
}

void files_delete(apphost::AppState& state) {
    if (ramfs::file_count() == 0) {
        return;
    }
    const char* name = ramfs::name_at(state.data[0]);
    if (!name) {
        return;
    }
    char copy[ramfs::kNameLength];
    strcpy(copy, name);
    if (ramfs::remove(copy)) {
        serial::write("[files] delete ");
        serial::write(copy);
        serial::write("\n");
        files_refresh_selection(state);
    }
}

void files_open(apphost::AppState& state) {
    const char* name = ramfs::name_at(state.data[0]);
    if (!name) {
        return;
    }
    u32 length = 0;
    const u8* content = ramfs::read_file(name, &length);
    if (!content) {
        return;
    }
    u32 copy = length;
    if (copy > sizeof(state.text) - 1) {
        copy = sizeof(state.text) - 1;
    }
    for (u32 i = 0; i < copy; ++i) {
        state.text[i] = static_cast<char>(content[i]);
    }
    state.text[copy] = '\0';
    state.text_length = copy;
    serial::write("[files] open ");
    serial::write(name);
    serial::write("\n");
}

void files_click(apphost::AppState& state, i32 x, i32 y) {
    // Toolbar: New / Delete / Open / Refresh.
    if (y >= 4 && y < 28) {
        if (x >= 8 && x < 68) {
            files_new(state);
        } else if (x >= 72 && x < 140) {
            files_delete(state);
        } else if (x >= 144 && x < 204) {
            files_open(state);
        } else if (x >= 208 && x < 280) {
            files_refresh_selection(state);
        }
        return;
    }
    // File rows.
    if (x >= 140 && y >= 60) {
        const i32 row = (y - 60) / 24;
        if (row >= 0 && static_cast<u32>(row) < ramfs::file_count()) {
            state.data[0] = static_cast<u32>(row);
            if (x > 300) {
                files_open(state);
            }
        }
    }
}

void paint_files(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xFFFFFF);
    // Toolbar.
    fill(w, 0, 0, w.width, 32, 0xF3F6FA);
    fill(w, 0, 32, w.width, 1, 0xC8D4E4);
    const char* buttons[4] = {"New", "Delete", "Open", "Refresh"};
    for (i32 i = 0; i < 4; ++i) {
        const i32 bx = 8 + i * (i == 3 ? 64 : 68);
        fb::rounded_rect(w.target, w.x + bx, w.y + 4, i == 3 ? 60 : 60, 24, 4, 0x9FB6CE);
        fb::rounded_top_vgradient(w.target, w.x + bx + 1, w.y + 5, 58, 22, 3, 0xFFFFFF,
                                  0xDFE7F2);
        text_t(w, bx + 8, 8, buttons[i], 0x16273A);
    }
    // Address bar.
    fb::rounded_rect(w.target, w.x + 300, w.y + 4, w.width - 308, 24, 4, 0x9FB6CE);
    fb::rect(w.target, w.x + 301, w.y + 5, w.width - 310, 22, 0xFFFFFF);
    text_t(w, 308, 8, "This PC  >  RAMFS", 0x203040);

    // Left navigation pane.
    fill(w, 0, 33, 136, w.height - 33, 0xF7F9FC);
    fill(w, 136, 33, 1, w.height - 33, 0xD8E0EA);
    text_t(w, 10, 38, "Quick access", 0x6E7B8A);
    const char* places[4] = {"This PC", "Documents", "RAMFS", "Network"};
    for (i32 i = 0; i < 4; ++i) {
        const i32 py = 58 + i * 24;
        if (i == 2) {
            fb::rounded_rect(w.target, w.x + 4, w.y + py - 3, 128, 22, 4, 0xDCE9F8);
        }
        fb::rounded_rect(w.target, w.x + 10, w.y + py + 2, 12, 12, 3, 0x2E6FA8);
        text_t(w, 28, py, places[i], 0x203040);
    }

    // Column headers.
    text_t(w, 148, 38, "Name", 0x5A6B7E);
    text_t(w, w.width - 80, 38, "Size", 0x5A6B7E);
    fill(w, 140, 56, w.width - 140, 1, 0xD8E0EA);

    const u32 count = ramfs::file_count();
    const u32 max_rows = (w.height - 60 - 110) / 24;
    for (u32 i = 0; i < count && i < max_rows; ++i) {
        const i32 ry = 60 + static_cast<i32>(i) * 24;
        if (i == w.state->data[0]) {
            fill(w, 140, ry, w.width - 140, 22, 0xCCE4F7);
        }
        // Document icon.
        fill(w, 148, ry + 4, 12, 15, 0xFFFFFF);
        fb::frame(w.target, w.x + 148, w.y + ry + 4, 12, 15, 0x9FB6CE);
        fill(w, 150, ry + 8, 8, 1, 0x8FA8C0);
        fill(w, 150, ry + 11, 8, 1, 0x8FA8C0);
        text_t(w, 168, ry + 3, ramfs::name_at(i), 0x203040);
        char size[16];
        format_int(static_cast<i32>(ramfs::size_at(i)), size, sizeof(size));
        const u32 size_width = fb::text_width(size);
        text_t(w, w.width - 12 - static_cast<i32>(size_width), ry + 3, size, 0x5A6B7E);
    }

    // Preview pane.
    const i32 preview_y = w.height - 104;
    fill(w, 140, preview_y, w.width - 140, 1, 0xD8E0EA);
    fb::rounded_rect(w.target, w.x + 144, w.y + preview_y + 6, w.width - 152, 80, 3,
                     0x9FB6CE);
    fb::rect(w.target, w.x + 145, w.y + preview_y + 7, w.width - 154, 78, 0xFFFFFF);
    if (w.state->text_length > 0) {
        i32 line = 0;
        i32 column = 0;
        for (u32 i = 0; i < w.state->text_length && line < 4; ++i) {
            const char c = w.state->text[i];
            if (c == '\n') {
                ++line;
                column = 0;
                continue;
            }
            if (column >= (w.width - 170) / 8) {
                continue;
            }
            glyph(w, 150 + column * 8, preview_y + 10 + line * 16, c, 0x203040, 0xFFFFFF);
            ++column;
        }
    } else {
        text_t(w, 152, preview_y + 10, "Select a file and press Open to preview it.",
               0x8A8A8A);
    }

    // Status bar.
    fill(w, 0, w.height - 20, w.width, 20, 0xF3F6FA);
    fill(w, 0, w.height - 20, w.width, 1, 0xC8D4E4);
    char status[64];
    status[0] = '\0';
    char number[12];
    format_int(static_cast<i32>(count), number, sizeof(number));
    append(status, sizeof(status), number);
    append(status, sizeof(status), " file(s)   ");
    format_int(static_cast<i32>(ramfs::bytes_used()), number, sizeof(number));
    append(status, sizeof(status), number);
    append(status, sizeof(status), " bytes used");
    text_t(w, 8, w.height - 16, status, 0x5A6B7E);
}

void paint_sysinfo(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    xp_header(w, 4, 4, w.width - 8, 40, "Breeze OS 7", "C++ x86 operating system");

    char buffer[56];
    char num[12];
    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "RAM: ");
    format_int(static_cast<i32>(memory::usable_bytes() >> 20), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " MB");
    text_t(w, 16, 54, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Video: ");
    format_int(static_cast<i32>(fb::width()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), "x");
    format_int(static_cast<i32>(fb::height()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), "x32");
    text_t(w, 16, 72, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Heap: ");
    format_int(static_cast<i32>(heap::total() >> 10), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " KB");
    text_t(w, 16, 90, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Uptime: ");
    format_int(static_cast<i32>(timer::seconds()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " s");
    text_t(w, 16, 108, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "ACPI: ");
    append(buffer, sizeof(buffer), acpi::available() ? "available" : "fallback");
    text_t(w, 16, 126, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "RAMFS files: ");
    format_int(static_cast<i32>(ramfs::file_count()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    text_t(w, 16, 144, buffer, 0x0A246A);

    const i32 bx = w.width - 88;
    const i32 by = w.height - 34;
    xp_key(w, bx, by, 76, 26, true);
    text_t(w, bx + 28, by + 7, "OK", 0x0A246A);
}

// -------------------------------------------------------------- computer ---
void paint_computer(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0xECE9D8);
    xp_header(w, 4, 4, w.width - 8, 40, "My Computer", "Breeze OS 7");

    // Explorer-style list area.
    fb::rounded_rect(w.target, w.x + 6, w.y + 48, w.width - 12, w.height - 58, 3, 0x7F9DB9);
    fill(w, 7, 49, w.width - 14, w.height - 60, 0xFFFFFF);

    char buffer[40];
    char num[12];
    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Local Disk (C:)   RAM ");
    format_int(static_cast<i32>(memory::usable_bytes() >> 20), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " MB");
    text_t(w, 16, 56, buffer, 0x0A246A);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Files             ");
    format_int(static_cast<i32>(ramfs::file_count()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    text_t(w, 16, 80, buffer, 0x0A246A);

    text_t(w, 16, 104, "Breeze OS XP  (C++ x86)", 0x0A246A);
    text_t(w, 16, 128, "El Torito CD boot, BIOS firmware", 0x0A246A);
}

// -------------------------------------------------------------- terminal ---
void paint_terminal(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, 0x000000);
    text_bg(w, 4, 2, "Breeze XP Command Prompt", 0xC0C0C0, 0x000000);
    text_bg(w, 4, 20, "C:\\BREEZE>", 0xFFFFFF, 0x000000);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    i32 line_no = 0;
    i32 col = 0;
    const i32 max_lines = (w.height - 44) / 16;
    for (u32 i = 0; i < state.text_length && line_no < max_lines; ++i) {
        const char c = state.text[i];
        if (c == '\n') {
            ++line_no;
            col = 0;
            continue;
        }
        glyph(w, 4 + col * 8, 38 + line_no * 16, c, 0xFFFFFF, 0x000000);
        ++col;
    }
    if (line_no < max_lines) {
        fill(w, 4 + col * 8, 38 + line_no * 16, 1, 15, 0xFFFFFF);
    }
}

}  // namespace

namespace apphost {

const char* title(AppId id) {
    switch (id) {
        case AppComputer:
            return "My Computer";
        case AppNotepad:
            return "Untitled - Notepad";
        case AppPaint:
            return "Paintbrush";
        case AppClock:
            return "Clock";
        case AppCalculator:
            return "Calculator";
        case AppSysinfo:
            return "System Info";
        case AppTerminal:
            return "Terminal";
        case AppBrowser:
            return "Breeze Browser";
        case AppWin32:
            return "Win32 Application";
        case AppFiles:
            return "File Explorer";
        default:
            return "Breeze";
    }
}

void init_state(AppId id, AppState& state) {
    state.text[0] = '\0';
    state.text_length = 0;
    state.last_canvas_x = -1;
    state.last_canvas_y = -1;
    for (u32 i = 0; i < sizeof(state.canvas); ++i) {
        state.canvas[i] = 0;
    }
    if (id == AppCalculator) {
        calc_reset(state);
    }
    if (id == AppBrowser) {
        browser::init(*reinterpret_cast<browser::State*>(state.data));
    }
    if (id == AppFiles) {
        state.data[0] = 0;
        serial::write("[files] init, ");
        char number[12];
        format_int(static_cast<i32>(ramfs::file_count()), number, sizeof(number));
        serial::write(number);
        serial::write(" file(s)\n");
    }
}

void paint(const Window& window) {
    switch (window.app) {
        case AppClock:
            paint_clock(window);
            break;
        case AppCalculator:
            paint_calculator(window);
            break;
        case AppNotepad:
            paint_notepad(window);
            break;
        case AppPaint:
            paint_paint(window);
            break;
        case AppSysinfo:
            paint_sysinfo(window);
            break;
        case AppComputer:
            paint_computer(window);
            break;
        case AppTerminal:
            paint_terminal(window);
            break;
        case AppBrowser: {
            browser::State* state = reinterpret_cast<browser::State*>(window.state->data);
            browser::paint(window.target, window.x, window.y, window.width, window.height,
                           *state, window.state->text);
            break;
        }
        case AppWin32:
            paint_win32(window);
            break;
        case AppFiles:
            paint_files(window);
            break;
        default:
            break;
    }
}

void click(Window& window, i32 x, i32 y, u8 button, bool down) {
    if (!down || !window.state) {
        return;
    }
    AppState& state = *window.state;
    if (window.app == AppBrowser) {
        browser::State* browser_state = reinterpret_cast<browser::State*>(state.data);
        browser::click(window.x, window.y, window.width, window.height, *browser_state,
                       window.x + x, window.y + y);
        return;
    }
    if (window.app == AppFiles) {
        files_click(state, x, y);
        return;
    }
    if (window.app == AppCalculator) {
        const i32 bottom_y = 38 + 4 * kKeyStepY;
        if (y >= bottom_y && y < bottom_y + kKeyH) {
            if (x >= 8 && x < 8 + kKeyW) {
                calc_digit(state, 0);
            } else if (x >= 8 + kKeyStepX && x < 8 + 2 * kKeyStepX) {
                // decimal point: integer calculator, ignore
            } else if (x >= 8 + 2 * kKeyStepX && x < 8 + 4 * kKeyStepX) {
                calc_equals(state);
            }
            return;
        }
        if (x < 8 || y < 38) {
            return;
        }
        const i32 col = (x - 8) / kKeyStepX;
        const i32 row = (y - 38) / kKeyStepY;
        if (col < 0 || col > 3 || row < 0 || row > 3) {
            return;
        }
        const char labels[16] = {'C', '<', '%', '/', '7', '8', '9', '*',
                                 '4', '5', '6', '-', '1', '2', '3', '+'};
        const char label = labels[row * 4 + col];
        if (label >= '0' && label <= '9') {
            calc_digit(state, label - '0');
        } else if (label == 'C') {
            calc_reset(state);
        } else if (label == '<') {
            CalcState* calc = calc_state(state);
            if (calc->entering) {
                calc->current /= 10;
                calc_refresh(state);
            }
        } else if (label == '%') {
            CalcState* calc = calc_state(state);
            calc->accumulator = calc->accumulator / 100;
            calc_refresh(state);
        } else {
            calc_operator(state, label);
        }
        return;
    }
    if (window.app == AppPaint) {
        paint_click(state, x, y);
        return;
    }
    (void)button;
}

}  // namespace apphost
