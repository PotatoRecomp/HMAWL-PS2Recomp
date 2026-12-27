// Widescreen 3D: the camera sees as much more to the sides as the picture is wider than the PS2's 4:3.
// The game has one camera (0x1114xx-0x1119xx) for everything it draws, and builds what it culls against from the
// aspect ratio it is given. The 2D is narrowed by the SDK (GameInfo::widescreen_2d). Menus, the title and dreams are
// drawn for 4:3, some with 3D models placed on 2D frames, and stay 4:3.
#include "app/app.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

#include <algorithm>
#include <atomic>
#include <bit>

namespace {
constexpr uint32_t kScaleX = 0x5C8ED8;    // picture units per unit of slope, 1.0
constexpr uint32_t kClipWidth = 0x5C8EF8; // width of the volume VU1 clips triangles to, before kScaleX
constexpr uint32_t kDistance = 0x5C8F30;  // to the projection plane; setting the same value again does nothing

std::atomic<bool> world = false; // walking around, not in a menu; read by the SDK's window thread
std::atomic<bool> naming = false; // giving someone a name, the same
float wide = 1.0f;               // picture width / the PS2's

// Multiplies a float of the game's while one of its functions reads it.
class Scaled {
public:
    Scaled(ps2::CpuContext& ctx, uint32_t address, float factor)
        : ctx_(ctx), address_(address), value_(ps2::mem::read32(ctx, address)) {
        ps2::mem::write32(ctx, address, std::bit_cast<uint32_t>(std::bit_cast<float>(value_) * factor));
    }
    ~Scaled() { ps2::mem::write32(ctx_, address_, value_); }

private:
    ps2::CpuContext& ctx_;
    uint32_t address_, value_;
};

// Moves a picture position away from the centre, or towards it. The PS2's picture is centred on 2048.
void spread(ps2::CpuContext& ctx, uint32_t address, float factor) {
    const float x = std::bit_cast<float>(ps2::mem::read32(ctx, address));
    ps2::mem::write32(ctx, address, std::bit_cast<uint32_t>(2048.0f + (x - 2048.0f) * factor));
}

// What the game culls against is built once, when a place loads. Kept to build it again when the picture changes shape.
struct Culling {
    void (*build)(ps2::CpuContext&);
    uint32_t object, view[4]; // fov, aspect, near, far
};
Culling culling[3];

void remember(Culling& c, ps2::CpuContext& ctx, void (*build)(ps2::CpuContext&)) {
    c = {build, ctx.gpr[4].u32[0], {ctx.fpr[12], ctx.fpr[13], ctx.fpr[14], ctx.fpr[15]}};
}
} // namespace

EE_FUNC(sub_00111490) { // camera to picture matrix
    Scaled x(ctx, kScaleX, 1.0f / wide);
    __imp__sub_00111490(ctx);
}

EE_FUNC(sub_00111560) { // camera to clip volume matrix: the volume keeps its size in the picture
    Scaled w(ctx, kClipWidth, wide);
    __imp__sub_00111560(ctx);
}

EE_FUNC(sub_00111640) { // clip volume to picture matrix
    Scaled w(ctx, kClipWidth, wide);
    __imp__sub_00111640(ctx);
}

EE_FUNC(sub_00402DD0) { // frustum(object, fov, aspect, near, far)
    if (ctx.gpr[4].u32[0] == 0x7AD230) remember(culling[0], ctx, sub_00402DD0); // rain and snow
    ctx.fpr[13] = std::bit_cast<uint32_t>(std::bit_cast<float>(ctx.fpr[13]) * wide);
    __imp__sub_00402DD0(ctx);
}

EE_FUNC(sub_002D6C10) { // shadows
    remember(culling[1], ctx, sub_002D6C10);
    __imp__sub_002D6C10(ctx);
}

EE_FUNC(sub_003FCC90) { // everything else
    remember(culling[2], ctx, sub_003FCC90);
    __imp__sub_003FCC90(ctx);
}

EE_FUNC(sub_00111950) { // set the distance to the projection plane: once or more for each picture
    const float now = world ? std::max(1.0f, app::OutputAspect() / (4.0f / 3.0f)) : 1.0f;
    if (now != wide) {
        wide = now;
        ps2::mem::write32(ctx, kDistance, std::bit_cast<uint32_t>(-1.0f));
        for (const Culling& c : culling) {
            if (!c.build) continue;
            ps2::CpuContext call = ctx;
            call.gpr[4].u64[0] = c.object;
            std::copy_n(c.view, 4, &call.fpr[12]);
            c.build(call);
        }
    }
    __imp__sub_00111950(ctx);
}

// The sun and the rain are 2D, drawn where this puts them: undo the camera's narrowing, the SDK does its own.
EE_FUNC(sub_00111A80) { // world to picture(out, position)
    const uint32_t out = ctx.gpr[4].u32[0];
    __imp__sub_00111A80(ctx);
    spread(ctx, out, wide);
}

EE_FUNC(sub_001788A0) { // is a position from the above in the picture?(position, margin)
    const uint32_t position = ctx.gpr[4].u32[0], x = ps2::mem::read32(ctx, position);
    spread(ctx, position, 1.0f / wide);
    __imp__sub_001788A0(ctx);
    ps2::mem::write32(ctx, position, x);
}

// A room's walls end just outside a 4:3 picture. Past them is the background, mid-grey: black, like the bars of a menu.
EE_FUNC(sub_003DD1A0) { // set the background(screen, r, g, b, a)
    auto& r = ctx.gpr;
    if (r[5].u32[0] == 0x80 && r[6].u32[0] == 0x80 && r[7].u32[0] == 0x80) r[5].u64[0] = r[6].u64[0] = r[7].u64[0] = 0;
    __imp__sub_003DD1A0(ctx);
}

EE_FUNC(sub_003DA330) { // make a scene(manager, number), on entering and on coming back
    const uint32_t scene = ctx.gpr[5].u32[0];
    world = scene == 2 || scene == 4 || (scene >= 6 && scene <= 9); // outdoors, rooms, the grave, the board, the bar
    naming = scene == 39;
    __imp__sub_003DA330(ctx);
}

bool picture_4_3() { return !world; }
bool picture_stretched() { return naming; } // testers want it larger, and wider letters are still easy to read
