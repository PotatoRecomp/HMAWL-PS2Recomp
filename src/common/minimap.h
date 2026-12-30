#pragma once

#include <cstdint>

extern bool minimap_enabled;

constexpr float kMinimapMinX = 35.0f;
constexpr float kMinimapMaxX = 305.0f;
constexpr float kMinimapMinZ = 25.0f;
constexpr float kMinimapMaxZ = 265.0f;
constexpr int kMinimapMaxNpcs = 48;

struct MinimapNpc {
    float x = 0.0f;
    float z = 0.0f;
};

void minimap_update_state(bool outdoors, float px, float pz, float cam_dx, float cam_dz,
                          const MinimapNpc* npcs, int npc_count);

void minimap_load_fonts();
void minimap_draw(double fps, int frame_w, int frame_h, const char* backend_name);
bool minimap_consume_open_map();
