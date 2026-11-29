#include "desktop.h"

#include "apps.h"

#include "browser.h"
#include "console.h"
#include "console.h"
#include "draw.h"
#include "fb.h"
#include "io.h"
#include "keyboard.h"
#include "mouse.h"
#include "serial.h"
#include "string.h"
#include "timer.h"

namespace desktop {

extern "C" {
extern const u8 _binary_cloud_bmp_start[];
extern const u8 _binary_cloud_bmp_end[];
}

namespace {

constexpr u32 kCloudKey = 0xFF00FF;

[[maybe_unused]] void draw_cloud(i32 x, i32 y, i32 width, i32 height) {
    const u32 size = static_cast<u32>(_binary_cloud_bmp_end - _binary_cloud_bmp_start);
    fb::draw_bmp_keyed_sized(fb::back_buffer(), _binary_cloud_bmp_start, size, x, y, width,
                             height, kCloudKey);
}

void gui_log(const char* message) {
    serial::write("[gui] ");
    serial::write(message);
    serial::write("\n");
}

// ---------------------------------------------------------------- palette --
// ---------------------------------------------------------------- palette --
// Windows XP "Luna" blue theme.
// ---------------------------------------------------------------- palette --
// Windows 7 "Aero" glass theme.
[[maybe_unused]] constexpr u32 kDesktopColor = 0x1F3A5F;
constexpr u32 kFaceColor = 0xF2F5F9;
[[maybe_unused]] constexpr u32 kLightColor = 0xFFFFFF;
[[maybe_unused]] constexpr u32 kDarkColor = 0x000000;
constexpr u32 kTitleText = 0x16273A;
constexpr u32 kTitleInactiveText = 0x6E7B8A;
constexpr u32 kWindowBorder = 0x7FA6D0;
constexpr u32 kWindowBorderInactive = 0xC3CDD8;
constexpr u32 kTitleTop = 0xFFFFFF;
constexpr u32 kTitleBottom = 0xC9DDF3;
constexpr u32 kTitleTopInactive = 0xFAFCFE;
constexpr u32 kTitleBottomInactive = 0xDFE6EE;
constexpr u32 kTaskbarTop = 0x2B3B4D;
constexpr u32 kTaskbarBottom = 0x101B26;
[[maybe_unused]] constexpr u32 kStartTop = 0x3E7FB8;
[[maybe_unused]] constexpr u32 kStartBottom = 0x0E2C4A;
constexpr u32 kNotifyTop = 0x1B2B3B;
constexpr u32 kNotifyBottom = 0x0D1822;
constexpr u32 kWhite = 0xFFFFFF;
constexpr u32 kBlack = 0x000000;

// ------------------------------------------------------------- metrics -----
constexpr i32 kTitleHeight = 26;
[[maybe_unused]] constexpr i32 kBorder = 3;
constexpr i32 kTaskbarHeight = 40;
[[maybe_unused]] constexpr i32 kButtonHeight = 22;
constexpr i32 kMaxWindows = 8;
[[maybe_unused]] constexpr i32 kDesktopIconWidth = 76;
[[maybe_unused]] constexpr i32 kMenuItemHeight = 24;
constexpr i32 kMenuWidth = 384;
constexpr i32 kMenuLeftWidth = 232;
constexpr i32 kMenuHeader = 62;
constexpr i32 kMenuFooter = 46;
constexpr i32 kMenuRowHeight = 30;
constexpr i32 kMenuRows = 8;
constexpr u32 kBackMaxWidth = 1280;
constexpr u32 kBackMaxHeight = 1024;

struct Rect {
    i32 x, y, w, h;
    bool contains(i32 px, i32 py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

struct Window {
    bool open = false;
    bool minimized = false;
    apphost::AppId app = apphost::AppNone;
    i32 x = 0;
    i32 y = 0;
    i32 w = 0;
    i32 h = 0;
    u32 z = 0;
    bool maximized = false;
    i32 restore_x = 0;
    i32 restore_y = 0;
    i32 restore_w = 0;
    i32 restore_h = 0;
    apphost::AppState state;
};

Window g_windows[kMaxWindows];
u32 g_z_counter = 0;
u32 g_active = 0xFFFFFFFF;
bool g_running = true;
bool g_start_menu = false;
bool g_dirty = true;
// Drag state (window being moved with the left button held).
u32 g_drag_index = 0xFFFFFFFF;
i32 g_drag_dx = 0;
i32 g_drag_dy = 0;
char g_clock_text[12] = "12:00 AM";

// Scratch window for the apphost API.
struct Scratch {
    fb::DrawTarget target;
} g_scratch;

i32 screen_width() {
    return static_cast<i32>(fb::width());
}

i32 screen_height() {
    return static_cast<i32>(fb::height());
}

i32 work_height() {
    return screen_height() - kTaskbarHeight;
}

// ------------------------------------------------------------- painting ----
void fill_rect(i32 x, i32 y, i32 w, i32 h, u32 color) {
    fb::rect(g_scratch.target, x, y, w, h, color);
}

void frame_rect(i32 x, i32 y, i32 w, i32 h, u32 color) {
    fb::frame(g_scratch.target, x, y, w, h, color);
}

void draw_text_transparent(i32 x, i32 y, const char* text, u32 color) {
    fb::text_transparent(g_scratch.target, x, y, text, color);
}

void bevel_raised(i32 x, i32 y, i32 w, i32 h) {
    fb::bevel_raised(g_scratch.target, x, y, w, h);
}

[[maybe_unused]] void bevel_sunken(i32 x, i32 y, i32 w, i32 h) {
    fb::bevel_sunken(g_scratch.target, x, y, w, h);
}

Rect title_rect(const Window& win) {
    return Rect{win.x + 8, win.y + 2, win.w - 16 - 96, kTitleHeight};
}

Rect client_rect(const Window& win) {
    return Rect{win.x + 3, win.y + kTitleHeight + 2, win.w - 6,
                win.h - kTitleHeight - 5};
}

Rect close_rect(const Window& win) {
    return Rect{win.x + win.w - 30, win.y + 5, 26, 18};
}

Rect minimize_rect(const Window& win) {
    return Rect{win.x + win.w - 86, win.y + 5, 26, 18};
}

Rect maximize_rect(const Window& win) {
    return Rect{win.x + win.w - 58, win.y + 5, 26, 18};
}

Rect window_rect(const Window& win) {
    return Rect{win.x, win.y, win.w, win.h};
}

// --------------------------------------------------------------- windows ---
Window* window_at(u32 index) {
    if (index >= kMaxWindows || !g_windows[index].open) {
        return nullptr;
    }
    return &g_windows[index];
}

void activate(u32 index) {
    Window* win = window_at(index);
    if (!win) {
        return;
    }
    win->minimized = false;
    win->z = ++g_z_counter;
    g_active = index;
}

void refresh_active() {
    Window* top = nullptr;
    u32 top_index = 0xFFFFFFFF;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        Window& win = g_windows[i];
        if (!win.open || win.minimized) {
            continue;
        }
        if (!top || win.z > top->z) {
            top = &win;
            top_index = i;
        }
    }
    g_active = top ? top_index : 0xFFFFFFFF;
}

void open_window(apphost::AppId id) {
    for (u32 i = 0; i < kMaxWindows; ++i) {
        if (g_windows[i].open && g_windows[i].app == id) {
            activate(i);
            return;
        }
    }
    i32 free_index = -1;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        if (!g_windows[i].open) {
            free_index = static_cast<i32>(i);
            break;
        }
    }
    if (free_index < 0) {
        return;
    }
    Window& win = g_windows[free_index];
    win.open = true;
    win.minimized = false;
    win.maximized = false;
    win.app = id;
    i32 width = 320;
    i32 height = 200;
    switch (id) {
        case apphost::AppNotepad:
            width = 360;
            height = 230;
            break;
        case apphost::AppPaint:
            width = 300;
            height = 236;
            break;
        case apphost::AppClock:
            width = 190;
            height = 196;
            break;
        case apphost::AppCalculator:
            width = 200;
            height = 226;
            break;
        case apphost::AppSysinfo:
            width = 340;
            height = 210;
            break;
        case apphost::AppComputer:
            width = 300;
            height = 168;
            break;
        case apphost::AppTerminal:
            width = 400;
            height = 230;
            break;
        case apphost::AppBrowser:
            width = 540;
            height = 400;
            break;
        default:
            break;
    }
    win.w = width;
    win.h = height + kTitleHeight;
    win.x = 110;
    win.y = 50;
    if (win.x + win.w > screen_width() - 6) {
        win.x = screen_width() - win.w - 6;
    }
    if (win.y + win.h > work_height() - 6) {
        win.y = work_height() - win.h - 6;
    }
    if (win.x < 90) {
        win.x = 90;
    }
    if (win.y < 8) {
        win.y = 8;
    }

    // Reset application state.
    apphost::init_state(id, win.state);
    serial::write("[gui] open ");
    serial::write(apphost::title(id));
    serial::write("\n");
    activate(static_cast<u32>(free_index));
}

bool pointer_inside(i32 x, i32 y, i32 w, i32 h) {
    const i32 px = fb::pointer_x();
    const i32 py = fb::pointer_y();
    return px >= x && py >= y && px < x + w && py < y + h;
}

void draw_caption_button(i32 x, i32 y, i32 w, i32 h, bool hot, u32 glyph) {
    // Glassy Aero caption button.
    fb::rounded_rect(g_scratch.target, x, y, w, h, 4, hot ? 0x8DB4DC : 0xB9C8D8);
    fb::rounded_top_vgradient(g_scratch.target, x + 1, y + 1, w - 2, h - 2, 3,
                              hot ? 0xFFFFFF : 0xF4F8FD, hot ? 0xDCEAF9 : 0xD5E0EC);
}

void draw_glyph_minimize(i32 x, i32 y, i32 w, u32 color) {
    fill_rect(x + w / 2 - 5, y + 9, 10, 2, color);
}

void draw_glyph_maximize(i32 x, i32 y, i32 w, u32 color) {
    frame_rect(x + w / 2 - 5, y + 5, 10, 8, color);
    fill_rect(x + w / 2 - 4, y + 5, 8, 1, color);
}

void draw_glyph_close(i32 x, i32 y, i32 w, u32 color) {
    const i32 cx = x + w / 2;
    const i32 cy = y + 9;
    fb::line(g_scratch.target, cx - 4, cy - 4, cx + 4, cy + 4, color);
    fb::line(g_scratch.target, cx + 4, cy - 4, cx - 4, cy + 4, color);
}

void draw_window_buttons(const Window& win) {
    const i32 by = win.y + 5;
    const i32 bh = 18;
    draw_caption_button(win.x + win.w - 86, by, 26, bh,
                        pointer_inside(win.x + win.w - 86, by, 26, bh), 0);
    draw_glyph_minimize(win.x + win.w - 86, by, 26, 0x30455C);
    draw_caption_button(win.x + win.w - 58, by, 26, bh,
                        pointer_inside(win.x + win.w - 58, by, 26, bh), 0);
    draw_glyph_maximize(win.x + win.w - 58, by, 26, 0x30455C);
    if (pointer_inside(win.x + win.w - 30, by, 26, bh)) {
        fb::rounded_rect(g_scratch.target, win.x + win.w - 30, by, 26, bh, 4, 0xC75050);
        fb::rounded_top_vgradient(g_scratch.target, win.x + win.w - 29, by + 1, 24,
                                  bh - 2, 3, 0xE87474, 0xC75050);
    } else {
        fb::rounded_rect(g_scratch.target, win.x + win.w - 30, by, 26, bh, 4, 0xB86A6A);
        fb::rounded_top_vgradient(g_scratch.target, win.x + win.w - 29, by + 1, 24,
                                  bh - 2, 3, 0xD98A8A, 0xB86A6A);
    }
    draw_glyph_close(win.x + win.w - 30, by, 26, 0xFFFFFF);
}

void draw_window(Window& win, u32 index) {
    const bool active = (g_active == index);
    const u32 border = active ? kWindowBorder : kWindowBorderInactive;
    const u32 title_top = active ? kTitleTop : kTitleTopInactive;
    const u32 title_bottom = active ? kTitleBottom : kTitleBottomInactive;

    // Aero drop shadow and outer glass frame.
    fb::rounded_rect(g_scratch.target, win.x + 5, win.y + 6, win.w, win.h, 12, 0x50606E);
    fb::rounded_rect(g_scratch.target, win.x - 2, win.y - 2, win.w + 4, win.h + 4, 11,
                     border);
    fb::rounded_rect(g_scratch.target, win.x, win.y, win.w, win.h, 9, 0xF7FAFD);
    // Glass caption.
    fb::rounded_top_vgradient(g_scratch.target, win.x + 1, win.y + 1, win.w - 2,
                              kTitleHeight, 8, title_top, title_bottom);
    // Caption highlight line under the glass.
    fill_rect(win.x + 2, win.y + kTitleHeight, win.w - 4, 1,
              active ? 0x9FC0E2 : 0xD8E0E8);
    draw_text_transparent(win.x + 10, win.y + 6, apphost::title(win.app),
                          active ? kTitleText : kTitleInactiveText);
    draw_window_buttons(win);

    const Rect client = client_rect(win);
    fb::rounded_rect(g_scratch.target, client.x - 1, client.y, client.w + 2,
                     client.h + 2, 4, 0xBFCCDA);
    fill_rect(client.x, client.y, client.w, client.h, kWhite);

    apphost::Window app_window;
    app_window.target = g_scratch.target;
    app_window.x = client.x;
    app_window.y = client.y;
    app_window.width = client.w;
    app_window.height = client.h;
    app_window.app = win.app;
    app_window.state = &win.state;
    apphost::paint(app_window);
}

// ------------------------------------------------------------- desktop -----
struct Icon {
    apphost::AppId id;
    const char* label;
    void (*shape)(i32 x, i32 y);
};

void icon_computer(i32 x, i32 y) {
    fill_rect(x, y, 32, 22, kFaceColor);
    bevel_raised(x, y, 32, 22);
    fill_rect(x + 3, y + 3, 26, 14, 0x000080);
    fill_rect(x + 6, y + 6, 20, 2, 0x40A0FF);
    fill_rect(x + 9, y + 22, 14, 3, kFaceColor);
    fill_rect(x + 5, y + 25, 22, 4, kFaceColor);
    bevel_raised(x + 5, y + 25, 22, 4);
}

void icon_notepad(i32 x, i32 y) {
    fill_rect(x, y, 24, 30, kWhite);
    bevel_raised(x, y, 24, 30);
    for (i32 line = 0; line < 7; ++line) {
        fill_rect(x + 4, y + 5 + line * 3, 16, 1, 0x000080);
    }
    fill_rect(x + 15, y, 9, 9, 0x808080);
}

void icon_paint(i32 x, i32 y) {
    fill_rect(x, y + 8, 26, 14, kWhite);
    bevel_raised(x, y + 8, 26, 14);
    fill_rect(x + 4, y + 11, 6, 4, 0xFF0000);
    fill_rect(x + 12, y + 11, 6, 4, 0x00C000);
    fill_rect(x + 8, y + 17, 6, 3, 0x0000FF);
    fill_rect(x + 16, y + 2, 4, 12, 0x804000);
    fill_rect(x + 16, y, 4, 4, 0xFF00FF);
}

void icon_clock(i32 x, i32 y) {
    fill_rect(x + 2, y + 2, 28, 28, kWhite);
    frame_rect(x + 2, y + 2, 28, 28, kBlack);
    frame_rect(x + 3, y + 3, 26, 26, kFaceColor);
    fill_rect(x + 15, y + 8, 2, 10, kBlack);
    fill_rect(x + 15, y + 15, 9, 2, kBlack);
}

void icon_calculator(i32 x, i32 y) {
    fill_rect(x + 4, y + 2, 24, 28, kFaceColor);
    bevel_raised(x + 4, y + 2, 24, 28);
    fill_rect(x + 7, y + 5, 18, 6, 0x00C000);
    for (i32 r = 0; r < 3; ++r) {
        for (i32 c = 0; c < 3; ++c) {
            fill_rect(x + 7 + c * 6, y + 14 + r * 5, 5, 4, kFaceColor);
            bevel_raised(x + 7 + c * 6, y + 14 + r * 5, 5, 4);
        }
    }
}

void icon_sysinfo(i32 x, i32 y) {
    fill_rect(x + 4, y + 3, 24, 26, 0x1040A0);
    fill_rect(x + 6, y + 6, 20, 4, kWhite);
    for (i32 r = 0; r < 4; ++r) {
        fill_rect(x + 7, y + 13 + r * 4, 18 - r * 2, 2, 0x40C0FF);
    }
}

void icon_browser(i32 x, i32 y) {
    // Globe: blue disc with two white latitude lines.
    for (i32 row = 0; row < 22; ++row) {
        const i32 dy = row - 11;
        const i32 reach = 11 * 11 - dy * dy;
        i32 span = 0;
        while ((span + 1) * (span + 1) <= reach) {
            ++span;
        }
        fill_rect(x + 16 - span, y + 2 + row, span * 2 + 1, 1, 0x2A6BE0);
    }
    fill_rect(x + 4, y + 9, 25, 2, 0xFFFFFF);
    fill_rect(x + 4, y + 15, 25, 2, 0xFFFFFF);
    fill_rect(x + 15, y + 2, 2, 22, 0xFFFFFF);
}

void icon_terminal(i32 x, i32 y) {
    fill_rect(x + 2, y + 4, 28, 24, kFaceColor);
    bevel_raised(x + 2, y + 4, 28, 24);
    fill_rect(x + 5, y + 8, 22, 16, kBlack);
    fb::text(g_scratch.target, x + 6, y + 8, ">", 0x00FF00, kBlack);
    fill_rect(x + 6, y + 20, 12, 2, 0x00FF00);
}

void draw_icon(i32 x, i32 y, apphost::AppId id) {
    switch (id) {
        case apphost::AppComputer: icon_computer(x, y); break;
        case apphost::AppNotepad: icon_notepad(x, y); break;
        case apphost::AppPaint: icon_paint(x, y); break;
        case apphost::AppClock: icon_clock(x, y); break;
        case apphost::AppCalculator: icon_calculator(x, y); break;
        case apphost::AppSysinfo: icon_sysinfo(x, y); break;
        case apphost::AppTerminal: icon_terminal(x, y); break;
        case apphost::AppBrowser: icon_browser(x, y); break;
        default: break;
    }
}

const apphost::AppId kDesktopApps[] = {
    apphost::AppComputer, apphost::AppNotepad,    apphost::AppPaint, apphost::AppClock,
    apphost::AppCalculator, apphost::AppSysinfo, apphost::AppTerminal,
    apphost::AppBrowser,
};
const char* const kDesktopLabels[] = {
    "My Computer", "Notepad", "Paintbrush", "Clock", "Calculator", "System Info",
    "Terminal", "Browser",
};
constexpr i32 kDesktopIconCount = 8;

i32 desktop_icon_y(i32 index) {
    return 10 + index * 66;
}

// Wallpaper is rendered once into a cache and blitted each frame.
u32 g_wallpaper[1280 * 1024];
bool g_wallpaper_ready = false;
i32 g_wallpaper_w = 0;
i32 g_wallpaper_h = 0;

void build_wallpaper() {
    g_wallpaper_w = screen_width();
    g_wallpaper_h = screen_height();
    fb::DrawTarget canvas{g_wallpaper, static_cast<u32>(g_wallpaper_w),
                          static_cast<u32>(g_wallpaper_h),
                          static_cast<u32>(g_wallpaper_w)};
    const i32 w = g_wallpaper_w;
    const i32 h = g_wallpaper_h;

    // Aero "Harmony" inspired wallpaper: deep blue base with a bright glow,
    // sweeping light ribbons and a green haze at the bottom.
    for (i32 y = 0; y < h; ++y) {
        u32 color;
        if (y < h * 55 / 100) {
            color = fb::blend(0x0A1B33, 0x2E6FA8,
                              static_cast<u32>(y * 255 / (h * 55 / 100)));
        } else {
            color = fb::blend(0x2E6FA8, 0x0C2A45,
                              static_cast<u32>((y - h * 55 / 100) * 255 /
                                               (h - h * 55 / 100)));
        }
        fb::rect(canvas, 0, y, w, 1, color);
    }

    // Bright radial glow behind the ribbons.
    const i32 gx = w * 62 / 100;
    const i32 gy = h * 38 / 100;
    const i32 max_radius = h * 46 / 100;
    for (i32 r = max_radius; r > 0; r -= 4) {
        const u32 alpha = static_cast<u32>((max_radius - r) * 150 / max_radius);
        const u32 tint = fb::blend(0x2A5F94, 0xBFE4FF, alpha);
        fb::rounded_rect(canvas, gx - r, gy - r, r * 2, r * 2, r, tint);
    }

    // Sweeping light ribbons (approximated with rotated bands of parabolas).
    for (i32 band = 0; band < 5; ++band) {
        const i32 base_y = h * (30 + band * 9) / 100;
        const u32 color = fb::blend(0x5AA8E8, 0xF2FAFF, static_cast<u32>(40 + band * 20));
        for (i32 x = 0; x < w; ++x) {
            const i32 dx = x - w / 2;
            const i32 curve = (dx * dx) / (w * 3 + 1);
            const i32 y = base_y + curve - band * 12;
            for (i32 t = 0; t < 3 + band; ++t) {
                if (y + t >= 0 && y + t < h) {
                    fb::rect(canvas, x, y + t, 1, 1, color);
                }
            }
        }
    }

    // Green haze near the bottom edge.
    for (i32 y = h * 78 / 100; y < h; ++y) {
        const u32 color = fb::blend(0x2E6FA8, 0x6FA84A,
                                    static_cast<u32>((y - h * 78 / 100) * 150 /
                                                     (h - h * 78 / 100)));
        for (i32 x = 0; x < w; ++x) {
            fb::rect(canvas, x, y, 1, 1, color);
        }
    }
    g_wallpaper_ready = true;
}

void draw_desktop_background() {
    if (!g_wallpaper_ready || g_wallpaper_w != screen_width() ||
        g_wallpaper_h != screen_height()) {
        build_wallpaper();
    }
    fb::DrawTarget source{g_wallpaper, static_cast<u32>(g_wallpaper_w),
                          static_cast<u32>(g_wallpaper_h),
                          static_cast<u32>(g_wallpaper_w)};
    fb::blit(g_scratch.target, source, 0, 0, 0, 0, g_wallpaper_w, g_wallpaper_h);

    for (i32 i = 0; i < kDesktopIconCount; ++i) {
        const i32 center_x = 46;
        draw_icon(center_x - 16, desktop_icon_y(i) + 2, kDesktopApps[i]);
        const char* label = kDesktopLabels[i];
        const u32 label_width = fb::text_width(label);
        const i32 lx = center_x - static_cast<i32>(label_width) / 2;
        // XP-style icon label: white text with a soft dark shadow.
        fb::text_transparent(g_scratch.target, lx + 1, desktop_icon_y(i) + 37, label,
                             0x203040);
        fb::text_transparent(g_scratch.target, lx, desktop_icon_y(i) + 36, label, kWhite);
    }
}

void draw_windows() {
    u32 order[kMaxWindows];
    u32 count = 0;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        if (g_windows[i].open && !g_windows[i].minimized) {
            order[count++] = i;
        }
    }
    // Insertion sort by z.
    for (u32 i = 1; i < count; ++i) {
        const u32 value = order[i];
        u32 j = i;
        while (j > 0 && g_windows[order[j - 1]].z > g_windows[value].z) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = value;
    }
    for (u32 i = 0; i < count; ++i) {
        draw_window(g_windows[order[i]], order[i]);
    }
}

void draw_circle(i32 cx, i32 cy, i32 radius, u32 color) {
    fb::rounded_rect(g_scratch.target, cx - radius, cy - radius, radius * 2,
                     radius * 2, radius, color);
}

void draw_cloud_mark(i32 cx, i32 cy, i32 scale, u32 color) {
    // Simple white cloud built from circles and a rounded base.
    draw_circle(cx - 4 * scale, cy + 1 * scale, 5 * scale, color);
    draw_circle(cx + 2 * scale, cy - 2 * scale, 6 * scale, color);
    draw_circle(cx + 7 * scale, cy + 1 * scale, 4 * scale, color);
    fb::rounded_rect(g_scratch.target, cx - 9 * scale, cy + 1 * scale, 18 * scale,
                     7 * scale, 3 * scale, color);
}

void draw_taskbar() {
    const i32 top = screen_height() - kTaskbarHeight;
    const i32 w = screen_width();
    // Aero glass superbar.
    fb::vgradient(g_scratch.target, 0, top, w, kTaskbarHeight, kTaskbarTop, kTaskbarBottom);
    fill_rect(0, top, w, 1, 0x6E92B4);
    fill_rect(0, top + 1, w, 1, 0x36506B);
    fill_rect(0, top + kTaskbarHeight - 1, w, 1, 0x0A1118);

    // Start orb.
    const i32 orb_x = 26;
    const i32 orb_y = top + kTaskbarHeight / 2;
    const bool orb_hot = pointer_inside(orb_x - 20, orb_y - 20, 40, 40);
    draw_circle(orb_x, orb_y, 20, orb_hot ? 0x8FC4F0 : 0x4F7FA8);
    draw_circle(orb_x, orb_y, 18, 0x123047);
    for (i32 r = 16; r > 0; --r) {
        const u32 color = fb::blend(0x1E5A8A, 0x0A2238,
                                    static_cast<u32>((16 - r) * 255 / 16));
        draw_circle(orb_x, orb_y, r, color);
    }
    draw_cloud_mark(orb_x, orb_y - 1, 1, 0xFFFFFF);

    // Running application buttons.
    i32 x = 54;
    const i32 button_w = 48;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        Window& win = g_windows[i];
        if (!win.open) {
            continue;
        }
        const bool hot = (g_active == i) && !win.minimized;
        fb::rounded_rect(g_scratch.target, x, top + 4, button_w, kTaskbarHeight - 8, 5,
                         hot ? 0x5A88BC : 0x2E4A66);
        fb::rounded_top_vgradient(g_scratch.target, x + 1, top + 5, button_w - 2,
                                  kTaskbarHeight - 12, 4,
                                  hot ? 0x9FC8EE : 0x53718F,
                                  hot ? 0x4E7FB4 : 0x22364A);
        // Small app colour tile + glyph.
        fb::rounded_rect(g_scratch.target, x + 6, top + 11, 18, 18, 4, 0xDFEBF7);
        fill_rect(x + 9, top + 14, 12, 3, hot ? 0x2A6BE0 : 0x4A6B8A);
        fill_rect(x + 9, top + 19, 12, 3, hot ? 0x2A6BE0 : 0x4A6B8A);
        fill_rect(x + 9, top + 24, 8, 2, hot ? 0x7A9AC0 : 0x8AA0B8);
        if (!win.minimized) {
            fill_rect(x + 6, top + kTaskbarHeight - 5, button_w - 12, 2,
                      hot ? 0x8FD0FF : 0x4A7FA8);
        }
        x += button_w + 4;
    }

    // Notification area: glass panel, tray icons and clock.
    const i32 nw = 150;
    fb::vgradient(g_scratch.target, w - nw, top + 1, nw, kTaskbarHeight - 2, kNotifyTop,
                  kNotifyBottom);
    fill_rect(w - nw, top + 1, 1, kTaskbarHeight - 2, 0x3A5670);
    // Speaker.
    fill_rect(w - nw + 12, top + 20, 5, 7, 0xC8DCF0);
    fb::line(g_scratch.target, w - nw + 17, top + 18, w - nw + 21, top + 14, 0xC8DCF0);
    fb::line(g_scratch.target, w - nw + 17, top + 29, w - nw + 21, top + 33, 0xC8DCF0);
    // Network.
    fill_rect(w - nw + 30, top + 17, 13, 9, 0xC8DCF0);
    fill_rect(w - nw + 32, top + 19, 9, 5, 0x1B2B3B);
    fill_rect(w - nw + 34, top + 27, 5, 2, 0xC8DCF0);
    // Clock.
    draw_text_transparent(w - nw + 52, top + 14, g_clock_text, 0xEAF3FB);
    draw_text_transparent(w - nw + 52, top + 26, "Breeze OS", 0x8FA8BF);
}

bool start_menu_rect(Rect* out) {
    const i32 body = kMenuRows * kMenuRowHeight;
    const i32 menu_h = kMenuHeader + body + kMenuFooter;
    out->x = 6;
    out->y = screen_height() - kTaskbarHeight - menu_h;
    out->w = kMenuWidth;
    out->h = menu_h;
    return g_start_menu;
}

void draw_start_menu() {
    if (!g_start_menu) {
        return;
    }
    Rect menu;
    start_menu_rect(&menu);
    // Aero glass panel: soft outer glow, rounded white body.
    fb::rounded_rect(g_scratch.target, menu.x - 3, menu.y - 3, menu.w + 6, menu.h + 6, 12,
                     0x4A6B8A);
    fb::rounded_rect(g_scratch.target, menu.x - 1, menu.y - 1, menu.w + 2, menu.h + 2, 10,
                     0x7FA6D0);
    fb::rounded_rect(g_scratch.target, menu.x, menu.y, menu.w, menu.h, 9, 0xFFFFFF);

    // Glass header with the user.
    fb::rounded_top_vgradient(g_scratch.target, menu.x + 2, menu.y + 1, menu.w - 4,
                              kMenuHeader, 9, 0xFDFEFF, 0xE1EDF9);
    draw_circle(menu.x + 30, menu.y + 31, 17, 0x2E6FA8);
    draw_circle(menu.x + 30, menu.y + 31, 15, 0xBFD9F0);
    draw_cloud_mark(menu.x + 30, menu.y + 30, 1, 0x1F4F7F);
    draw_text_transparent(menu.x + 56, menu.y + 16, "Breeze", 0x16273A);
    draw_text_transparent(menu.x + 56, menu.y + 34, "Breeze OS 7", 0x6E7B8A);
    fill_rect(menu.x + 2, menu.y + kMenuHeader, menu.w - 4, 1, 0xC3D3E4);

    // Left column: programs.
    const i32 left_x = menu.x + 6;
    const i32 left_w = kMenuLeftWidth - 8;
    const char* left_items[kMenuRows] = {"Notepad",  "Paintbrush", "Clock", "Calculator",
                                         "System Info", "Terminal", "Breeze Browser",
                                         "My Computer"};
    const i32 pointer_x = fb::pointer_x();
    const i32 pointer_y = fb::pointer_y();
    for (i32 i = 0; i < kMenuRows; ++i) {
        const i32 iy = menu.y + kMenuHeader + 4 + i * kMenuRowHeight;
        const bool hot = pointer_y >= iy && pointer_y < iy + kMenuRowHeight &&
                         pointer_x >= left_x && pointer_x < left_x + left_w;
        fb::rounded_rect(g_scratch.target, left_x, iy, left_w, kMenuRowHeight - 2, 4,
                         hot ? 0xDFEBF9 : 0xFFFFFF);
        fb::rounded_rect(g_scratch.target, left_x + 5, iy + 7, 16, 16, 4, 0xBFD9F0);
        fb::rounded_rect(g_scratch.target, left_x + 8, iy + 10, 10, 10, 3, 0x2E6FA8);
        draw_text_transparent(left_x + 28, iy + 6, left_items[i], 0x16273A);
    }

    // Right column: places.
    const i32 rx = menu.x + kMenuLeftWidth;
    const i32 rw = menu.w - kMenuLeftWidth - 6;
    fb::rounded_rect(g_scratch.target, rx, menu.y + kMenuHeader + 2, rw,
                     kMenuRows * kMenuRowHeight, 5, 0xEDF3FA);
    const char* right_items[4] = {"My Documents", "My Computer", "Control Panel",
                                  "Shut Down"};
    for (i32 i = 0; i < 4; ++i) {
        const i32 iy = menu.y + kMenuHeader + 8 + i * 24;
        const bool hot = pointer_y >= iy && pointer_y < iy + 24 && pointer_x >= rx &&
                         pointer_x < rx + rw;
        if (hot) {
            fb::rounded_rect(g_scratch.target, rx + 2, iy, rw - 4, 22, 3, 0xCFE2F5);
        }
        fb::rounded_rect(g_scratch.target, rx + 8, iy + 4, 13, 13, 3, 0x2E6FA8);
        draw_text_transparent(rx + 28, iy + 2, right_items[i], 0x1F3A5F);
    }

    // Footer: search box and power button.
    const i32 fy = menu.y + menu.h - kMenuFooter;
    fill_rect(menu.x + 2, fy, menu.w - 4, 1, 0xC3D3E4);
    fb::rounded_rect(g_scratch.target, menu.x + 8, fy + 10, menu.w - 120, 26, 4, 0xB6C6D6);
    fb::rounded_rect(g_scratch.target, menu.x + 9, fy + 11, menu.w - 122, 24, 3, 0xFFFFFF);
    draw_text_transparent(menu.x + 16, fy + 15, "Search programs and files", 0x9AA8B8);
    // Power button.
    const bool power_hot = pointer_y >= fy + 10 && pointer_y < fy + 36 &&
                           pointer_x >= menu.x + menu.w - 104 &&
                           pointer_x < menu.x + menu.w - 12;
    fb::rounded_rect(g_scratch.target, menu.x + menu.w - 104, fy + 10, 92, 26, 4,
                     power_hot ? 0xC75050 : 0x8C3030);
    fb::rounded_top_vgradient(g_scratch.target, menu.x + menu.w - 103, fy + 11, 90, 24, 3,
                              power_hot ? 0xE87474 : 0xC05050, 0x8C3030);
    draw_text_transparent(menu.x + menu.w - 96, fy + 15, "Shut down", 0xFFFFFF);
}

void render() {
    g_scratch.target = fb::back_buffer();
    draw_desktop_background();
    draw_windows();
    draw_taskbar();
    draw_start_menu();
    fb::pointer_draw(g_scratch.target.pixels, g_scratch.target.stride, g_scratch.target.width,
                     g_scratch.target.height);
    fb::present();
}

// --------------------------------------------------------------- clock -----
u8 cmos_read(u8 reg) {
    io::outb(0x70, reg);
    return io::inb(0x71);
}

u8 from_bcd(u8 value) {
    return static_cast<u8>((value & 0x0F) + ((value >> 4) * 10));
}

void update_clock() {
    static u8 last_minute = 0xFF;
    while (cmos_read(0x0A) & 0x80) {
    }
    u8 minute = cmos_read(0x02);
    u8 hour = cmos_read(0x04);
    const u8 reg_b = cmos_read(0x0B);
    if (!(reg_b & 0x04)) {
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
    if (minute == last_minute) {
        return;
    }
    last_minute = minute;
    const bool pm = hour >= 12;
    u32 h12 = pm ? static_cast<u32>(hour - 12) : hour;
    if (h12 == 0) {
        h12 = 12;
    }
    g_clock_text[0] = static_cast<char>('0' + h12 / 10);
    g_clock_text[1] = static_cast<char>('0' + h12 % 10);
    g_clock_text[2] = ':';
    g_clock_text[3] = static_cast<char>('0' + minute / 10);
    g_clock_text[4] = static_cast<char>('0' + minute % 10);
    g_clock_text[5] = ' ';
    g_clock_text[6] = pm ? 'P' : 'A';
    g_clock_text[7] = 'M';
    g_clock_text[8] = '\0';
}

// ------------------------------------------------------------- actions -----
void menu_action(i32 column, i32 index) {
    if (column == 0) {
        switch (index) {
            case 0: open_window(apphost::AppNotepad); break;
            case 1: open_window(apphost::AppPaint); break;
            case 2: open_window(apphost::AppClock); break;
            case 3: open_window(apphost::AppCalculator); break;
            case 4: open_window(apphost::AppSysinfo); break;
            case 5: open_window(apphost::AppTerminal); break;
            case 6: open_window(apphost::AppBrowser); break;
            case 7: open_window(apphost::AppComputer); break;
            default: break;
        }
        return;
    }
    switch (index) {
        case 0: open_window(apphost::AppComputer); break;
        case 1: open_window(apphost::AppComputer); break;
        case 2: open_window(apphost::AppSysinfo); break;
        case 3: g_running = false; break;
        default: break;
    }
}

void handle_left_down(i32 mx, i32 my) {
    // Start menu.
    Rect menu;
    if (g_start_menu) {
        start_menu_rect(&menu);
        if (menu.contains(mx, my)) {
            g_start_menu = false;
            serial::write("[gui] menu close\n");
            const i32 fy = menu.y + menu.h - kMenuFooter;
            if (my >= fy) {
                if (mx >= menu.x + menu.w - 104) {
                    g_running = false;  // Shut down
                }
                return;
            }
            const i32 content_y = menu.y + kMenuHeader + 4;
            if (my < content_y) {
                return;
            }
            if (mx < menu.x + kMenuLeftWidth) {
                i32 item = (my - content_y) / kMenuRowHeight;
                if (item < 0) {
                    item = 0;
                }
                if (item > kMenuRows - 1) {
                    item = kMenuRows - 1;
                }
                menu_action(0, item);
            } else {
                i32 item = (my - (menu.y + kMenuHeader + 4)) / 24;
                if (item < 0) {
                    item = 0;
                }
                if (item > 3) {
                    item = 3;
                }
                menu_action(1, item);
            }
            return;
        }
        g_start_menu = false;
        serial::write("[gui] menu close\n");
    }

    // Taskbar.
    if (my >= screen_height() - kTaskbarHeight) {
        const i32 orb_x = 26;
        const i32 orb_y = screen_height() - kTaskbarHeight / 2;
        const i32 dx = mx - orb_x;
        const i32 dy = my - orb_y;
        if (dx * dx + dy * dy <= 20 * 20) {
            g_start_menu = !g_start_menu;
            serial::write(g_start_menu ? "[gui] menu open\n" : "[gui] menu close\n");
            return;
        }
        i32 x = 54;
        for (u32 i = 0; i < kMaxWindows; ++i) {
            Window& win = g_windows[i];
            if (!win.open) {
                continue;
            }
            if (mx >= x && mx < x + 48) {
                activate(i);
                return;
            }
            x += 52;
        }
        return;
    }

    // Topmost window hit test.
    i32 best = -1;
    u32 best_z = 0;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        const Window& win = g_windows[i];
        if (!win.open || win.minimized) {
            continue;
        }
        if (window_rect(win).contains(mx, my) && (best < 0 || win.z > best_z)) {
            best = static_cast<i32>(i);
            best_z = win.z;
        }
    }
    if (best >= 0) {
        Window& win = g_windows[best];
        activate(static_cast<u32>(best));
        if (close_rect(win).contains(mx, my)) {
            serial::write("[gui] close ");
            serial::write(apphost::title(win.app));
            serial::write("\n");
            win.open = false;
            refresh_active();
            return;
        }
        if (minimize_rect(win).contains(mx, my)) {
            serial::write("[gui] minimize ");
            serial::write(apphost::title(win.app));
            serial::write("\n");
            win.minimized = true;
            refresh_active();
            return;
        }
        if (maximize_rect(win).contains(mx, my)) {
            if (win.maximized) {
                win.x = win.restore_x;
                win.y = win.restore_y;
                win.w = win.restore_w;
                win.h = win.restore_h;
                win.maximized = false;
                serial::write("[gui] restore ");
            } else {
                win.restore_x = win.x;
                win.restore_y = win.y;
                win.restore_w = win.w;
                win.restore_h = win.h;
                win.x = 0;
                win.y = 0;
                win.w = screen_width();
                win.h = work_height();
                win.maximized = true;
                serial::write("[gui] maximize ");
            }
            serial::write(apphost::title(win.app));
            serial::write("\n");
            return;
        }
        if (my < win.y + kTitleHeight && title_rect(win).contains(mx, my)) {
            g_drag_index = static_cast<u32>(best);
            g_drag_dx = mx - win.x;
            g_drag_dy = my - win.y;
            return;
        }
        const Rect client = client_rect(win);
        if (client.contains(mx, my)) {
            apphost::Window app_window;
            app_window.target = g_scratch.target;
            app_window.x = client.x;
            app_window.y = client.y;
            app_window.width = client.w;
            app_window.height = client.h;
            app_window.app = win.app;
            app_window.state = &win.state;
            apphost::click(app_window, mx - client.x, my - client.y, mouse::kButtonLeft, true);
        }
        return;
    }

    // Desktop icons.
    for (i32 i = 0; i < kDesktopIconCount; ++i) {
        const i32 iy = desktop_icon_y(i);
        if (mx >= 6 && mx < 6 + 88 && my >= iy && my < iy + 56) {
            open_window(kDesktopApps[i]);
            return;
        }
    }
    g_active = 0xFFFFFFFF;
}

void handle_mouse() {
    i32 mx = 0;
    i32 my = 0;
    u8 buttons = 0;
    bool down = false;
    while (mouse::poll(&mx, &my, &buttons, &down)) {
        g_dirty = true;
        if (buttons & mouse::kButtonLeft) {
            // Press engages the widget under the pointer.
            handle_left_down(mx, my);
        }
    }
    if ((mouse::held() & mouse::kButtonLeft) && g_active < kMaxWindows) {
        Window& active_win = g_windows[g_active];
        if (active_win.open && !active_win.minimized && active_win.app == apphost::AppPaint) {
            const Rect client = client_rect(active_win);
            const i32 px = fb::pointer_x();
            const i32 py = fb::pointer_y();
            if (client.contains(px, py)) {
                apphost::Window app_window;
                app_window.target = g_scratch.target;
                app_window.x = client.x;
                app_window.y = client.y;
                app_window.width = client.w;
                app_window.height = client.h;
                app_window.app = active_win.app;
                app_window.state = &active_win.state;
                apphost::click(app_window, px - client.x, py - client.y,
                               mouse::kButtonLeft, true);
            }
        }
    }
    if (mouse::was_released(mouse::kButtonLeft)) {
        g_drag_index = 0xFFFFFFFF;
    }
    if (g_drag_index < kMaxWindows && g_windows[g_drag_index].open) {
        // While the button is held the window follows the pointer.
        Window& win = g_windows[g_drag_index];
        win.x = fb::pointer_x() - g_drag_dx;
        win.y = fb::pointer_y() - g_drag_dy;
        if (win.x < 0) { win.x = 0; }
        if (win.y < 0) { win.y = 0; }
        if (win.x + win.w > screen_width()) { win.x = screen_width() - win.w; }
        if (win.y + win.h > work_height()) { win.y = work_height() - win.h; }
    }
}
void handle_keyboard() {
    while (keyboard::has_input()) {
        const u16 key = keyboard::read_key();
        g_dirty = true;
        if (key == keyboard::KeyEscape) {
            if (g_start_menu) {
                g_start_menu = false;
                serial::write("[gui] menu close\n");
                continue;
            }
            g_running = false;
            continue;
        }
        if (key == keyboard::KeyF1) {
            open_window(apphost::AppNotepad);
            continue;
        }
        if (key == keyboard::KeyF2) {
            open_window(apphost::AppPaint);
            continue;
        }
        if (key == keyboard::KeyF3) {
            open_window(apphost::AppClock);
            continue;
        }
        if (key == keyboard::KeyF4) {
            open_window(apphost::AppCalculator);
            continue;
        }
        if (key == keyboard::KeyF5) {
            open_window(apphost::AppSysinfo);
            continue;
        }
        if (key == keyboard::KeyF6) {
            open_window(apphost::AppTerminal);
            continue;
        }
        if (key == keyboard::KeyF7) {
            open_window(apphost::AppBrowser);
            continue;
        }
        if (key == keyboard::KeyF10) {
            g_start_menu = !g_start_menu;
            serial::write(g_start_menu ? "[gui] menu open\n" : "[gui] menu close\n");
            continue;
        }
        Window* active = window_at(g_active);
        if (!active) {
            continue;
        }
        if (active->app == apphost::AppBrowser) {
            // Address-bar editing: printable keys append, backspace deletes and
            // Enter navigates to the typed page.
            apphost::AppState& browser_state = active->state;
            if (key == '\n') {
                browser::State* state =
                    reinterpret_cast<browser::State*>(browser_state.data);
                browser::navigate(*state, browser_state.text);
                browser_state.text[0] = '\0';
                browser_state.text_length = 0;
            } else if (key == '\b') {
                if (browser_state.text_length > 0) {
                    browser_state.text[--browser_state.text_length] = '\0';
                }
            } else if (key >= 32 && key < 127) {
                if (browser_state.text_length + 1 < sizeof(browser_state.text)) {
                    browser_state.text[browser_state.text_length++] =
                        static_cast<char>(key);
                    browser_state.text[browser_state.text_length] = '\0';
                }
            }
            continue;
        }
        if (active->app == apphost::AppNotepad || active->app == apphost::AppTerminal) {
            apphost::AppState& state = active->state;
            if (key == '\n' || key == '\b' || (key >= 32 && key < 127)) {
                if (key == '\b') {
                    if (state.text_length > 0) {
                        --state.text_length;
                    }
                } else if (state.text_length + 1 < sizeof(state.text)) {
                    state.text[state.text_length++] = static_cast<char>(key);
                }
                state.text[state.text_length] = '\0';
            }
        }
    }
}

}  // namespace

bool available() {
    if (!fb::available()) {
        return false;
    }
    return fb::width() <= kBackMaxWidth && fb::height() <= kBackMaxHeight;
}

void debug_dump() {
    console::printf("[dbg] windows:\n");
    for (u32 i = 0; i < kMaxWindows; ++i) {
        Window& w = g_windows[i];
        console::printf("  %u open=%d min=%d app=%u z=%u at %d,%d %dx%d\n", i,
                        w.open ? 1 : 0, w.minimized ? 1 : 0, static_cast<u32>(w.app), w.z,
                        w.x, w.y, w.w, w.h);
    }
    console::printf("[dbg] active=%d start=%d ptr=%d,%d\n", static_cast<int>(g_active),
                    g_start_menu ? 1 : 0, fb::pointer_x(), fb::pointer_y());
}

bool run() {
    if (!available()) {
        return false;
    }
    if (!fb::acquire_compositor()) {
        return false;
    }
    g_running = true;
    g_z_counter = 0;
    g_active = 0xFFFFFFFF;
    g_start_menu = false;
    g_drag_index = 0xFFFFFFFF;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        g_windows[i].open = false;
        g_windows[i].minimized = false;
        g_windows[i].z = 0;
    }

    open_window(apphost::AppSysinfo);
    open_window(apphost::AppCalculator);
    open_window(apphost::AppClock);
    // Give the three boot windows distinct positions (new windows always open
    // at a deterministic spot so screenshots and tests stay reproducible).
    {
        Window& info = g_windows[0];
        info.x = 40;
        info.y = 40;
        Window& calc = g_windows[1];
        calc.x = 330;
        calc.y = 96;
        Window& clock = g_windows[2];
        clock.x = 566;
        clock.y = 40;
    }
    update_clock();
    gui_log("start");
    render();

    u32 last_tick = 0;
    u32 last_render = 0;
    u32 last_second = 0;
    i32 last_pointer_x = -1;
    i32 last_pointer_y = -1;
    while (g_running) {
        handle_mouse();
        handle_keyboard();
        if (timer::ticks() != last_tick) {
            last_tick = timer::ticks();
            update_clock();
            const u32 second = timer::ticks() / 100;
            if (second != last_second) {
                last_second = second;
                g_dirty = true;  // clock hands need a repaint
            }
        }
        const bool pointer_moved = (fb::pointer_x() != last_pointer_x) ||
                                   (fb::pointer_y() != last_pointer_y);
        if (g_dirty || pointer_moved) {
            // Cap repaint rate so the software compositor stays responsive.
            if (timer::ticks() - last_render >= 2) {
                render();
                last_render = timer::ticks();
                last_pointer_x = fb::pointer_x();
                last_pointer_y = fb::pointer_y();
                g_dirty = false;
            }
        }
    }
    fb::set_compositor(false);
    gui_log("exit");
    return true;
}

}  // namespace desktop

