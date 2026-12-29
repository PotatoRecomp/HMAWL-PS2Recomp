#pragma once

#include "cpu/ee_context.h"

// 60 pictures a second. Kept in settings.toml.
extern bool sixty_fps;
// Outdoor night ambient/moonlight lift (1.0 = original, up to 2.0 = brighter night without washing out HUD/blacks).
extern float night_brightness;

void smooth_step(ps2::CpuContext& ctx, bool on); // the main loop is about to move the game on, and to draw it
uint32_t smooth_mark(); // of what VU1 is at (ps2::hw::GsMotion), 0 if it does not move. For its thread
