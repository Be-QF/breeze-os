#pragma once

#include "types.h"

namespace fb {

// ---------------------------------------------------------------------------
// DrawTarget: a 32 bpp surface.  The desktop compositor renders into an
// off-screen back buffer and presents it in one go, so windows can be
// composited without flicker.
// ---------------------------------------------------------------------------
struct DrawTarget {
    u32* pixels;
    u32 width;
    u32 height;
    u32 stride;  // in pixels
};

DrawTarget back_buffer();

// Fill entire surface.
void fill(const DrawTarget& target, u32 color);

// Clipped rectangle.
void rect(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 color);
void frame(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 color);  // 1px outline
void line(const DrawTarget& target, i32 x0, i32 y0, i32 x1, i32 y1, u32 color);
void pixel(const DrawTarget& target, i32 x, i32 y, u32 color);

// Copy a rectangle from one surface to another (no scaling, clipped).
void blit(const DrawTarget& dst, const DrawTarget& src, i32 src_x, i32 src_y, i32 dst_x,
          i32 dst_y, i32 w, i32 h);
void blit_surface(const DrawTarget& dst, const DrawTarget& src, i32 dst_x, i32 dst_y);

// --- text ------------------------------------------------------------------
u32 text_width(const char* text);   // pixels
u32 text_height();                  // pixels (font height)

// Draw text with opaque background.
void text(const DrawTarget& target, i32 x, i32 y, const char* text, u32 color, u32 background);
// Draw text with transparent background (background pixels are left untouched).
void text_transparent(const DrawTarget& target, i32 x, i32 y, const char* text, u32 color);
// Draw a single character.
void glyph(const DrawTarget& target, i32 x, i32 y, char c, u32 color, u32 background);
// Draw text clipped to a maximum pixel width.
void text_clipped(const DrawTarget& target, i32 x, i32 y, const char* text, i32 max_width,
                  u32 color, u32 background);

// --- bevel helpers (Windows 3.x/95 style edges) ----------------------------
void bevel_raised(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h);
void bevel_sunken(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h);

// --- Windows XP (Luna) helpers -------------------------------------------
u32 blend(u32 from, u32 to, u32 t);  // t = 0..255
void vgradient(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, u32 top, u32 bottom);
void rounded_rect(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h, i32 radius,
                  u32 color);
void rounded_top_vgradient(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h,
                           i32 radius, u32 top, u32 bottom);

// Draws a 24/32-bpp BMP, skipping pixels that match |key| (colour-keyed sprite).
bool draw_bmp_keyed(const DrawTarget& target, const u8* data, u32 size, i32 x, i32 y,
                    u32 key);
bool draw_bmp_keyed_sized(const DrawTarget& target, const u8* data, u32 size, i32 x,
                          i32 y, i32 width, i32 height, u32 key);
void bevel_sunken(const DrawTarget& target, i32 x, i32 y, i32 w, i32 h);

// Present the back buffer to the physical framebuffer.
void present();
// Allocate the compositor back buffer (must succeed before back_buffer()).
bool acquire_compositor();
void release_compositor();

}  // namespace fb
