#pragma once

#include <cstdint>

namespace ps2 {
struct CpuContext;
}

// What the cheats page of the settings menu turns on. Kept in settings.toml.
struct Cheats {
    bool infinite_gold = false, never_tired = false, never_hungry = false, happy_animals = false;
    uint32_t time = 0;      // the clock: 0 normal, 1 half speed, 2 stopped
    uint32_t run_speed = 0; // 0 normal, 1 one and a half times, 2 twice, 3 three times
    bool time_buttons = false; // R3 stops the clock, L3 starts it
};
extern Cheats cheats;

void apply_cheats(ps2::CpuContext& ctx); // once a frame
bool cheats_ready(ps2::CpuContext& ctx); // save loaded and not on title/load/naming screens

// Done once. Saving the game keeps what they did.
void max_gold(ps2::CpuContext& ctx);
void max_friendship(ps2::CpuContext& ctx);
void all_tools(ps2::CpuContext& ctx);
void master_tools(ps2::CpuContext& ctx);
