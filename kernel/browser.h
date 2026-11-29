#pragma once

#include "draw.h"
#include "types.h"

// Breeze Browser: a small viewer for Breeze Markup documents.
namespace browser {

struct State {
    u8 page;
    u8 history[8];
    u8 history_count;
    u8 history_pos;
    i32 scroll;
};

void init(State& state);
void paint(const fb::DrawTarget& target, i32 x, i32 y, i32 width, i32 height,
           State& state, const char* typed);
void navigate(State& state, const char* input);
bool click(i32 x, i32 y, i32 width, i32 height, State& state, i32 mouse_x,
           i32 mouse_y);

}  // namespace browser
