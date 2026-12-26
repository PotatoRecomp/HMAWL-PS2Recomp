// The camera outdoors. The game only turns it around the player, with the right stick, and has it look down at the same
// 18 degrees always. Here the stick's other axis raises and lowers it too, and so does a finger on a phone. Places with a
// view of their own, like the houses, keep it.
#include "../common/camera.h"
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
constexpr uint32_t kPitch = 24, kYaw = 28, kSlope = 140, kFree = 152; // in the camera: radians, and whether it may turn

constexpr float kOwnView = -0.5f;                 // the pitch of places with their own view is below this
constexpr float kLowest = -1.22f, kHighest = 0.14f; // from 70 degrees down to 8 up, where the camera is on the ground
constexpr float kStraightDown = -1.48f;           // any further and the picture turns over
constexpr float kStickPart = 0.25f;               // of the speed the stick turns at: there is less way to go
constexpr float kSwipe = 2.2f;                    // radians for a finger's way as long as the screen is high
constexpr float kUnits = 65536.0f;

float tilt = 0.0f; // on top of the game's pitch
uint32_t moved = 0; // the vblank the camera last could move
std::atomic<int32_t> swiped_x = 0, swiped_y = 0; // since then, in 1/kUnits

float get(ps2::CpuContext& ctx, uint32_t address) { return std::bit_cast<float>(read32(ctx, address)); }
void put(ps2::CpuContext& ctx, uint32_t address, float value) {
    ps2::mem::write32(ctx, address, std::bit_cast<uint32_t>(value));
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
    if (read32(ctx, read32(ctx, kPad) + kPressed) & kL1) tilt = 0.0f; // it also goes behind the player
    const float up = float(int8_t(read8(ctx, kStickY))) / 256.0f;
    tilt -= up * std::fabs(up) * kStickPart; // the camera goes where the stick does, as the game has it for left and right
    const float x = float(swiped_x.exchange(0)) / kUnits, y = float(swiped_y.exchange(0)) / kUnits;
    if (now - moved < 30) { // else it is from a menu or a house
        if (read8(ctx, camera + kFree)) put(ctx, camera + kYaw, get(ctx, camera + kYaw) - x * kSwipe * swipe_speed);
        tilt -= y * kSwipe * swipe_speed;
    }
    moved = now;
}

EE_FUNC(sub_001BB2E0) { // set the pitch(camera, radians), at every step
    const float pitch = std::bit_cast<float>(ctx.fpr[12]);
    if (pitch > kOwnView) {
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
