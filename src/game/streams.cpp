// Streamed sounds (ADX: music, doors, animals). The host plays them, so nothing empties the buffer the game's own CRI
// library fills for the sound processor and a stream never got to its end. The game keeps one of its 16 sound objects for
// every effect that still plays: after 16 streamed ones there were no footsteps, voices or animals left, only music.
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

using ps2::mem::read16;
using ps2::mem::read32;
using ps2::mem::read8;

namespace {
constexpr uint32_t kVblanks = 0x4A057C; // counted by the library, 60 a second
constexpr uint32_t kPlaying = 3, kEnded = 5;
constexpr uint64_t kTail = 15;          // vblanks for the host to get to the end as well
} // namespace

EE_FUNC(sub_00121538) { // ADXT_GetStat(stream)
    const uint32_t stream = ctx.gpr[4].u32[0];
    __imp__sub_00121538(ctx);
    if (!stream || ctx.gpr[2].u32[0] != kPlaying || read8(ctx, stream + 114)) return; // +114: paused
    const uint32_t decoder = read32(ctx, stream + 4), header = decoder ? read32(ctx, decoder + 4) : 0;
    if (!header || int16_t(read16(ctx, header + 36)) > 0) return; // loops
    const uint32_t rate = read32(ctx, header + 20), samples = read32(ctx, header + 24);
    const uint64_t played = read32(ctx, kVblanks) - read32(ctx, stream + 160);
    if (rate && played > kTail && (played - kTail) * rate >= uint64_t(samples) * 60) ctx.gpr[2].u64[0] = kEnded;
}
