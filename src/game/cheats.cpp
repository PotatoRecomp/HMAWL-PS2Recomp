// The cheats. They work on what a save holds, all of it at *kSave, and mostly on the game's own "meters":
// {value, most, least}, three ints.
#include "../common/cheats.h"
#include "../common/guest_call.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

using ps2::mem::read32;
using ps2::mem::read8;
using ps2::mem::write32;

Cheats cheats;

namespace {
constexpr uint32_t kSave = 0x5C5E24;
constexpr uint32_t kSceneMgr = 0x5C5E78; // current scene id at +0x50
constexpr uint32_t kClockStep = 0x5C5ABC; // how far the clock went this frame: what dries and grows goes by it
constexpr uint32_t kGold = 17704, kPlayer = 18064, kPeople = 20448, kToolShed = 12324; // from there
// All 227 game scripts use signed 32-bit Q24.7 fixed-point (gold << 7, max positive 16,777,215).
// Setting gold to the wallet cap (99,999,999) overflows to -84,902,016 in Celia/Vesta/Van/Marlin shops.
constexpr uint32_t kSafeMaxGold = 9999999;
constexpr uint32_t kStamina = kPlayer + 4, kFullness = kPlayer + 20;
constexpr uint32_t kSkill = kPlayer + 64, kSkills = 8; // meters, one for each kind of tool
constexpr uint32_t kPerson = 292, kPersons = 33;       // size, number
constexpr uint32_t kToolSlots = 22;
constexpr uint32_t kAnimalPlaces[] = {85568, 82080}; // the barn's and the coop's, eight animals each
constexpr uint32_t kAnimal = 436, kAnimals = 8, kAnimalClass = 32;

// Each class of animal keeps its meters elsewhere. These start half full or full, and good care raises them.
struct {
    uint32_t vtable, meters[3];
} constexpr kAnimalMeters[] = {{0x5BA9D0, {112, 124, 148}}, // affection, condition, health
                               {0x5BA850, {108, 120, 144}},
                               {0x5BA770, {108, 144, 168}},
                               {0x5BA910, {116, 140, 140}}}; // poultry: affection, which starts at none, and health

void fill(ps2::CpuContext& ctx, uint32_t meter) { write32(ctx, meter, read32(ctx, meter + 4)); }

void fill_animals(ps2::CpuContext& ctx, uint32_t animals) {
    for (uint32_t animal = animals; animal < animals + kAnimals * kAnimal; animal += kAnimal) {
        const uint32_t vtable = read32(ctx, animal + kAnimalClass);
        for (const auto& kind : kAnimalMeters) {
            if (kind.vtable != vtable) continue;
            for (const uint32_t meter : kind.meters) fill(ctx, animal + meter);
        }
    }
}
} // namespace

bool cheats_ready(ps2::CpuContext& ctx) {
    if (!read32(ctx, kSave)) return false;
    const uint32_t mgr = read32(ctx, kSceneMgr);
    if (!mgr) return false;
    const uint32_t scene = read32(ctx, mgr + 0x50);
    // Block Init (0, 1), Naming (39), Title (41), Load/Save boot (43); allow all in-game scenes and menus.
    return scene != 0 && scene != 1 && scene != 39 && scene != 41 && scene != 43;
}

void apply_cheats(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return;
    const uint32_t save = read32(ctx, kSave);
    if (cheats.infinite_gold && read32(ctx, save + kGold) != kSafeMaxGold) write32(ctx, save + kGold, kSafeMaxGold);
    if (cheats.never_tired) fill(ctx, save + kStamina);
    if (cheats.never_hungry) fill(ctx, save + kFullness);
    if (cheats.happy_animals) {
        for (const uint32_t place : kAnimalPlaces) fill_animals(ctx, save + place);
    }
}

void max_gold(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return;
    write32(ctx, read32(ctx, kSave) + kGold, kSafeMaxGold);
}

void max_friendship(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return;
    const uint32_t save = read32(ctx, kSave);
    for (uint32_t i = 0; i < kPersons; i++) {
        const uint32_t person = save + kPeople + i * kPerson;
        if (!ps2::mem::read16(ctx, person + 4)) continue; // no one yet
        call_guest(ctx, 0x211840, {person, 0, 100u - read8(ctx, person + 15)}); // friendship (+15) -> 100
        call_guest(ctx, 0x211E70, {person, 100});                              // affection / hearts (+7) -> 100
    }
}

void all_tools(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return;
    const uint32_t save = read32(ctx, kSave);
    for (uint32_t slot = 0; slot < kToolSlots; slot++) {
        if (read8(ctx, save + kToolShed + 8 + slot) & 0x80) continue; // had it already: in the shed, in hand or sold
        call_guest(ctx, 0x1E21A0, {save + kToolShed, slot});
    }
}

void master_tools(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return;
    const uint32_t save = read32(ctx, kSave);
    for (uint32_t i = 0; i < kSkills; i++) fill(ctx, save + kSkill + i * 12);
}

EE_FUNC(sub_002CDF50) { // add to a wallet(wallet, gold): every shop and event pays with this, some with a copy
    // the order screen gives back what the open orders cost, then takes it again: with neither, the gold stays as it is
    const uint32_t from = ctx.gpr[31].u32[0];
    const bool refund = from == 0x36F978 || from == 0x376F3C;
    if (cheats.infinite_gold && (refund || ctx.gpr[5].s32[0] < 0)) ctx.gpr[5].u64[0] = 0;
    __imp__sub_002CDF50(ctx);
}

// The game finds new minutes and hours in the clock itself, 600 units a minute, ten of them the same time to it: left
// standing on one, the clock would bring the weather and everything else that goes by the hour every frame.
EE_FUNC(sub_0018CF70) { // the clock goes on by a frame(clock)
    static bool skip = false;
    skip = !skip;
    const uint32_t clock = ctx.gpr[4].u32[0];
    const bool playing = ctx.gpr[31].u32[0] - 0x191B50 < 560; // not the start of a new day
    const bool running = ps2::mem::read8(ctx, clock + 8) != 0;
    const bool new_minute = read32(ctx, clock) % 600 < 10;
    if (playing && running && !new_minute && (cheats.time == 2 || (cheats.time == 1 && skip))) {
        write32(ctx, kClockStep, 1);          // next to nothing for hunger and the like; the game divides by it
        ps2::mem::write8(ctx, clock + 10, 0); // not held back at the end of a day: nobody could do anything until then
        ps2::mem::write8(ctx, clock + 11, 0); // the day did not change
        return;
    }
    __imp__sub_0018CF70(ctx);
}
