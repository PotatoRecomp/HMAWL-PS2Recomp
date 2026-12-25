#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace input { struct Pad; }
namespace ps2 { struct CpuContext; }

// The touch controls (src/game/touch_ui.cpp). They show while fingers are used, and go once a gamepad is.
void touch_fonts();
void touch_draw();
bool touch_showing();
void touch_finger(int phase, int64_t id, float x, float y); // 0 down, 1 moved, 2 up; 0 to 1 over the screen
bool touch_back();                                          // Android's Back key: false if there is nothing to leave
void touch_pad(input::Pad& pad);                            // adds what the fingers press
#ifdef _WIN32
bool touch_message(void* hwnd, uint32_t msg, intptr_t lp);  // the mouse as a finger, for trying this out
#endif
void touch_arrows(std::vector<std::array<float, 3>> around); // for the settings' values: left x, right x, y
void touch_frame(ps2::CpuContext& ctx);                     // once a frame of the game's

// The row of a ConsoleFontBox under a point of the game's 640 x 448 picture, measured from its middle; or -1.
int box_row_at(ps2::CpuContext& ctx, uint32_t box, float x, float y);
