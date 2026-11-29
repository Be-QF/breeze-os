#include "apps.h"

#include "acpi.h"
#include "fb.h"
#include "heap.h"
#include "io.h"
#include "memory.h"
#include "ramfs.h"
#include "string.h"
#include "timer.h"

namespace {

constexpr u32 kFace = 0xC0C0C0;
constexpr u32 kWhite = 0xFFFFFF;
constexpr u32 kBlack = 0x000000;
constexpr u32 kNavy = 0x000080;
constexpr u32 kMaroon = 0x800000;

// ------------------------------------------------------------ primitives ---
void fill(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height, u32 color) {
    fb::rect(w.target, w.x + x, w.y + y, width, height, color);
}

void text_bg(const apphost::Window& w, i32 x, i32 y, const char* s, u32 color, u32 background) {
    fb::text(w.target, w.x + x, w.y + y, s, color, background);
}

void text_t(const apphost::Window& w, i32 x, i32 y, const char* s, u32 color) {
    fb::text_transparent(w.target, w.x + x, w.y + y, s, color);
}

void glyph(const apphost::Window& w, i32 x, i32 y, char c, u32 color, u32 background) {
    fb::glyph(w.target, w.x + x, w.y + y, c, color, background);
}

void raised(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height) {
    fb::bevel_raised(w.target, w.x + x, w.y + y, width, height);
}

void sunken(const apphost::Window& w, i32 x, i32 y, i32 width, i32 height) {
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
    fill(w, 0, 0, w.width, w.height, kFace);
    const i32 radius_base = (w.width < w.height ? w.width : w.height);
    const i32 radius = radius_base / 2 - 8;
    const i32 cx = w.width / 2;
    const i32 cy = w.height / 2 - 4;

    // Circular face rasterised row by row.
    for (i32 y = -radius; y <= radius; ++y) {
        const i32 rr = radius * radius - y * y;
        if (rr < 0) {
            continue;
        }
        i32 s = 0;
        while ((s + 1) * (s + 1) <= rr) {
            ++s;
        }
        fill(w, cx - s, cy + y, s * 2 + 1, 1, kWhite);
    }
    // Outline and ticks.
    for (i32 hour = 0; hour < 12; ++hour) {
        const i32 angle = hour * 30;
        const i32 sx = sin10k(angle);
        const i32 cc = cos10k(angle);
        const i32 x1 = cx + (sx * (radius - 3)) / 10000;
        const i32 y1 = cy - (cc * (radius - 3)) / 10000;
        const i32 x2 = cx + (sx * (radius - 8)) / 10000;
        const i32 y2 = cy - (cc * (radius - 8)) / 10000;
        line(w, x1, y1, x2, y2, kBlack);
    }
    const TimeNow now = read_time();
    const i32 hour_angle = static_cast<i32>((now.hour % 12) * 30 + now.minute / 2);
    const i32 minute_angle = static_cast<i32>(now.minute * 6);
    const i32 second_angle = static_cast<i32>(now.second * 6);
    const i32 hour_len = radius * 50 / 100;
    const i32 minute_len = radius * 75 / 100;
    const i32 second_len = radius * 86 / 100;
    line(w, cx, cy, cx + (sin10k(hour_angle) * hour_len) / 10000,
         cy - (cos10k(hour_angle) * hour_len) / 10000, kBlack);
    line(w, cx, cy, cx + (sin10k(minute_angle) * minute_len) / 10000,
         cy - (cos10k(minute_angle) * minute_len) / 10000, kBlack);
    line(w, cx, cy, cx + (sin10k(second_angle) * second_len) / 10000,
         cy - (cos10k(second_angle) * second_len) / 10000, kMaroon);
    fill(w, cx - 2, cy - 2, 5, 5, kBlack);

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
    text_bg(w, cx - 34, w.height - 20, buffer, kBlack, kFace);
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
    fill(w, 0, 0, w.width, w.height, kFace);
    // Display.
    fill(w, 8, 8, w.width - 16, 24, kWhite);
    sunken(w, 8, 8, w.width - 16, 24);
    char display[16];
    if (w.state) {
        CalcState* calc = calc_state(*w.state);
        strncpy(display, calc->display, sizeof(display) - 1);
    } else {
        strcpy(display, "0");
    }
    const u32 dw = fb::text_width(display);
    text_bg(w, w.width - 16 - static_cast<i32>(dw), 12, display, kBlack, kWhite);

    // Keys.
    const char* labels[16] = {"C", "<", "%", "/", "7", "8", "9", "*",
                              "4", "5", "6", "-", "1", "2", "3", "+"};
    for (i32 i = 0; i < 16; ++i) {
        const i32 col = i % 4;
        const i32 row = i / 4;
        const i32 x = 8 + col * kKeyStepX;
        const i32 y = 38 + row * kKeyStepY;
        fill(w, x, y, kKeyW, kKeyH, kFace);
        raised(w, x, y, kKeyW, kKeyH);
        const u32 lw = fb::text_width(labels[i]);
        text_t(w, x + (kKeyW - static_cast<i32>(lw)) / 2, y + 5, labels[i], kBlack);
    }
    // Bottom row: 0, ., =.
    const i32 bottom_y = 38 + 4 * kKeyStepY;
    fill(w, 8, bottom_y, kKeyW, kKeyH, kFace);
    raised(w, 8, bottom_y, kKeyW, kKeyH);
    text_t(w, 8 + 16, bottom_y + 5, "0", kBlack);
    fill(w, 8 + kKeyStepX, bottom_y, kKeyW, kKeyH, kFace);
    raised(w, 8 + kKeyStepX, bottom_y, kKeyW, kKeyH);
    text_t(w, 8 + kKeyStepX + 16, bottom_y + 5, ".", kBlack);
    fill(w, 8 + 2 * kKeyStepX, bottom_y, kKeyW * 2, kKeyH, kFace);
    raised(w, 8 + 2 * kKeyStepX, bottom_y, kKeyW * 2, kKeyH);
    text_t(w, 8 + 2 * kKeyStepX + 38, bottom_y + 5, "=", kBlack);
}

// --------------------------------------------------------------- notepad ---
void paint_notepad(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, kFace);
    text_t(w, 4, 1, "File", kBlack);
    text_t(w, 44, 1, "Edit", kBlack);
    text_t(w, 84, 1, "Help", kBlack);
    fill(w, 0, 18, w.width, 1, 0x808080);

    const i32 ex = 2;
    const i32 ey = 20;
    const i32 ew = w.width - 4;
    const i32 eh = w.height - ey - 2;
    fill(w, ex, ey, ew, eh, kWhite);
    sunken(w, ex, ey, ew, eh);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    i32 line_no = 0;
    i32 col = 0;
    const i32 max_lines = (eh - 8) / 16;
    for (u32 i = 0; i < state.text_length && line_no < max_lines; ++i) {
        const char c = state.text[i];
        if (c == '\n') {
            ++line_no;
            col = 0;
            continue;
        }
        if (4 + col * 8 + 8 > ew - 8) {
            continue;
        }
        glyph(w, ex + 4 + col * 8, ey + 4 + line_no * 16, c, kBlack, kWhite);
        ++col;
    }
    if (line_no < max_lines) {
        fill(w, ex + 4 + col * 8, ey + 4 + line_no * 16, 1, 15, kBlack);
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
    fill(w, 0, 0, w.width, w.height, kFace);
    for (i32 i = 0; i < 8; ++i) {
        fill(w, 6 + i * 22, 4, 18, 18, palette_color(static_cast<u32>(i)));
        raised(w, 6 + i * 22, 4, 18, 18);
    }
    const i32 cx = 4;
    const i32 cy = 26;
    const i32 cw = w.width - 8;
    const i32 ch = w.height - cy - 4;
    fill(w, cx, cy, cw, ch, kWhite);
    sunken(w, cx, cy, cw, ch);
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
void paint_sysinfo(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, kFace);
    fill(w, 6, 6, w.width - 12, 36, kNavy);
    text_bg(w, 12, 10, "Breeze OS XP", kWhite, kNavy);
    text_bg(w, 12, 24, "C++ x86 operating system", 0xA0C0FF, kNavy);

    char buffer[56];
    char num[12];
    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "RAM: ");
    format_int(static_cast<i32>(memory::usable_bytes() >> 20), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " MB");
    text_t(w, 14, 50, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Video: ");
    format_int(static_cast<i32>(fb::width()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), "x");
    format_int(static_cast<i32>(fb::height()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), "x32");
    text_t(w, 14, 68, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Heap: ");
    format_int(static_cast<i32>(heap::total() >> 10), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " KB");
    text_t(w, 14, 86, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Uptime: ");
    format_int(static_cast<i32>(timer::seconds()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " s");
    text_t(w, 14, 104, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "ACPI: ");
    append(buffer, sizeof(buffer), acpi::available() ? "available" : "fallback");
    text_t(w, 14, 122, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "RAMFS files: ");
    format_int(static_cast<i32>(ramfs::file_count()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    text_t(w, 14, 140, buffer, kBlack);

    const i32 bx = w.width - 80;
    const i32 by = w.height - 32;
    fill(w, bx, by, 70, 24, kFace);
    raised(w, bx, by, 70, 24);
    text_t(w, bx + 26, by + 4, "OK", kBlack);
}

// -------------------------------------------------------------- computer ---
void paint_computer(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, kFace);
    fill(w, 8, 8, 34, 30, kFace);
    raised(w, 8, 8, 34, 30);
    fill(w, 12, 12, 26, 22, kNavy);
    fill(w, 15, 15, 20, 2, 0x40A0FF);
    text_t(w, 70, 12, "My Computer", kBlack);

    char buffer[40];
    char num[12];
    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "RAM ");
    format_int(static_cast<i32>(memory::usable_bytes() >> 20), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    append(buffer, sizeof(buffer), " MB");
    text_t(w, 70, 30, buffer, kBlack);

    buffer[0] = '\0';
    append(buffer, sizeof(buffer), "Files ");
    format_int(static_cast<i32>(ramfs::file_count()), num, sizeof(num));
    append(buffer, sizeof(buffer), num);
    text_t(w, 70, 48, buffer, kBlack);

    text_t(w, 12, 80, "Breeze OS XP  (C++ x86)", kBlack);
    text_t(w, 12, 100, "El Torito CD boot, BIOS firmware", kBlack);
}

// -------------------------------------------------------------- terminal ---
void paint_terminal(const apphost::Window& w) {
    fill(w, 0, 0, w.width, w.height, kBlack);
    text_bg(w, 4, 2, "Breeze XP terminal - type help", 0x00FF00, kBlack);
    if (!w.state) {
        return;
    }
    const apphost::AppState& state = *w.state;
    i32 line_no = 0;
    i32 col = 0;
    const i32 max_lines = (w.height - 26) / 16;
    for (u32 i = 0; i < state.text_length && line_no < max_lines; ++i) {
        const char c = state.text[i];
        if (c == '\n') {
            ++line_no;
            col = 0;
            continue;
        }
        glyph(w, 4 + col * 8, 20 + line_no * 16, c, 0x00FF00, kBlack);
        ++col;
    }
    if (line_no < max_lines) {
        fill(w, 4 + col * 8, 20 + line_no * 16, 1, 15, 0x00FF00);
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
        default:
            break;
    }
}

void click(Window& window, i32 x, i32 y, u8 button, bool down) {
    if (!down || !window.state) {
        return;
    }
    AppState& state = *window.state;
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
