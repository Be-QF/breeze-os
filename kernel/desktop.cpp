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

// ---------------------------------------------------------------- themes ---
enum class ThemeId : u32 { Win7 = 0, Win10 = 1, Win11 = 2 };

enum class CaptionStyle : u32 { Glass = 0, Flat = 1 };
enum class TaskbarStyle : u32 { Orb = 0, Win10 = 1, Win11 = 2 };
enum class MenuStyle : u32 { Win7 = 0, Win10 = 1, Win11 = 2 };
enum class WallpaperStyle : u32 { Aero = 0, Win10 = 1, Win11 = 2 };

struct Theme {
    const char* name;
    ThemeId id;
    CaptionStyle caption;
    TaskbarStyle taskbar;
    MenuStyle menu;
    WallpaperStyle wallpaper;
    i32 corner_radius;
    u32 face;
    u32 title_text;
    u32 title_text_inactive;
    u32 border_active;
    u32 border_inactive;
    u32 title_top;
    u32 title_bottom;
    u32 title_top_inactive;
    u32 title_bottom_inactive;
    u32 taskbar_top;
    u32 taskbar_bottom;
    u32 button_active;
    u32 button_idle;
    u32 accent;
    u32 menu_panel;
    u32 menu_left;
    u32 menu_right;
    u32 menu_header_top;
    u32 menu_header_bottom;
    u32 menu_text;
};

const Theme kThemes[3] = {
    {"win7", ThemeId::Win7, CaptionStyle::Glass, TaskbarStyle::Orb, MenuStyle::Win7,
     WallpaperStyle::Aero, 9, 0xF2F5F9, 0x16273A, 0x6E7B8A, 0x7FA6D0, 0xC3CDD8,
     0xFFFFFF, 0xC9DDF3, 0xFAFCFE, 0xDFE6EE, 0x2B3B4D, 0x101B26, 0x5A88BC, 0x2E4A66,
     0x3A93FF, 0xFFFFFF, 0xFFFFFF, 0xEDF3FA, 0xFDFEFF, 0xE1EDF9, 0x16273A},
    {"win10", ThemeId::Win10, CaptionStyle::Flat, TaskbarStyle::Win10, MenuStyle::Win10,
     WallpaperStyle::Win10, 2, 0xFFFFFF, 0x000000, 0x808080, 0xCCCCCC, 0xD0D0D0,
     0xFFFFFF, 0xFFFFFF, 0xF6F6F6, 0xF6F6F6, 0x1F1F1F, 0x1F1F1F, 0x2D5E8C, 0x333333,
     0x0078D7, 0x2B2B2B, 0x2B2B2B, 0x333333, 0x2B2B2B, 0x2B2B2B, 0xFFFFFF},
    {"win11", ThemeId::Win11, CaptionStyle::Glass, TaskbarStyle::Win11, MenuStyle::Win11,
     WallpaperStyle::Win11, 8, 0xF3F3F3, 0x1B1B1B, 0x808080, 0xE5E5E5, 0xE0E0E0,
     0xFBFBFB, 0xEFEFEF, 0xF7F7F7, 0xEDEDED, 0x202020, 0x202020, 0x2E5F8A, 0x2A2A2A,
     0x0067C0, 0xF3F3F3, 0xF3F3F3, 0xEBEBEB, 0xF3F3F3, 0xF3F3F3, 0x1B1B1B},
};

Theme g_theme = kThemes[2];
bool g_theme_dirty = false;

void apply_theme(ThemeId id) {
    g_theme = kThemes[static_cast<u32>(id)];
    g_theme_dirty = true;  // repaint the cached wallpaper
}

// ---------------------------------------------------------------- palette --
constexpr u32 kWhite = 0xFFFFFF;
[[maybe_unused]] constexpr u32 kBlack = 0x000000;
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
constexpr i32 kMenuRows = 9;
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
    char title[40] = {0};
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

[[maybe_unused]] void bevel_raised(i32 x, i32 y, i32 w, i32 h) {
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
    win.title[0] = '\0';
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
        case apphost::AppWin32:
            width = 470;
            height = 260;
            break;
        case apphost::AppFiles:
            width = 540;
            height = 380;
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

void draw_caption_button_glass(i32 x, i32 y, i32 w, i32 h, bool hot) {
    fb::rounded_rect(g_scratch.target, x, y, w, h, 4, hot ? 0x8DB4DC : 0xB9C8D8);
    fb::rounded_top_vgradient(g_scratch.target, x + 1, y + 1, w - 2, h - 2, 3,
                              hot ? 0xFFFFFF : 0xF4F8FD, hot ? 0xDCEAF9 : 0xD5E0EC);
}

void draw_flat_caption_button(i32 x, i32 y, i32 w, i32 h, bool close_hover) {
    const bool hot = pointer_inside(x, y, w, h);
    if (close_hover) {
        fill_rect(x, y, w, h, hot ? 0xE81123 : 0xFFFFFF);
    } else {
        fill_rect(x, y, w, h, hot ? 0xE5E5E5 : 0xFFFFFF);
    }
}

void draw_min_glyph(i32 x, i32 y, i32 w, u32 color) {
    fill_rect(x + w / 2 - 5, y + 10, 10, 1, color);
}

void draw_max_glyph(i32 x, i32 y, i32 w, u32 color) {
    frame_rect(x + w / 2 - 5, y + 6, 10, 8, color);
    fill_rect(x + w / 2 - 4, y + 6, 8, 1, color);
}

void draw_close_glyph(i32 x, i32 y, i32 w, u32 color) {
    const i32 cx = x + w / 2;
    const i32 cy = y + 10;
    fb::line(g_scratch.target, cx - 4, cy - 4, cx + 4, cy + 4, color);
    fb::line(g_scratch.target, cx + 4, cy - 4, cx - 4, cy + 4, color);
}

void draw_window_buttons(const Window& win) {
    const i32 by = win.y + 3;
    const i32 bh = kTitleHeight - 6;
    if (g_theme.caption == CaptionStyle::Flat) {
        const bool close_hot = pointer_inside(win.x + win.w - 46, by, 46, bh);
        draw_flat_caption_button(win.x + win.w - 138, by, 46, bh, false);
        draw_min_glyph(win.x + win.w - 138, by, 46, 0x303030);
        draw_flat_caption_button(win.x + win.w - 92, by, 46, bh, false);
        draw_max_glyph(win.x + win.w - 92, by, 46, 0x303030);
        draw_flat_caption_button(win.x + win.w - 46, by, 46, bh, true);
        draw_close_glyph(win.x + win.w - 46, by, 46, close_hot ? 0xFFFFFF : 0x303030);
        return;
    }
    draw_caption_button_glass(win.x + win.w - 86, by, 26, bh, false);
    draw_min_glyph(win.x + win.w - 86, by, 26, 0x30455C);
    draw_caption_button_glass(win.x + win.w - 58, by, 26, bh, false);
    draw_max_glyph(win.x + win.w - 58, by, 26, 0x30455C);
    if (pointer_inside(win.x + win.w - 30, by, 26, bh)) {
        fb::rounded_rect(g_scratch.target, win.x + win.w - 30, by, 26, bh, 4, 0xC75050);
        fb::rounded_top_vgradient(g_scratch.target, win.x + win.w - 29, by + 1, 24,
                                  bh - 2, 3, 0xE87474, 0xC75050);
    } else {
        fb::rounded_rect(g_scratch.target, win.x + win.w - 30, by, 26, bh, 4, 0xB86A6A);
        fb::rounded_top_vgradient(g_scratch.target, win.x + win.w - 29, by + 1, 24,
                                  bh - 2, 3, 0xD98A8A, 0xB86A6A);
    }
    draw_close_glyph(win.x + win.w - 30, by, 26, 0xFFFFFF);
}

const char* window_title(const Window& win) {
    return win.title[0] ? win.title : apphost::title(win.app);
}

void draw_window(Window& win, u32 index) {
    const bool active = (g_active == index);
    const u32 border = active ? g_theme.border_active : g_theme.border_inactive;
    const i32 radius = g_theme.corner_radius;

    if (g_theme.caption == CaptionStyle::Flat) {
        // Flat Windows 10 / 11 chrome: thin border, solid caption, square body.
        fb::rounded_rect(g_scratch.target, win.x + 3, win.y + 4, win.w, win.h, 4, 0x707070);
        fill_rect(win.x - 1, win.y - 1, win.w + 2, win.h + 2, border);
        fill_rect(win.x, win.y, win.w, win.h, g_theme.face);
        fill_rect(win.x, win.y, win.w, kTitleHeight,
                  active ? g_theme.title_top : g_theme.title_top_inactive);
        draw_text_transparent(win.x + 8, win.y + 6, window_title(win),
                              active ? g_theme.title_text : g_theme.title_text_inactive);
        draw_window_buttons(win);
        const Rect client = client_rect(win);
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
        return;
    }

    // Rounded glass chrome (Windows 7 / 11).
    fb::rounded_rect(g_scratch.target, win.x + 5, win.y + 6, win.w, win.h, radius + 3,
                     0x50606E);
    fb::rounded_rect(g_scratch.target, win.x - 2, win.y - 2, win.w + 4, win.h + 4,
                     radius + 2, border);
    fb::rounded_rect(g_scratch.target, win.x, win.y, win.w, win.h, radius, g_theme.face);
    fb::rounded_top_vgradient(g_scratch.target, win.x + 1, win.y + 1, win.w - 2,
                              kTitleHeight, radius - 1,
                              active ? g_theme.title_top : g_theme.title_top_inactive,
                              active ? g_theme.title_bottom : g_theme.title_bottom_inactive);
    fill_rect(win.x + 2, win.y + kTitleHeight, win.w - 4, 1,
              active ? 0x9FC0E2 : 0xD8E0E8);
    draw_text_transparent(win.x + 10, win.y + 6, window_title(win),
                          active ? g_theme.title_text : g_theme.title_text_inactive);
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

void icon_shadow(i32 x, i32 y, i32 w) {
    fill_rect(x + 2, y + 31, w - 4, 2, 0x203040);
}

void icon_computer(i32 x, i32 y) {
    // Monitor with a blue desktop and a stand.
    fb::rounded_rect(g_scratch.target, x + 1, y + 2, 31, 23, 3, 0xE9EEF5);
    fb::rounded_rect(g_scratch.target, x + 2, y + 3, 29, 21, 3, 0x4A5A6A);
    fb::rounded_top_vgradient(g_scratch.target, x + 4, y + 5, 25, 17, 2, 0x5AA8E8,
                              0x1B4A80);
    fill_rect(x + 6, y + 7, 21, 1, 0x9FD0F5);
    fill_rect(x + 13, y + 25, 7, 3, 0xC8D2DC);
    fb::rounded_rect(g_scratch.target, x + 8, y + 28, 17, 3, 2, 0xC8D2DC);
    icon_shadow(x, y, 32);
}

void icon_notepad(i32 x, i32 y) {
    // White page with blue rules and a red margin.
    fb::rounded_rect(g_scratch.target, x + 5, y + 1, 23, 30, 2, 0xE0E6EE);
    fill_rect(x + 6, y + 2, 21, 28, 0xFFFFFF);
    fill_rect(x + 9, y + 2, 2, 28, 0xE8A0A0);
    for (i32 line = 0; line < 6; ++line) {
        fill_rect(x + 12, y + 6 + line * 4, 13, 1, 0x8FB4DE);
    }
    fb::rounded_rect(g_scratch.target, x + 17, y + 22, 12, 4, 2, 0xE8B84A);
    fb::rounded_rect(g_scratch.target, x + 26, y + 21, 4, 3, 1, 0x6B5A3A);
    icon_shadow(x, y, 32);
}

void icon_paint(i32 x, i32 y) {
    // Painter's palette with colour dots and a brush.
    fb::rounded_rect(g_scratch.target, x + 3, y + 6, 26, 21, 10, 0xE8DFC8);
    fb::rounded_rect(g_scratch.target, x + 4, y + 7, 24, 19, 9, 0xF5EDD8);
    fill_rect(x + 20, y + 20, 4, 5, 0xE8DFC8);
    const u32 dots[5] = {0xE85B4A, 0x2A6BE0, 0x7ED32B, 0xF5D800, 0x9B59D0};
    for (i32 i = 0; i < 5; ++i) {
        const i32 dx = 8 + (i % 3) * 7;
        const i32 dy = 10 + (i / 3) * 7;
        fb::rounded_rect(g_scratch.target, x + dx, y + dy, 5, 5, 3, dots[i]);
    }
    fb::line(g_scratch.target, x + 20, y + 4, x + 27, y + 12, 0x8A6A3A);
    fb::line(g_scratch.target, x + 21, y + 3, x + 28, y + 11, 0xC8A870);
    icon_shadow(x, y, 32);
}

void icon_clock(i32 x, i32 y) {
    fb::rounded_rect(g_scratch.target, x + 4, y + 2, 25, 25, 13, 0xB8C8D8);
    fb::rounded_rect(g_scratch.target, x + 5, y + 3, 23, 23, 12, 0xFFFFFF);
    fb::rounded_rect(g_scratch.target, x + 15, y + 11, 2, 9, 1, 0x203040);
    fb::rounded_rect(g_scratch.target, x + 15, y + 14, 7, 2, 1, 0x203040);
    fb::rounded_rect(g_scratch.target, x + 15, y + 12, 3, 7, 1, 0xE85B4A);
    fill_rect(x + 16, y + 14, 2, 2, 0x203040);
    fill_rect(x + 10, y + 27, 12, 2, 0xB8C8D8);
    icon_shadow(x, y, 32);
}

void icon_calculator(i32 x, i32 y) {
    fb::rounded_rect(g_scratch.target, x + 5, y + 1, 23, 30, 3, 0xB8C4D2);
    fb::rounded_rect(g_scratch.target, x + 6, y + 2, 21, 28, 2, 0xE8EEF6);
    fill_rect(x + 8, y + 4, 17, 6, 0x2A3A4A);
    fill_rect(x + 9, y + 5, 12, 4, 0x8FD0A8);
    for (i32 row = 0; row < 3; ++row) {
        for (i32 col = 0; col < 4; ++col) {
            fb::rounded_rect(g_scratch.target, x + 8 + col * 5, y + 13 + row * 5, 4, 4, 2,
                             0x8FA0B4);
        }
    }
    fb::rounded_rect(g_scratch.target, x + 8, y + 28, 17, 2, 1, 0x8FA0B4);
    icon_shadow(x, y, 32);
}

void icon_sysinfo(i32 x, i32 y) {
    fb::rounded_rect(g_scratch.target, x + 3, y + 4, 26, 24, 3, 0x2E5F8A);
    fb::rounded_top_vgradient(g_scratch.target, x + 4, y + 5, 24, 22, 2, 0x3F86C8,
                              0x1B3A5C);
    fb::rounded_rect(g_scratch.target, x + 15, y + 9, 3, 11, 1, 0xFFFFFF);
    fill_rect(x + 15, y + 22, 3, 3, 0xFFFFFF);
    fill_rect(x + 8, y + 28, 17, 3, 0x2E5F8A);
    icon_shadow(x, y, 32);
}

void icon_terminal(i32 x, i32 y) {
    fb::rounded_rect(g_scratch.target, x + 2, y + 4, 29, 24, 3, 0x303A44);
    fill_rect(x + 3, y + 5, 27, 22, 0x0C141C);
    fill_rect(x + 3, y + 5, 27, 4, 0x303A44);
    fill_rect(x + 6, y + 7, 2, 2, 0xE85B4A);
    fill_rect(x + 10, y + 7, 2, 2, 0xF5D800);
    fill_rect(x + 14, y + 7, 2, 2, 0x7ED32B);
    // ">_" prompt.
    fb::line(g_scratch.target, x + 7, y + 13, x + 11, y + 17, 0x7ED32B);
    fb::line(g_scratch.target, x + 11, y + 17, x + 7, y + 21, 0x7ED32B);
    fill_rect(x + 14, y + 21, 7, 2, 0x7ED32B);
    icon_shadow(x, y, 32);
}

void icon_browser(i32 x, i32 y) {
    fb::rounded_rect(g_scratch.target, x + 3, y + 1, 27, 27, 14, 0xB8C8D8);
    fb::rounded_rect(g_scratch.target, x + 4, y + 2, 25, 25, 13, 0x1B4A80);
    fb::rounded_rect(g_scratch.target, x + 5, y + 3, 23, 23, 12, 0x3F86C8);
    for (i32 i = 0; i < 3; ++i) {
        fill_rect(x + 5, y + 9 + i * 5, 23, 1, 0xCFE6FA);
    }
    fb::rounded_rect(g_scratch.target, x + 13, y + 3, 6, 23, 3, 0xCFE6FA);
    fb::rounded_rect(g_scratch.target, x + 6, y + 4, 9, 8, 4, 0xEAF4FF);
    fill_rect(x + 8, y + 30, 16, 2, 0xB8C8D8);
    icon_shadow(x, y, 32);
}

[[maybe_unused]] void icon_files(i32 x, i32 y) {
    // Folder with a document peeking out.
    fill_rect(x + 3, y + 6, 27, 20, 0xE8B84A);
    fill_rect(x + 3, y + 6, 12, 4, 0xF5D67A);
    fill_rect(x + 5, y + 9, 23, 15, 0xF5CE6A);
    fill_rect(x + 9, y + 3, 12, 8, 0xFFFFFF);
    frame_rect(x + 9, y + 3, 12, 8, 0xC8D2DC);
    fill_rect(x + 12, y + 8, 15, 2, 0xE8B84A);
    icon_shadow(x, y, 32);
}

[[maybe_unused]] void icon_settings(i32 x, i32 y) {
    // Gear wheel built from a ring and eight teeth.
    fb::rounded_rect(g_scratch.target, x + 9, y + 3, 14, 26, 7, 0x8FA0B4);
    fb::rounded_rect(g_scratch.target, x + 3, y + 9, 26, 14, 7, 0x8FA0B4);
    fb::rounded_rect(g_scratch.target, x + 11, y + 5, 10, 22, 5, 0xDCE6F2);
    fb::rounded_rect(g_scratch.target, x + 5, y + 11, 22, 10, 5, 0xDCE6F2);
    fb::rounded_rect(g_scratch.target, x + 12, y + 12, 8, 8, 4, 0x3A5A7A);
    icon_shadow(x, y, 32);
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
        case apphost::AppFiles: icon_files(x, y); break;
        default: break;
    }
}

const apphost::AppId kDesktopApps[] = {
    apphost::AppComputer, apphost::AppNotepad,    apphost::AppPaint, apphost::AppClock,
    apphost::AppCalculator, apphost::AppSysinfo, apphost::AppTerminal,
    apphost::AppBrowser,    apphost::AppFiles,
};
const char* const kDesktopLabels[] = {
    "My Computer", "Notepad", "Paintbrush", "Clock", "Calculator", "System Info",
    "Terminal", "Browser", "Files",
};
constexpr i32 kDesktopIconCount = 9;

i32 desktop_icon_y(i32 index) {
    return 6 + index * 54;
}

// Wallpaper is rendered once into a cache and blitted each frame.
u32 g_wallpaper[1280 * 1024];
bool g_wallpaper_ready = false;
i32 g_wallpaper_w = 0;
i32 g_wallpaper_h = 0;

void build_wallpaper_win10() {
    const i32 w = screen_width();
    const i32 h = screen_height();
    g_wallpaper_w = w;
    g_wallpaper_h = h;
    fb::DrawTarget canvas{g_wallpaper, static_cast<u32>(w), static_cast<u32>(h),
                          static_cast<u32>(w)};
    // Dark blue gradient with light rays from the lower centre.
    for (i32 y = 0; y < h; ++y) {
        const u32 color = fb::blend(0x081426, 0x1C4A78, static_cast<u32>(y * 255 / h));
        fb::rect(canvas, 0, y, w, 1, color);
    }
    const i32 fx = w / 2;
    const i32 fy = h - 10;
    for (i32 i = -14; i <= 14; ++i) {
        const i32 dx = i * 26;
        const u32 alpha = static_cast<u32>(90 - (i < 0 ? -i : i) * 5);
        const u32 color = fb::blend(0x1C4A78, 0xBFE0FF, alpha);
        for (i32 t = 0; t < h; ++t) {
            const i32 x = fx + dx * t / h;
            const i32 y = fy - t;
            if (x >= 0 && x < w && y >= 0 && y < h) {
                fb::rect(canvas, x, y, 2, 1, color);
            }
        }
    }
    for (i32 r = 160; r > 0; r -= 6) {
        const u32 alpha = static_cast<u32>((160 - r) * 140 / 160);
        fb::rounded_rect(canvas, fx - r, fy - r / 2, r * 2, r, r / 2,
                         fb::blend(0x123B5E, 0xDCF0FF, alpha));
    }
    g_wallpaper_ready = true;
}

void build_wallpaper_win11() {
    const i32 w = screen_width();
    const i32 h = screen_height();
    g_wallpaper_w = w;
    g_wallpaper_h = h;
    fb::DrawTarget canvas{g_wallpaper, static_cast<u32>(w), static_cast<u32>(h),
                          static_cast<u32>(w)};
    for (i32 y = 0; y < h; ++y) {
        const u32 color = fb::blend(0x14305C, 0x7FB7E8, static_cast<u32>(y * 255 / h));
        fb::rect(canvas, 0, y, w, 1, color);
    }
    // Bloom: overlapping soft petals.
    const i32 cx = w / 2;
    const i32 cy = h / 2;
    const i32 kPetalX[6] = {0, 866, 866, 0, -866, -866};
    const i32 kPetalY[6] = {1000, 500, -500, -1000, -500, 500};
    for (i32 petal = 0; petal < 6; ++petal) {
        const i32 dx = kPetalX[petal] * (h / 5) / 1000;
        const i32 dy = kPetalY[petal] * (h / 5) / 1000;
        for (i32 k = 40; k > 0; k -= 3) {
            const u32 color = fb::blend(0x2E6FA8, 0xE8F4FF,
                                        static_cast<u32>((40 - k) * 130 / 40));
            fb::rounded_rect(canvas, cx + dx - k * 3, cy + dy - k * 2, k * 6, k * 4, k * 2,
                             color);
        }
    }
    fb::rounded_rect(canvas, cx - 90, cy - 60, 180, 120, 60, 0xEAF4FF);
    g_wallpaper_ready = true;
}

void build_wallpaper() {
    if (g_theme.wallpaper == WallpaperStyle::Win10) {
        build_wallpaper_win10();
        return;
    }
    if (g_theme.wallpaper == WallpaperStyle::Win11) {
        build_wallpaper_win11();
        return;
    }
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
    if (g_theme_dirty) {
        g_wallpaper_ready = false;
        g_theme_dirty = false;
    }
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

    if (g_theme.taskbar == TaskbarStyle::Win10 || g_theme.taskbar == TaskbarStyle::Win11) {
        // Flat dark superbar shared by Windows 10 and 11.
        fill_rect(0, top, w, kTaskbarHeight, g_theme.taskbar_top);
        fill_rect(0, top, w, 1, 0x3A3A3A);
        const bool win11 = g_theme.taskbar == TaskbarStyle::Win11;
        i32 x = win11 ? 0 : 4;
        if (win11) {
            i32 count = 1;
            for (u32 i = 0; i < kMaxWindows; ++i) {
                if (g_windows[i].open) {
                    ++count;
                }
            }
            x = (w - count * 48) / 2;
        }
        // Start.
        const bool start_hot = pointer_inside(x, top + 4, 44, kTaskbarHeight - 8);
        if (start_hot) {
            fb::rounded_rect(g_scratch.target, x, top + 4, 44, kTaskbarHeight - 8, 4,
                             win11 ? 0x333333 : 0x2F2F2F);
        }
        draw_cloud_mark(x + 14, top + kTaskbarHeight / 2 - 1, 1, 0xEAF4FF);
        x += 48;
        for (u32 i = 0; i < kMaxWindows; ++i) {
            Window& win = g_windows[i];
            if (!win.open) {
                continue;
            }
            const bool active_window = (g_active == i) && !win.minimized;
            if (active_window && pointer_inside(x, top + 3, 44, kTaskbarHeight - 6)) {
                fb::rounded_rect(g_scratch.target, x, top + 3, 44, kTaskbarHeight - 6, 4,
                                 0x2F2F2F);
            }
            draw_icon(x + 6, top + 4, win.app);
            if (!win.minimized) {
                fb::rounded_rect(g_scratch.target, x + 14, top + kTaskbarHeight - 4, 16,
                                 2, 1, g_theme.accent);
            }
            x += 48;
        }
        // Notification area.
        draw_text_transparent(w - 78, top + 13, g_clock_text, 0xF0F0F0);
        return;
    }

    // Windows 7 Aero glass superbar.
    fb::vgradient(g_scratch.target, 0, top, w, kTaskbarHeight, g_theme.taskbar_top,
                  g_theme.taskbar_bottom);
    fill_rect(0, top, w, 1, 0x6E92B4);
    fill_rect(0, top + 1, w, 1, 0x36506B);
    fill_rect(0, top + kTaskbarHeight - 1, w, 1, 0x0A1118);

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

    i32 x = 54;
    const i32 button_w = 48;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        Window& win = g_windows[i];
        if (!win.open) {
            continue;
        }
        const bool hot = (g_active == i) && !win.minimized;
        fb::rounded_rect(g_scratch.target, x, top + 4, button_w, kTaskbarHeight - 8, 5,
                         hot ? g_theme.button_active : g_theme.button_idle);
        fb::rounded_top_vgradient(g_scratch.target, x + 1, top + 5, button_w - 2,
                                  kTaskbarHeight - 12, 4,
                                  hot ? 0x9FC8EE : 0x53718F,
                                  hot ? 0x4E7FB4 : 0x22364A);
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

    const i32 nw = 150;
    fb::vgradient(g_scratch.target, w - nw, top + 1, nw, kTaskbarHeight - 2,
                  g_theme.taskbar_top, g_theme.taskbar_bottom);
    fill_rect(w - nw, top + 1, 1, kTaskbarHeight - 2, 0x3A5670);
    fill_rect(w - nw + 12, top + 20, 5, 7, 0xC8DCF0);
    fb::line(g_scratch.target, w - nw + 17, top + 18, w - nw + 21, top + 14, 0xC8DCF0);
    fb::line(g_scratch.target, w - nw + 17, top + 29, w - nw + 21, top + 33, 0xC8DCF0);
    fill_rect(w - nw + 30, top + 17, 13, 9, 0xC8DCF0);
    fill_rect(w - nw + 32, top + 19, 9, 5, 0x1B2B3B);
    fill_rect(w - nw + 34, top + 27, 5, 2, 0xC8DCF0);
    draw_text_transparent(w - nw + 52, top + 14, g_clock_text, 0xEAF3FB);
    draw_text_transparent(w - nw + 52, top + 26, "Breeze OS", 0x8FA8BF);
}

bool start_menu_rect(Rect* out) {
    if (g_theme.menu == MenuStyle::Win11) {
        out->w = 460;
        out->h = 440;
        out->x = (screen_width() - out->w) / 2;
        out->y = screen_height() - kTaskbarHeight - out->h - 8;
        return g_start_menu;
    }
    const i32 body = kMenuRows * kMenuRowHeight;
    const i32 menu_h = kMenuHeader + body + kMenuFooter;
    out->x = 6;
    out->y = screen_height() - kTaskbarHeight - menu_h;
    out->w = kMenuWidth;
    out->h = menu_h;
    return g_start_menu;
}

void menu_action_win11(i32 index) {
    switch (index) {
        case 0: open_window(apphost::AppComputer); break;
        case 1: open_window(apphost::AppNotepad); break;
        case 2: open_window(apphost::AppPaint); break;
        case 3: open_window(apphost::AppClock); break;
        case 4: open_window(apphost::AppCalculator); break;
        case 5: open_window(apphost::AppSysinfo); break;
        case 6: open_window(apphost::AppTerminal); break;
        case 7: open_window(apphost::AppBrowser); break;
        case 8: open_window(apphost::AppFiles); break;
        default: break;
    }
}

void draw_start_menu_win11() {
    Rect menu;
    start_menu_rect(&menu);
    // Soft shadow and rounded light panel.
    fb::rounded_rect(g_scratch.target, menu.x + 2, menu.y + 4, menu.w, menu.h, 14, 0x9AA4AE);
    fb::rounded_rect(g_scratch.target, menu.x, menu.y, menu.w, menu.h, 12,
                     g_theme.menu_panel);
    fb::rounded_rect(g_scratch.target, menu.x, menu.y, menu.w, menu.h, 12, g_theme.menu_panel);
    fb::rounded_rect(g_scratch.target, menu.x + 1, menu.y + 1, menu.w - 2, menu.h - 2, 11,
                     0xF9F9F9);

    // Search pill.
    fb::rounded_rect(g_scratch.target, menu.x + 56, menu.y + 16, menu.w - 112, 30, 15,
                     0xFFFFFF);
    draw_text_transparent(menu.x + 72, menu.y + 23, "Search apps", 0x8A8A8A);

    // App grid: 4 columns x 2 rows.
    const char* names[9] = {"Computer", "Notepad",  "Paint",    "Clock",
                            "Calc",     "System",   "Terminal", "Browser",
                            "Files"};
    const apphost::AppId ids[9] = {apphost::AppComputer, apphost::AppNotepad,
                                   apphost::AppPaint,    apphost::AppClock,
                                   apphost::AppCalculator, apphost::AppSysinfo,
                                   apphost::AppTerminal, apphost::AppBrowser,
                                   apphost::AppFiles};
    const i32 grid_x = menu.x + 22;
    const i32 grid_y = menu.y + 64;
    const i32 cell_w = 104;
    const i32 cell_h = 96;
    const i32 pointer_x = fb::pointer_x();
    const i32 pointer_y = fb::pointer_y();
    for (i32 i = 0; i < 9; ++i) {
        const i32 cx = grid_x + (i % 4) * cell_w;
        const i32 cy = grid_y + (i / 4) * cell_h;
        const bool hot = pointer_x >= cx && pointer_x < cx + cell_w - 8 &&
                         pointer_y >= cy && pointer_y < cy + cell_h - 8;
        if (hot) {
            fb::rounded_rect(g_scratch.target, cx - 4, cy - 4, cell_w - 4, cell_h - 4, 8,
                             0xE9E9E9);
        }
        draw_icon(cx + 30, cy + 8, ids[i]);
        fb::text_transparent(g_scratch.target, cx + 8, cy + 58, names[i], 0x1B1B1B);
    }

    // Footer: user, and power button.
    const i32 fy = menu.y + menu.h - 52;
    draw_circle(menu.x + 32, fy + 22, 14, 0x2E6FA8);
    draw_cloud_mark(menu.x + 32, fy + 21, 1, 0xFFFFFF);
    draw_text_transparent(menu.x + 52, fy + 14, "Breeze", 0x1B1B1B);
    const bool power_hot = pointer_x >= menu.x + menu.w - 56 &&
                           pointer_y >= fy + 8 && pointer_y < fy + 44;
    fb::rounded_rect(g_scratch.target, menu.x + menu.w - 56, fy + 8, 36, 36, 6,
                     power_hot ? 0xE81123 : 0xFFFFFF);
    fill_rect(menu.x + menu.w - 46, fy + 20, 16, 3, power_hot ? 0xFFFFFF : 0x303030);
    fill_rect(menu.x + menu.w - 39, fy + 17, 3, 12, power_hot ? 0xFFFFFF : 0x303030);
}

void draw_start_menu() {
    if (!g_start_menu) {
        return;
    }
    if (g_theme.menu == MenuStyle::Win11) {
        draw_start_menu_win11();
        return;
    }
    Rect menu;
    start_menu_rect(&menu);
    // Rounded panel body.
    fb::rounded_rect(g_scratch.target, menu.x - 3, menu.y - 3, menu.w + 6, menu.h + 6, 12,
                     0x4A6B8A);
    fb::rounded_rect(g_scratch.target, menu.x - 1, menu.y - 1, menu.w + 2, menu.h + 2, 10,
                     g_theme.border_active);
    fb::rounded_rect(g_scratch.target, menu.x, menu.y, menu.w, menu.h, 9,
                     g_theme.menu_panel);

    // Header with user.
    fb::rounded_top_vgradient(g_scratch.target, menu.x + 2, menu.y + 1, menu.w - 4,
                              kMenuHeader, 9, g_theme.menu_header_top,
                              g_theme.menu_header_bottom);
    draw_circle(menu.x + 30, menu.y + 31, 17, 0x2E6FA8);
    draw_circle(menu.x + 30, menu.y + 31, 15, 0xBFD9F0);
    draw_cloud_mark(menu.x + 30, menu.y + 30, 1, 0x1F4F7F);
    draw_text_transparent(menu.x + 56, menu.y + 16, "Breeze", g_theme.menu_text);
    draw_text_transparent(menu.x + 56, menu.y + 34, "Breeze OS", 0x8A8A8A);
    fill_rect(menu.x + 2, menu.y + kMenuHeader, menu.w - 4, 1,
              g_theme.menu == MenuStyle::Win10 ? 0x3F3F3F : 0xC3D3E4);

    // Left column: programs.
    const i32 left_x = menu.x + 6;
    const i32 left_w = kMenuLeftWidth - 8;
    const char* left_items[kMenuRows] = {"Notepad",  "Paintbrush", "Clock", "Calculator",
                                         "System Info", "Terminal", "Breeze Browser",
                                         "File Explorer", "My Computer"};
    const i32 pointer_x = fb::pointer_x();
    const i32 pointer_y = fb::pointer_y();
    for (i32 i = 0; i < kMenuRows; ++i) {
        const i32 iy = menu.y + kMenuHeader + 4 + i * kMenuRowHeight;
        const bool hot = pointer_y >= iy && pointer_y < iy + kMenuRowHeight &&
                         pointer_x >= left_x && pointer_x < left_x + left_w;
        const u32 row = hot ? fb::blend(g_theme.menu_left, g_theme.accent, 70)
                            : g_theme.menu_left;
        fb::rounded_rect(g_scratch.target, left_x, iy, left_w, kMenuRowHeight - 2, 4, row);
        fb::rounded_rect(g_scratch.target, left_x + 5, iy + 7, 16, 16, 4, 0xBFD9F0);
        fb::rounded_rect(g_scratch.target, left_x + 8, iy + 10, 10, 10, 3, 0x2E6FA8);
        draw_text_transparent(left_x + 28, iy + 6, left_items[i], g_theme.menu_text);
    }

    // Right column: places.
    const i32 rx = menu.x + kMenuLeftWidth;
    const i32 rw = menu.w - kMenuLeftWidth - 6;
    fb::rounded_rect(g_scratch.target, rx, menu.y + kMenuHeader + 2, rw,
                     kMenuRows * kMenuRowHeight, 5, g_theme.menu_right);
    const char* right_items[4] = {"My Documents", "My Computer", "Control Panel",
                                  "Shut Down"};
    for (i32 i = 0; i < 4; ++i) {
        const i32 iy = menu.y + kMenuHeader + 8 + i * 24;
        const bool hot = pointer_y >= iy && pointer_y < iy + 24 && pointer_x >= rx &&
                         pointer_x < rx + rw;
        if (hot) {
            fb::rounded_rect(g_scratch.target, rx + 2, iy, rw - 4, 22, 3,
                             fb::blend(g_theme.menu_right, g_theme.accent, 70));
        }
        fb::rounded_rect(g_scratch.target, rx + 8, iy + 4, 13, 13, 3,
                         i == 3 ? 0xC75050 : g_theme.accent);
        draw_text_transparent(rx + 28, iy + 2, right_items[i], g_theme.menu_text);
    }

    // Footer: search box and power button.
    const i32 fy = menu.y + menu.h - kMenuFooter;
    fill_rect(menu.x + 2, fy, menu.w - 4, 1,
              g_theme.menu == MenuStyle::Win10 ? 0x3F3F3F : 0xC3D3E4);
    fb::rounded_rect(g_scratch.target, menu.x + 8, fy + 10, menu.w - 120, 26, 4,
                     g_theme.menu == MenuStyle::Win10 ? 0x3A3A3A : 0xB6C6D6);
    fb::rounded_rect(g_scratch.target, menu.x + 9, fy + 11, menu.w - 122, 24, 3,
                     g_theme.menu == MenuStyle::Win10 ? 0x2B2B2B : 0xFFFFFF);
    draw_text_transparent(menu.x + 16, fy + 15, "Search programs and files", 0x9AA8B8);
    const bool power_hot = pointer_y >= fy + 10 && pointer_y < fy + 36 &&
                           pointer_x >= menu.x + menu.w - 104 &&
                           pointer_x < menu.x + menu.w - 12;
    fb::rounded_rect(g_scratch.target, menu.x + menu.w - 104, fy + 10, 92, 26, 4,
                     power_hot ? 0xC75050 : 0x8C3030);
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
            case 7: open_window(apphost::AppFiles); break;
            case 8: open_window(apphost::AppComputer); break;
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
            if (g_theme.menu == MenuStyle::Win11) {
                const i32 fy = menu.y + menu.h - 52;
                if (my >= fy + 8 && mx >= menu.x + menu.w - 56) {
                    g_running = false;  // power button
                    return;
                }
                const i32 grid_x = menu.x + 22;
                const i32 grid_y = menu.y + 64;
                const i32 col = (mx - grid_x) / 104;
                const i32 row = (my - grid_y) / 96;
                if (col >= 0 && col < 4 && row >= 0 && row < 3 && my >= grid_y) {
                    const i32 index = row * 4 + col;
                    if (index < 9) {
                        menu_action_win11(index);
                    }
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
        if (key == keyboard::KeyF8) {
            set_theme("win7");
            continue;
        }
        if (key == keyboard::KeyF9) {
            set_theme("win10");
            continue;
        }
        if (key == keyboard::KeyF11) {
            set_theme("win11");
            continue;
        }
        if (key == keyboard::KeyF7) {
            open_window(apphost::AppBrowser);
            continue;
        }
        if (key == keyboard::KeyF12) {
            open_window(apphost::AppFiles);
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

bool set_theme(const char* name) {
    const char* names[3] = {"win7", "win10", "win11"};
    for (u32 i = 0; i < 3; ++i) {
        const char* a = names[i];
        const char* b = name;
        bool same = true;
        while (*a && *b) {
            if (*a != *b) {
                same = false;
                break;
            }
            ++a;
            ++b;
        }
        if (same && *a == '\0' && *b == '\0') {
            apply_theme(static_cast<ThemeId>(i));
            g_dirty = true;
            serial::write("[gui] theme ");
            serial::write(names[i]);
            serial::write("\n");
            return true;
        }
    }
    return false;
}

const char* theme_name() {
    return g_theme.name;
}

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


[[maybe_unused]] void run_win32_window(const char* const* lines, i32 count, const char* title) {
    if (!available()) {
        return;
    }
    if (!fb::acquire_compositor()) {
        return;
    }
    g_running = true;
    g_start_menu = false;
    g_active = 0xFFFFFFFF;
    g_z_counter = 0;
    g_drag_index = 0xFFFFFFFF;
    for (u32 i = 0; i < kMaxWindows; ++i) {
        g_windows[i].open = false;
        g_windows[i].minimized = false;
        g_windows[i].z = 0;
    }
    Window& win = g_windows[0];
    win.open = true;
    win.minimized = false;
    win.maximized = false;
    win.app = apphost::AppWin32;
    apphost::init_state(win.app, win.state);
    win.x = 90;
    win.y = 70;
    win.w = 470;
    win.h = 260;
    u32 length = 0;
    for (i32 i = 0; i < count && length + 64 < sizeof(win.state.text); ++i) {
        const char* line = lines[i];
        for (i32 c = 0; line[c] && length + 1 < sizeof(win.state.text); ++c) {
            win.state.text[length++] = line[c];
        }
        win.state.text[length++] = '\n';
    }
    win.state.text[length] = '\0';
    win.state.text_length = length;
    activate(0);
    update_clock();
    serial::write("[win32gui] window shown\n");
    render();
    u32 last_tick = 0;
    while (g_running) {
        handle_mouse();
        handle_keyboard();
        if (timer::ticks() != last_tick) {
            last_tick = timer::ticks();
            update_clock();
        }
        render();
    }
    fb::set_compositor(false);
    serial::write("[win32gui] window closed\n");
}


// ------------------------------------------------------- Win32 message pump -
bool g_win32_active = false;
u32 g_win32_last_render = 0;

Win32Event pump_win32(const char* title, const char* const* lines, i32 count) {
    if (!g_win32_active) {
        if (!available() || !fb::acquire_compositor()) {
            Win32Event none{Win32EventKind::None, 0};
            return none;
        }
        g_running = true;
        g_start_menu = false;
        g_active = 0xFFFFFFFF;
        g_z_counter = 0;
        g_drag_index = 0xFFFFFFFF;
        for (u32 i = 0; i < kMaxWindows; ++i) {
            g_windows[i].open = false;
            g_windows[i].minimized = false;
            g_windows[i].z = 0;
        }
        Window& win = g_windows[0];
        win.open = true;
        win.minimized = false;
        win.maximized = false;
        win.app = apphost::AppWin32;
        apphost::init_state(win.app, win.state);
        win.x = 110;
        win.y = 70;
        win.w = 520;
        win.h = 330;
        u32 length = 0;
        while (title[length] && length < sizeof(win.title) - 1) {
            win.title[length] = title[length];
            ++length;
        }
        win.title[length] = '\0';
        activate(0);
        update_clock();
        render();
        g_win32_active = true;
        g_win32_last_render = timer::ticks();
        serial::write("[win32gui] window shown\n");
    }

    Window& win = g_windows[0];
    // Refresh the guest's painted lines.
    u32 length = 0;
    for (i32 i = 0; i < count && length + 64 < sizeof(win.state.text); ++i) {
        const char* line = lines[i];
        for (i32 c = 0; line[c] && length + 1 < sizeof(win.state.text); ++c) {
            win.state.text[length++] = line[c];
        }
        win.state.text[length++] = '\n';
    }
    win.state.text[length] = '\0';
    win.state.text_length = length;

    if (timer::ticks() - g_win32_last_render >= 1) {
        update_clock();
        render();
        g_win32_last_render = timer::ticks();
    }

    while (keyboard::has_input()) {
        const u16 key = keyboard::read_key();
        if (key == keyboard::KeyEscape) {
            finish_win32();
            Win32Event close_event{Win32EventKind::Close, 0};
            return close_event;
        }
        if (key != 0) {
            Win32Event key_event{Win32EventKind::Key, static_cast<i32>(key)};
            serial::write("[win32gui] key\n");
            return key_event;
        }
    }
    __asm__ volatile("hlt");
    Win32Event none{Win32EventKind::None, 0};
    return none;
}

void finish_win32() {
    if (!g_win32_active) {
        return;
    }
    fb::set_compositor(false);
    g_win32_active = false;
    serial::write("[win32gui] window closed\n");
}

}  // namespace desktop

