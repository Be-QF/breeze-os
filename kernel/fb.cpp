#include "fb.h"

#include "font8x16.h"
#include "string.h"

namespace {

// Header published by the stage-1 boot loader after a successful VBE mode set.
struct BootVideo {
    u32 magic;
    u32 framebuffer;
    u16 pitch;
    u16 width;
    u16 height;
    u8 bpp;
    u8 reserved;
} __attribute__((packed));

constexpr u32 kMagic = 0x31454256u;
constexpr u32 kMaxColumns = 256;
constexpr u32 kMaxRows = 128;
constexpr u32 kCellWidth = 8;
constexpr u32 kCellHeight = 16;

u8* g_buffer = nullptr;
u32 g_pitch_bytes = 0;
u32 g_bytes_per_pixel = 4;
u32 g_bpp = 32;
u32 g_width = 0;
u32 g_height = 0;
u32 g_columns = 0;
u32 g_rows = 0;
u32 g_row = 0;
u32 g_col = 0;
u8 g_fg = 15;
u8 g_bg = 0;
u8 g_attr = 0x0F;

char g_chars[kMaxRows * kMaxColumns];
u8 g_attrs[kMaxRows * kMaxColumns];

const u32 kPalette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

// Software mouse pointer: 10x16, 'X' = white, '#' = black, '.' = transparent.
constexpr i32 kPointerWidth = 10;
constexpr i32 kPointerHeight = 16;
const char* const kPointerShape[kPointerHeight] = {
    "X.........",
    "XX........",
    "X#X.......",
    "X##X......",
    "X###X.....",
    "X####X....",
    "X#####X...",
    "X######X..",
    "X#######X.",
    "X########X",
    "X#####XXXX",
    "X##X##X...",
    "X#X.X##X..",
    "XX..X##X..",
    "X....X##X.",
    ".....X##X.",
};

u32 g_pointer_saved[kPointerWidth * kPointerHeight];
i32 g_pointer_x = 0;
i32 g_pointer_y = 0;
bool g_pointer_visible = false;
bool g_compositor = false;

// Text cursor (underline under the next character cell).
bool g_text_cursor_visible = false;
u32 g_text_cursor_col = 0;
u32 g_text_cursor_row = 0;

u32 color_of(u8 attr) {
    return kPalette[attr & 0x0F];
}

u32 background_of(u8 attr) {
    return kPalette[(attr >> 4) & 0x0F];
}

u8* row_pointer(u32 y) {
    return g_buffer + y * g_pitch_bytes;
}

u32 read_pixel(u32 x, u32 y) {
    const u8* pixel = row_pointer(y) + x * g_bytes_per_pixel;
    if (g_bytes_per_pixel == 4) {
        return *reinterpret_cast<const u32*>(pixel);
    }
    return static_cast<u32>(pixel[0]) | (static_cast<u32>(pixel[1]) << 8) |
           (static_cast<u32>(pixel[2]) << 16);
}

void write_pixel(u32 x, u32 y, u32 color) {
    u8* pixel = row_pointer(y) + x * g_bytes_per_pixel;
    if (g_bytes_per_pixel == 4) {
        *reinterpret_cast<u32*>(pixel) = color;
        return;
    }
    pixel[0] = static_cast<u8>(color & 0xFF);
    pixel[1] = static_cast<u8>((color >> 8) & 0xFF);
    pixel[2] = static_cast<u8>((color >> 16) & 0xFF);
}

void draw_glyph(u32 col, u32 row, char c, u8 attr) {
    const u8* glyph = nullptr;
    const u8 code = static_cast<u8>(c);
    if (code >= font::kFirstChar && code <= font::kLastChar) {
        glyph = font::kGlyphs[code - font::kFirstChar];
    }
    const u32 fg = color_of(attr);
    const u32 bg = background_of(attr);
    const u32 x0 = col * kCellWidth;
    const u32 y0 = row * kCellHeight;
    for (u32 gy = 0; gy < kCellHeight; ++gy) {
        const u8 bits = glyph ? glyph[gy] : 0;
        for (u32 gx = 0; gx < kCellWidth; ++gx) {
            write_pixel(x0 + gx, y0 + gy, (bits & (0x80u >> gx)) ? fg : bg);
        }
    }
}

void text_cursor_draw() {
    if (g_text_cursor_visible) {
        return;
    }
    fb::fill_rect(g_col * kCellWidth, g_row * kCellHeight + kCellHeight - 2, kCellWidth, 2,
                  color_of(g_fg));
    g_text_cursor_visible = true;
    g_text_cursor_col = g_col;
    g_text_cursor_row = g_row;
}

void text_cursor_erase() {
    if (!g_text_cursor_visible) {
        return;
    }
    const u32 index = g_text_cursor_row * g_columns + g_text_cursor_col;
    draw_glyph(g_text_cursor_col, g_text_cursor_row, g_chars[index], g_attrs[index]);
    g_text_cursor_visible = false;
}

void scroll() {
    if (g_row < g_rows) {
        return;
    }
    for (u32 row = 0; row + 1 < g_rows; ++row) {
        memcpy(g_chars + row * g_columns, g_chars + (row + 1) * g_columns, g_columns);
        memcpy(g_attrs + row * g_columns, g_attrs + (row + 1) * g_columns, g_columns);
    }
    const u32 last = g_rows - 1;
    for (u32 col = 0; col < g_columns; ++col) {
        g_chars[last * g_columns + col] = ' ';
        g_attrs[last * g_columns + col] = g_attr;
    }

    const u32 row_bytes = g_width * g_bytes_per_pixel;
    for (u32 y = 0; y + kCellHeight < g_height; ++y) {
        memcpy(row_pointer(y), row_pointer(y + kCellHeight), row_bytes);
    }
    fb::fill_rect(0, g_height - kCellHeight, g_width, kCellHeight, background_of(g_attr));

    g_row = g_rows - 1;
    g_text_cursor_visible = false;
}

}  // namespace

namespace fb {

bool init() {
    const auto* video = reinterpret_cast<const BootVideo*>(0x2000);
    if (video->magic != kMagic || video->framebuffer == 0) {
        return false;
    }
    if (video->bpp != 32 && video->bpp != 24) {
        return false;
    }
    if (video->width == 0 || video->height == 0 ||
        static_cast<u32>(video->pitch) < static_cast<u32>(video->width) * (video->bpp / 8)) {
        return false;
    }

    g_buffer = reinterpret_cast<u8*>(video->framebuffer);
    g_pitch_bytes = video->pitch;
    g_bpp = video->bpp;
    g_bytes_per_pixel = g_bpp / 8;
    g_width = video->width;
    g_height = video->height;
    g_columns = g_width / kCellWidth;
    g_rows = g_height / kCellHeight;
    if (g_columns > kMaxColumns) {
        g_columns = kMaxColumns;
    }
    if (g_rows > kMaxRows) {
        g_rows = kMaxRows;
    }

    g_fg = 15;
    g_bg = 0;
    g_attr = 0x0F;
    clear();
    g_pointer_x = static_cast<i32>(g_width) / 2;
    g_pointer_y = static_cast<i32>(g_height) / 2;
    return true;
}

bool available() {
    return g_buffer != nullptr;
}

u32 width() {
    return g_width;
}

u32 height() {
    return g_height;
}

u32 pitch() {
    return g_pitch_bytes;
}

u32 bpp() {
    return g_bpp;
}

u32 framebuffer() {
    return reinterpret_cast<u32>(g_buffer);
}

u32 columns() {
    return g_columns;
}

u32 rows() {
    return g_rows;
}

void fill_rect(u32 x, u32 y, u32 w, u32 h, u32 color) {
    if (!g_buffer) {
        return;
    }
    u32 x1 = x + w;
    u32 y1 = y + h;
    if (x1 > g_width) {
        x1 = g_width;
    }
    if (y1 > g_height) {
        y1 = g_height;
    }
    for (u32 py = y; py < y1; ++py) {
        u8* line = row_pointer(py);
        if (g_bytes_per_pixel == 4) {
            auto* pixels = reinterpret_cast<u32*>(line);
            for (u32 px = x; px < x1; ++px) {
                pixels[px] = color;
            }
        } else {
            for (u32 px = x; px < x1; ++px) {
                u8* pixel = line + px * 3;
                pixel[0] = static_cast<u8>(color & 0xFF);
                pixel[1] = static_cast<u8>((color >> 8) & 0xFF);
                pixel[2] = static_cast<u8>((color >> 16) & 0xFF);
            }
        }
    }
}

void fill(u32 color) {
    fill_rect(0, 0, g_width, g_height, color);
}

namespace {

void blit_bmp_scaled(const u8* data, u32 size, i32 x, i32 y, u32 scale) {
    if (!g_buffer || !data || size < 54 || data[0] != 'B' || data[1] != 'M') {
        return;
    }
    const u32 offset = *reinterpret_cast<const u32*>(data + 10);
    const i32 width = *reinterpret_cast<const i32*>(data + 18);
    const i32 height = *reinterpret_cast<const i32*>(data + 22);
    const u16 bits = *reinterpret_cast<const u16*>(data + 28);
    const u32 compression = *reinterpret_cast<const u32*>(data + 30);
    if (width <= 0 || height == 0 || compression != 0 || (bits != 24 && bits != 32)) {
        return;
    }
    const u32 scale_value = scale == 0 ? 1 : scale;
    const bool top_down = height < 0;
    const u32 image_height = top_down ? static_cast<u32>(-height) : static_cast<u32>(height);
    const u32 row_bytes = ((static_cast<u32>(width) * bits + 31) / 32) * 4;
    if (static_cast<u64>(offset) + static_cast<u64>(row_bytes) * image_height > size) {
        return;
    }
    const u32 bytes_per_pixel = bits / 8;

    pointer_hide();
    for (u32 row = 0; row < image_height; ++row) {
        const u32 source_row = top_down ? row : image_height - 1 - row;
        const u8* source = data + offset + source_row * row_bytes;
        for (u32 col = 0; col < static_cast<u32>(width); ++col) {
            const u8* pixel = source + col * bytes_per_pixel;
            const u32 color = (static_cast<u32>(pixel[2]) << 16) |
                              (static_cast<u32>(pixel[1]) << 8) | pixel[0];
            for (u32 sy = 0; sy < scale_value; ++sy) {
                const i32 screen_y = y + static_cast<i32>(row * scale_value + sy);
                if (screen_y < 0 || screen_y >= static_cast<i32>(g_height)) {
                    continue;
                }
                for (u32 sx = 0; sx < scale_value; ++sx) {
                    const i32 screen_x = x + static_cast<i32>(col * scale_value + sx);
                    if (screen_x < 0 || screen_x >= static_cast<i32>(g_width)) {
                        continue;
                    }
                    write_pixel(static_cast<u32>(screen_x), static_cast<u32>(screen_y),
                                color);
                }
            }
        }
    }
    pointer_show();
}

}  // namespace

void clear() {
    if (!g_buffer) {
        return;
    }
    pointer_hide();
    fill(background_of(g_attr));
    for (u32 i = 0; i < g_rows * g_columns; ++i) {
        g_chars[i] = ' ';
        g_attrs[i] = g_attr;
    }
    g_row = 0;
    g_col = 0;
    g_text_cursor_visible = false;
    text_cursor_draw();
    pointer_show();
}

void set_color(u8 fg, u8 bg) {
    g_fg = fg & 0x0F;
    g_bg = bg & 0x0F;
    g_attr = static_cast<u8>((g_bg << 4) | g_fg);
}

void putc(char c) {
    if (!g_buffer) {
        return;
    }
    pointer_hide();
    text_cursor_erase();

    if (c == '\n') {
        g_col = 0;
        ++g_row;
    } else if (c == '\r') {
        g_col = 0;
    } else if (c == '\b') {
        if (g_col > 0) {
            --g_col;
            const u32 index = g_row * g_columns + g_col;
            g_chars[index] = ' ';
            g_attrs[index] = g_attr;
            draw_glyph(g_col, g_row, ' ', g_attr);
        }
    } else if (c == '\t') {
        u32 next = (g_col + 4) & ~3u;
        if (next > g_columns) {
            next = g_columns;
        }
        while (g_col < next) {
            const u32 index = g_row * g_columns + g_col;
            g_chars[index] = ' ';
            g_attrs[index] = g_attr;
            draw_glyph(g_col, g_row, ' ', g_attr);
            ++g_col;
        }
    } else {
        const u32 index = g_row * g_columns + g_col;
        g_chars[index] = c;
        g_attrs[index] = g_attr;
        draw_glyph(g_col, g_row, c, g_attr);
        ++g_col;
        if (g_col >= g_columns) {
            g_col = 0;
            ++g_row;
        }
    }

    scroll();
    text_cursor_draw();
    pointer_show();
}

void draw_bmp(const u8* data, u32 size, i32 x, i32 y) {
    if (!g_buffer || !data || size < 54) {
        return;
    }
    if (data[0] != 'B' || data[1] != 'M') {
        return;
    }
    const u32 offset = *reinterpret_cast<const u32*>(data + 10);
    const u32 header_size = *reinterpret_cast<const u32*>(data + 14);
    if (header_size < 40) {
        return;
    }
    const i32 width = *reinterpret_cast<const i32*>(data + 18);
    const i32 height = *reinterpret_cast<const i32*>(data + 22);
    const u16 planes = *reinterpret_cast<const u16*>(data + 26);
    const u16 bits = *reinterpret_cast<const u16*>(data + 28);
    const u32 compression = *reinterpret_cast<const u32*>(data + 30);
    if (width <= 0 || height == 0 || planes != 1 || compression != 0) {
        return;
    }
    if (bits != 24 && bits != 32) {
        return;
    }

    const bool top_down = height < 0;
    const u32 image_height = top_down ? static_cast<u32>(-height) : static_cast<u32>(height);
    const u32 row_bytes = ((static_cast<u32>(width) * bits + 31) / 32) * 4;
    if (static_cast<u64>(offset) + static_cast<u64>(row_bytes) * image_height > size) {
        return;
    }
    const u32 bytes_per_pixel = bits / 8;

    pointer_hide();
    for (u32 row = 0; row < image_height; ++row) {
        const i32 screen_y = y + static_cast<i32>(row);
        if (screen_y < 0 || screen_y >= static_cast<i32>(g_height)) {
            continue;
        }
        const u32 source_row = top_down ? row : image_height - 1 - row;
        const u8* source = data + offset + source_row * row_bytes;
        for (u32 col = 0; col < static_cast<u32>(width); ++col) {
            const i32 screen_x = x + static_cast<i32>(col);
            if (screen_x < 0 || screen_x >= static_cast<i32>(g_width)) {
                continue;
            }
            const u8* pixel = source + col * bytes_per_pixel;
            write_pixel(static_cast<u32>(screen_x), static_cast<u32>(screen_y),
                        (static_cast<u32>(pixel[2]) << 16) |
                            (static_cast<u32>(pixel[1]) << 8) | pixel[0]);
        }
    }
    pointer_show();
}

bool draw_bmp_centered(const u8* data, u32 size) {
    if (!g_buffer || !data || size < 54 || data[0] != 'B' || data[1] != 'M') {
        return false;
    }
    const i32 width = *reinterpret_cast<const i32*>(data + 18);
    const i32 height = *reinterpret_cast<const i32*>(data + 22);
    if (width <= 0 || height == 0) {
        return false;
    }
    const u32 image_height = height < 0 ? static_cast<u32>(-height) : static_cast<u32>(height);
    u32 scale = 1;
    if (static_cast<u32>(width) * 2 <= g_width && image_height * 2 <= g_height) {
        scale = 2;
    }
    const i32 x = (static_cast<i32>(g_width) - width * static_cast<i32>(scale)) / 2;
    const i32 y = (static_cast<i32>(g_height) - static_cast<i32>(image_height * scale)) / 2;
    blit_bmp_scaled(data, size, x, y, scale);
    return true;
}

void pointer_set(i32 x, i32 y) {
    g_pointer_x = x;
    g_pointer_y = y;
}

i32 pointer_x() {
    return g_pointer_x;
}

i32 pointer_y() {
    return g_pointer_y;
}

void pointer_hide() {
    if (!g_pointer_visible || !g_buffer) {
        return;
    }
    for (i32 row = 0; row < kPointerHeight; ++row) {
        for (i32 col = 0; col < kPointerWidth; ++col) {
            write_pixel(static_cast<u32>(g_pointer_x + col),
                        static_cast<u32>(g_pointer_y + row),
                        g_pointer_saved[row * kPointerWidth + col]);
        }
    }
    g_pointer_visible = false;
}

void pointer_show() {
    if (g_pointer_visible || !g_buffer) {
        return;
    }
    if (g_pointer_x + kPointerWidth > static_cast<i32>(g_width) ||
        g_pointer_y + kPointerHeight > static_cast<i32>(g_height)) {
        return;
    }
    for (i32 row = 0; row < kPointerHeight; ++row) {
        const char* shape = kPointerShape[row];
        for (i32 col = 0; col < kPointerWidth; ++col) {
            const u32 x = static_cast<u32>(g_pointer_x + col);
            const u32 y = static_cast<u32>(g_pointer_y + row);
            g_pointer_saved[row * kPointerWidth + col] = read_pixel(x, y);
            const char pixel = shape[col];
            if (pixel == 'X') {
                write_pixel(x, y, 0xFFFFFF);
            } else if (pixel == '#') {
                write_pixel(x, y, 0x000000);
            }
        }
    }
    g_pointer_visible = true;
}

void pointer_warp(i32 x, i32 y) {
    pointer_move(x - g_pointer_x, y - g_pointer_y);
}

void pointer_move(i32 dx, i32 dy) {
    if (!g_buffer) {
        return;
    }
    const bool was_visible = g_pointer_visible;
    pointer_hide();
    g_pointer_x += dx;
    g_pointer_y += dy;
    if (g_pointer_x < 0) {
        g_pointer_x = 0;
    }
    if (g_pointer_y < 0) {
        g_pointer_y = 0;
    }
    const i32 max_x = static_cast<i32>(g_width) - kPointerWidth;
    const i32 max_y = static_cast<i32>(g_height) - kPointerHeight;
    if (g_pointer_x > max_x) {
        g_pointer_x = max_x;
    }
    if (g_pointer_y > max_y) {
        g_pointer_y = max_y;
    }
    // The desktop compositor draws the pointer into its back buffer and
    // presents it itself, so the physical framebuffer is left untouched.
    if (was_visible && !g_compositor) {
        pointer_show();
    }
}

void set_compositor(bool enabled) {
    if (enabled == g_compositor) {
        return;
    }
    if (enabled) {
        pointer_hide();
        g_compositor = true;
    } else {
        g_compositor = false;
        pointer_show();
    }
}

bool compositor() {
    return g_compositor;
}

u32 pointer_width() {
    return static_cast<u32>(kPointerWidth);
}

u32 pointer_height() {
    return static_cast<u32>(kPointerHeight);
}

void pointer_draw(u32* pixels, u32 stride, u32 width, u32 height) {
    if (!pixels) {
        return;
    }
    for (i32 row = 0; row < kPointerHeight; ++row) {
        const i32 y = g_pointer_y + row;
        if (y < 0 || static_cast<u32>(y) >= height) {
            continue;
        }
        const char* shape = kPointerShape[row];
        u32* line = pixels + static_cast<u32>(y) * stride;
        for (i32 col = 0; col < kPointerWidth; ++col) {
            const i32 x = g_pointer_x + col;
            if (x < 0 || static_cast<u32>(x) >= width) {
                continue;
            }
            const char pixel = shape[col];
            if (pixel == 'X') {
                line[x] = 0xFFFFFF;
            } else if (pixel == '#') {
                line[x] = 0x000000;
            }
        }
    }
}

}  // namespace fb
