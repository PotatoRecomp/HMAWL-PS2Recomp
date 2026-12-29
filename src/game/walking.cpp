// Walking about. The player runs only when the stick is all the way out, 126 of 127, and the game takes 40 off each of its
// axes before it looks. So a stick that goes round in a circle, on a gamepad or a touch screen, ran within 5 degrees of up,
// down, left and right, and went at a third of the speed anywhere else. Here it is how far the stick is out that counts.
#include "../common/cheats.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <iterator>

std::atomic<uint32_t> g_last_walk_vblank{0};

using ps2::mem::read32;
using ps2::mem::read8;
using ps2::mem::write32;
using ps2::mem::write8;

namespace {
constexpr uint32_t kPad = 0x5D9828;             // pointer: the pad as it was read, the stick's bytes at +98 and +99
constexpr uint32_t kStick = 0x76F528;           // what the game made of them, two signed bytes
// The slowest walk indoors and outdoors, of which a run is three times, and how fast the player gets there and stops again.
constexpr uint32_t kPace[] = {0x4D01F0, 0x4D0200, 0x5C32D0};
constexpr float kFull = 127.0f, kFarOut = 115.0f;
constexpr float kRunSpeeds[] = {1.0f, 1.5f, 2.0f, 3.0f};
} // namespace

EE_FUNC(sub_001BA0B0) { // walk as the stick says(player, ...)
    g_last_walk_vblank.store(read32(ctx, 0x5C598Cu), std::memory_order_relaxed);
    const uint32_t pad = read32(ctx, kPad);
    const auto x = int8_t(read8(ctx, kStick)), y = int8_t(read8(ctx, kStick + 1));
    const float length = std::hypot(float(x), float(y));
    const float out = std::hypot(float(read8(ctx, pad + 98)) - 128.0f, float(read8(ctx, pad + 99)) - 128.0f);
    if (length > 0.0f && length < kFull && out >= kFarOut) {
        write8(ctx, kStick, uint8_t(std::lround(float(x) * kFull / length)));
        write8(ctx, kStick + 1, uint8_t(std::lround(float(y) * kFull / length)));
    }
    const float speed = kRunSpeeds[cheats.run_speed < std::size(kRunSpeeds) ? cheats.run_speed : 0];
    uint32_t pace[std::size(kPace)];
    for (size_t i = 0; i < std::size(kPace); i++) {
        pace[i] = read32(ctx, kPace[i]);
        write32(ctx, kPace[i], std::bit_cast<uint32_t>(std::bit_cast<float>(pace[i]) * speed));
    }
    __imp__sub_001BA0B0(ctx);
    for (size_t i = 0; i < std::size(kPace); i++) write32(ctx, kPace[i], pace[i]);
    write8(ctx, kStick, uint8_t(x));
    write8(ctx, kStick + 1, uint8_t(y));
}
