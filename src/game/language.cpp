// The game's text in another language. Everything the game writes comes from numbered messages in its .mes files, and all
// of it through one function. What is not translated stays as it is on the disc.
#include "../common/language.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"
#include "lang_id.h"

#include <array>
#include <iterator>
#include <string_view>

uint32_t game_language = 0;

namespace {
constexpr uint32_t kAlwaysLoaded = 69; // the first of the files that stay in memory; the others take turns in one buffer

// Room in the PS2 kernel's megabyte, which nothing here uses. The texts of files that take turns do so here too: a text
// is written over only after 320 KB of others, and the game keeps one no longer than it keeps the file.
struct {
    uint32_t begin, end, next;
} rooms[] = {{0xB0000, 0x100000, 0xB0000}, {0x90000, 0xB0000, 0x90000}};
uint32_t placed[std::size(kLangAt)]; // where each is, or 0

constexpr auto kGlyphs = [] { // the game's number for each character
    std::array<uint8_t, 128> glyphs{};
    constexpr std::string_view order = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-*~?!,.'\"%&\\\1\1():";
    for (size_t i = 0; i < order.size(); i++) glyphs[size_t(order[i])] = uint8_t(i);
    return glyphs;
}();

// To the game's codes: two bytes a letter, one for a space or a new line. Returns the length; writes if there is a place.
uint32_t put(ps2::CpuContext& ctx, uint32_t at, const char* text) {
    uint32_t n = 0;
    const auto byte = [&](int b) {
        if (at) ps2::mem::write8(ctx, at + n, uint8_t(b));
        n++;
    };
    for (; *text; text++) {
        switch (*text) {
        case ' ': byte(2); break;
        case '\n': byte(1); break;
        case 14: // so many bytes of the game's own codes
            for (int left = uint8_t(*++text); left; left--) byte(*++text);
            break;
        default: byte(0x80), byte(kGlyphs[size_t(*text)]);
        }
    }
    byte(0);
    return n;
}

uint32_t find(uint32_t file, uint32_t message) {
    if (file == 65) { // item descriptions go on over four files
        for (; file < 68 && message >= 335; file++) message -= 335;
    }
    for (const LangFile& f : kLangFiles) {
        if (f.file == file) return message < f.count && kLangAt[f.first + message] ? f.first + message : UINT32_MAX;
    }
    return UINT32_MAX;
}
} // namespace

EE_FUNC(sub_002AA170) { // a message(messages, file, number)
    const uint32_t file = ctx.gpr[5].u8[0], message = ctx.gpr[6].u32[0];
    __imp__sub_002AA170(ctx);
    if (!game_language) return;
    const uint32_t i = find(file, message);
    if (i == UINT32_MAX) return;
    const char* text = kLangText + kLangAt[i];
    if (!placed[i]) {
        const uint32_t size = (put(ctx, 0, text) + 3) & ~3u;
        auto& room = rooms[file >= kAlwaysLoaded];
        if (room.next + size > room.end) {
            for (uint32_t& p : placed) {
                if (p >= room.begin && p < room.end) p = 0;
            }
            room.next = room.begin;
        }
        placed[i] = room.next;
        room.next += size;
    }
    put(ctx, placed[i], text); // every time: the game may have been started anew
    ctx.gpr[2].u64[0] = placed[i];
}
