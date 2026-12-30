#include "minimap.h"
#include "minimap_map_data.h"
#include "language.h"
#include "app/app.h"
#include "app/menu.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <mutex>

#ifdef PS2RECOMP_ANDROID
#include "android/touch.h"
namespace ps2::android_host {
bool MenuOpen();
}
#endif

bool minimap_enabled = true;

namespace {

struct Landmark {
    float x;
    float z;
    const char* short_en;
    const char* short_id;
    uint32_t color; // IM_COL32
};

// Coordinates verified from SLUS_211.71 ELF door table (0x54341C) and live outdoor probes.
const Landmark kLandmarks[] = {
    {168.0f, 124.0f, "Farm",     "Ladang",       IM_COL32(238, 178, 42, 255)},
    {278.0f, 214.0f, "Vesta's",  "Toko Vesta",   IM_COL32(76, 168, 72, 255)},
    {279.0f, 113.0f, "Dig Site", "Situs Galian", IM_COL32(215, 125, 48, 255)},
    {231.0f, 47.0f,  "Villa",    "Vila Romana",  IM_COL32(168, 92, 196, 255)},
    {140.0f, 88.0f,  "Blue Bar", "Blue Bar",     IM_COL32(62, 134, 206, 255)},
    {140.0f, 130.0f, "Inn",      "Penginapan",   IM_COL32(212, 86, 86, 255)},
    {156.0f, 74.0f,  "Village",  "Desa",         IM_COL32(158, 140, 116, 255)},
    {123.0f, 218.0f, "Daryl",    "Lab Daryl",    IM_COL32(72, 164, 184, 255)},
    {98.0f,  146.0f, "Cody",     "Studio Cody",  IM_COL32(198, 134, 72, 255)},
    {76.0f,  63.0f,  "Beach",    "Pantai",       IM_COL32(56, 152, 208, 255)},
    {158.0f, 222.0f, "Bridge",   "Jembatan",     IM_COL32(166, 118, 66, 255)},
};

struct State {
    std::mutex lock;
    bool outdoors = false;
    float px = 168.0f;
    float pz = 124.0f;
    float cam_dx = 0.0f;
    float cam_dz = -1.0f;
    int npc_count = 0;
    std::array<MinimapNpc, kMinimapMaxNpcs> npcs{};
    std::chrono::steady_clock::time_point last_update{};
};

State g_state;
std::atomic<bool> g_open_native_map{false};
ImFont* g_map_font = nullptr;
bool g_map_atlas_ready = false;
float g_map_u0 = 0.0f, g_map_v0 = 0.0f, g_map_u1 = 0.0f, g_map_v1 = 0.0f;

void draw_leaf(ImDrawList* dl, ImVec2 base, float angle, float len, float wid, uint32_t fill, uint32_t rim) {
    const float ca = std::cos(angle), sa = std::sin(angle);
    const float px = -sa, py = ca;
    ImVec2 tip(base.x + ca * len, base.y + sa * len);
    ImVec2 left(base.x + ca * (len * 0.45f) + px * wid, base.y + sa * (len * 0.45f) + py * wid);
    ImVec2 right(base.x + ca * (len * 0.45f) - px * wid, base.y + sa * (len * 0.45f) - py * wid);
    ImVec2 pts[4] = {base, left, tip, right};
    dl->AddConvexPolyFilled(pts, 4, fill);
    dl->AddPolyline(pts, 4, rim, ImDrawFlags_Closed, 1.1f);
}

// Rustic HMAWL wooden chalkboard frame with hanging twine rope, beveled cedar planks, corner pegs, and ivy vines.
void draw_wood_frame(ImDrawList* dl, ImVec2 outer0, ImVec2 outer1, float border) {
    // Hanging twine rope above top-center
    const float cx = (outer0.x + outer1.x) * 0.5f;
    const float span = std::min((outer1.x - outer0.x) * 0.28f, 44.0f);
    const ImVec2 apex(cx, std::max(2.0f, outer0.y - border * 1.9f));
    const ImVec2 lpt(cx - span, outer0.y + 1.0f);
    const ImVec2 rpt(cx + span, outer0.y + 1.0f);
    dl->AddLine(lpt, apex, IM_COL32(62, 40, 20, 220), 3.2f);
    dl->AddLine(rpt, apex, IM_COL32(62, 40, 20, 220), 3.2f);
    dl->AddLine(lpt, apex, IM_COL32(214, 182, 126, 240), 1.6f);
    dl->AddLine(rpt, apex, IM_COL32(214, 182, 126, 240), 1.6f);
    dl->AddCircleFilled(apex, 2.8f, IM_COL32(92, 62, 34, 240));

    // Soft drop shadow
    dl->AddRectFilled(ImVec2(outer0.x + 3.0f, outer0.y + 4.0f),
                      ImVec2(outer1.x + 3.0f, outer1.y + 4.0f),
                      IM_COL32(14, 10, 6, 130), 8.0f);

    // Outer cedar wood plank body
    dl->AddRectFilled(outer0, outer1, IM_COL32(184, 132, 74, 250), 7.0f);

    // Top & left sunlit bevel highlights
    dl->AddLine(ImVec2(outer0.x + 5.0f, outer0.y + 1.8f), ImVec2(outer1.x - 5.0f, outer0.y + 1.8f),
                IM_COL32(232, 188, 126, 230), 2.0f);
    dl->AddLine(ImVec2(outer0.x + 1.8f, outer0.y + 5.0f), ImVec2(outer0.x + 1.8f, outer1.y - 5.0f),
                IM_COL32(224, 178, 118, 220), 2.0f);

    // Bottom & right shaded bevel
    dl->AddLine(ImVec2(outer0.x + 5.0f, outer1.y - 1.8f), ImVec2(outer1.x - 5.0f, outer1.y - 1.8f),
                IM_COL32(118, 74, 34, 235), 2.2f);
    dl->AddLine(ImVec2(outer1.x - 1.8f, outer0.y + 5.0f), ImVec2(outer1.x - 1.8f, outer1.y - 5.0f),
                IM_COL32(118, 74, 34, 235), 2.2f);

    // Subtle woodgrain lines
    const float gy_top = outer0.y + border * 0.55f;
    const float gy_bot = outer1.y - border * 0.45f;
    dl->AddLine(ImVec2(outer0.x + border, gy_top), ImVec2(outer1.x - border, gy_top),
                IM_COL32(142, 92, 46, 120), 1.0f);
    dl->AddLine(ImVec2(outer0.x + border, gy_bot), ImVec2(outer1.x - border, gy_bot),
                IM_COL32(142, 92, 46, 120), 1.0f);

    // Dark bark outer outline
    dl->AddRect(outer0, outer1, IM_COL32(62, 36, 16, 250), 7.0f, 0, 2.0f);

    // 4 corner wooden pegs
    const float peg_r = std::clamp(border * 0.28f, 1.8f, 3.0f);
    const float po = border * 0.52f;
    const ImVec2 pegs[4] = {
        {outer0.x + po, outer0.y + po},
        {outer1.x - po, outer0.y + po},
        {outer0.x + po, outer1.y - po},
        {outer1.x - po, outer1.y - po},
    };
    for (const ImVec2& pg : pegs) {
        dl->AddCircleFilled(pg, peg_r, IM_COL32(82, 48, 22, 240));
        dl->AddCircleFilled(ImVec2(pg.x - 0.5f, pg.y - 0.5f), peg_r * 0.45f, IM_COL32(215, 174, 120, 200));
    }

    // Inner dark recessed lip
    const ImVec2 inner0(outer0.x + border, outer0.y + border);
    const ImVec2 inner1(outer1.x - border, outer1.y - border);
    dl->AddRect(ImVec2(inner0.x - 1.0f, inner0.y - 1.0f),
                ImVec2(inner1.x + 1.0f, inner1.y + 1.0f),
                IM_COL32(68, 40, 18, 245), 3.0f, 0, 1.6f);

    // Green ivy vine curling around corners
    const float s = std::clamp(border / 7.0f, 0.85f, 1.45f);
    const uint32_t stem_col = IM_COL32(46, 98, 38, 240);
    const uint32_t leaf_hi = IM_COL32(114, 186, 72, 245);
    const uint32_t leaf_lo = IM_COL32(74, 146, 52, 245);
    const uint32_t leaf_rim = IM_COL32(34, 72, 26, 230);

    ImVec2 tr_vine[4] = {
        {outer1.x - 26.0f * s, outer0.y + 2.0f * s},
        {outer1.x - 10.0f * s, outer0.y + 1.0f * s},
        {outer1.x - 2.0f * s,  outer0.y + 10.0f * s},
        {outer1.x - 3.0f * s,  outer0.y + 28.0f * s},
    };
    dl->AddPolyline(tr_vine, 4, stem_col, 0, 2.0f * s);
    draw_leaf(dl, tr_vine[1], -0.6f, 10.0f * s, 4.2f * s, leaf_hi, leaf_rim);
    draw_leaf(dl, tr_vine[2],  0.3f, 11.0f * s, 4.5f * s, leaf_lo, leaf_rim);
    draw_leaf(dl, tr_vine[3],  1.2f,  9.5f * s, 4.0f * s, leaf_hi, leaf_rim);

    ImVec2 bl_vine[3] = {
        {outer0.x + 2.5f * s,  outer1.y - 20.0f * s},
        {outer0.x + 3.0f * s,  outer1.y - 5.0f * s},
        {outer0.x + 18.0f * s, outer1.y - 2.5f * s},
    };
    dl->AddPolyline(bl_vine, 3, stem_col, 0, 1.8f * s);
    draw_leaf(dl, bl_vine[0], -2.2f, 8.5f * s, 3.8f * s, leaf_lo, leaf_rim);
    draw_leaf(dl, bl_vine[1],  2.4f, 9.5f * s, 4.0f * s, leaf_hi, leaf_rim);
}

void draw_player_and_cone(ImDrawList* dl, ImVec2 center, float cam_dx, float cam_dz, float scale) {
    float len = std::sqrt(cam_dx * cam_dx + cam_dz * cam_dz);
    float fx = (len > 1e-4f) ? (cam_dx / len) : 0.0f;
    float fz = (len > 1e-4f) ? (cam_dz / len) : -1.0f;
    const float rx = -fz;
    const float rz = fx;

    const float cone_len = 24.0f * scale;
    const float cone_half = 12.0f * scale;
    ImVec2 c1(center.x + fx * cone_len + rx * cone_half, center.y + fz * cone_len + rz * cone_half);
    ImVec2 c2(center.x + fx * cone_len - rx * cone_half, center.y + fz * cone_len - rz * cone_half);
    dl->AddTriangleFilled(center, c1, c2, IM_COL32(255, 244, 175, 85));

    const float tip = 8.5f * scale;
    const float back = 5.5f * scale;
    const float wing = 5.5f * scale;
    ImVec2 p_tip(center.x + fx * tip, center.y + fz * tip);
    ImVec2 p_left(center.x - fx * back + rx * wing, center.y - fz * back + rz * wing);
    ImVec2 p_right(center.x - fx * back - rx * wing, center.y - fz * back - rz * wing);
    dl->AddTriangleFilled(p_tip, p_left, p_right, IM_COL32(255, 224, 68, 255));
    dl->AddTriangle(p_tip, p_left, p_right, IM_COL32(58, 32, 12, 245), 1.8f);
}

} // namespace

void minimap_load_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    // Preserve SDK menu's default font as index 0.
    if (io.Fonts->Fonts.empty()) {
        io.Fonts->AddFontDefault();
    }
#ifdef PS2RECOMP_ANDROID
    const char* candidates[] = {
        "/system/fonts/Roboto-Bold.ttf",
        "/system/fonts/Roboto-Medium.ttf",
        "/system/fonts/DroidSans-Bold.ttf",
        "/system/fonts/NotoSans-Bold.ttf",
    };
#else
    const char* candidates[] = {
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\seguisb.ttf",
        "C:\\Windows\\Fonts\\comicbd.ttf",
        "C:\\Windows\\Fonts\\arialbd.ttf",
    };
#endif
    for (const char* path : candidates) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(path, 22.0f)) {
                g_map_font = f;
                break;
            }
        }
    }

    // Pack the static 384x384 Forget-Me-Not Valley relief map directly into ImGui's font atlas
    // so drawing the entire map is literally 1 textured quad with 0 extra texture binds or draw calls!
    const int rect_id = io.Fonts->AddCustomRectRegular(kMinimapTexW, kMinimapTexH);
    io.Fonts->Build();
    unsigned char* pixels = nullptr;
    int tex_w = 0, tex_h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &tex_w, &tex_h);
    if (pixels && tex_w > 0 && tex_h > 0 && rect_id >= 0) {
        if (const ImFontAtlasCustomRect* rect = io.Fonts->GetCustomRectByIndex(rect_id)) {
            int px_idx = 0;
            const int total_px = kMinimapTexW * kMinimapTexH;
            constexpr size_t rle_len = sizeof(kMinimapRle);
            for (size_t i = 0; i + 1 < rle_len && px_idx < total_px; i += 2) {
                const int run = kMinimapRle[i];
                const int pal = kMinimapRle[i + 1] * 3;
                const uint8_t r = kMinimapPalette[pal + 0];
                const uint8_t g = kMinimapPalette[pal + 1];
                const uint8_t b = kMinimapPalette[pal + 2];
                for (int k = 0; k < run && px_idx < total_px; ++k, ++px_idx) {
                    const int x = rect->X + (px_idx % kMinimapTexW);
                    const int y = rect->Y + (px_idx / kMinimapTexW);
                    unsigned char* dst = pixels + (size_t(y) * size_t(tex_w) + size_t(x)) * 4u;
                    dst[0] = r;
                    dst[1] = g;
                    dst[2] = b;
                    dst[3] = 245;
                }
            }
            // Inset half a texel so linear filtering never bleeds outside the custom rect.
            g_map_u0 = (float(rect->X) + 0.5f) / float(tex_w);
            g_map_v0 = (float(rect->Y) + 0.5f) / float(tex_h);
            g_map_u1 = (float(rect->X + rect->Width) - 0.5f) / float(tex_w);
            g_map_v1 = (float(rect->Y + rect->Height) - 0.5f) / float(tex_h);
            g_map_atlas_ready = true;
        }
    }
}

void minimap_update_state(bool outdoors, float px, float pz, float cam_dx, float cam_dz,
                          const MinimapNpc* npcs, int npc_count) {
    std::lock_guard lk(g_state.lock);
    g_state.outdoors = outdoors;
    if (outdoors) {
        g_state.px = px;
        g_state.pz = pz;
        g_state.cam_dx = cam_dx;
        g_state.cam_dz = cam_dz;
        if (npcs && npc_count >= 0) {
            g_state.npc_count = std::min(npc_count, kMinimapMaxNpcs);
            for (int i = 0; i < g_state.npc_count; ++i) g_state.npcs[i] = npcs[i];
        }
        g_state.last_update = std::chrono::steady_clock::now();
    }
}

void minimap_draw(double, int, int, const char*) {
    if (!minimap_enabled) return;

    bool editing_layout = false;
    bool picked_layout = false;
    bool hidden_layout = false;
    bool has_touch_box = false;
    float ov_cx = 0.240f, ov_cy = 0.195f, ov_size_h = 0.285f;
#ifdef PS2RECOMP_ANDROID
    touch::OverlayBox ov{};
    if (touch::GetOverlayBox("minimap", ov)) {
        has_touch_box = true;
        ov_cx = ov.x;
        ov_cy = ov.y;
        ov_size_h = ov.size_h;
        hidden_layout = ov.hidden;
        editing_layout = ov.editing;
        picked_layout = ov.picked;
    }
    if (!editing_layout && (ps2::android_host::MenuOpen() || hidden_layout)) return;
#endif
    if (!editing_layout && (app::Paused() || app::menu::Open())) return;

    // Snapshot state under lock
    float px = 168.0f, pz = 124.0f, cam_dx = 0.0f, cam_dz = -1.0f;
    int npc_count = 0;
    std::array<MinimapNpc, kMinimapMaxNpcs> npcs{};
    {
        std::lock_guard lk(g_state.lock);
        const auto age_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - g_state.last_update).count();
        if (!editing_layout && (!g_state.outdoors || age_ms >= 500)) return;
        if (g_state.outdoors) {
            px = g_state.px;
            pz = g_state.pz;
            cam_dx = g_state.cam_dx;
            cam_dz = g_state.cam_dz;
            npc_count = g_state.npc_count;
            for (int i = 0; i < npc_count; ++i) npcs[i] = g_state.npcs[i];
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;
    if (sw < 100.0f || sh < 100.0f) return;

    const bool is_id = (game_language == 1);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = g_map_font ? g_map_font : ImGui::GetFont();
    const float ui_s = std::clamp(sh / 720.0f, 0.78f, 1.8f);

    float mini_size = std::clamp(sh * 0.285f, 144.0f, 260.0f);
    float mini_x = 18.0f;
    float mini_y = 20.0f;
    if (has_touch_box) {
        mini_size = std::clamp(ov_size_h * sh, 84.0f, sh * 0.65f);
        mini_x = std::clamp(ov_cx * sw - mini_size * 0.5f, 4.0f, std::max(4.0f, sw - mini_size - 4.0f));
        mini_y = std::clamp(ov_cy * sh - mini_size * 0.5f, 4.0f, std::max(4.0f, sh - mini_size - 4.0f));
    }
    const float frame_b = std::clamp(mini_size * 0.036f, 4.5f, 11.0f);
    const ImVec2 outer0(mini_x, mini_y);
    const ImVec2 outer1(mini_x + mini_size, mini_y + mini_size);
    const ImVec2 m0(outer0.x + frame_b, outer0.y + frame_b);
    const ImVec2 m1(outer1.x - frame_b, outer1.y - frame_b);
    const float inner_size = m1.x - m0.x;

    draw_wood_frame(dl, outer0, outer1, frame_b);

    // Forest backdrop behind map edges
    dl->AddRectFilled(m0, m1, IM_COL32(56, 74, 48, 240), 2.0f);
    dl->PushClipRect(m0, m1, true);

    const float half_span = 68.0f;
    const float wx0 = px - half_span;
    const float wx1 = px + half_span;
    const float wz0 = pz - half_span;
    const float wz1 = pz + half_span;

    // Draw the ENTIRE static 384x384 Forget-Me-Not Valley map as 1 single textured quad!
    if (g_map_atlas_ready && io.Fonts->TexID) {
        const float map_w_world = kMinimapMaxX - kMinimapMinX;
        const float map_h_world = kMinimapMaxZ - kMinimapMinZ;
        const float cx0 = std::max(wx0, kMinimapMinX);
        const float cx1 = std::min(wx1, kMinimapMaxX);
        const float cz0 = std::max(wz0, kMinimapMinZ);
        const float cz1 = std::min(wz1, kMinimapMaxZ);
        if (cx1 > cx0 && cz1 > cz0) {
            const ImVec2 q0(
                m0.x + (cx0 - wx0) / (wx1 - wx0) * inner_size,
                m0.y + (cz0 - wz0) / (wz1 - wz0) * inner_size
            );
            const ImVec2 q1(
                m0.x + (cx1 - wx0) / (wx1 - wx0) * inner_size,
                m0.y + (cz1 - wz0) / (wz1 - wz0) * inner_size
            );
            const float u0 = g_map_u0 + ((cx0 - kMinimapMinX) / map_w_world) * (g_map_u1 - g_map_u0);
            const float u1 = g_map_u0 + ((cx1 - kMinimapMinX) / map_w_world) * (g_map_u1 - g_map_u0);
            const float v0 = g_map_v0 + ((cz0 - kMinimapMinZ) / map_h_world) * (g_map_v1 - g_map_v0);
            const float v1 = g_map_v0 + ((cz1 - kMinimapMinZ) / map_h_world) * (g_map_v1 - g_map_v0);
            dl->AddImage(io.Fonts->TexID, q0, q1, ImVec2(u0, v0), ImVec2(u1, v1));
        }
    }

    auto to_mini = [&](float wx, float wz) -> ImVec2 {
        return ImVec2(
            m0.x + (wx - wx0) / (wx1 - wx0) * inner_size,
            m0.y + (wz - wz0) / (wz1 - wz0) * inner_size
        );
    };

    // Real-time outdoor NPC dots
    for (int i = 0; i < npc_count; ++i) {
        const float dx = npcs[i].x - px;
        const float dz = npcs[i].z - pz;
        if (dx * dx + dz * dz < 1.5f * 1.5f) continue;
        if (npcs[i].x < wx0 || npcs[i].x > wx1 || npcs[i].z < wz0 || npcs[i].z > wz1) continue;
        const ImVec2 np = to_mini(npcs[i].x, npcs[i].z);
        dl->AddCircleFilled(np, 3.6f * ui_s, IM_COL32(94, 242, 224, 250));
        dl->AddCircle(np, 3.8f * ui_s, IM_COL32(38, 24, 14, 235), 0, 1.3f);
    }

    // Nearby landmark pins + non-overlapping labels
    const float lbl_px = std::clamp(13.5f * ui_s, 11.5f, 19.0f);
    struct PlacedRect { float x0, y0, x1, y1; };
    PlacedRect placed[16];
    int placed_n = 0;
    for (const auto& lm : kLandmarks) {
        if (lm.x < wx0 + 4.0f || lm.x > wx1 - 4.0f || lm.z < wz0 + 4.0f || lm.z > wz1 - 4.0f) continue;
        const ImVec2 lp = to_mini(lm.x, lm.z);
        dl->AddCircleFilled(lp, 3.8f * ui_s, lm.color);
        dl->AddCircle(lp, 4.0f * ui_s, IM_COL32(46, 26, 12, 240), 0, 1.3f);
        const char* label = is_id ? lm.short_id : lm.short_en;
        const ImVec2 ts = font->CalcTextSizeA(lbl_px, FLT_MAX, 0.0f, label);
        const float tx = std::clamp(lp.x - ts.x * 0.5f, m0.x + 4.0f, m1.x - ts.x - 4.0f);
        const float ty = std::clamp(lp.y - ts.y - 4.5f, m0.y + 14.0f * ui_s, m1.y - ts.y - 4.0f);
        bool overlaps = false;
        for (int j = 0; j < placed_n; ++j) {
            if (tx < placed[j].x1 + 3.0f && tx + ts.x > placed[j].x0 - 3.0f &&
                ty < placed[j].y1 + 2.0f && ty + ts.y > placed[j].y0 - 2.0f) {
                overlaps = true;
                break;
            }
        }
        if (!overlaps && placed_n < 16) {
            placed[placed_n++] = {tx, ty, tx + ts.x, ty + ts.y};
            dl->AddRectFilled(ImVec2(tx - 3.0f, ty - 1.0f), ImVec2(tx + ts.x + 3.0f, ty + ts.y + 1.0f),
                              IM_COL32(42, 28, 16, 175), 3.0f);
            dl->AddText(font, lbl_px, ImVec2(tx, ty), IM_COL32(255, 246, 224, 250), label);
        }
    }

    // Real-time player directional arrow + camera view cone
    draw_player_and_cone(dl, to_mini(px, pz), cam_dx, cam_dz, ui_s);
    dl->PopClipRect();

    // Rustic North medallion pinned on top plank
    const float nr = std::clamp(9.5f * ui_s, 8.0f, 13.0f);
    const ImVec2 n_pos((outer0.x + outer1.x) * 0.5f, outer0.y + frame_b * 0.55f);
    dl->AddCircleFilled(n_pos, nr, IM_COL32(244, 232, 198, 250));
    dl->AddCircle(n_pos, nr, IM_COL32(72, 42, 18, 250), 0, 1.8f);
    const float n_px = std::clamp(13.0f * ui_s, 11.0f, 18.0f);
    const ImVec2 ns = font->CalcTextSizeA(n_px, FLT_MAX, 0.0f, "N");
    dl->AddText(font, n_px, ImVec2(n_pos.x - ns.x * 0.5f, n_pos.y - ns.y * 0.5f),
                IM_COL32(192, 44, 34, 255), "N");

    // Visual highlight when moving/resizing in Android Edit Touch Controls
    if (editing_layout) {
        if (hidden_layout) {
            dl->AddRectFilled(outer0, outer1, IM_COL32(12, 12, 12, 145), 7.0f);
        }
        const uint32_t sel_col = picked_layout ? IM_COL32(255, 130, 120, 255) : IM_COL32(255, 240, 180, 180);
        dl->AddRect(ImVec2(outer0.x - 2.0f, outer0.y - 2.0f),
                    ImVec2(outer1.x + 2.0f, outer1.y + 2.0f),
                    sel_col, 8.0f, 0, picked_layout ? 3.0f : 1.5f);
    } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const ImVec2 mp = io.MousePos;
        if (mp.x >= outer0.x && mp.x <= outer1.x && mp.y >= outer0.y && mp.y <= outer1.y) {
            g_open_native_map.store(true, std::memory_order_relaxed);
        }
    }
}

bool minimap_consume_open_map() {
    return g_open_native_map.exchange(false, std::memory_order_relaxed);
}
