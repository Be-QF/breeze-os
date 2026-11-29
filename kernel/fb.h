#pragma once

#include "types.h"

namespace fb {

bool init();
bool available();

u32 width();
u32 height();
u32 pitch();
u32 bpp();
u32 framebuffer();
u32 columns();
u32 rows();

void clear();
void set_color(u8 fg, u8 bg);
void putc(char c);

void fill(u32 color);
void fill_rect(u32 x, u32 y, u32 w, u32 h, u32 color);
void draw_bmp(const u8* data, u32 size, i32 x, i32 y);
bool draw_bmp_centered(const u8* data, u32 size);

void pointer_set(i32 x, i32 y);
void pointer_warp(i32 x, i32 y);
void pointer_move(i32 dx, i32 dy);
void pointer_hide();
void pointer_show();
i32 pointer_x();
i32 pointer_y();

// In compositor mode the pointer is part of the back buffer and no longer
// written directly to the physical framebuffer.
void set_compositor(bool enabled);
bool compositor();

// Draw the software pointer into an arbitrary 32 bpp surface (compositor).
void pointer_draw(u32* pixels, u32 stride, u32 width, u32 height);
u32 pointer_width();
u32 pointer_height();

}  // namespace fb
