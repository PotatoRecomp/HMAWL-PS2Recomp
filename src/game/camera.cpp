// The camera outdoors. The game only turns it around the player, with the right stick, and has it look down at the same
// 18 degrees always. Here the stick's other axis raises and lowers it too, and so does a finger on a phone. Places with a
// view of their own, like the houses, keep it.
#include "../common/camera.h"
#include "../common/guest_call.h"
#include "../common/minimap.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>

using ps2::mem::read32;
using ps2::mem::read8;

bool swipe_camera = true;
float swipe_speed = 1.0f;

namespace {
constexpr uint32_t kPad = 0x5D9828;                           // pointer: the pad as it was read
constexpr uint32_t kPressed = 8, kL1 = 4;                     // in there: what went down just now
constexpr uint32_t kStickY = 0x76F52B;                        // what the game made of the right stick, a signed byte, up is more
constexpr uint32_t kVblanks = 0x5C598C;
constexpr uint32_t kSceneState = 0x5C5E78, kSceneNow = 0x50, kOutdoors = 4;
constexpr uint32_t kPitch = 24, kYaw = 28, kSlope = 140, kFree = 152; // in the camera: radians, and whether it may turn

constexpr float kOwnView = -0.5f;                 // the pitch of places with their own view is below this
constexpr float kLowest = -1.22f, kHighest = 0.14f; // from 70 degrees down to 8 up, where the camera is on the ground
constexpr float kStraightDown = -1.48f;           // any further and the picture turns over
constexpr float kOffGround = 0.85f;               // lower than this, the bottom of the picture clips into sloped ground
constexpr float kStickPart = 0.25f;               // of the speed the stick turns at: there is less way to go
constexpr float kSwipe = 2.2f;                    // radians for a finger's way as long as the screen is high
constexpr float kUnits = 65536.0f;

float tilt = 0.0f; // on top of the game's pitch
bool was_swipe_camera = true;
float smooth_pull = 1.0f; // smoothed obstacle pull-in factor (prevents step jitter on slopes)
float smooth_eye_y = 0.0f;
bool has_smooth_eye_y = false;
uint32_t last_eye_vblank = 0;
uint32_t moved = 0; // the vblank the camera last could move
uint32_t followed = 0; // and last followed the player
bool following = false; // it is doing so now
std::atomic<int32_t> swiped_x = 0, swiped_y = 0; // since then, in 1/kUnits

float get(ps2::CpuContext& ctx, uint32_t address) { return std::bit_cast<float>(read32(ctx, address)); }
void put(ps2::CpuContext& ctx, uint32_t address, float value) {
    ps2::mem::write32(ctx, address, std::bit_cast<uint32_t>(value));
}
bool outdoors(ps2::CpuContext& ctx) {
    const uint32_t state = read32(ctx, kSceneState);
    return state != 0 && read32(ctx, state + kSceneNow) == kOutdoors;
}
} // namespace

bool camera_swipe(float x, float y) {
    if (!swipe_camera) return false;
    swiped_x += int32_t(x * kUnits);
    swiped_y += int32_t(y * kUnits);
    return true;
}

EE_FUNC(sub_00226650) { // turn with the right stick(camera)
    const uint32_t camera = ctx.gpr[4].u32[0], now = read32(ctx, kVblanks);
    __imp__sub_00226650(ctx);
    const bool free = read8(ctx, camera + kFree) != 0;
    if (read32(ctx, read32(ctx, kPad) + kPressed) & kL1) tilt = 0.0f; // it also goes behind the player
    if (was_swipe_camera && !swipe_camera) tilt = 0.0f;
    was_swipe_camera = swipe_camera;
    const float x = float(swiped_x.exchange(0)) / kUnits, y = float(swiped_y.exchange(0)) / kUnits;
    if (free) {
        const float up = float(int8_t(read8(ctx, kStickY))) / 256.0f;
        tilt -= up * std::fabs(up) * kStickPart; // the camera goes where the stick does, as the game has it for left and right
        if (now - moved < 30 && swipe_camera) { // else it is from a menu or a house
            put(ctx, camera + kYaw, get(ctx, camera + kYaw) - x * kSwipe * swipe_speed);
            tilt -= y * kSwipe * swipe_speed;
        }
    }
    moved = now;
}

EE_FUNC(sub_001BB2E0) { // set the pitch(camera, radians), at every step
    const uint32_t camera = ctx.gpr[4].u32[0];
    const float pitch = std::bit_cast<float>(ctx.fpr[12]);
    if (pitch > kOwnView && outdoors(ctx) && read8(ctx, camera + kFree) != 0) {
        tilt = std::clamp(tilt, kLowest - pitch, kHighest - pitch);
        ctx.fpr[12] = std::bit_cast<uint32_t>(pitch + tilt);
    }
    __imp__sub_001BB2E0(ctx);
}

EE_FUNC(sub_001BF900) { // lean with the slope(camera, angles)
    const uint32_t camera = ctx.gpr[4].u32[0];
    __imp__sub_001BF900(ctx);
    const float most = kStraightDown - get(ctx, camera + kPitch);
    if (get(ctx, camera + kSlope) < most) put(ctx, camera + kSlope, most);
}

EE_FUNC(sub_001BAEF0) { // follow the player(kind, position), at every step
    following = true;
    __imp__sub_001BAEF0(ctx);
    following = false;
    followed = read32(ctx, kVblanks);
}

// The game keeps the eye out of the ground too, but only after it has made the matrix to draw with. At its own angle the
// eye never gets that low. When tilted below the game's -18 degrees, pull the eye in before solid obstacles (buildings,
// porches, shipping bins, off-bridge drops) and clamp above both terrain (0x19F5B0) and walkable floors (0x19F4D0).
EE_FUNC(sub_003DE9A0) { // keep the eye where the place allows(camera, eye)
    const uint32_t camera = ctx.gpr[4].u32[0], eye = ctx.gpr[5].u32[0];
    __imp__sub_003DE9A0(ctx);
    if (!outdoors(ctx)) return;

    float ex = get(ctx, eye), ey = get(ctx, eye + 4), ez = get(ctx, eye + 8);
    const float tx = get(ctx, camera) + get(ctx, camera + 12);
    const float ty = get(ctx, camera + 4) + get(ctx, camera + 16);
    const float tz = get(ctx, camera + 8) + get(ctx, camera + 20);
    const bool free = read8(ctx, camera + kFree) != 0;
    const uint32_t now = read32(ctx, kVblanks);
    if (now - last_eye_vblank > 15) {
        smooth_pull = 1.0f;
        has_smooth_eye_y = false;
        swiped_x.store(0, std::memory_order_relaxed);
        swiped_y.store(0, std::memory_order_relaxed);
    }
    last_eye_vblank = now;

    if (following && free && get(ctx, camera + kPitch) > kOwnView) {
        float target_pull = 1.0f;
        if (tilt > 0.01f) {
            constexpr int kSteps = 12;
            constexpr float kMinT = 0.12f;
            float t_lo = kMinT, t_hi = 1.0f;
            bool blocked = false;
            for (int i = 1; i <= kSteps; ++i) {
                const float t = kMinT + (1.0f - kMinT) * (float(i) / float(kSteps));
                put(ctx, eye, tx + (ex - tx) * t);
                put(ctx, eye + 4, ty + (ey - ty) * t);
                put(ctx, eye + 8, tz + (ez - tz) * t);
                if ((call_guest(ctx, 0x19F570, {0, eye}) & 0xFFu) == 0u) {
                    t_lo = kMinT + (1.0f - kMinT) * (float(i - 1) / float(kSteps));
                    t_hi = t;
                    blocked = true;
                    break;
                }
            }
            if (blocked) {
                // Refine hit distance with 4 binary-search steps to eliminate discrete step pops.
                for (int b = 0; b < 4; ++b) {
                    const float mid = 0.5f * (t_lo + t_hi);
                    put(ctx, eye, tx + (ex - tx) * mid);
                    put(ctx, eye + 4, ty + (ey - ty) * mid);
                    put(ctx, eye + 8, tz + (ez - tz) * mid);
                    if ((call_guest(ctx, 0x19F570, {0, eye}) & 0xFFu) == 0u) {
                        t_hi = mid;
                    } else {
                        t_lo = mid;
                    }
                }
                target_pull = t_lo;
            }
        }
        // Pull in immediately to prevent clipping; ease out smoothly so hills/edges never jitter.
        if (target_pull < smooth_pull) {
            smooth_pull = target_pull;
        } else {
            smooth_pull += (target_pull - smooth_pull) * 0.18f;
            if (smooth_pull > 0.995f) smooth_pull = 1.0f;
        }
        if (smooth_pull < 1.0f) {
            ex = tx + (ex - tx) * smooth_pull;
            ey = ty + (ey - ty) * smooth_pull;
            ez = tz + (ez - tz) * smooth_pull;
        }

        auto sample_ground = [&](float px, float py, float pz) -> float {
            put(ctx, eye, px);
            put(ctx, eye + 4, py);
            put(ctx, eye + 8, pz);
            float g_cam = 0.0f, g_walk = 0.0f;
            call_guest(ctx, 0x19F5B0, {0, eye}, &g_cam);  // height of the terrain(, position)
            call_guest(ctx, 0x19F4D0, {0, eye}, &g_walk); // height of the walkable floor (bridges, decks, stairs)
            float g = g_cam;
            if (std::isfinite(g_walk) && std::fabs(g_walk - g_cam) < 20.0f) g = std::max(g, g_walk);
            return g;
        };

        float ground = sample_ground(ex, ey, ez);
        const float dx = tx - ex, dz = tz - ez;
        const float hdist = std::sqrt(dx * dx + dz * dz);
        if (hdist > 1.5f) {
            const float step = std::min(1.25f, hdist * 0.25f) / hdist;
            const float g_ahead = sample_ground(ex + dx * step, ey, ez + dz * step);
            if (std::isfinite(g_ahead) && std::fabs(g_ahead - ground) < 10.0f) {
                ground = std::max(ground, g_ahead);
            }
        }
        const float want_y = std::max(ey, ground + kOffGround);
        if (!has_smooth_eye_y || std::fabs(want_y - smooth_eye_y) > 8.0f) {
            smooth_eye_y = want_y;
            has_smooth_eye_y = true;
        } else if (want_y > smooth_eye_y) {
            // Rise quickly to stay above terrain, but without 1-frame spikes.
            smooth_eye_y += (want_y - smooth_eye_y) * 0.55f;
        } else {
            // Descend smoothly when walking downhill to eliminate 30 Hz bounce.
            smooth_eye_y += (want_y - smooth_eye_y) * 0.22f;
        }
        const float final_y = std::max(smooth_eye_y, ground + 0.55f);
        put(ctx, eye, ex);
        put(ctx, eye + 4, final_y);
        put(ctx, eye + 8, ez);
    }

    // Feed real-time player + camera + outdoor NPC positions to the static-texture minimap.
    if (minimap_enabled) {
        float px = get(ctx, 0x794BE0u), pz = get(ctx, 0x794BE8u);
        if (!(px > kMinimapMinX && px < kMinimapMaxX && pz > kMinimapMinZ && pz < kMinimapMaxZ)) {
            px = tx;
            pz = tz;
        }
        static uint32_t npc_frame = 0;
        const bool refresh_npcs = ((npc_frame++ % 6u) == 0u);
        MinimapNpc npcs[kMinimapMaxNpcs];
        int npc_count = -1;
        if (refresh_npcs) {
            npc_count = 0;
            // Outdoor villager actor pool (verified vtable 0x5B8670, self-ptr at +0x0C, pos at +0x40).
            for (uint32_t slot = 0x773000u; slot < 0x778000u && npc_count < kMinimapMaxNpcs; slot += 0x20u) {
                const uint32_t ptr = read32(ctx, slot);
                if (ptr < 0x00A00000u || ptr >= 0x01FF0000u || (ptr & 3u) != 0u) continue;
                if (read32(ctx, ptr) != 0x5B8670u || read32(ctx, ptr + 0x0Cu) != ptr) continue;
                const float nx = get(ctx, ptr + 0x40u);
                const float nz = get(ctx, ptr + 0x48u);
                if (nx > kMinimapMinX && nx < kMinimapMaxX && nz > kMinimapMinZ && nz < kMinimapMaxZ) {
                    npcs[npc_count++] = {nx, nz};
                }
            }
        }
        minimap_update_state(true, px, pz, tx - ex, tz - ez,
                             refresh_npcs ? npcs : nullptr, npc_count);
    }
}

// The nearer the sun is to the middle of the picture, the whiter all of it gets, up to half. That is for the game's own
// angle, from which the sun is at the top edge at most, so it is worked out for that.
EE_FUNC(sub_002DC930) { // how near is the sun to the middle?(, position, position seen from the camera)
    const uint32_t seen = ctx.gpr[6].u32[0], y = read32(ctx, seen + 4);
    const float middle = 224.0f, turn = read32(ctx, kVblanks) - followed < 30 ? tilt : 0.0f;
    put(ctx, seen + 4, middle + (get(ctx, seen + 4) - middle) * std::cos(turn) - get(ctx, seen + 8) * std::sin(turn));
    __imp__sub_002DC930(ctx);
    ps2::mem::write32(ctx, seen + 4, y);
}
