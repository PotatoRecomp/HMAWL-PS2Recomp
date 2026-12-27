#pragma once

#include <cstdint>

namespace input {
struct Pad;
}
namespace ps2 {
struct CpuContext;
}

// The settings menu drawn by the game: F10, or L3 and R3 together. Both stand in for the SDK menu's of the same kind
// (app::GameInfo) and pass on what is not theirs.
bool settings_message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void settings_pad(int port, input::Pad& pad);
uint16_t settings_touch_buttons(); // these have a use now: on the touch pad even if hidden there
// For the SDK's menu: the game does this on its own thread, as soon as the player is walking around.
void ask_game(void (*cheat)(ps2::CpuContext& ctx));
