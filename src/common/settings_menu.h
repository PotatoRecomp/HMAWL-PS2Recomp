#pragma once

#include <cstdint>

namespace input {
struct Pad;
}

// The settings menu drawn by the game: F10, or L3 and R3 together. Both stand in for the SDK menu's of the same kind
// (app::GameInfo) and pass on what is not theirs.
bool settings_message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void settings_pad(int port, input::Pad& pad);

// For the touch controls.
bool settings_shown();
bool settings_toggle(); // false if it cannot show now
void settings_back();
void settings_tap(float x, float y); // on the game's 640 x 448 picture, from its middle
