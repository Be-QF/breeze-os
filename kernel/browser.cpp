#include "browser.h"

#include "net.h"
#include "serial.h"

extern "C" {
extern const u8 _binary_cloud_bmp_start[];
extern const u8 _binary_cloud_bmp_end[];
extern const u8 _binary_breeze_bmp_start[];
extern const u8 _binary_breeze_bmp_end[];
}

namespace {

// ------------------------------------------------------------- documents ---
struct Document {
    const char* url;
    const char* lines[16];
};

constexpr u8 kPageCount = 5;

const Document kDocuments[kPageCount] = {
    {"breeze://home",
     {"# Breeze Browser",
      "## Welcome to the web on Breeze OS",
      "This build renders local Breeze Markup pages, including images.",
      "%img|cloud",
      "@breeze://about|About Breeze OS",
      "@breeze://gallery|Image gallery",
      "@breeze://programs|Bundled programs",
      "@breeze://compat|Software compatibility",
      "! ",
      "Type a page name in the address bar and press Enter.",
      nullptr}},
    {"breeze://about",
     {"# About Breeze OS",
      "## Version 12.0 (Win32 message loop)",
      "Breeze OS is a hobby x86 operating system written in C++20.",
      "* VBE framebuffer, 800x600 or 1280x960",
      "* PS/2 mouse and keyboard, PIT timer",
      "* Paging, heap, RAMFS and ACPI shutdown",
      "* Windows 7 Aero style desktop shell",
      "",
      "@breeze://home|Back to home",
      nullptr}},
    {"breeze://gallery",
     {"# Image gallery",
      "The browser can draw BMP images bundled in the kernel.",
      "%img|cloud",
      "The cloud emblem used by the start orb.",
      "%img|logo",
      "The Breeze OS boot splash logo.",
      "",
      "@breeze://home|Back to home",
      nullptr}},
    {"breeze://programs",
     {"# Bundled programs",
      "The ISO ships two compatible ELF32 executables:",
      "* hello.elf - prints a greeting through int 0x80",
      "* fileio.elf - writes and reads a RAMFS file",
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
      "* 5 open(path, mode)  6 read(fd, buf, len)",
      "* 7 write(fd, buf, len)  8 close(fd)",
      "* 9 sleep(ms)  10 time(buf)  11 sysinfo(buf)",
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

bool text_equals(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

u8 find_page_by_url(const char* url) {
    for (u8 i = 0; i < kPageCount; ++i) {
        if (text_equals(kDocuments[i].url, url)) {
            return i;
        }
    }
    return 0;
}

// Accepts "about", "breeze://about" and full URLs.
u8 find_page_by_name(const char* name) {
    if (name[0] == '\0') {
        return 0;
    }
    const char* prefix = "breeze://";
    const char* candidate = name;
    bool has_prefix = true;
    for (i32 i = 0; i < 9; ++i) {
        if (name[i] != prefix[i]) {
            has_prefix = false;
            break;
        }
    }
    if (has_prefix) {
        candidate = name + 9;
    }
    for (u8 i = 0; i < kPageCount; ++i) {
        const char* url = kDocuments[i].url + 9;  // skip "breeze://"
        if (text_equals(url, candidate)) {
            return i;
        }
    }
    return 0xFF;
}

void draw_label(const fb::DrawTarget& target, i32 x, i32 y, const char* text, u32 color) {
    fb::text_transparent(target, x, y, text, color);
}

void draw_image(const fb::DrawTarget& target, i32 x, i32 y, const char* name) {
    if (text_equals(name, "cloud")) {
        const u32 size = static_cast<u32>(_binary_cloud_bmp_end - _binary_cloud_bmp_start);
        fb::draw_bmp_keyed_sized(target, _binary_cloud_bmp_start, size, x, y, 132, 82,
                                 0xFF00FF);
        serial::write("[browser] image cloud\n");
    } else if (text_equals(name, "logo")) {
        const u32 size = static_cast<u32>(_binary_breeze_bmp_end - _binary_breeze_bmp_start);
        fb::draw_bmp_keyed_sized(target, _binary_breeze_bmp_start, size, x, y, 200, 76,
                                 0xFFFFFFFF);
        serial::write("[browser] image logo\n");
    }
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
                draw_label(target, x + 2, cursor + 2, line + 2, 0x1C3B6B);
                draw_label(target, x + 1, cursor + 2, line + 2, 0x1C3B6B);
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
        } else if (line[0] == '%' && line[1] == 'i' && line[2] == 'm' && line[3] == 'g') {
            // "%img|name"
            const char* name = line + 5;
            const bool cloud = name[0] == 'c';
            if (draw) {
                draw_image(target, x + 12, cursor + 2, name);
            }
            cursor += cloud ? 86 : 82;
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
        for (u8 i = 1; i < 8; ++i) {
            state.history[i - 1] = state.history[i];
        }
        state.history_count = 7;
    }
    state.history[state.history_count++] = page;
    state.history_pos = static_cast<u8>(state.history_count - 1);
    state.page = page;
}


// ------------------------------------------------------------ remote pages --
constexpr u8 kRemotePage = 255;
char g_remote_url[128];
char g_remote_text[4096];

u32 remote_text_length = 0;

bool starts_with(const char* text, const char* prefix) {
    while (*prefix) {
        if (*text++ != *prefix++) {
            return false;
        }
    }
    return true;
}

void strip_html(const char* html, u32 length) {
    u32 out = 0;
    for (u32 i = 0; i < length && out + 1 < sizeof(g_remote_text); ++i) {
        const char c = html[i];
        if (c == '<') {
            // Skip the tag, but keep line breaks for block tags.
            const char* tag = html + i + 1;
            if ((tag[0] == 'b' && tag[1] == 'r') || tag[0] == 'p' || tag[0] == '/' ||
                tag[0] == 'h' || tag[0] == 'l' || tag[0] == 'd') {
                g_remote_text[out++] = '\n';
            }
            while (i < length && html[i] != '>') {
                ++i;
            }
            continue;
        }
        if (c == '&') {
            if (starts_with(html + i, "&amp;")) {
                g_remote_text[out++] = '&';
                i += 4;
                continue;
            }
            if (starts_with(html + i, "&lt;")) {
                g_remote_text[out++] = '<';
                i += 3;
                continue;
            }
            if (starts_with(html + i, "&gt;")) {
                g_remote_text[out++] = '>';
                i += 3;
                continue;
            }
        }
        if (c == '\r') {
            continue;
        }
        if (c == '\t') {
            g_remote_text[out++] = ' ';
            continue;
        }
        g_remote_text[out++] = c;
    }
    g_remote_text[out] = '\0';
    remote_text_length = out;
}

bool load_http(const char* input, browser::State& state) {
    // "http://host[:port]/path"
    const char* start = input + 7;
    char host[64];
    u32 host_length = 0;
    while (*start && *start != '/' && *start != ':' && host_length + 1 < sizeof(host)) {
        host[host_length++] = *start++;
    }
    host[host_length] = '\0';
    u16 port = 80;
    if (*start == ':') {
        ++start;
        port = 0;
        while (*start >= '0' && *start <= '9') {
            port = static_cast<u16>(port * 10 + (*start - '0'));
            ++start;
        }
    }
    const char* path = (*start == '/') ? start : "/";

    g_remote_url[0] = '\0';
    u32 url_length = 0;
    const char* prefix = "http://";
    while (*prefix && url_length + 1 < sizeof(g_remote_url)) {
        g_remote_url[url_length++] = *prefix++;
    }
    for (u32 i = 0; host[i] && url_length + 1 < sizeof(g_remote_url); ++i) {
        g_remote_url[url_length++] = host[i];
    }
    if (port != 80 && url_length + 6 < sizeof(g_remote_url)) {
        g_remote_url[url_length++] = ':';
        char digits[6];
        i32 count = 0;
        u16 value = port;
        while (value > 0 && count < 5) {
            digits[count++] = static_cast<char>('0' + value % 10);
            value /= 10;
        }
        while (count > 0) {
            g_remote_url[url_length++] = digits[--count];
        }
    }
    for (u32 i = 0; path[i] && url_length + 1 < sizeof(g_remote_url); ++i) {
        g_remote_url[url_length++] = path[i];
    }
    g_remote_url[url_length] = '\0';

    static char response[8192];
    u32 length = 0;
    if (!net::http_get(host, path, port, response, sizeof(response), &length)) {
        const char* failure = "Could not load the page (network error).";
        for (u32 i = 0; failure[i] && i < sizeof(g_remote_text) - 1; ++i) {
            g_remote_text[i] = failure[i];
            remote_text_length = i + 1;
        }
        g_remote_text[remote_text_length] = '\0';
            serial::write("[browser] http failed\n");
        state.page = kRemotePage;
        return false;
    }
    u32 body = 0;
    for (u32 i = 0; i + 3 < length; ++i) {
        if (response[i] == '\r' && response[i + 1] == '\n' && response[i + 2] == '\r' &&
            response[i + 3] == '\n') {
            body = i + 4;
            break;
        }
    }
    strip_html(response + body, length - body);
    state.page = kRemotePage;
    serial::write("[browser] http ");
    serial::write(g_remote_url);
    serial::write("\n");
    return true;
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

void navigate(State& state, const char* input) {
    if (starts_with(input, "http://")) {
        load_http(input, state);
        return;
    }
    const u8 page = find_page_by_name(input);
    const char* url = (page == 0xFF) ? "breeze://error" : find_page_url(page);
    serial::write("[browser] nav ");
    serial::write(url);
    serial::write("\n");
    if (page == 0xFF) {
        return;  // unknown page: keep the current document
    }
    if (page != state.page) {
        push_history(state, page);
    }
}

void paint(const fb::DrawTarget& target, i32 x, i32 y, i32 width, i32 height,
           State& state, const char* typed) {
    // Chrome: toolbar with navigation buttons and the address bar.
    fb::rect(target, x, y, width, height, 0xF2F5F9);
    fb::vgradient(target, x, y, width, kToolbarHeight, 0xFBFDFF, 0xE3EDF8);
    fb::rect(target, x, y + kToolbarHeight, width, 1, 0xA8B9CB);

    const char* buttons[3] = {"Back", "Fwd", "Home"};
    for (i32 i = 0; i < 3; ++i) {
        const i32 bx = x + 4 + i * 46;
        fb::rounded_rect(target, bx, y + 6, 42, 22, 4, 0x9FB6CE);
        fb::rounded_top_vgradient(target, bx + 1, y + 7, 40, 20, 3, 0xFFFFFF, 0xE1E9F4);
        draw_label(target, bx + 8, y + 9, buttons[i], 0x16273A);
    }

    // Address bar (shows the text being typed when it is not empty).
    const i32 bar_x = x + 4 + 3 * 46 + 4;
    const i32 bar_w = width - (bar_x - x) - 8;
    fb::rounded_rect(target, bar_x, y + 6, bar_w, 22, 3, 0x9FB6CE);
    fb::rect(target, bar_x + 1, y + 7, bar_w - 2, 20, 0xFFFFFF);
    if (typed && typed[0] != '\0') {
        draw_label(target, bar_x + 6, y + 9, typed, 0x16273A);
        const u32 typed_width = fb::text_width(typed);
        fb::rect(target, bar_x + 7 + static_cast<i32>(typed_width), y + 9, 1, 16,
                 0x16273A);
    } else {
        draw_label(target, bar_x + 6, y + 9,
                   (state.page == kRemotePage && g_remote_url[0]) ? g_remote_url
                                                                  : find_page_url(state.page),
                   0x203040);
    }

    // Document area.
    const i32 content_x = x + 2;
    const i32 content_y = y + kToolbarHeight + 3;
    const i32 content_w = width - 4;
    const i32 content_h = height - kToolbarHeight - 6;
    fb::rect(target, content_x, content_y, content_w, content_h, 0xFFFFFF);
    if (state.page == kRemotePage) {
        i32 line = 0;
        i32 column = 0;
        for (u32 i = 0; i < remote_text_length && line < 20; ++i) {
            const char c = g_remote_text[i];
            if (c == '\n' || column >= (content_w - 16) / 8) {
                ++line;
                column = 0;
                if (c == '\n') {
                    continue;
                }
            }
            draw_label(target, content_x + 8 + column * 8,
                       content_y + 6 + line * 16, " ", 0x16273A);
            fb::glyph(target, content_x + 8 + column * 8, content_y + 6 + line * 16, c,
                      0x16273A, 0xFFFFFF);
            ++column;
        }
        return;
    }
    layout_document(target, content_x, content_y, content_w, state.page, true);
}

bool click(i32 x, i32 y, i32 width, i32 height, State& state, i32 mouse_x,
           i32 mouse_y) {
    if (mouse_y >= y + 6 && mouse_y < y + 28) {
        if (mouse_x >= x + 4 && mouse_x < x + 46) {  // Back
            if (state.history_pos > 0) {
                --state.history_pos;
                state.page = state.history[state.history_pos];
                serial::write("[browser] nav ");
                serial::write(find_page_url(state.page));
                serial::write("\n");
            }
            return true;
        }
        if (mouse_x >= x + 50 && mouse_x < x + 92) {  // Forward
            if (state.history_pos + 1 < state.history_count) {
                ++state.history_pos;
                state.page = state.history[state.history_pos];
                serial::write("[browser] nav ");
                serial::write(find_page_url(state.page));
                serial::write("\n");
            }
            return true;
        }
        if (mouse_x >= x + 96 && mouse_x < x + 138) {  // Home
            if (state.page != 0) {
                push_history(state, 0);
                serial::write("[browser] nav breeze://home\n");
            }
            return true;
        }
    }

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
                serial::write("[browser] nav ");
                serial::write(find_page_url(hit.page));
                serial::write("\n");
            }
            return true;
        }
    }
    (void)height;
    return true;
}

}  // namespace browser
