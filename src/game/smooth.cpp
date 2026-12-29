// Sixty pictures a second of a game that moves on thirty times. The clock, the walking and everything else go by the
// frame, so it still does that, and draws once. The SDK shows what it drew twice: first halfway from the step before, then
// as it is (ps2::hw::GsMotion). For that each thing drawn gets a number here, and the matrix that takes it back half a
// step in the picture. VU1 works no harder, and what it is sent is the same but for the numbers.
// What the game bends itself (skin) or places on the picture (2D) stays at thirty.
#include "../common/smooth.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"
#include "hw/gs_hw_stream.h"
#include "hw/vif.h"
#include "kernel/runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <utility>
#include <vector>

bool movie_showing();
bool sixty_fps = true;
float night_brightness = 1.0f;

namespace {
using ps2::mem::read32;
using ps2::mem::write32;

constexpr uint32_t kShared = 0x5C8AE8; // the packet with the camera, for all that is drawn until something in it changes
constexpr uint32_t kVifMark = 0x07000000;

using Matrix = std::array<double, 16>; // in rows, the last one the place; a point is a row, times it
struct Drawn {
    uint32_t what; // mesh, or who draws; 0 the camera
    Matrix at;
    std::pair<uint32_t, double> key() const { return {what, what && at[12] == at[12] ? at[12] : 0}; }
};
std::vector<Drawn> last, now; // last is sorted by what and x
bool halfway = false; // the step being drawn is to be shown twice
uint32_t mesh = 0;    // being drawn
uint32_t marks = 0;   // given out so far
ps2::hw::Vif* vif1 = nullptr;

struct Camera {
    Matrix from_picture; // to the world
    Matrix to_picture;   // from the world, half a step before
    uint32_t mark;       // for what is where it was
} camera;

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix m;
    for (size_t r = 0; r < 16; r += 4)
        for (size_t c = 0; c < 4; ++c) m[r + c] = a[r] * b[c] + a[r + 1] * b[4 + c] + a[r + 2] * b[8 + c] + a[r + 3] * b[12 + c];
    return m;
}

// False if there is none: a thing pressed flat, as shadows are.
bool invert(Matrix a, Matrix& out) {
    out = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (size_t c = 0; c < 4; ++c) {
        size_t p = c;
        double row = 0; // of the ones left, how large the largest is
        for (size_t r = c; r < 4; ++r) {
            if (std::fabs(a[4 * r + c]) > std::fabs(a[4 * p + c])) p = r;
            for (size_t k = c; k < 4; ++k) row = std::fmax(row, std::fabs(a[4 * r + k]));
        }
        if (!(std::fabs(a[4 * p + c]) > row * 1e-9)) return false;
        const double by = 1 / a[4 * p + c];
        for (size_t k = 0; k < 4; ++k) {
            std::swap(a[4 * p + k], a[4 * c + k]), std::swap(out[4 * p + k], out[4 * c + k]);
            a[4 * c + k] *= by, out[4 * c + k] *= by;
        }
        for (size_t r = 0; r < 4; ++r) {
            const double f = a[4 * r + c];
            if (r == c || f == 0) continue;
            for (size_t k = 0; k < 4; ++k) a[4 * r + k] -= f * a[4 * c + k], out[4 * r + k] -= f * out[4 * c + k];
        }
    }
    return true;
}

Matrix load(ps2::CpuContext& ctx, uint32_t address) {
    Matrix m;
    for (uint32_t i = 0; i < 16; ++i) m[i] = std::bit_cast<float>(read32(ctx, address + 4 * i));
    return m;
}

double square(double x) { return x * x; }

// How far apart, too far for one step: a cut, or another thing of the same shape.
double apart(uint32_t what, const Matrix& a, const Matrix& b) {
    // the camera's place is not in its matrix, only where the world's origin is from there
    const auto place = [&](const Matrix& m, size_t i) {
        return what ? m[12 + i] : m[4 * i] * m[12] + m[4 * i + 1] * m[13] + m[4 * i + 2] * m[14];
    };
    double turned = 0, moved = 0;
    for (size_t i = 0; i < 3; ++i) moved += square(place(a, i) - place(b, i));
    if (moved > square(4)) return INFINITY; // most of a field
    for (size_t i = 0; i < 12; ++i) turned += square(a[i] - b[i]);
    return turned > 1 ? INFINITY : turned + moved;
}

// Where it was half a step before, or false if it has not moved.
bool before(uint32_t what, const Matrix& at, Matrix& half) {
    now.push_back({what, at});
    // A field has thousands of things, many of one mesh. Most stand still, at the very same x; for the others it goes out
    // from there both ways, until x alone is further than the nearest so far.
    const auto key = now.back().key();
    const auto from = std::ranges::lower_bound(last, key, {}, &Drawn::key);
    const Matrix* was = nullptr;
    double nearest = square(4) + 2; // more than apart ever says of two that belong together
    const auto look = [&](const Drawn& d) {
        if (d.what != what || square(d.key().second - key.second) > nearest) return false;
        if (const double a = apart(what, at, d.at); a < nearest) nearest = a, was = &d.at;
        return nearest > 0;
    };
    for (auto i = from; i != last.end() && look(*i);) ++i;
    for (auto i = from; i != last.begin() && look(*--i);) {}
    half = at;
    if (!was || nearest == 0) return false;
    for (size_t i = 0; i < 16; ++i) half[i] = (at[i] + (*was)[i]) / 2;
    return true;
}

uint32_t give_mark(const Matrix& m) {
    if (++marks > 0xFFFF) marks = 1;
    auto& to = ps2::hw::g_motion.at(marks);
    for (size_t i = 0; i < 16; ++i) to[i] = float(m[i]);
    return marks;
}
} // namespace

uint32_t smooth_mark() { return vif1 ? vif1->mark() : 0; }

void smooth_step(ps2::CpuContext& ctx, bool on) {
    vif1 = ctx.rt->vif[1].get();
    halfway = on && sixty_fps && !movie_showing();
    ps2::hw::g_motion.on = halfway;
    last.swap(now);
    now.clear();
    std::ranges::stable_sort(last, {}, &Drawn::key);
}

EE_FUNC(sub_0010A540) { // draw a mesh(mesh)
    mesh = ctx.gpr[4].u32[0];
    __imp__sub_0010A540(ctx);
    mesh = 0;
}

EE_FUNC(sub_0010D600) { // packet: where it is drawn from (shared) and where it is
    const uint32_t what = mesh ? mesh : ctx.gpr[31].u32[0];
    const bool new_camera = read32(ctx, kShared) == 0;
    __imp__sub_0010D600(ctx);
    if (new_camera && night_brightness > 1.001f) {
        const uint32_t mgr = read32(ctx, 0x5C5E78u);
        const bool is_outdoors = (mgr != 0u && read32(ctx, mgr + 0x50u) == 4u);
        const uint32_t spkt = read32(ctx, kShared);
        if (is_outdoors && spkt >= 0x100000u && spkt < 0x2000000u) {
            auto rd_f = [&](uint32_t a) { return std::bit_cast<float>(read32(ctx, a)); };
            auto wr_f = [&](uint32_t a, float v) { write32(ctx, a, std::bit_cast<uint32_t>(v)); };
            // kShared + 384 (0x180): VU1 ambient light RGB; +336 (0x150) & +416 (0x1A0): directional light 0 RGB.
            float ar = rd_f(spkt + 384u), ag = rd_f(spkt + 388u), ab = rd_f(spkt + 392u);
            if (std::isfinite(ar) && std::isfinite(ag) && std::isfinite(ab) &&
                ar >= 0.0f && ar <= 1.2f && ag >= 0.0f && ag <= 1.2f && ab >= 0.0f && ab <= 1.2f) {
                const float luma = (ar + ag + ab) * (1.0f / 3.0f);
                // Smoothly engages only when outdoor lighting gets dim (dusk/night/dark rain); 0% at noon (luma ~0.67).
                const float darkness = std::clamp((0.58f - luma) / 0.30f, 0.0f, 1.0f);
                if (darkness > 0.0f) {
                    const float boost = std::clamp(night_brightness - 1.0f, 0.0f, 1.5f) * darkness;
                    wr_f(spkt + 384u, std::min(0.82f, ar * (1.0f + boost * 1.15f) + boost * 0.06f));
                    wr_f(spkt + 388u, std::min(0.85f, ag * (1.0f + boost * 1.15f) + boost * 0.07f));
                    wr_f(spkt + 392u, std::min(0.92f, ab * (1.0f + boost * 1.05f) + boost * 0.08f));

                    float lr = rd_f(spkt + 336u), lg = rd_f(spkt + 340u), lb = rd_f(spkt + 344u);
                    if (std::isfinite(lr) && std::isfinite(lg) && std::isfinite(lb) &&
                        lr >= 0.0f && lr <= 1.5f && lg >= 0.0f && lg <= 1.5f && lb >= 0.0f && lb <= 1.5f) {
                        const float nlr = std::min(0.95f, lr * (1.0f + boost * 0.85f));
                        const float nlg = std::min(0.98f, lg * (1.0f + boost * 0.85f));
                        const float nlb = std::min(1.00f, lb * (1.0f + boost * 0.25f));
                        wr_f(spkt + 336u, nlr); wr_f(spkt + 340u, nlg); wr_f(spkt + 344u, nlb);
                        wr_f(spkt + 416u, nlr); wr_f(spkt + 420u, nlg); wr_f(spkt + 424u, nlb);
                    }
                }
            }
        }
    }
    if (!halfway) return;
    Matrix half, back;
    if (new_camera) {
        const uint32_t packet = read32(ctx, kShared);
        const Matrix at = load(ctx, packet + 16), to_picture = load(ctx, packet + 80);
        const bool moved = before(0, at, half);
        invert(at * to_picture, camera.from_picture);
        camera.to_picture = half * to_picture;
        camera.mark = moved ? give_mark(camera.from_picture * camera.to_picture) : 0;
    }
    const uint32_t packet = ctx.gpr[2].u32[0];
    const Matrix at = load(ctx, packet + 32);
    uint32_t mark = camera.mark;
    if (before(what, at, half) && invert(at, back)) mark = give_mark(camera.from_picture * back * half * camera.to_picture);
    write32(ctx, packet + 8, kVifMark | mark);
}
