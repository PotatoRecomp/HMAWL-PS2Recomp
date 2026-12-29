// The game sends VU1 its meshes in batches of 48 vertices, and of a large one, such as the ground, most lie outside
// the picture: half of all batches in the village. VU1 would light and project them and the GS then drop every
// triangle. Here such a batch is known by its places alone and goes no further.
#include "../common/smooth.h"
#include "cpu/ee_context.h"
#include "cpu/vu_native.h"
#include "hw/gs_hw_stream.h"
#include "hw/vu_program.h"

#include <array>
#include <cfloat>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
extern "C" const ps2::vu::Program EEVu1Programs[];
#endif

namespace {
using namespace ps2::vu::nat;

constexpr uint32_t kFirst = 3, kSize = 4;   // of the vertices in a batch, in quadwords: place, colour, texture, normal
constexpr uint32_t kMask = 0x3FF0;           // of VU1's memory
constexpr uint32_t kBufferA = 0xC4, kBufferB = 0x262;
constexpr uint32_t kSent = 0x2D88;          // where every batch ends, after its XGKICK

template <int L>
F all(F v) { return __builtin_shufflevector(v, v, L, L, L, L); }

// Whether all of a batch lies beyond one side of the picture, or behind the camera. A place times rows is x y z w, not yet
// divided by w. What the GS cuts out is 640 by 448 around 2048, 2048; the rest is room for rounding.
template <bool kFixed>
bool misses(const uint8_t* data, uint32_t top, uint32_t count, const F (&rows)[4]) {
    constexpr float kWide = 320 + 16, kHigh = 224 + 16;
    F side[4]; // how far inside the left, right, top and bottom
    for (int i = 0; i < 4; ++i) {
        const F r = rows[i];
        side[i] = F{r[0], -r[0], r[1], -r[1]} + r[3] * F{kWide - 2048, kWide + 2048, kHigh - 2048, kHigh + 2048};
    }
    F most = F{} - FLT_MAX, front = most;
    for (uint32_t i = 0; i < count; ++i) {
        const U at = ld(data, kMask, top + kFirst + kSize * i);
        const F p = f(kFixed ? itof0(at) : at);
        const F in = all<0>(p) * side[0] + all<1>(p) * side[1] + all<2>(p) * side[2] + side[3];
        most = __builtin_elementwise_max(most, in);
        front = __builtin_elementwise_max(front, in + __builtin_shufflevector(in, in, 1, 0, 3, 2)); // w, times the width
        if (i % 8 == 7 && __builtin_reduce_min(most) >= 0 && front[0] > 0) return false;
    }
    return __builtin_reduce_min(most) < 0 || front[0] <= 0;
}

const ps2::vu::Program* programs() {
#if defined(_WIN32)
    return reinterpret_cast<const ps2::vu::Program*>(GetProcAddress(GetModuleHandleW(L"HMAWL.dll"), "EEVu1Programs"));
#else
    return EEVu1Programs;
#endif
}

ps2::vu::ProgramFn original(uint64_t hash) {
    const ps2::vu::Program* p = programs();
    while (p->hash != hash) ++p;
    return p->fn;
}

// A batch program, and how VU1 is left by it as far as the next one can tell: the last two vertices of the strip at the
// start of the other buffer, and where to go on, at kSetup if the batch says that something else follows.
template <uint64_t kHash, uint32_t kEntry, uint32_t kSetup, bool kFixed>
bool batch(ps2::vu::State& vs, ps2::vu::Run& vr) {
    static const ps2::vu::ProgramFn draw = original(kHash);
    const uint32_t top = vs.top & 0x3FF, count = ld(vs.data, kMask, top)[0] & 0x7FFF;
    F rows[4];
    for (int i = 0; i < 4; ++i) rows[i] = f(cl(get(vs.vf[27 + i])));
    if (kFixed) {
        const F scale = f(cl(get(vs.vf[18]))) * (1.0f / 4096.0f);
        for (int i = 0; i < 3; ++i) rows[i] *= scale[i];
    }
    if (vs.xgkick_pending || !misses<kFixed>(vs.data, top, count, rows)) return draw(vs, vr);
    if (const uint32_t mark = smooth_mark()) { // shown half a step before too
        const std::array<float, 16>& m = ps2::hw::g_motion.at(mark);
        F half[4];
        for (F& to : half) {
            const F r = rows[&to - half];
            to = F{};
            for (int c = 0; c < 4; ++c) to += r[c] * F{m[4 * c], m[4 * c + 1], m[4 * c + 2], m[4 * c + 3]};
        }
        if (!misses<kFixed>(vs.data, top, count, half)) return draw(vs, vr);
    }
    const uint32_t next = top != kBufferA ? kBufferA : kBufferB;
    for (uint32_t i = kFirst; i < kFirst + 2 * kSize; ++i) {
        U v = ld(vs.data, kMask, top + 48 * kSize + i);
        if (i % kSize == 0) v[3] = 1; // the second quadword of each
        st<15>(vs.data, kMask, next + i, v);
    }
    vs.vi[15] = (ld(vs.data, kMask, top + 2)[0] & 0xFFFF) ? kSetup / 8 : kEntry / 8;
    vs.vi[26] = kSent / 8;
    vr.pc = kSent;
    return true;
}

#define BATCH(hash, entry, setup, fixed) const ps2::hw::VuProgramRegistrar r_##hash(hash, entry, &batch<hash, entry, setup, fixed>)
BATCH(0xDEBE3142EF5755E7, 0x2B8, 0x240, true);
BATCH(0x653D73134E3BEB37, 0x2B8, 0x240, true);
BATCH(0x20E008907CEC82C3, 0x2B8, 0x240, true);
BATCH(0x8544FFAF1B45E9E1, 0x230, 0x1E0, true);
BATCH(0x07EF5DD3507BA336, 0x230, 0x1E0, true);
BATCH(0xD2319101C37A36FC, 0x230, 0x1E0, true);
BATCH(0x05602525160747EC, 0x3B0, 0x318, true);
BATCH(0x76998C9543F46ADF, 0x2B8, 0x240, false);
BATCH(0xB791E49F60CCE9B9, 0x2B8, 0x240, false);
BATCH(0xA6CD594664624702, 0x2B8, 0x240, false);
BATCH(0xE6535B5AA66A35DC, 0x230, 0x1E0, false);
BATCH(0xB03BB016A8B6A43F, 0x230, 0x1E0, false);
}
