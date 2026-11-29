#include "browser.h"

namespace {

// ------------------------------------------------------------- documents ---
struct Document {
    const char* url;
    const char* lines[16];
};

constexpr u8 kPageCount = 4;

const Document kDocuments[kPageCount] = {
    {"breeze://home",
     {"# Breeze Browser",
      "## Welcome to the web on Breeze OS",
      "This build can render local Breeze Markup pages.",
      "@breeze://about|About Breeze OS",
      "@breeze://programs|Bundled programs",
      "@breeze://compat|Software compatibility",
      "! ",
      "Click a blue link to navigate, or use Back / Home.",
      "",
      "Breeze Markup supports headings, bullets, rules and links.",
      nullptr}},
    {"breeze://about",
     {"# About Breeze OS",
      "## Version 3.5 (compatibility + browser)",
      "Breeze OS is a hobby x86 operating system written in C++20.",
      "* VBE framebuffer, 800x600 or 1280x960",
      "* PS/2 mouse and keyboard, PIT timer",
      "* Paging, heap, RAMFS and ACPI shutdown",
      "* XP/Luna desktop with overlapping windows",
      "",
      "@breeze://home|Back to home",
      nullptr}},
    {"breeze://programs",
     {"# Bundled programs",
      "The ISO ships two compatible ELF32 executables:",
      "* hello.elf - prints a greeting through int 0x80",
      "* demo.elf - ASCII banner plus timer ticks",
      "Open Terminal and type: run hello  or  run demo",
      "",
      "@breeze://compat|How the compatibility layer works",
      "@breeze://home|Back to home",
      nullptr}},
    {"breeze://compat",
     {"# Software compatibility",
      "The kernel loads statically linked ELF32 executables.",
      "Programs live at 32 MiB and call int 0x80:",
      "* 1 write(buffer, length)",
      "* 2 exit(code)",
      "* 3 clear()",
      "* 4 ticks()",
      "",
      "@breeze://programs|Bundled programs",
      "@breeze://home|Back to home",
      nullptr}},
};

// ---------------------------------------------------------------- layout ---
constexpr i32 kToolbarHeight = 34;
constexpr i32 kLineHeight = 18;

struct LinkHit {
    i32 x;
    i32 y;
    i32 w;
    i32 h;
    u8 page;
};

struct LayoutResult {
    i32 content_height;
    i32 link_count;
    LinkHit links[12];
};

const char* find_page_url(u8 page) {
    return page < kPageCount ? kDocuments[page].url : "breeze://home";
}

u8 find_page_by_url(const char* url) {
    for (u8 i = 0; i < kPageCount; ++i) {
        const char* a = kDocuments[i].url;
        const char* b = url;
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
            return i;
        }
    }
    return 0;
}

void draw_label(const fb::DrawTarget& target, i32 x, i32 y, const char* text, u32 color) {
    fb::text_transparent(target, x, y, text, color);
}

// Renders (and optionally measures) one document. Returns the layout so the
// click handler can use exactly the same geometry.
LayoutResult layout_document(const fb::DrawTarget& target, i32 x, i32 y, i32 width,
                             u8 page, bool draw) {
    LayoutResult result;
    result.content_height = 0;
    result.link_count = 0;
    if (page >= kPageCount) {
        page = 0;
    }
    i32 cursor = y;
    const Document& document = kDocuments[page];
    for (i32 i = 0; i < 16; ++i) {
        const char* line = document.lines[i];
        if (!line) {
            break;
        }
        if (line[0] == '#' && line[1] == ' ') {
            if (draw) {
                const i32 title_y = cursor + 2;
                draw_label(target, x + 2, title_y, line + 2, 0x1C3B6B);
                draw_label(target, x + 1, title_y, line + 2, 0x1C3B6B);
            }
            cursor += 26;
        } else if (line[0] == '#' && line[1] == '#' && line[2] == ' ') {
            if (draw) {
                draw_label(target, x + 2, cursor + 2, line + 3, 0x3A6EA5);
            }
            cursor += 22;
        } else if (line[0] == '*' && line[1] == ' ') {
            if (draw) {
                fb::rounded_rect(target, x + 2, cursor + 7, 5, 5, 2, 0x3A6EA5);
                draw_label(target, x + 14, cursor + 1, line + 2, 0x203040);
            }
            cursor += kLineHeight;
        } else if (line[0] == '!' && line[1] == ' ') {
            if (draw) {
                fb::rect(target, x + 2, cursor + 6, width - 12, 1, 0xC8D4E4);
            }
            cursor += 12;
        } else if (line[0] == '@') {
            // "@url|label"
            const char* url = line + 1;
            const char* bar = url;
            while (*bar && *bar != '|') {
                ++bar;
            }
            const char* label = (*bar == '|') ? bar + 1 : url;
            const i32 label_width = static_cast<i32>(fb::text_width(label));
            if (draw) {
                draw_label(target, x + 12, cursor + 1, label, 0x0A4EA8);
                fb::rect(target, x + 12, cursor + 15, label_width, 1, 0x0A4EA8);
            }
            if (result.link_count < 12) {
                LinkHit& hit = result.links[result.link_count++];
                hit.x = x + 12;
                hit.y = cursor;
                hit.w = label_width;
                hit.h = kLineHeight;
                // Resolve the destination URL by temporarily copying it.
                char url_buffer[40];
                i32 n = 0;
                while (url != bar && n < 39) {
                    url_buffer[n++] = *url++;
                }
                url_buffer[n] = '\0';
                hit.page = find_page_by_url(url_buffer);
            }
            cursor += kLineHeight;
        } else if (line[0] == '\0') {
            cursor += 8;
        } else {
            if (draw) {
                draw_label(target, x + 12, cursor + 1, line, 0x203040);
            }
            cursor += kLineHeight;
        }
    }
    result.content_height = cursor - y;
    return result;
}

void push_history(browser::State& state, u8 page) {
    if (state.history_pos < state.history_count) {
        state.history_count = static_cast<u8>(state.history_pos + 1);
    }
    if (state.history_count >= 8) {
        // Drop the oldest entry.
        for (u8 i = 1; i < 8; ++i) {
            state.history[i - 1] = state.history[i];
        }
        state.history_count = 7;
    }
    state.history[state.history_count++] = page;
    state.history_pos = static_cast<u8>(state.history_count - 1);
    state.page = page;
}

}  // namespace

namespace browser {

void init(State& state) {
    state.page = 0;
    state.history[0] = 0;
    state.history_count = 1;
    state.history_pos = 0;
    state.scroll = 0;
}

void paint(const fb::DrawTarget& target, i32 x, i32 y, i32 width, i32 height,
           State& state) {
    // Chrome: toolbar with navigation buttons and the address bar.
    fb::rect(target, x, y, width, height, 0xECE9D8);
    fb::vgradient(target, x, y, width, kToolbarHeight, 0xF6F8FC, 0xE1E8F4);
    fb::rect(target, x, y + kToolbarHeight, width, 1, 0x9AA8C0);

    const char* buttons[3] = {"Back", "Fwd", "Home"};
    for (i32 i = 0; i < 3; ++i) {
        const i32 bx = x + 4 + i * 46;
        fb::rounded_rect(target, bx, y + 6, 42, 22, 4, 0x7F9DB9);
        fb::rounded_top_vgradient(target, bx + 1, y + 7, 40, 20, 3, 0xFFFFFF, 0xDCE4F0);
        draw_label(target, bx + 8, y + 9, buttons[i], 0x0A246A);
    }

    // Address bar.
    const i32 bar_x = x + 4 + 3 * 46 + 4;
    const i32 bar_w = width - (bar_x - x) - 8;
    fb::rounded_rect(target, bar_x, y + 6, bar_w, 22, 3, 0x7F9DB9);
    fb::rect(target, bar_x + 1, y + 7, bar_w - 2, 20, 0xFFFFFF);
    draw_label(target, bar_x + 6, y + 9, find_page_url(state.page), 0x203040);

    // Document area.
    const i32 content_x = x + 2;
    const i32 content_y = y + kToolbarHeight + 3;
    const i32 content_w = width - 4;
    const i32 content_h = height - kToolbarHeight - 6;
    fb::rect(target, content_x, content_y, content_w, content_h, 0xFFFFFF);
    layout_document(target, content_x, content_y, content_w, state.page, true);
}

bool click(i32 x, i32 y, i32 width, i32 height, State& state, i32 mouse_x,
           i32 mouse_y) {
    // Toolbar buttons.
    if (mouse_y >= y + 6 && mouse_y < y + 28) {
        if (mouse_x >= x + 4 && mouse_x < x + 46) {  // Back
            if (state.history_pos > 0) {
                --state.history_pos;
                state.page = state.history[state.history_pos];
            }
            return true;
        }
        if (mouse_x >= x + 50 && mouse_x < x + 92) {  // Forward
            if (state.history_pos + 1 < state.history_count) {
                ++state.history_pos;
                state.page = state.history[state.history_pos];
            }
            return true;
        }
        if (mouse_x >= x + 96 && mouse_x < x + 138) {  // Home
            if (state.page != 0) {
                push_history(state, 0);
            }
            return true;
        }
    }

    // Links in the document.
    const i32 content_x = x + 2;
    const i32 content_y = y + kToolbarHeight + 3;
    const i32 content_w = width - 4;
    LayoutResult layout = layout_document(fb::DrawTarget{}, content_x, content_y,
                                          content_w, state.page, false);
    for (i32 i = 0; i < layout.link_count; ++i) {
        const LinkHit& hit = layout.links[i];
        if (mouse_x >= hit.x && mouse_x < hit.x + hit.w && mouse_y >= hit.y &&
            mouse_y < hit.y + hit.h) {
            if (hit.page != state.page) {
                push_history(state, hit.page);
            }
            return true;
        }
    }
    (void)height;
    return true;
}

}  // namespace browser
