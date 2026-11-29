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
void pointer_move(i32 dx, i32 dy);
void pointer_hide();
void pointer_show();
i32 pointer_x();
i32 pointer_y();

}  // namespace fb
