#include "draw.h"

#include "fb.h"
#include "font8x16.h"
#include "string.h"

namespace {

u32* g_back = nullptr;

// Maximum supported mode is 1024x768; the buffer lives in .bss.
constexpr u32 kBackMaxWidth = 1280;
constexpr u32 kBackMaxHeight = 1024;
u32 g_back_storage[kBackMaxWidth * kBackMaxHeight * 2];

bool ensure_back_buffer(u32 width, u32 height) {
    if (!fb::available()) {
        return false;
    }
    g_back = g_back_storage;
    return width <= kBackMaxWidth && height <= kBackMaxHeight;
}

inline bool inside(const fb::DrawTarget& t, i32 x, i32 y) {
    return x >= 0 && y >= 0 && static_cast<u32>(x) < t.width && static_cast<u32>(y) < t.height;
}

inline void put(const fb::DrawTarget& t, i32 x, i32 y, u32 color) {
    if (inside(t, x, y)) {
        t.pixels[static_cast<u32>(y) * t.stride + static_cast<u32>(x)] = color;
    }
}

}  // namespace

namespace fb {

DrawTarget back_buffer() {
    if (!ensure_back_buffer(width(), height())) {
        // Fall back to the physical framebuffer if the back buffer is too small.
        return DrawTarget{reinterpret_cast<u32*>(framebuffer()), width(), height(), pitch() / 4};
    }
    return DrawTarget{g_back, width(), height(), width()};
}

void fill(const DrawTarget& target, u32 color) {
    for (u32 y = 0; y < target.height; ++y) {
        u32* row = target.pixels + y * target.stride;
        for (u32 x = 0; x < target.width; ++x) {
            row[x] = color;
        }
    }
}

void rect(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    i32 x1 = x + w;
    i32 y1 = y + h;
    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }
    if (x1 > static_cast<i32>(target.width)) { x1 = static_cast<i32>(target.width); }
    if (y1 > static_cast<i32>(target.height)) { y1 = static_cast<i32>(target.height); }
    for (i32 py = y; py < y1; ++py) {
        u32* row = target.pixels + static_cast<u32>(py) * target.stride;
        for (i32 px = x; px < x1; ++px) {
            row[px] = color;
        }
    }
}

void frame(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    rect(target, x, y, w, 1, color);
    rect(target, x, y + h - 1, w, 1, color);
    rect(target, x, y, 1, h, color);
    rect(target, x + w - 1, y, 1, h, color);
}

void line(const DrawTarget& target, i32 x0, i32 y0, i32 x1, i32 y1, u32 color) {
    i32 dx = x1 - x0;
    i32 dy = y1 - y0;
    i32 sx = dx > 0 ? 1 : -1;
    i32 sy = dy > 0 ? 1 : -1;
    if (dx < 0) { dx = -dx; }
    if (dy < 0) { dy = -dy; }
    i32 err = (dx > dy ? dx : -dy) / 2;
    for (;;) {
        put(target, x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const i32 e2 = err;
        if (e2 > -dx) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dy) {
            err += dx;
            y0 += sy;
        }
    }
}

void pixel(const DrawTarget& target, i32 x, i32 y, u32 color) {
    put(target, x, y, color);
}

void blit(const DrawTarget& dst, const DrawTarget& src, i32 src_x, i32 src_y, i32 dst_x,
          i32 dst_y, i32 w, i32 h) {
    for (i32 row = 0; row < h; ++row) {
        const i32 sy = src_y + row;
        const i32 dy = dst_y + row;
        if (sy < 0 || dy < 0 || static_cast<u32>(sy) >= src.height ||
            static_cast<u32>(dy) >= dst.height) {
            continue;
        }
        for (i32 col = 0; col < w; ++col) {
            const i32 sx = src_x + col;
            const i32 dx = dst_x + col;
            if (sx < 0 || dx < 0 || static_cast<u32>(sx) >= src.width ||
                static_cast<u32>(dx) >= dst.width) {
                continue;
            }
            dst.pixels[static_cast<u32>(dy) * dst.stride + static_cast<u32>(dx)] =
                src.pixels[static_cast<u32>(sy) * src.stride + static_cast<u32>(sx)];
        }
    }
}

void blit_surface(const DrawTarget& dst, const DrawTarget& src, i32 dst_x, i32 dst_y) {
    blit(dst, src, 0, 0, dst_x, dst_y, static_cast<i32>(src.width),
         static_cast<i32>(src.height));
}

u32 text_width(const char* text) {
    return static_cast<u32>(strlen(text)) * font::kWidth;
}

u32 text_height() {
    return font::kHeight;
}

void glyph(const DrawTarget& target, i32 x, i32 y, char c, u32 color, u32 background) {
    const u8 code = static_cast<u8>(c);
    if (code < font::kFirstChar || code > font::kLastChar) {
        rect(target, x, y, font::kWidth, font::kHeight, background);
        return;
    }
    const u8* glyph_data = font::kGlyphs[code - font::kFirstChar];
    for (i32 gy = 0; gy < font::kHeight; ++gy) {
        const u8 bits = glyph_data[gy];
        for (i32 gx = 0; gx < font::kWidth; ++gx) {
            put(target, x + gx, y + gy, (bits & (0x80u >> gx)) ? color : background);
        }
    }
}

void text(const DrawTarget& target, i32 x, i32 y, const char* text, u32 color, u32 background) {
    i32 cursor = x;
    for (const char* p = text; *p; ++p) {
        glyph(target, cursor, y, *p, color, background);
        cursor += font::kWidth;
    }
}

void text_transparent(const DrawTarget& target, i32 x, i32 y, const char* text, u32 color) {
    i32 cursor = x;
    for (const char* p = text; *p; ++p, cursor += font::kWidth) {
        const u8 code = static_cast<u8>(*p);
        if (code < font::kFirstChar || code > font::kLastChar) {
            continue;
        }
        const u8* glyph_data = font::kGlyphs[code - font::kFirstChar];
        for (i32 gy = 0; gy < font::kHeight; ++gy) {
            const u8 bits = glyph_data[gy];
            for (i32 gx = 0; gx < font::kWidth; ++gx) {
                if (bits & (0x80u >> gx)) {
                    put(target, cursor + gx, y + gy, color);
                }
            }
        }
    }
}

void text_clipped(const DrawTarget& target, i32 x, i32 y, const char* text, i32 max_width,
                  u32 color, u32 background) {
    i32 cursor = x;
    for (const char* p = text; *p; ++p) {
        if (cursor + static_cast<i32>(font::kWidth) > x + max_width) {
            break;
        }
        glyph(target, cursor, y, *p, color, background);
        cursor += font::kWidth;
    }
}

void bevel_raised(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h) {
    rect(target, x, y, w, 1, 0xFFFFFF);
    rect(target, x, y, 1, h, 0xFFFFFF);
    rect(target, x + w - 1, y + 1, 1, h - 1, 0x404040);
    rect(target, x + 1, y + h - 1, w - 1, 1, 0x404040);
    frame(target, x, y, w, h, 0x000000);
}

void bevel_sunken(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h) {
    rect(target, x, y, w, 1, 0x404040);
    rect(target, x, y, 1, h, 0x404040);
    rect(target, x + w - 1, y + 1, 1, h - 1, 0xFFFFFF);
    rect(target, x + 1, y + h - 1, w - 1, 1, 0xFFFFFF);
    frame(target, x, y, w, h, 0x000000);
}

void present() {
    if (!fb::available()) {
        return;
    }
    u32* physical = reinterpret_cast<u32*>(framebuffer());
    const u32 physical_stride = pitch() / 4;
    const u32 w = width();
    const u32 h = height();
    const bool portable = bpp() == 32;
    if (portable) {
        for (u32 y = 0; y < h; ++y) {
            memcpy(physical + y * physical_stride, g_back + y * w, w * 4);
        }
        return;
    }
    // 24 bpp fallback: expand one pixel at a time.
    for (u32 y = 0; y < h; ++y) {
        u8* row = reinterpret_cast<u8*>(physical) + y * pitch();
        const u32* source = g_back + y * w;
        for (u32 x = 0; x < w; ++x) {
            const u32 color = source[x];
            row[x * 3 + 0] = static_cast<u8>(color & 0xFF);
            row[x * 3 + 1] = static_cast<u8>((color >> 8) & 0xFF);
            row[x * 3 + 2] = static_cast<u8>((color >> 16) & 0xFF);
        }
    }
}

bool acquire_compositor() {
    if (!ensure_back_buffer(fb::width(), fb::height())) {
        return false;
    }
    fb::set_compositor(true);
    return true;
}

void release_compositor() {
}

bool back_buffer_available() {
    return g_back != nullptr;
}

u32 blend(u32 from, u32 to, u32 t) {
    t &= 0xFF;
    const u32 fr = (from >> 16) & 0xFF;
    const u32 fg = (from >> 8) & 0xFF;
    const u32 fb = from & 0xFF;
    const u32 tr = (to >> 16) & 0xFF;
    const u32 tg = (to >> 8) & 0xFF;
    const u32 tb = to & 0xFF;
    const u32 r = fr + ((tr - fr) * t) / 255;
    const u32 g = fg + ((tg - fg) * t) / 255;
    const u32 b = fb + ((tb - fb) * t) / 255;
    return (r << 16) | (g << 8) | b;
}

void vgradient(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 top, u32 bottom) {
    if (w <= 0 || h <= 0) {
        return;
    }
    const i32 last = h > 1 ? h - 1 : 1;
    for (i32 row = 0; row < h; ++row) {
        const u32 color = blend(top, bottom, static_cast<u32>(row * 255 / last));
        rect(target, x, y + row, w, 1, color);
    }
}

static i32 corner_inset(i32 radius, i32 row, i32 height) {
    i32 dy = 0;
    if (row < radius) {
        dy = radius - 1 - row;
    } else if (row >= height - radius) {
        dy = row - (height - radius);
    }
    if (dy <= 0) {
        return 0;
    }
    const i32 rr = radius * radius - dy * dy;
    if (rr <= 0) {
        return radius;
    }
    i32 s = 0;
    while ((s + 1) * (s + 1) <= rr) {
        ++s;
    }
    return radius - s;
}

void rounded_rect(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, i32 radius,
                  u32 color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    if (radius <= 0) {
        rect(target, x, y, w, h, color);
        return;
    }
    for (i32 row = 0; row < h; ++row) {
        const i32 inset = corner_inset(radius, row, h);
        if (w - 2 * inset > 0) {
            rect(target, x + inset, y + row, w - 2 * inset, 1, color);
        }
    }
}

void rounded_top_vgradient(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h,
                           i32 radius, u32 top, u32 bottom) {
    if (w <= 0 || h <= 0) {
        return;
    }
    const i32 last = h > 1 ? h - 1 : 1;
    for (i32 row = 0; row < h; ++row) {
        i32 inset = 0;
        if (radius > 0 && row < radius) {
            const i32 dy = radius - 1 - row;
            const i32 rr = radius * radius - dy * dy;
            i32 s = 0;
            while ((s + 1) * (s + 1) <= rr) {
                ++s;
            }
            inset = radius - s;
        }
        const u32 color = blend(top, bottom, static_cast<u32>(row * 255 / last));
        if (w - 2 * inset > 0) {
            rect(target, x + inset, y + row, w - 2 * inset, 1, color);
        }
    }
}

bool draw_bmp_keyed(const DrawTarget& target, const u8* data, u32 size, i32 x, i32 y,
                    u32 key) {
    if (!data || size < 54 || data[0] != 'B' || data[1] != 'M') {
        return false;
    }
    const u32 offset = *reinterpret_cast<const u32*>(data + 10);
    const i32 width = *reinterpret_cast<const i32*>(data + 18);
    const i32 height = *reinterpret_cast<const i32*>(data + 22);
    const u16 bits = *reinterpret_cast<const u16*>(data + 28);
    const u32 compression = *reinterpret_cast<const u32*>(data + 30);
    if (width <= 0 || height == 0 || compression != 0 || (bits != 24 && bits != 32)) {
        return false;
    }
    const bool top_down = height < 0;
    const u32 image_height = top_down ? static_cast<u32>(-height) : static_cast<u32>(height);
    const u32 row_bytes = ((static_cast<u32>(width) * bits + 31) / 32) * 4;
    if (static_cast<u64>(offset) + static_cast<u64>(row_bytes) * image_height > size) {
        return false;
    }
    const u32 bytes_per_pixel = bits / 8;
    for (u32 row = 0; row < image_height; ++row) {
        const i32 screen_y = y + static_cast<i32>(row);
        if (screen_y < 0 || screen_y >= static_cast<i32>(target.height)) {
            continue;
        }
        const u32 source_row = top_down ? row : image_height - 1 - row;
        const u8* source = data + offset + source_row * row_bytes;
        for (u32 col = 0; col < static_cast<u32>(width); ++col) {
            const i32 screen_x = x + static_cast<i32>(col);
            if (screen_x < 0 || screen_x >= static_cast<i32>(target.width)) {
                continue;
            }
            const u8* texel = source + col * bytes_per_pixel;
            const u32 color = (static_cast<u32>(texel[2]) << 16) |
                              (static_cast<u32>(texel[1]) << 8) | texel[0];
            if (color == key) {
                continue;
            }
            pixel(target, screen_x, screen_y, color);
        }
    }
    return true;
}

bool draw_bmp_keyed_sized(const DrawTarget& target, const u8* data, u32 size, i32 x,
                          i32 y, i32 width, i32 height, u32 key) {
    if (!data || size < 54 || data[0] != 'B' || data[1] != 'M' || width <= 0 ||
        height <= 0) {
        return false;
    }
    const u32 offset = *reinterpret_cast<const u32*>(data + 10);
    const i32 src_width = *reinterpret_cast<const i32*>(data + 18);
    const i32 src_height = *reinterpret_cast<const i32*>(data + 22);
    const u16 bits = *reinterpret_cast<const u16*>(data + 28);
    const u32 compression = *reinterpret_cast<const u32*>(data + 30);
    if (src_width <= 0 || src_height == 0 || compression != 0 ||
        (bits != 24 && bits != 32)) {
        return false;
    }
    const bool top_down = src_height < 0;
    const u32 image_height =
        top_down ? static_cast<u32>(-src_height) : static_cast<u32>(src_height);
    const u32 row_bytes = ((static_cast<u32>(src_width) * bits + 31) / 32) * 4;
    if (static_cast<u64>(offset) + static_cast<u64>(row_bytes) * image_height > size) {
        return false;
    }
    const u32 bytes_per_pixel = bits / 8;
    for (i32 dy = 0; dy < height; ++dy) {
        const i32 screen_y = y + dy;
        if (screen_y < 0 || screen_y >= static_cast<i32>(target.height)) {
            continue;
        }
        const u32 src_row = static_cast<u32>(dy) * image_height / static_cast<u32>(height);
        const u32 source_row = top_down ? src_row : image_height - 1 - src_row;
        const u8* source = data + offset + source_row * row_bytes;
        for (i32 dx = 0; dx < width; ++dx) {
            const i32 screen_x = x + dx;
            if (screen_x < 0 || screen_x >= static_cast<i32>(target.width)) {
                continue;
            }
            const u32 src_col = static_cast<u32>(dx) * static_cast<u32>(src_width) /
                                static_cast<u32>(width);
            const u8* texel = source + src_col * bytes_per_pixel;
            const u32 color = (static_cast<u32>(texel[2]) << 16) |
                              (static_cast<u32>(texel[1]) << 8) | texel[0];
            if (color == key) {
                continue;
            }
            pixel(target, screen_x, screen_y, color);
        }
    }
    return true;
}

}  // namespace fb
