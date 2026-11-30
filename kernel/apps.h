#pragma once

#include "draw.h"
#include "types.h"

namespace apphost {

// Application identifiers shown as desktop icons.
enum AppId : u32 {
    AppNone = 0,
    AppComputer,
    AppNotepad,
    AppPaint,
    AppClock,
    AppCalculator,
    AppSysinfo,
    AppTerminal,
    AppBrowser,
    AppWin32,
    AppFiles,
    AppCount,
};

// Per-window application state supplied by the desktop compositor.
struct AppState {
    char text[512];
    u32 text_length;
    u8 canvas[32 * 20];
    i32 last_canvas_x;
    i32 last_canvas_y;
    char display[40];
    u32 display_length;
    u32 data[4];
};

struct Window {
    fb::DrawTarget target;  // the compositor back buffer
    i32 x;                  // client origin in screen coordinates
    i32 y;
    i32 width;
    i32 height;
    AppId app;
    AppState* state;
};

// Prepare a fresh application state (also called when a window is reopened).
void init_state(AppId id, AppState& state);

// Draw the application content inside the window client rectangle.
void paint(const Window& window);

// Window content receives a mouse click at client-relative coordinates.
void click(Window& window, i32 x, i32 y, u8 button, bool down);

const char* title(AppId id);

}  // namespace apphost
