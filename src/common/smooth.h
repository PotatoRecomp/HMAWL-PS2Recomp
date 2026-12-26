#pragma once

#include "cpu/ee_context.h"

// 60 pictures a second. Kept in settings.toml.
extern bool sixty_fps;

void smooth_step(ps2::CpuContext& ctx, bool on); // the main loop is about to move the game on, and to draw it
