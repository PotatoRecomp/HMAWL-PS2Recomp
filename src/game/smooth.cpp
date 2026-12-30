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
using MatrixF = std::array<float, 16>;
struct Drawn {
    uint32_t what; // mesh, or who draws; 0 the camera
    float sort_x;  // cached key x (0 for camera or NaN)
    MatrixF at;
    std::pair<uint32_t, float> key() const { return {what, sort_x}; }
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
    // Fast path for affine 3x4 transforms (row-vector convention: last column is [0, 0, 0, 1]).
    if (a[3] == 0.0 && a[7] == 0.0 && a[11] == 0.0 && a[15] == 1.0) {
        const double c00 = a[5] * a[10] - a[6] * a[9];
        const double c01 = a[6] * a[8]  - a[4] * a[10];
        const double c02 = a[4] * a[9]  - a[5] * a[8];
        const double det = a[0] * c00 + a[1] * c01 + a[2] * c02;
        const double scale = std::fmax(std::fmax(std::fabs(a[0]), std::fabs(a[5])), std::fabs(a[10]));
        if (std::fabs(det) > scale * scale * scale * 1e-9 && std::fabs(det) > 1e-12) {
            const double inv_det = 1.0 / det;
            out[0] = c00 * inv_det;
            out[1] = (a[2] * a[9]  - a[1] * a[10]) * inv_det;
            out[2] = (a[1] * a[6]  - a[2] * a[5])  * inv_det;
            out[3] = 0.0;
            out[4] = c01 * inv_det;
            out[5] = (a[0] * a[10] - a[2] * a[8])  * inv_det;
            out[6] = (a[2] * a[4]  - a[0] * a[6])  * inv_det;
            out[7] = 0.0;
            out[8] = c02 * inv_det;
            out[9] = (a[1] * a[8]  - a[0] * a[9])  * inv_det;
            out[10] = (a[0] * a[5] - a[1] * a[4])  * inv_det;
            out[11] = 0.0;
            out[12] = -(a[12] * out[0] + a[13] * out[4] + a[14] * out[8]);
            out[13] = -(a[12] * out[1] + a[13] * out[5] + a[14] * out[9]);
            out[14] = -(a[12] * out[2] + a[13] * out[6] + a[14] * out[10]);
            out[15] = 1.0;
            return true;
        }
        return false;
    }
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

MatrixF load_f(ps2::CpuContext& ctx, uint32_t address) {
    MatrixF m;
    for (uint32_t i = 0; i < 16; ++i) m[i] = std::bit_cast<float>(read32(ctx, address + 4 * i));
    return m;
}

Matrix widen(const MatrixF& f) {
    Matrix m;
    for (size_t i = 0; i < 16; ++i) m[i] = f[i];
    return m;
}

float square_f(float x) { return x * x; }

// How far apart, too far for one step: a cut, or another thing of the same shape.
float apart(uint32_t what, const MatrixF& a, const MatrixF& b) {
    // the camera's place is not in its matrix, only where the world's origin is from there
    const auto place = [&](const MatrixF& m, size_t i) {
        return what ? m[12 + i] : m[4 * i] * m[12] + m[4 * i + 1] * m[13] + m[4 * i + 2] * m[14];
    };
    float turned = 0, moved = 0;
    for (size_t i = 0; i < 3; ++i) moved += square_f(place(a, i) - place(b, i));
    if (moved > 16.0f) return INFINITY; // most of a field
    for (size_t i = 0; i < 12; ++i) turned += square_f(a[i] - b[i]);
    return turned > 1.0f ? INFINITY : turned + moved;
}

// Where it was half a step before, or false if it has not moved.
bool before(uint32_t what, const MatrixF& at, Matrix& half) {
    const float sx = (what && at[12] == at[12]) ? at[12] : 0.0f;
    now.push_back({what, sx, at});
    // A field has thousands of things, many of one mesh. Most stand still, at the very same x; for the others it goes out
    // from there both ways, until x alone is further than the nearest so far.
    const auto key = std::pair<uint32_t, float>{what, sx};
    const auto from = std::lower_bound(last.begin(), last.end(), key,
        [](const Drawn& d, const std::pair<uint32_t, float>& k) { return d.key() < k; });
    const MatrixF* was = nullptr;
    float nearest = 18.0f; // more than apart ever says of two that belong together (4^2 + 2)
    const auto look = [&](const Drawn& d) {
        if (d.what != what || square_f(d.sort_x - sx) > nearest) return false;
        if (const float a = apart(what, at, d.at); a < nearest) nearest = a, was = &d.at;
        return nearest > 0.0f;
    };
    for (auto i = from; i != last.end() && look(*i);) ++i;
    for (auto i = from; i != last.begin() && look(*--i);) {}
    if (!was || nearest == 0.0f) return false;
    for (size_t i = 0; i < 16; ++i) half[i] = (double(at[i]) + double((*was)[i])) * 0.5;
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
    static uint32_t prev_scene = ~0u;
    static int scene_settle = 0;
    const uint32_t mgr = read32(ctx, 0x5C5E78u);
    const uint32_t scene = mgr ? read32(ctx, mgr + 0x50u) : 0u;
    if (scene != prev_scene) {
        prev_scene = scene;
        scene_settle = 4;
        last.clear();
        now.clear();
    }
    if (scene_settle > 0) --scene_settle;
    halfway = on && sixty_fps && !movie_showing() && (scene_settle == 0);
    ps2::hw::g_motion.on = halfway;
    last.swap(now);
    now.clear();
    std::sort(last.begin(), last.end(), [](const Drawn& a, const Drawn& b) { return a.key() < b.key(); });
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
        const MatrixF at_f = load_f(ctx, packet + 16);
        const Matrix at = widen(at_f), to_picture = load(ctx, packet + 80);
        const bool moved = before(0, at_f, half);
        invert(at * to_picture, camera.from_picture);
        camera.to_picture = (moved ? half : at) * to_picture;
        camera.mark = moved ? give_mark(camera.from_picture * camera.to_picture) : 0;
    }
    const uint32_t packet = ctx.gpr[2].u32[0];
    const MatrixF at_f = load_f(ctx, packet + 32);
    uint32_t mark = camera.mark;
    if (before(what, at_f, half) && invert(widen(at_f), back)) mark = give_mark(camera.from_picture * back * half * camera.to_picture);
    write32(ctx, packet + 8, kVifMark | mark);
}
