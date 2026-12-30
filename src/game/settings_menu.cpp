// The settings menu in the game's own look: its list window (ConsoleFontBox), cursor, font and sounds, over the frozen
// picture. The SDK's menu has what this one leaves out (keys, patches, memory cards), and stands in while the game
// loads and draws nothing, and during movies, which take the place of the window's textures.
#include "../common/cheats.h"
#include "../common/guest_call.h"
#include "../common/language.h"
#include "../common/minimap.h"
#include "../common/settings_menu.h"
#include "../common/smooth.h"
#include "app/app.h"
#include "app/menu.h"
#include "core/input.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"

#ifdef PS2RECOMP_ANDROID
#include "android/android_host.h"
#include "android/touch.h"
#endif
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <iterator>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

bool movie_showing();
bool picture_4_3();

namespace {
// Between the game's thread, the window's and whoever reads the pads.
std::atomic<bool> toggle = false, back = false; // asked for with a key or the sticks
std::atomic<bool> shown = false;
std::atomic<int> time_asked = -1;   // with R3 or L3: what cheats.time is to be
std::mutex asked_lock;
std::vector<void (*)(ps2::CpuContext&)> asked; // in the SDK's menu, not done yet
std::atomic<uint16_t> held = 0;     // buttons, and the left stick as the D-pad
std::atomic<uint16_t> presses = 0;  // since the menu last looked: a quick tap can be over within a frame of the game's
std::atomic<uint64_t> frame_ms = 0; // when the game last began a frame of its own
std::atomic<int> map_select_frames = 0; // brief DS2 SELECT pulse when minimap is tapped (uses game's own map transition)

uint64_t now_ms() {
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

// ---- What the rows do ----

// A row's setting: moves it by step, 0 for not at all, and says what it is then.
using Value = std::string (*)(int step);
using Press = void (*)(ps2::CpuContext& ctx);
struct Row {
    const char* label;
    Value value = nullptr;
    Press press = nullptr;
};

int wrapped(int index, int count) { return (index % count + count) % count; }

template <typename T>
struct Named {
    T value;
    const char* name;
};

template <typename T, size_t N>
std::string pick(T& value, const Named<T> (&options)[N], int step) {
    const auto distance = [&](const Named<T>& o) { return std::abs(double(o.value) - double(value)); };
    const auto nearest = std::min_element(std::begin(options), std::end(options),
                                          [&](const auto& a, const auto& b) { return distance(a) < distance(b); });
    const Named<T>& option = options[wrapped(int(nearest - options) + step, int(N))];
    if (step) value = option.value;
    return option.name;
}

std::string on_off(bool& value, int step) {
    if (step) value = !value;
    return value ? "On" : "Off";
}

// These change the window or the renderer: only once the value has been left alone for a moment.
struct {
    bool pending = false;
    uint64_t changed_ms = 0;
    app::DisplayMode mode{};
    app::Mode size;
    app::Renderer renderer{};
} display;

void read_display() {
    if (display.pending) return;
    const app::Settings& s = app::Get();
    display.mode = s.display_mode;
    display.size = {s.width, s.height};
    display.renderer = s.renderer;
}

void display_changed(int step) {
    if (!step) return;
    display.pending = true;
    display.changed_ms = now_ms();
}

void apply_display() {
    if (!display.pending) return;
    display.pending = false;
    std::lock_guard lock(app::UiLock());
    app::Settings& s = app::Get();
    if (s.display_mode != display.mode || s.width != display.size.width || s.height != display.size.height) {
        s.display_mode = display.mode;
        s.width = display.size.width;
        s.height = display.size.height;
        app::ApplyDisplay();
        app::Save();
    }
    if (s.renderer != display.renderer) app::RequestRendererSwitch(display.renderer);
}

#ifndef PS2RECOMP_ANDROID // a phone has one screen, one window and one renderer
std::string display_mode(int step) {
    read_display();
    constexpr Named<app::DisplayMode> kModes[] = {{app::DisplayMode::Fullscreen, "Fullscreen"},
                                                  {app::DisplayMode::Borderless, "Borderless"},
                                                  {app::DisplayMode::Windowed, "Window"}};
    display_changed(step);
    return pick(display.mode, kModes, step);
}

std::string resolution(int step) {
    read_display();
    if (display.mode == app::DisplayMode::Borderless) return "Desktop";
    if (step) {
        const std::vector<app::Mode> modes = app::menu::DisplayModes(); // after "Desktop", 0 x 0
        const auto now = std::find_if(modes.begin(), modes.end(), [](const app::Mode& m) {
            return m.width == display.size.width && m.height == display.size.height;
        });
        const int index = now == modes.end() ? 0 : int(now - modes.begin()) + 1;
        const int next = wrapped(index + step, int(modes.size()) + 1);
        display.size = next ? modes[size_t(next - 1)] : app::Mode{};
        display_changed(step);
    }
    if (!display.size.width || !display.size.height) return "Desktop";
    return std::to_string(display.size.width) + " x " + std::to_string(display.size.height);
}

std::string renderer(int step) {
    read_display();
    constexpr Named<app::Renderer> kRenderers[] = {{app::Renderer::D3D12, "Direct3D 12"},
                                                   {app::Renderer::D3D11, "Direct3D 11"},
                                                   {app::Renderer::Vulkan, "Vulkan"}};
    display_changed(step);
    return pick(display.renderer, kRenderers, step);
}
#endif

std::string aspect_ratio(int step) {
    constexpr Named<uint32_t> kRatios[] = {{0, "4:3"}, {3, "16:10"}, {1, "16:9"}, {4, "21:9"}, {5, "32:9"}, {2, "Window"}};
    return pick(app::Get().aspect_mode, kRatios, step);
}

std::string render_scale(int step) {
#ifdef PS2RECOMP_ANDROID
    uint32_t& pct = app::Get().render_percent;
    int val = int(std::clamp(pct, 35u, 150u));
    val = (val / 5) * 5;
    if (step) {
        val = std::clamp(val + step * 5, 35, 150);
        pct = uint32_t(val);
    }
    return std::to_string(val);
#else
    constexpr Named<float> kScales[] = {{0.75f, "0.75x"}, {1.0f, "1x"}, {1.5f, "1.5x"}, {2.0f, "2x"}, {2.5f, "2.5x"},
                                        {3.0f, "3x"}, {3.5f, "3.5x"}, {4.0f, "4x"}, {4.5f, "4.5x"}, {5.0f, "5x"}, {6.0f, "6x"}};
    return pick(app::Get().resolution_scale, kScales, step);
#endif
}

std::string night_bright(int step) {
    int percent = int(std::lround(night_brightness * 20.0f)) * 5;
    if (step) {
        percent = std::clamp(percent + step * 5, 100, 200);
        night_brightness = float(percent) / 100.0f;
    }
    return std::to_string(percent);
}

std::string fps_overlay(int step) {
#ifdef PS2RECOMP_ANDROID
    constexpr Named<uint32_t> kKinds[] = {{0, "Off"}, {1, "Minimum"}, {2, "Full"}, {3, "Custom"}};
#else
    constexpr Named<uint32_t> kKinds[] = {{0, "Off"}, {1, "Minimum"}, {2, "Full"}};
#endif
    return pick(app::Get().debug_overlay, kKinds, step);
}

std::string scaling_filter(int step) {
    constexpr Named<uint32_t> kFilters[] = {{0, "Nearest"}, {1, "Bilinear"}, {2, "CAS"}, {3, "FSR 1"}};
    return pick(app::Get().filter_mode, kFilters, step);
}

std::string anti_aliasing(int step) {
    constexpr Named<uint32_t> kKinds[] = {{0, "Off"}, {1, "FXAA"}, {2, "SMAA"}, {3, "MSAA 2x"}, {4, "MSAA 4x"},
                                          {5, "MSAA 2x, FXAA"}, {6, "MSAA 4x, SMAA"}};
    return pick(app::Get().anti_aliasing, kKinds, step);
}

std::string volume(int step) {
    float& volume = app::Get().audio_volume;
    int percent = int(std::lround(volume * 20.0f)) * 5;
    if (step) {
        percent = std::clamp(percent + step * 5, 0, 100);
        volume = float(percent) / 100.0f;
    }
    return std::to_string(percent);
}

std::string clock_speed(int step) {
    constexpr Named<uint32_t> kSpeeds[] = {{0, "Normal"}, {1, "Half"}, {2, "Stopped"}};
    return pick(cheats.time, kSpeeds, step);
}

std::string run_speed(int step) {
    constexpr Named<uint32_t> kSpeeds[] = {{0, "Normal"}, {1, "1.5x"}, {2, "2x"}, {3, "3x"}};
    return pick(cheats.run_speed, kSpeeds, step);
}

std::string language(int step) {
    constexpr Named<uint32_t> kLanguages[] = {{0, "English"}, {1, "Indonesia"}};
    return pick(game_language, kLanguages, step);
}

enum PageId { kMain, kDisplay, kGraphics, kSound, kCheats };
void open_page(int id);
void sdk_menu(ps2::CpuContext& ctx);

constexpr Row kMainRows[] = {
    {"Display", nullptr, [](auto&) { open_page(kDisplay); }},
    {"Graphics", nullptr, [](auto&) { open_page(kGraphics); }},
    {"Sound and Controls", nullptr, [](auto&) { open_page(kSound); }},
    {"Cheats", nullptr, [](auto&) { open_page(kCheats); }},
    {"More Settings", nullptr, sdk_menu},
    {"Back to the Game", nullptr, [](auto&) { toggle = true; }},
};
constexpr Row kDisplayRows[] = {
    {"Language", language},
#ifndef PS2RECOMP_ANDROID
    {"Display Mode", display_mode},
    {"Resolution", resolution},
#endif
    {"Aspect Ratio", aspect_ratio},
    {"Render Scale", render_scale},
    {"Vertical Sync", [](int step) { return on_off(app::Get().vsync, step); }},
    {"60 FPS", [](int step) { return on_off(sixty_fps, step); }},
    {"Minimap", [](int step) { return on_off(minimap_enabled, step); }},
    {"Night Brightness", night_bright},
    {"FPS Overlay", fps_overlay},
};
constexpr Row kGraphicsRows[] = {
#ifndef PS2RECOMP_ANDROID
    {"Renderer", renderer},
#endif
    {"Scaling Filter", scaling_filter},
    {"Anti-Aliasing", anti_aliasing},
};
constexpr Row kSoundRows[] = {
    {"Volume", volume},
    {"Mute", [](int step) { return on_off(app::Get().audio_muted, step); }},
    {"Vibration", [](int step) { return on_off(app::Get().rumble, step); }},
#ifndef PS2RECOMP_ANDROID // a phone always does
    {"Pause in Background", [](int step) { return on_off(app::Get().pause_on_focus_loss, step); }},
#endif
};
constexpr Row kCheatRows[] = {
    {"Infinite Gold", [](int step) { return on_off(cheats.infinite_gold, step); }},
    {"Never Tired", [](int step) { return on_off(cheats.never_tired, step); }},
    {"Never Hungry", [](int step) { return on_off(cheats.never_hungry, step); }},
    {"Happy Animals", [](int step) { return on_off(cheats.happy_animals, step); }},
    {"Run Speed", run_speed},
    {"Time", clock_speed},
    {"R3 Stops Time, L3 Starts", [](int step) { return on_off(cheats.time_buttons, step); }},
    {"Get Max Gold", nullptr, max_gold},
    {"Get All Tools", nullptr, all_tools},
    {"Master All Tools", nullptr, master_tools},
    {"Befriend Everyone", nullptr, max_friendship},
};
struct Page {
    const char* title;
    std::span<const Row> rows;
};
constexpr Page kPages[] = {{"Settings", kMainRows}, {"Display", kDisplayRows}, {"Graphics", kGraphicsRows},
                           {"Sound and Controls", kSoundRows}, {"Cheats", kCheatRows}};
constexpr int kMostRows = 1 + int(std::size(kCheatRows)); // with the title
static_assert(std::ranges::all_of(kPages, [](const Page& p) { return int(p.rows.size()) < kMostRows; }));

// ---- The game's side ----

constexpr uint32_t kScene = 0x5C5E94, kScreen = 0x5C5E0C; // pointers
constexpr uint32_t kList3D = 84, kList2D = 56;            // in the scene: what this frame draws

constexpr uint32_t kBoxSize = 1360, kStringSize = 16, kColumns = 32, kTextSize = 2 * kColumns + 2;
constexpr uint32_t kAlphabet = kBoxSize + kMostRows * (kStringSize + kTextSize), kAlphabetSize = 2 * 95 + 2;
constexpr uint32_t kSourceName = 0x4CADC0; // "Main.cpp": the game's heap notes who asked

enum class State { Closed, Listing, Open } state = State::Closed;
uint32_t box = 0; // ConsoleFontBox, then its strings, then their text, then every letter there is
int page = kMain, row = 0, main_row = 0;
int done = -1; // the row of an action just carried out
bool stale = true;
int held_frames = 0;

// The game's font: two bytes a character, one for a space.
int glyph(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return 0x0A + c - 'A';
    if (c >= 'a' && c <= 'z') return 0x24 + c - 'a';
    switch (c) {
    case '-': return 0x3E;
    case ',': return 0x43;
    case '.': return 0x44;
    case ':': return 0x4E;
    default: return -1;
    }
}

void put_text(ps2::CpuContext& ctx, uint32_t address, std::string_view text) {
    for (const char c : text) {
        const int g = glyph(c);
        if (g >= 0) {
            ps2::mem::write8(ctx, address++, 0x80);
            ps2::mem::write8(ctx, address++, uint8_t(g));
        } else {
            ps2::mem::write8(ctx, address++, 0x02);
        }
    }
    ps2::mem::write8(ctx, address, 0);
}

void put_row(ps2::CpuContext& ctx, int index, std::string text, const std::string& value) {
    text.resize(std::max<size_t>(kColumns - value.size(), text.size() + 1), ' ');
    text = (text + value).substr(0, kColumns);
    const uint32_t string = box + kBoxSize + uint32_t(index) * kStringSize;
    const uint32_t chars = box + kBoxSize + kMostRows * kStringSize + uint32_t(index) * kTextSize;
    put_text(ctx, chars, text);
    ps2::mem::write32(ctx, string + 12, chars);
}

void put_page(ps2::CpuContext& ctx) {
    const Page& p = kPages[page];
    put_row(ctx, 0, std::string((kColumns - std::string_view(p.title).size()) / 2, ' ') + p.title, "");
    for (int i = 0; i < int(p.rows.size()); i++) {
        const Row& r = p.rows[size_t(i)];
        put_row(ctx, i + 1, std::string(" ") + r.label, r.value ? r.value(0) : i == done ? "Done" : "");
    }
    call_guest(ctx, 0x29A790, {box, box + kBoxSize, 0, uint32_t(p.rows.size()) + 1}); // left column, right, rows
    call_guest(ctx, 0x29A980, {box});                                                 // centre
}

void open_page(int id) {
    if (page == kMain) main_row = row;
    page = id;
    row = id == kMain ? main_row : 0;
    done = -1;
    stale = true;
}

void sound(ps2::CpuContext& ctx, uint32_t play) {
    if (const uint32_t sounds = call_guest(ctx, 0x186D80)) call_guest(ctx, play, {sounds});
}
constexpr uint32_t kSoundOk = 0x299EC0, kSoundBack = 0x299EB0, kSoundMove = 0x224820;

bool open_box(ps2::CpuContext& ctx) {
    box = call_guest(ctx, 0x17C940, {kAlphabet + kAlphabetSize, kSourceName, 0});
    if (!box) return false;
    call_guest(ctx, 0x29A230, {box}); // constructor
    // every part goes in the last layer (-1), and takes its depth from it (-1): over the game's own boxes
    for (uint32_t depth : {32, 164, 404, 468, 708, 924, 1140}) {
        ps2::mem::write32(ctx, box + depth, 0xFFFFFFFF);
        ps2::mem::write32(ctx, box + depth + 4, 0xFFFFFFFF);
    }
    for (uint32_t i = 0; i < kMostRows * kStringSize; i += 4) ps2::mem::write32(ctx, box + kBoxSize + i, 0);
    std::string letters; // the box can only draw the ones it is told about here
    for (char c = '!'; c <= '~'; c++) {
        if (glyph(c) >= 0) letters += c;
    }
    put_text(ctx, box + kAlphabet, letters);
    call_guest(ctx, 0x29A810, {box, box + kAlphabet});
    page = kMain;
    row = main_row = 0;
    done = -1;
    put_page(ctx);
    call_guest(ctx, 0x29AD60, {box}); // open
    return true;
}

void close(ps2::CpuContext& ctx) {
    apply_display();
    if (box) call_guest(ctx, 0x29A640, {box, 1}); // destructor, and frees it
    box = 0;
    state = State::Closed;
    const uint32_t scene = ps2::mem::read32(ctx, kScene);
    call_guest(ctx, 0x3E04C0, {scene + kList3D});
    call_guest(ctx, 0x3E0410, {scene + kList2D});
    shown = false;
}

void sdk_menu(ps2::CpuContext&) {
    toggle = true;
#ifdef PS2RECOMP_ANDROID
    ps2::android_host::OpenSettingsMenuUi();
#else
    std::lock_guard lock(app::UiLock());
    app::menu::SetOpen(true);
#endif
}

void change(ps2::CpuContext& ctx, int step) {
    {
        std::lock_guard lock(app::UiLock());
        kPages[page].rows[size_t(row)].value(step);
#ifdef PS2RECOMP_ANDROID
        ps2::android_host::ApplySettings();
#endif
        app::Save();
    }
    stale = true;
    sound(ctx, kSoundMove);
}

void run(ps2::CpuContext& ctx) {
    using namespace input;
    uint16_t pressed = presses.exchange(0);
    // held down: again after a third of a second, then ten times a second (the game runs at 30 frames)
    const uint16_t way = held & (ds2::kUp | ds2::kDown | ds2::kLeft | ds2::kRight);
    held_frames = pressed || !way ? 0 : held_frames + 1;
    if (held_frames >= 10 && held_frames % 3 == 1) pressed = way;

    const Page& p = kPages[page];
    const Row& r = p.rows[size_t(row)];
    if (back.exchange(false) || (pressed & (ds2::kCircle | ds2::kTriangle))) {
        sound(ctx, kSoundBack);
        if (page == kMain) toggle = true;
        else open_page(kMain);
    } else if (pressed & (ds2::kUp | ds2::kDown)) {
        row = wrapped(row + (pressed & ds2::kDown ? 1 : -1), int(p.rows.size()));
        sound(ctx, kSoundMove);
    } else if (r.value && (pressed & (ds2::kLeft | ds2::kRight | ds2::kCross | ds2::kStart))) {
        change(ctx, pressed & ds2::kLeft ? -1 : 1);
    } else if (r.press && (pressed & (ds2::kCross | ds2::kStart))) {
        done = row;
        stale = true;
        sound(ctx, kSoundOk);
        r.press(ctx);
    }
    if (display.pending && now_ms() - display.changed_ms > 800) apply_display();
}

void draw(ps2::CpuContext& ctx) {
    if (stale) put_page(ctx);
    stale = false;
    call_guest(ctx, 0x29ACE0, {box, uint32_t(row) + 1}); // cursor
    call_guest(ctx, 0x3E7590, {box + 8});                // the window's opening

    const uint32_t scene = ps2::mem::read32(ctx, kScene), screen = ps2::mem::read32(ctx, kScreen);
    call_guest(ctx, 0x3E04F0, {scene + kList3D, 0});
    call_guest(ctx, 0x3DCFA0, {screen});
    call_guest(ctx, 0x3E0440, {scene + kList2D, 0});
    // the box's three parts, each after what the game's 2D list has before it
    call_guest(ctx, 0x3E6E30);
    call_guest(ctx, 0x29AF20, {box}); // window
    call_guest(ctx, 0x28ED60);
    call_guest(ctx, 0x29AF70, {box}); // cursor
    call_guest(ctx, 0x28ED80);
    call_guest(ctx, 0x29B000, {box}); // text
    call_guest(ctx, 0x3DD030, {screen});
}

bool can_show() { return !movie_showing() && now_ms() - frame_ms < 1000; }

void set_time(ps2::CpuContext& ctx, int time) {
    if (time < 0 || cheats.time == uint32_t(time)) return;
    {
        std::lock_guard lock(app::UiLock());
        cheats.time = uint32_t(time);
        app::Save();
    }
    sound(ctx, time ? kSoundBack : kSoundOk); // nothing else says so away from the clock
}

void do_asked(ps2::CpuContext& ctx) {
    if (!cheats_ready(ctx)) return; // at the title/load screen there is no active save yet to change
    std::vector<void (*)(ps2::CpuContext&)> now;
    {
        std::lock_guard lock(asked_lock);
        now.swap(asked);
    }
    if (now.empty()) return;
    for (const auto cheat : now) cheat(ctx);
    sound(ctx, kSoundOk);
}
} // namespace

// The main loop asks this once a frame, and does nothing else that frame if so. While the menu is open it is always so,
// and what the game drew last is drawn again. For that one frame has to pass without its lists emptied after it: the
// game's objects list themselves as they move on.
EE_FUNC(sub_00184320) { // skip this frame?()
    __imp__sub_00184320(ctx);
    if (ctx.gpr[2].u32[0]) return;
    frame_ms = now_ms();
    apply_cheats(ctx);
    set_time(ctx, time_asked.exchange(-1));
    do_asked(ctx);
    {
        const uint32_t mgr = ps2::mem::read32(ctx, 0x5C5E78u);
        const uint32_t scene = mgr ? ps2::mem::read32(ctx, mgr + 0x50u) : 0u;
        const uint32_t start_menu = ps2::mem::read32(ctx, 0x5C5AE4u);
        // EventManager singleton (sub_00192B20 -> 0x5C5E14) and !EventManager::IsIdle (sub_00195CF0):
        // event_id at +1628 (!= -1) or queued event count at +1396 (!= 0), verified on SLUS_211.71 PC build.
        const uint32_t ev = ps2::mem::read32(ctx, 0x5C5E14u);
        const bool in_event = (scene == 4u || scene == 6u) && !shown && start_menu == 0u &&
                              ev >= 0x100000u && ev < 0x1F00000u &&
                              (int32_t(ps2::mem::read32(ctx, ev + 1628u)) != -1 ||
                               ps2::mem::read32(ctx, ev + 1396u) != 0u);
#ifdef PS2RECOMP_ANDROID
        touch::SetCutsceneActive(in_event);
#endif
        bool want_map = minimap_consume_open_map();
#ifdef PS2RECOMP_ANDROID
        if (touch::ConsumeOverlayTap("minimap")) want_map = true;
#endif
        if (want_map && minimap_enabled && mgr && scene == 4u && !shown && start_menu == 0u && !in_event) {
            map_select_frames.store(4, std::memory_order_relaxed);
        }
    }
    smooth_step(ctx, state == State::Closed && !toggle);
    if (state == State::Closed) {
        if (toggle.exchange(false)) {
            back = false;
            shown = true;
            presses = 0;
            state = State::Listing;
        }
        return;
    }
    if (state == State::Listing) {
        if (!open_box(ctx)) toggle = true;
        state = State::Open;
    }
    if (!toggle) run(ctx);
    if (toggle.exchange(false)) return close(ctx);
    draw(ctx);
    ctx.gpr[2].u64[0] = 1;
}

EE_FUNC(sub_003E04C0) { // empty a 3D list(list)
    if (state != State::Listing || ctx.gpr[31].u32[0] != 0x1848C0) __imp__sub_003E04C0(ctx);
}

EE_FUNC(sub_003E0410) { // empty a 2D list(list)
    if (state != State::Listing || ctx.gpr[31].u32[0] != 0x1848F4) __imp__sub_003E0410(ctx);
}

#ifdef _WIN32
bool settings_message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    const bool pressed = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !(lp & (1 << 30));
    if (pressed && !app::menu::Open() && (shown || can_show()) && (wp == VK_F10 || (wp == VK_ESCAPE && shown))) {
        (wp == VK_F10 ? toggle : back) = true;
        *result = 0;
        return true;
    }
    return app::menu::HandleMessage(hwnd, msg, wp, lp, result);
}
#endif

void settings_pad(int port, input::Pad& pad) {
    using namespace input;
    app::menu::ApplyPad(port, pad);
    static std::atomic<bool> release = false; // after the menu: not before every button is up
    if (port == 0) {
        uint16_t now = uint16_t(~pad.buttons);
        if (shown) release = true;
        else if (!now) release = false;
        if (pad.lx < 0x40) now |= ds2::kLeft;
        if (pad.lx > 0xC0) now |= ds2::kRight;
        if (pad.ly < 0x40) now |= ds2::kUp;
        if (pad.ly > 0xC0) now |= ds2::kDown;
        const uint16_t before = held.exchange(now), down = now & ~before;
        presses |= down;
        constexpr uint16_t kOpen = ds2::kL3 | ds2::kR3; // the game has no use for these
        if ((down & kOpen) && (now & kOpen) == kOpen && (shown || can_show())) toggle = true;
        // One of the two alone, on letting go: until then it may still become both, for the menu.
        static std::atomic<bool> both = false;
        const uint16_t up = before & ~now & kOpen;
        if ((now & kOpen) == kOpen || shown) both = true;
        if (cheats.time_buttons && up && !both && can_show()) time_asked = up & ds2::kR3 ? 2 : 0;
        if (!(now & kOpen)) both = false;
    }
    if (shown || release) {
        pad.buttons = 0xFFFF;
        pad.lx = pad.ly = pad.rx = pad.ry = 0x80;
    } else if (port == 0) {
        const int f = map_select_frames.load(std::memory_order_relaxed);
        if (f > 0) {
            map_select_frames.store(f - 1, std::memory_order_relaxed);
            pad.buttons &= static_cast<uint16_t>(~ds2::kSelect);
        }
    }
}

void ask_game(void (*cheat)(ps2::CpuContext& ctx)) {
    std::lock_guard lock(asked_lock);
    asked.push_back(cheat);
}

uint16_t settings_touch_buttons() { return cheats.time_buttons ? input::ds2::kL3 | input::ds2::kR3 : 0; }
