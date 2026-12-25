// Touch controls that follow the game. It says itself what is going on: its action board, its hand cursor, its choice
// boxes and its quick bag each have a function that runs in every frame they are on the screen. So a button is only
// there when it does something, and says what; menus are used by touching them; and anything else takes a tap.
#include "../common/guest_call.h"
#include "../common/settings_menu.h"
#include "../common/touch_ui.h"
#include "app/app.h"
#include "app/menu.h"
#include "core/input.h"
#include "cpu/ee_abi.h"
#include "cpu/ee_ops.h"
#include "touch_font.h"
#include "touch_icons.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

bool movie_showing();

namespace {
using V2 = ImVec2;
using namespace input;

uint64_t now_ms() {
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

float length(V2 v) { return std::hypot(v.x, v.y); }

// ---- What the game shows ----

enum class Mode { Talk, Walk, Look, Bag, Choice, Cursor, Amount, Slots, Map, Ledger, Tv, Title, Settings, Movie };
constexpr const char* kModeNames[] = {"talk", "walk", "look", "bag", "choice", "cursor", "amount", "slots", "map", "ledger", "tv", "title", "settings", "movie"};

// The board's places, and the buttons they stand for.
enum { kActCross, kActTriangle, kActSquare, kActCircle, kActPad, kActs };

struct Seen { // the frame something was last on the screen
    uint32_t board = 0, bag = 0, choice = 0, cursor = 0, nodes = 0, popup = 0, next = 0, amount = 0, slots = 0, map = 0,
             ledger = 0, answer = 0, goods = 0, line = 0, tv = 0, title = 0;
};

std::mutex lock; // over everything here down to "The game's side"
#ifdef PS2RECOMP_ANDROID
std::atomic<bool> using_touch = true;
#else
std::atomic<bool> using_touch = false;
#endif
Mode mode = Mode::Talk;
uint32_t frame = 10; // the game's
Seen seen;
std::array<uint32_t, kActs> acts{};
bool outdoors = false, has_dog = false, has_horse = false;
bool bite = false; // on the fishing line
uint32_t look_frame = 0; // when the look button was pressed: the board goes, and is back when that is over
uint32_t scene = 0;
V2 cursor{}, dial{}; // the hand, and how many
int hours = 0, minutes = 0; // as the board has them: up to 11
bool morning = false;
V2 screen{1280, 720}; // in pixels, as last drawn

struct Press {
    uint16_t mask;
    uint64_t from, until;
};
std::vector<Press> presses;
struct Tap {
    V2 at; // in the game's picture
    uint32_t frame;
    uint16_t mask = ds2::kCross; // to press there
};
std::optional<Tap> tap;
bool leave = false; // the choice box

bool recent(uint32_t since) { return frame - since <= 2; }
std::vector<std::array<float, 3>> arrows; // the settings'

constexpr uint64_t kPressMs = 80, kStepMs = 45; // over two frames, and over one

void press(uint16_t mask, uint64_t ms = kPressMs) {
    uint64_t t = now_ms();
    for (const Press& p : presses) { // again only once it has been let go of
        if (p.mask & mask) t = std::max(t, p.until + ms);
    }
    presses.push_back({mask, t, t + ms});
}

// The 640 x 448 the game's own 2D is laid out in: always 4:3, in the middle of the picture. Like the game, from there.
float picture_height() {
    constexpr float kRatios[] = {4.0f / 3, 16.0f / 9, 0, 16.0f / 10, 21.0f / 9, 32.0f / 9};
    const uint32_t aspect = app::Get().aspect_mode;
    const float ratio = aspect < std::size(kRatios) ? kRatios[aspect] : 0;
    return ratio > 0 ? std::min(screen.y, screen.x / ratio) : std::min(screen.y, screen.x * 3 / 4);
}
V2 to_game(V2 p) { return (p - screen / 2) / picture_height() * V2(640 * 0.75f, 448); }
V2 from_game(V2 p) { return p / V2(640 * 0.75f, 448) * picture_height() + screen / 2; }

// ---- The buttons ----

// The words on the board, by their number in the game's table.
constexpr uint32_t kActionWords = 0x540CD0;
struct Word {
    const char* text = nullptr;
    ImWchar icon = 0;
};
constexpr Word kWords[] = {
    {}, {"Info", icon::kBoard}, {"Door", icon::kDoor}, {"Put In", icon::kPutIn}, {"Put Down", icon::kPutDown},
    {"Milk", icon::kMilk}, {"Check", icon::kCheck}, {"Throw Away", icon::kWaste}, {"Use", icon::kTools},
    {"Fish", icon::kFish}, {"TV", icon::kTv}, {"Take Out", icon::kTakeOut}, {"Harvest", icon::kHarvest},
    {"Ride", icon::kRide}, {"Talk", icon::kTalk}, {"Pick Up", icon::kPickUp}, {"Show", icon::kShow},
    {"Hold", icon::kHold}, {"Shake", icon::kShake}, {"Cook", icon::kCook}, {"Get Off", icon::kGetOff},
    {"Wash", icon::kWash}, {"Eat", icon::kEat}, {"Pet", icon::kPet}, {"Bag", icon::kBag}, {"Play", icon::kPlay},
    {"Brush", icon::kBrush}, {}, {"Sell", icon::kSell}, {"Dig", icon::kDig}, {"Dog", icon::kDog},
    {"Call", icon::kWhistle}, {"Send", icon::kSend}, {"Train", icon::kTrain}, {"Horse", icon::kHorse},
    {"Map", icon::kMap}, {"Push", icon::kPush}, {}, {}};

enum Id { kCross, kTriangle, kSquare, kCircle, kPad, kGear, kPack, kMap, kLook, kDog, kHorse, kBack, kSkip,
     kLess10, kLess, kMore, kMore10, kOk, kStart, kButtons, kNone = -1 };

struct Button {
    V2 at{};
    float r = 0;
    uint16_t mask = 0;
    Word word{};
    bool on = false;
};
using Buttons = std::array<Button, kButtons>;

// Where every button is now, and which are there: the drawing and the fingers both go by this. Sizes go by the height,
// and the places by the nearest side: a phone is held by its ends.
Buttons buttons(const std::array<Word, kActs>& words) {
    const float w = screen.x, u = screen.y;
    const bool walk = mode == Mode::Walk;
    const bool line = recent(seen.line);
    const auto act = [&](int place) { return walk && words[size_t(place)].text; };
    Buttons b;
    b[kCross] = {{w - 0.23f * u, 0.77f * u}, (line && bite ? 0.14f : 0.115f) * u, ds2::kCross,
                 line ? Word{"Reel", icon::kReel} : words[kActCross], act(kActCross)};
    b[kSquare] = {{w - 0.5f * u, 0.83f * u}, 0.08f * u, ds2::kSquare, words[kActSquare], act(kActSquare)};
    b[kTriangle] = {{w - 0.47f * u, 0.6f * u}, 0.08f * u, ds2::kTriangle, words[kActTriangle], act(kActTriangle)};
    b[kCircle] = {{w - 0.21f * u, 0.5f * u}, 0.08f * u, ds2::kCircle, words[kActCircle], act(kActCircle)};
    b[kPad] = {{w - 0.76f * u, 0.83f * u}, 0.08f * u, ds2::kUp, words[kActPad], act(kActPad)};

    const bool hands_free = !words[kActCircle].text; // with something in them, there is no whistling
    float x = 0.12f * u;
    const auto small = [&](Id id, uint16_t mask, ImWchar picture, bool on) {
        b[id] = {{x, 0.11f * u}, 0.06f * u, mask, {nullptr, picture}, on};
        if (on) x += 0.15f * u;
    };
    // Not from dreams, a new day, a feedbox that needs a place, a question that wants an answer, or a text to read on.
    const bool stay = (scene >= 27 && scene < 30) || scene == 38 || scene == 23 || recent(seen.answer);
    const bool screens = scene >= 7 && scene < 40 && !recent(seen.next);
    small(kBack, ds2::kCircle, icon::kBack,
          mode == Mode::Settings || (!stay && (mode == Mode::Talk ? screens : !walk && mode != Mode::Title && mode != Mode::Movie)));
    small(kGear, 0, icon::kGear, walk);
    const bool roam = walk && outdoors && !line;
    small(kPack, ds2::kStart, icon::kMenu, walk && !line);
    small(kMap, ds2::kSelect, icon::kMap, roam);
    small(kLook, ds2::kR1, icon::kEye, roam);
    small(kDog, ds2::kR2, icon::kCallDog, roam && hands_free && has_dog);
    small(kHorse, ds2::kL2, icon::kCallHorse, roam && hands_free && has_horse);
    b[kSkip] = {{w - 0.14f * u, 0.13f * u}, 0.075f * u, ds2::kStart, {nullptr, icon::kSkip}, mode == Mode::Movie};

    const bool amount = mode == Mode::Amount;
    const auto count = [&](Id id, float place, uint16_t mask, ImWchar picture) {
        b[id] = {from_game(dial) + V2(place * u, 0), 0.07f * u, mask, {nullptr, picture}, amount};
    };
    count(kLess10, -0.33f, ds2::kRight, icon::kLess10); // the game's own way round
    count(kLess, -0.17f, ds2::kDown, icon::kLess1);
    count(kMore, 0.17f, ds2::kUp, icon::kMore1);
    count(kMore10, 0.33f, ds2::kLeft, icon::kMore10);
    const V2 corner(w - 0.13f * u, 0.82f * u);
    b[kOk] = {corner, 0.1f * u, ds2::kCross, {nullptr, icon::kDone}, amount};
    // cooking, and the plant that crosses seeds: when all is chosen
    b[kStart] = {corner, 0.1f * u, ds2::kStart, scene == 36 ? Word{"Cook", icon::kCook} : Word{nullptr, icon::kDone},
                 mode == Mode::Cursor && !recent(seen.popup) && (scene == 34 || scene == 36)};
    return b;
}

std::array<Word, kActs> words{}; // for acts

int button_at(V2 p) {
    const Buttons all = buttons(words);
    int best = kNone;
    float nearest = 1.35f; // a finger is wide
    for (int i = 0; i < kButtons; i++) {
        const float distance = all[size_t(i)].on ? length(p - all[size_t(i)].at) / all[size_t(i)].r : nearest;
        if (distance < nearest) best = i, nearest = distance;
    }
    return best;
}

// ---- The fingers ----

enum class Role { Button, Stick, Camera, Tap, Done };
struct Finger {
    int64_t id;
    Role role;
    int button;
    V2 start, now;
    uint64_t down_ms;
    Mode mode; // when it came down
    bool moved = false;
};
std::vector<Finger> fingers;

float stick_reach() { return 0.13f * screen.y; }
V2 stick_at() { return {0.27f * screen.y, 0.74f * screen.y}; } // it stays there

// How far a finger pushes its stick: 1 is all the way.
V2 push(const Finger& f) {
    const V2 d = (f.now - (f.role == Role::Stick && f.mode == Mode::Walk ? stick_at() : f.start)) / stick_reach();
    return d / std::max(1.0f, length(d));
}

void leave_mode() {
    switch (mode) {
    case Mode::Settings: settings_back(); break;
    case Mode::Choice: leave = true; break;
    case Mode::Look: press(ds2::kUp); break;
    case Mode::Movie: press(ds2::kStart); break;
    default: press(ds2::kCircle); break;
    }
}

void button_down(int id) {
    if (id == kGear) settings_toggle();
    else if (id == kBack) leave_mode();
    else press(buttons(words)[size_t(id)].mask);
    if (id == kLook) look_frame = frame;
}

struct Zone { // what the game draws that says a button, in its own picture
    uint32_t first, last; // scenes
    float x0, y0, x1, y1;
    uint16_t mask;
};
constexpr Zone kZones[] = {
    {17, 18, -260, 8, -130, 44, ds2::kTriangle}, // the bag's "Help"
    {17, 18, -95, -20, -50, 56, ds2::kL1},       // and its pages
    {17, 18, 242, -20, 290, 56, ds2::kR1},
    {19, 25, -190, -115, -135, -55, ds2::kL1}, // the bag's again, over
    {19, 25, 168, -115, 222, -55, ds2::kR1},
    {19, 25, -166, 47, -110, 107, ds2::kL1}, // a bin's or a shelf's
    {19, 25, 193, 47, 248, 107, ds2::kR1},
    {26, 26, 250, -30, 310, 30, ds2::kR1}, // the tools' walls
    {26, 26, -310, -30, -250, 30, ds2::kL1},
    {31, 31, 195, 20, 260, 110, ds2::kRight}, // the pages of the farm's book
    {31, 31, -260, 20, -195, 110, ds2::kLeft},
    {33, 33, 165, 30, 265, 135, ds2::kR1}, // the alarm clock's switch
};

void tapped(V2 pixel) {
    const V2 p = to_game(pixel);
    const auto zone = std::find_if(std::begin(kZones), std::end(kZones), [&](const Zone& z) {
        return scene >= z.first && scene <= z.last && p.x >= z.x0 && p.x < z.x1 && p.y >= z.y0 && p.y < z.y1;
    });
    const uint16_t says = zone != std::end(kZones) ? zone->mask : 0;
    switch (mode) {
    case Mode::Settings: settings_tap(p.x, p.y); break;
    case Mode::Bag:
        // the arrows on its sides, what is between them, and the kind of things above; anywhere else puts it away
        if (p.y > -54 || std::abs(p.x) > 190) press(ds2::kSquare);
        else if (p.y < -154) press(ds2::kR1);
        else press(p.x < -60 ? ds2::kLeft : p.x > 60 ? ds2::kRight : ds2::kCross);
        break;
    case Mode::Cursor:
        if (says == ds2::kTriangle) press(says);
        else tap = Tap{p, frame, says ? says : ds2::kCross}; // pages turn where the hand is
        break;
    case Mode::Ledger:
        if (says) {
            press(says);
            break;
        }
        [[fallthrough]];
    case Mode::Choice:
    case Mode::Slots:
    case Mode::Map:
    case Mode::Title: tap = Tap{p, frame}; break;
    case Mode::Tv: { // the four channels of its remote
        const V2 d = p - V2(-230, -130);
        if (length(d) > 110) break;
        if (std::abs(d.x) > std::abs(d.y)) press(d.x < 0 ? ds2::kLeft : ds2::kRight);
        else press(d.y < 0 ? ds2::kUp : ds2::kDown);
        break;
    }
    case Mode::Amount:
    case Mode::Movie:
    case Mode::Look:
    case Mode::Walk: break;
    case Mode::Talk: press(scene == 33 && !recent(seen.next) && says ? says : ds2::kCross); break;
    }
}

void swiped(V2 d) {
    const bool across = std::abs(d.x) > std::abs(d.y);
    const int steps = std::clamp(int((across ? std::abs(d.x) : std::abs(d.y)) / (0.12f * screen.y)), 1, 8);
    if (mode == Mode::Bag && across) {
        for (int i = 0; i < steps; i++) press(d.x < 0 ? ds2::kRight : ds2::kLeft);
    } else if ((mode == Mode::Ledger || recent(seen.goods)) && across) {
        press(d.x < 0 ? ds2::kRight : ds2::kLeft);
    } else if (mode == Mode::Cursor && across) {
        const uint16_t turn = d.x < 0 ? ds2::kR1 : ds2::kL1;
        if (scene == 26) tap = Tap{{}, frame, turn}; // the tools' walls, below
        else press(turn);
    } else if (mode == Mode::Cursor) {
        for (int i = 0; i < steps; i++) press(d.y < 0 ? ds2::kDown : ds2::kUp);
    }
}

// ---- The game's side ----

// Brings the hand to a point the way a thumb would: a step at a time, looking where each one got it, as every screen
// lays out its places in its own way. Where no step gets it nearer it has arrived.
struct {
    bool on = false;
    V2 to{}, from{}, last{};
    uint16_t way = 0;      // the step being taken
    bool undo = false;     // it is one back
    int dead[2] = {};      // across, down: 1 is nothing nearer that way, 2 is that it does not move that way at all
    int still = 0, steps = 0;
    uint16_t then = 0; // to press there
} hand;

void hand_to(const Tap& where) {
    hand = {};
    hand.on = true;
    hand.to = where.at;
    hand.then = where.mask;
}

void hand_frame() {
    if (!hand.on) return;
    hand.still = length(cursor - hand.last) < 0.5f ? hand.still + 1 : 0;
    hand.last = cursor;
    if (!presses.empty() || hand.still < 1) return;

    const V2 left = hand.to - cursor;
    if (hand.way) {
        const bool across = hand.way & (ds2::kLeft | ds2::kRight);
        if (hand.undo) {
            hand.undo = false;
        } else if (length(left) > length(hand.to - hand.from) - 1) {
            const bool moved = length(cursor - hand.from) > 2;
            hand.dead[across ? 0 : 1] = moved ? 1 : 2;
            if (moved) { // too far, or to another page
                hand.undo = true;
                hand.way = across ? hand.way ^ (ds2::kLeft | ds2::kRight) : hand.way ^ (ds2::kUp | ds2::kDown);
                return press(hand.way, kStepMs);
            }
        } else {
            for (int& dead : hand.dead) dead = dead == 2 ? 2 : 0;
        }
        hand.way = 0;
    }
    constexpr float kNear = 10;
    const bool can_x = !hand.dead[0] && std::abs(left.x) > kNear, can_y = !hand.dead[1] && std::abs(left.y) > kNear;
    if ((!can_x && !can_y) || ++hand.steps > 60) {
        hand.on = false;
        if ((std::abs(left.x) < 130 && std::abs(left.y) < 40) || hand.then != ds2::kCross) press(hand.then); // or it was beside it all
        return;
    }
    const bool across = can_x && (!can_y || std::abs(left.x) > std::abs(left.y));
    hand.way = across ? (left.x < 0 ? ds2::kLeft : ds2::kRight) : (left.y < 0 ? ds2::kUp : ds2::kDown);
    hand.from = cursor;
    press(hand.way, kStepMs);
}

uint32_t u32(ps2::CpuContext& ctx, uint32_t address) { return ps2::mem::read32(ctx, address); }
float f32(ps2::CpuContext& ctx, uint32_t address) { return std::bit_cast<float>(ps2::mem::read32(ctx, address)); }

Mode mode_now() {
    if (settings_shown()) return Mode::Settings;
    if (movie_showing()) return Mode::Movie;
    if (recent(seen.slots)) return Mode::Slots;
    if (recent(seen.amount)) return Mode::Amount;
    if (recent(seen.choice)) return Mode::Choice;
    if (recent(seen.bag)) return Mode::Bag;
    if (recent(seen.title)) return Mode::Title;
    if (recent(seen.ledger)) return Mode::Ledger;
    if (recent(seen.popup)) return Mode::Cursor;
    if (recent(seen.next)) return Mode::Talk;
    if (recent(seen.map)) return Mode::Map;
    if (recent(seen.tv)) return Mode::Tv;
    if (recent(seen.nodes) || recent(seen.cursor)) return Mode::Cursor;
    if (recent(seen.board)) return Mode::Walk;
    return look_frame ? Mode::Look : Mode::Talk;
}
} // namespace

int box_row_at(ps2::CpuContext& ctx, uint32_t box, float x, float y) {
    const float left = f32(ctx, box + 1224), top = f32(ctx, box + 1228);
    const float width = float(int(u32(ctx, box + 1244))), height = ps2::mem::read8(ctx, box + 1278) ? 32.0f : 24.0f;
    const int rows = int(u32(ctx, box + 1268));
    const float row = std::floor((y - top - f32(ctx, box + 1236)) / height);
    return x >= left && x < left + width && row >= 0 && row < float(rows) ? int(row) : -1;
}

void touch_frame(ps2::CpuContext& ctx) {
    std::lock_guard guard(lock);
    frame++;
    const uint32_t scenes = u32(ctx, 0x5C5E78);
    scene = scenes ? u32(ctx, scenes + 0x50) : 0;
    outdoors = scene == 2 || scene == 4;
    if (recent(seen.board) && frame - look_frame > 30) look_frame = 0;
    const Mode now = mode_now();
    if (now != mode) {
        if (std::getenv("HMAWL_TOUCH")) LOGI("touch: %s, scene %u", kModeNames[int(now)], scene);
        mode = now;
        hand.on = false;
        leave = false;
    }
    if (tap && frame - tap->frame > 15) tap.reset();
    if (mode == Mode::Cursor) {
        for (Finger& f : fingers) { // held on something: what is it?
            if (f.role != Role::Tap || f.moved || f.mode != mode || now_ms() - f.down_ms < 450) continue;
            f.role = Role::Done;
            tap = Tap{to_game(f.now), frame, recent(seen.popup) ? ds2::kCross : ds2::kTriangle};
        }
        if (tap && !recent(seen.nodes)) hand_to(*tap), tap.reset();
        hand_frame();
    }
}

EE_FUNC(sub_002216B0) { // put the board in the scene(board)
    const uint32_t board = ctx.gpr[4].u32[0], state = call_guest(ctx, 0x17DAA0);
    const bool dog = int(u32(ctx, state + 89252)) >= 0, horse = int(call_guest(ctx, 0x27C380, {state + 82076})) >= 0;
    {
        std::lock_guard guard(lock);
        seen.board = frame;
        has_dog = dog;
        has_horse = horse;
        for (size_t i = 0; i < kActs; i++) {
            acts[i] = u32(ctx, board + 64 + 4 * uint32_t(i));
            const uint32_t word = acts[i] < 110 ? ps2::mem::read8(ctx, kActionWords + acts[i]) : 0;
            words[i] = word < std::size(kWords) ? kWords[word] : Word{};
        }
    }
    __imp__sub_002216B0(ctx);
}

EE_FUNC(sub_00222490) { // list the board's parts(board)
    if (!using_touch) return __imp__sub_00222490(ctx);
    const uint32_t clock = ctx.gpr[4].u32[0] + 8368;
    std::lock_guard guard(lock);
    morning = ps2::mem::read8(ctx, clock + 672);
    hours = int(u32(ctx, clock + 676));
    minutes = int(u32(ctx, clock + 680));
}

EE_FUNC(sub_003313B0) { // a fishing line, a frame of(line): 1 is thrown, 2 is in the water, 3 is coming in
    const uint32_t line = ctx.gpr[4].u32[0], state = u32(ctx, line + 124);
    {
        std::lock_guard guard(lock);
        if (state >= 1 && state <= 3) seen.line = frame;
        bite = state == 3 || (state == 2 && int16_t(ps2::mem::read16(ctx, line + 106)) > 0);
    }
    __imp__sub_003313B0(ctx);
}

EE_FUNC(sub_00334D70) { // rumble(pattern). The game's own switch for it is off at first and hard to find; ours decides
    const uint32_t option = call_guest(ctx, 0x17DAA0) + 89156;
    const uint8_t was = ps2::mem::read8(ctx, option);
    if (using_touch) ps2::mem::write8(ctx, option, 1);
    __imp__sub_00334D70(ctx);
    ps2::mem::write8(ctx, option, was);
}

// The hand, and where it points. A box over a screen with a hand of its own has the other kind.
void hand_shown(V2 at, bool popup) {
    std::lock_guard guard(lock);
    if (popup) seen.popup = frame;
    else if (recent(seen.popup)) return;
    seen.cursor = frame;
    cursor = at;
}

EE_FUNC(sub_0028EAF0) { // draw a pointer(pointer): 0 is the hand, 14 the mark that there is more to read
    const uint32_t obj = ctx.gpr[4].u32[0], kind = u32(ctx, obj + 4);
    const bool shown = ps2::mem::read8(ctx, obj + 20);
    if (kind == 14 && shown) {
        std::lock_guard guard(lock);
        seen.next = frame;
    }
    if (!kind && shown) hand_shown({f32(ctx, obj + 40), f32(ctx, obj + 44)}, true);
    __imp__sub_0028EAF0(ctx);
}

EE_FUNC(sub_002924F0) { // list a hand with a name under it(hand, list): the bag's, the shops'
    const uint32_t obj = ctx.gpr[4].u32[0];
    hand_shown({f32(ctx, obj + 572), f32(ctx, obj + 576)}, false);
    __imp__sub_002924F0(ctx);
}

EE_FUNC(sub_0029ADF0) { // choice box, a frame of(box, held, pressed)
    const uint32_t box = ctx.gpr[4].u32[0];
    int row = -1;
    bool back = false;
    if (ps2::mem::read8(ctx, box + 1276)) {
        std::lock_guard guard(lock);
        seen.choice = frame;
        const bool ready = ps2::mem::read8(ctx, box + 1277) && !ps2::mem::read8(ctx, box + 1281);
        if (ready && tap) {
            row = box_row_at(ctx, box, tap->at.x, tap->at.y);
            tap.reset();
        }
        if (ready) back = std::exchange(leave, false);
    }
    if (row >= 0) {
        call_guest(ctx, 0x29ACE0, {box, uint32_t(row)}); // cursor
        ctx.gpr[6].u64[0] = 0x100;
    } else if (back) {
        ctx.gpr[6].u64[0] = 0x200;
    }
    __imp__sub_0029ADF0(ctx);
}

EE_FUNC(sub_002B5E10) { // a question in the text box, a frame of(question)
    if (!ps2::mem::read8(ctx, ctx.gpr[4].u32[0] + 52)) { // it has no way out
        std::lock_guard guard(lock);
        seen.answer = frame;
    }
    __imp__sub_002B5E10(ctx);
}

EE_FUNC(sub_003A97A0) { // title, a frame of its choice(title)
    const uint32_t title = ctx.gpr[4].u32[0];
    int item = -1;
    {
        std::lock_guard guard(lock);
        seen.title = frame;
        if (tap && std::abs(tap->at.x) < 130 && tap->at.y > 104 && tap->at.y < 174) item = tap->at.y > 136; // New Game, Continue
        tap.reset();
    }
    if (item >= 0) {
        ps2::mem::write32(ctx, title + 4 * 654, uint32_t(item));
        call_guest(ctx, 0x3A9560, {title});           // arrow
        call_guest(ctx, 0x3A9A10, {title, 0, 0x100}); // choose
    }
    __imp__sub_003A97A0(ctx);
}

EE_FUNC(sub_003A0790) { // the diaries, a frame of their choice(console, held, pressed)
    const uint32_t console = ctx.gpr[4].u32[0];
    int slot = -1;
    {
        std::lock_guard guard(lock);
        seen.slots = frame;
        if (tap && std::abs(tap->at.x) < 290) slot = int(std::floor((tap->at.y + 111) / 106));
        tap.reset();
    }
    const bool saving = u32(ctx, console + 25824);
    if (slot >= 0 && slot < 3 && (saving || ps2::mem::read8(ctx, console + 2208 * uint32_t(slot) + 7480))) { // or it is empty
        call_guest(ctx, 0x3A0BB0, {console, uint32_t(slot)});
        ctx.gpr[6].u64[0] = 0x100;
    }
    __imp__sub_003A0790(ctx);
}

EE_FUNC(sub_00299D40) { // how many, a frame of(chooser, held, pressed)
    const uint32_t chooser = ctx.gpr[4].u32[0];
    if (ps2::mem::read8(ctx, chooser + 2496) == 1) { // open
        std::lock_guard guard(lock);
        dial = {f32(ctx, chooser + 2456), f32(ctx, chooser + 2460)};
        seen.amount = frame;
    }
    __imp__sub_00299D40(ctx);
}

namespace {
// Most screens are a net of places: the number of each, its object, and the numbers of those above, below, left and
// right of it, in 56 bytes. They all move the same way, so a touch makes the place it is on the one above.
constexpr uint32_t kOut = 0; // for point_from
struct Net {
    uint32_t first, count, current; // in the screen: the places, and a pointer to the one the hand is on
    V2 weight = {0.45f, 1};         // of a distance, as most things are wider than they are high
};

// Calls a function of the game's that writes a point where one of its arguments says.
V2 point_from(ps2::CpuContext& ctx, uint32_t function, uint32_t a, uint32_t b, uint32_t c = 0) {
    const uint32_t out = ctx.gpr[29].u32[0] - 16;
    ctx.gpr[29].u32[0] -= 32;
    call_guest(ctx, function, {a == kOut ? out : a, b == kOut ? out : b, c});
    ctx.gpr[29].u32[0] += 32;
    return {f32(ctx, out), f32(ctx, out + 4)};
}
V2 place_of(ps2::CpuContext& ctx, uint32_t object) {
    return point_from(ctx, u32(ctx, u32(ctx, object + 4) + 12), object, kOut);
}

std::optional<Tap> net_tap() {
    std::lock_guard guard(lock);
    seen.nodes = frame;
    return mode == Mode::Cursor ? std::exchange(tap, std::nullopt) : std::nullopt;
}

// The place under a touch, or -1. A page is turned from anywhere.
int place_at(ps2::CpuContext& ctx, uint32_t screen, const Net& net, const Tap& t) {
    int best = -1;
    float nearest = t.mask == ds2::kCross ? 36 : FLT_MAX;
    for (uint32_t i = 0; i < net.count; i++) {
        const uint32_t object = u32(ctx, screen + net.first + 56 * i + 4);
        if (!object) continue;
        const V2 d = t.at - place_of(ctx, object);
        const float distance = length(d * net.weight);
        if (distance < nearest) best = int(i), nearest = distance;
    }
    return best;
}

void net_frame(ps2::CpuContext& ctx, const Net& net, void (*run)(ps2::CpuContext&)) { // (screen, held, pressed)
    const uint32_t screen = ctx.gpr[4].u32[0], here = u32(ctx, screen + net.current);
    const std::optional<Tap> t = net_tap();
    if (!t || !here) return run(ctx);
    const int place = place_at(ctx, screen, net, *t);
    const bool move = place >= 0 && screen + net.first + 56 * uint32_t(place) != here;
    const uint8_t above = ps2::mem::read8(ctx, here + 8);
    if (move) ps2::mem::write8(ctx, here + 8, uint8_t(place));
    if (move) ctx.gpr[5].u64[0] = ctx.gpr[6].u64[0] = 0x10008; // up
    run(ctx);
    if (move) ps2::mem::write8(ctx, here + 8, above);
    if (place < 0 && t->mask == ds2::kCross) return;
    std::lock_guard guard(lock);
    press(t->mask);
}
} // namespace

EE_FUNC(sub_002A1B10) { net_frame(ctx, {96, 35, 2056}, __imp__sub_002A1B10); }     // the bag
EE_FUNC(sub_00351DD0) { net_frame(ctx, {96, 35, 2056}, __imp__sub_00351DD0); }     // and with bins, shelves, a freezer
EE_FUNC(sub_003544B0) { net_frame(ctx, {96, 35, 2056}, __imp__sub_003544B0); }
EE_FUNC(sub_00357180) { net_frame(ctx, {96, 35, 2056}, __imp__sub_00357180); }
EE_FUNC(sub_00359420) { net_frame(ctx, {96, 35, 2056}, __imp__sub_00359420); }
EE_FUNC(sub_0035C6C0) { net_frame(ctx, {96, 35, 2056}, __imp__sub_0035C6C0); }
EE_FUNC(sub_0035F480) { net_frame(ctx, {96, 25, 1496}, __imp__sub_0035F480); }
EE_FUNC(sub_0036FC40) { net_frame(ctx, {96, 7, 496}, __imp__sub_0036FC40); }       // order and sell
EE_FUNC(sub_0037B7B0) { net_frame(ctx, {13248, 12, 13928}, __imp__sub_0037B7B0); } // the seed maker
EE_FUNC(sub_00381180) { net_frame(ctx, {68, 8, 524}, __imp__sub_00381180); }       // a place for the feedbox

EE_FUNC(sub_0037E3D0) { // tools on the wall. No button of this console goes from one half to the other
    uint16_t turn = 0;
    {
        std::lock_guard guard(lock);
        if (mode == Mode::Cursor && tap && tap->mask != ds2::kCross) turn = std::exchange(tap, std::nullopt)->mask;
    }
    if (turn) call_guest(ctx, turn == ds2::kL1 ? 0x37E1E0 : 0x37E300, {ctx.gpr[4].u32[0]});
    net_frame(ctx, {11120, 23, 12416, {0.8f, 0.4f}}, __imp__sub_0037E3D0); // hoes and rods stand
}

EE_FUNC(sub_002B7790) { // what a shop has, a frame of(console): six lines to a page
    const uint32_t list = u32(ctx, ctx.gpr[4].u32[0] + 4);
    const std::optional<Tap> t = net_tap();
    {
        std::lock_guard guard(lock);
        seen.goods = frame;
        const V2 d = t ? t->at - V2(f32(ctx, list + 32), f32(ctx, list + 36)) : V2(-1, -1); // in its box
        const uint32_t item = u32(ctx, list + 4) / 6 * 6 + uint32_t(std::clamp(d.y / 32, 0.0f, 5.0f));
        if (t && length(d - V2(0, 90)) < 40) {
            press(ds2::kLeft);
        } else if (t && length(d - V2(340, 90)) < 40) {
            press(ds2::kRight);
        } else if (d.x > 0 && d.x < 340 && d.y >= 0 && d.y < 192 && item < u32(ctx, list + 16)) {
            ps2::mem::write32(ctx, list + 4, item);
            press(ds2::kCross);
        }
    }
    __imp__sub_002B7790(ctx);
}

EE_FUNC(sub_002B8C30) { // and how many of it(console)
    const uint32_t chooser = u32(ctx, ctx.gpr[4].u32[0] + 8);
    {
        std::lock_guard guard(lock);
        seen.amount = frame;
        dial = {f32(ctx, chooser + 24) + 20, f32(ctx, chooser + 28) + 25};
    }
    __imp__sub_002B8C30(ctx);
}

EE_FUNC(sub_00368CC0) { // a name, a frame of(screen, held, pressed): one of its places is all the letters
    const uint32_t screen = ctx.gpr[4].u32[0];
    if (const std::optional<Tap> t = net_tap()) {
        constexpr uint32_t kLetters = 5;
        const V2 d = t->at - V2(f32(ctx, screen + 9116) + 12, f32(ctx, screen + 9120) + 12);
        int letter = -1;
        for (int i = 0; i < 90; i++) { // 15 across, in fives
            const V2 off = d - V2(float(24 * (i % 15) + 24 * (i % 15 / 5)), float(34 * (i / 15)));
            if (std::abs(off.x) < 14 && std::abs(off.y) < 17) letter = i;
        }
        if (letter >= 0 && ps2::mem::read8(ctx, u32(ctx, screen + 9144) + 4 * uint32_t(letter) + 2)) letter = -1; // none there
        const int place = letter >= 0 ? int(kLetters) : place_at(ctx, screen, {8704, kLetters, 9048}, {t->at, 0});
        if (letter >= 0) ps2::mem::write32(ctx, screen + 9124, uint32_t(letter));
        if (place >= 0) {
            call_guest(ctx, 0x36A060, {screen, uint32_t(place)}); // go there
            std::lock_guard guard(lock);
            press(ds2::kCross);
        }
    }
    __imp__sub_00368CC0(ctx);
}

EE_FUNC(sub_002A4940) { // move the hand on the map(map, held, pressed): anywhere, not from place to place
    const uint32_t map = ctx.gpr[4].u32[0], hand_at = map + 768 + 580;
    bool ask = false;
    {
        std::lock_guard guard(lock);
        seen.map = frame;
        if (tap) {
            ask = length(tap->at - V2(f32(ctx, hand_at), f32(ctx, hand_at + 4))) < 24; // the place it is on already
            ps2::mem::write32(ctx, hand_at, std::bit_cast<uint32_t>(tap->at.x));
            ps2::mem::write32(ctx, hand_at + 4, std::bit_cast<uint32_t>(tap->at.y));
            tap.reset();
        }
        if (ask) press(ds2::kCross);
    }
    __imp__sub_002A4940(ctx);
}

EE_FUNC(sub_003944E0) { // the farm's book, a frame of(book): nine tabs, and the page that is open
    const uint32_t book = ctx.gpr[4].u32[0], page = book + 9056;
    static int tab = -1, wait = 0; // to open, once the page before is closed
    int open = -1;
    {
        std::lock_guard guard(lock);
        seen.ledger = frame;
        if (tap && mode == Mode::Ledger && tap->at.y > -125 && tap->at.y < -68 && std::abs(tap->at.x) < 256) {
            tab = int(std::floor((tap->at.x + 256) / 57));
            wait = 0;
            tap.reset();
        }
        if (tab >= 0 && wait-- <= 0) {
            wait = 12;
            const bool closed = u32(ctx, page) == 0x5BFE80; // what it is with nothing open
            if (closed) open = std::exchange(tab, -1);
            press(closed ? ds2::kCross : ds2::kCircle);
        }
    }
    if (open >= 0) call_guest(ctx, 0x394080, {book, uint32_t(open)});
    __imp__sub_003944E0(ctx);
}

EE_FUNC(sub_003886C0) { // a list in it, a frame of(list, held, pressed)
    const uint32_t list = ctx.gpr[4].u32[0], per_page = u32(ctx, list + 20), first = u32(ctx, list + 32) / std::max(1u, per_page) * per_page;
    std::optional<Tap> t;
    {
        std::lock_guard guard(lock);
        if (mode == Mode::Ledger) t = std::exchange(tap, std::nullopt);
    }
    float nearest = 20;
    for (uint32_t i = 0; t && i < per_page && first + i < u32(ctx, list + 24); i++) {
        const float off = std::abs(t->at.y - point_from(ctx, u32(ctx, u32(ctx, list) + 24), kOut, list, i).y);
        if (off >= nearest) continue;
        nearest = off;
        ps2::mem::write32(ctx, list + 32, first + i);
        ctx.gpr[6].u64[0] = 0x100;
    }
    __imp__sub_003886C0(ctx);
}

EE_FUNC(sub_00384DA0) { // the calendar, a frame of(calendar, held, pressed): the 1st is the third of four across
    std::optional<Tap> t;
    {
        std::lock_guard guard(lock);
        if (mode == Mode::Cursor) t = std::exchange(tap, std::nullopt);
        seen.nodes = frame;
    }
    if (t && std::abs(t->at.x) < 192 && t->at.y > -135 && t->at.y < 132) {
        const int day = int((t->at.y + 135) / 89) * 4 + int((t->at.x + 192) / 96) - 2;
        if (day >= 0) {
            ps2::mem::write32(ctx, ctx.gpr[4].u32[0] + 23684, uint32_t(day));
            ctx.gpr[6].u64[0] = 0x100;
        }
    }
    __imp__sub_00384DA0(ctx);
}

EE_FUNC(sub_003D5050) { // the TV's remote, a frame of(remote, held, pressed)
    {
        std::lock_guard guard(lock);
        seen.tv = frame;
    }
    __imp__sub_003D5050(ctx);
}

EE_FUNC(sub_00223780) { // quick bag, a frame of(bag)
    if (ps2::mem::read8(ctx, ctx.gpr[4].u32[0] + 7588) == 1) {
        std::lock_guard guard(lock);
        seen.bag = frame;
    }
    __imp__sub_00223780(ctx);
}

// ---- Fingers, keys and pads, from the other threads ----

void touch_finger(int phase, int64_t id, float x, float y) {
    std::lock_guard guard(lock);
    const V2 p = V2(x, y) * screen;
    const auto f = std::find_if(fingers.begin(), fingers.end(), [&](const Finger& g) { return g.id == id; });
    if (phase == 0) {
        using_touch = true;
        if (f != fingers.end()) fingers.erase(f);
        const int button = button_at(p);
        const bool on_stick = length(p - stick_at()) < stick_reach() * 1.6f;
        const Role role = button != kNone                               ? Role::Button
                          : mode == Mode::Walk                         ? (on_stick ? Role::Stick : Role::Camera)
                          : mode == Mode::Look                         ? Role::Stick
                                                                        : Role::Tap;
        fingers.push_back({id, role, button, p, p, now_ms(), mode});
        if (role == Role::Button) button_down(button);
        return;
    }
    if (f == fingers.end()) return;
    f->now = p;
    f->moved |= length(p - f->start) > 0.04f * screen.y;
    if (phase != 2) return;
    const Finger gone = *f;
    fingers.erase(f);
    if (gone.role != Role::Tap || gone.mode != mode) return;
    if (gone.moved) swiped(gone.now - gone.start);
    else tapped(gone.now);
}

bool touch_back() {
    if (app::menu::Open()) return false;
    std::lock_guard guard(lock);
    if (mode == Mode::Walk || mode == Mode::Talk || mode == Mode::Title) return settings_toggle();
    leave_mode();
    return true;
}

bool touch_showing() { return using_touch; }

void touch_arrows(std::vector<std::array<float, 3>> around) {
    std::lock_guard guard(lock);
    arrows = std::move(around);
}

void touch_pad(Pad& pad) {
    const auto pushed = [](uint8_t v) { return v < 0x40 || v > 0xC0; };
    if (uint16_t(~pad.buttons) || pushed(pad.lx) || pushed(pad.ly) || pushed(pad.rx) || pushed(pad.ry)) using_touch = false;
    if (!using_touch) return;
    std::lock_guard guard(lock);
    const uint64_t t = now_ms();
    uint16_t down = 0;
    std::erase_if(presses, [&](const Press& p) { return p.until + kPressMs / 2 < t; }); // and let go of a while
    for (const Press& p : presses) {
        if (t >= p.from && t < p.until) down |= p.mask;
    }
    const auto axis = [](float v) { return uint8_t(std::clamp(int(std::lround(v * 127)) + 128, 0, 255)); };
    const Buttons all = buttons(words);
    for (const Finger& f : fingers) {
        const V2 d = push(f);
        switch (f.role) {
        case Role::Button:
            if (all[size_t(f.button)].on && f.button != kBack) down |= all[size_t(f.button)].mask;
            break;
        case Role::Stick: pad.lx = axis(d.x), pad.ly = axis(d.y); break;
        case Role::Camera: pad.rx = axis(d.x), pad.ry = axis(d.y); break;
        case Role::Done: break;
        case Role::Tap:
            if (f.mode != Mode::Talk || mode != Mode::Talk) break;
            if (f.moved) pad.lx = axis(d.x), pad.ly = axis(d.y); // some scenes have you move without the board
            else if (t - f.down_ms > 350) down |= ds2::kCross;
            break;
        }
    }
    pad.buttons &= uint16_t(~down);
}

#ifdef _WIN32
// For trying this out on a PC: with HMAWL_TOUCH set, the mouse is a finger.
bool touch_message(void* hwnd, uint32_t msg, intptr_t lp) {
    static const bool on = std::getenv("HMAWL_TOUCH");
    static bool down = false;
    if (!on || app::menu::Open() || (msg != WM_LBUTTONDOWN && msg != WM_MOUSEMOVE && msg != WM_LBUTTONUP)) return false;
    if (msg != WM_LBUTTONDOWN && !down) return false;
    down = msg != WM_LBUTTONUP;
    RECT r{};
    GetClientRect(HWND(hwnd), &r);
    const float x = float(short(LOWORD(lp))) / float(std::max(1L, r.right)), y = float(short(HIWORD(lp))) / float(std::max(1L, r.bottom));
    touch_finger(msg == WM_LBUTTONDOWN ? 0 : down ? 1 : 2, 0, x, y);
    return true;
}
#endif

// ---- Drawing ----

namespace {
ImFont *font = nullptr, *icons = nullptr, *signs = nullptr;
constexpr float kFontSize = 48, kIconSize = 144, kSignSize = 48;

ImU32 white(float alpha) { return IM_COL32(255, 255, 255, int(std::clamp(alpha, 0.0f, 1.0f) * 255)); }
ImU32 black(float alpha) { return IM_COL32(0, 0, 0, int(std::clamp(alpha, 0.0f, 1.0f) * 255)); }
// What is under a white picture: not black, or it is gone on the black beside a 4:3 screen.
ImU32 plate(float alpha) { return IM_COL32(44, 44, 44, int(std::clamp(alpha, 0.0f, 1.0f) * 190)); }

// One of src/game/touch_icons, as wide or high as its square of `size`.
void draw_icon(ImDrawList* d, ImFont* from, V2 c, float size, ImWchar picture, ImU32 ink) {
    const ImFontGlyph* g = from ? from->FindGlyphNoFallback(picture) : nullptr;
    if (!g) return;
    const float k = size / from->FontSize;
    const V2 corner = c - V2(size, size) / 2;
    d->AddImage(ImGui::GetIO().Fonts->TexID, corner + V2(g->X0, g->Y0) * k, corner + V2(g->X1, g->Y1) * k,
                {g->U0, g->V0}, {g->U1, g->V1}, ink);
}

void draw_text(ImDrawList* d, V2 c, float size, const char* text, float alpha) {
    ImFont* use = font ? font : ImGui::GetFont();
    const V2 at = c - use->CalcTextSizeA(size, FLT_MAX, 0, text) / 2;
    for (int i = 0; i < 16; i++) { // a soft shadow
        const float turn = float(i) * 0.7854f, away = size * (i < 8 ? 0.06f : 0.13f);
        d->AddText(use, size, at + V2(std::cos(turn), std::sin(turn) + 0.4f) * away, black((i < 8 ? 0.2f : 0.08f) * alpha), text);
    }
    d->AddText(use, size, at, white(alpha), text);
}

// Which button of the pad it is: the game's own texts call them by these signs.
void draw_sign(ImDrawList* d, V2 c, float size, uint16_t mask, ImU32 ink, ImU32 edge) {
    const ImWchar sign = mask == ds2::kCross ? icon::kPsCross : mask == ds2::kSquare ? icon::kPsSquare
                       : mask == ds2::kTriangle ? icon::kPsTriangle : mask == ds2::kCircle ? icon::kPsCircle
                       : mask == ds2::kR1 ? icon::kPsR1 : mask == ds2::kR2 ? icon::kPsR2 : mask == ds2::kL2 ? icon::kPsL2 : 0;
    if (!sign) return;
    const bool wide = mask & (ds2::kR1 | ds2::kR2 | ds2::kL2);
    const V2 half = V2(size, wide ? size * 0.68f : size) / 2 + V2(size, size) * 0.07f;
    d->AddRectFilled(c - half, c + half, edge, wide ? size * 0.26f : half.x);
    draw_icon(d, signs, c, size, sign, ink);
}
} // namespace

void touch_fonts() {
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    fonts->AddFontDefault(); // the SDK's menu
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    const auto add = [&](const auto& data, float size, const ImWchar* which) {
        return fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(data), sizeof(data), size, &config, which);
    };
    static constexpr ImWchar kIcons[] = {0xE000, icon::kPsCircle - 1, icon::kPsTriangle + 1, icon::kEnd - 1, 0};
    static constexpr ImWchar kSigns[] = {icon::kPsCircle, icon::kPsTriangle, 0};
    font = add(kTouchFont, kFontSize, nullptr);
    icons = add(icon::kFont, kIconSize, kIcons);
    signs = add(icon::kFont, kSignSize, kSigns);
}

void touch_draw() {
    const V2 size = ImGui::GetIO().DisplaySize;
    std::lock_guard guard(lock);
    if (size.x > 0 && size.y > 0) screen = size;
    if (!using_touch || app::menu::Open()) return;

    static std::array<float, kButtons> there{}; // 0 to 1: buttons come and go softly
    static std::array<Word, kButtons> word{};
    static uint64_t last_ms = 0;
    const uint64_t t = now_ms();
    const float step = std::min(1.0f, float(t - std::exchange(last_ms, t)) / 120.0f);
    const float clear = std::clamp(app::Get().touch_opacity / 0.65f, 0.1f, 1.5f); // 0.65 is what the settings start with

    ImDrawList* d = ImGui::GetBackgroundDrawList();
    const Buttons all = buttons(words);
    for (size_t i = 0; i < kButtons; i++) {
        const Button& b = all[i];
        there[i] = std::clamp(there[i] + (b.on ? step : -step), 0.0f, 1.0f);
        if (b.on) word[i] = b.word;
        if (there[i] <= 0) continue;
        const bool down = std::any_of(fingers.begin(), fingers.end(),
                                      [&](const Finger& f) { return f.role == Role::Button && f.button == int(i); });
        const float a = there[i] * clear, r = b.r * (down ? 0.93f : 0.8f + 0.2f * there[i]);
        const bool main = b.mask == ds2::kCross, light = main != down; // a finger turns the colors round
        if (i == kCross && bite && recent(seen.line)) { // a second to take it in
            const float wave = float(t % 400) / 400;
            d->AddCircleFilled(b.at, r * (1 + 0.45f * wave), white(0.5f * (1 - wave) * a), 48);
        }
        d->AddCircleFilled(b.at, r, light ? white(0.93f * a) : plate(a), 48);
        const ImU32 ink = light ? black(a) : white(a);
        draw_icon(d, icons, b.at, r * 1.24f, word[i].icon, ink);
        draw_sign(d, b.at + V2(r, r) * 0.72f, std::max(0.042f * screen.y, r * 0.5f), b.mask, ink, light ? white(a) : black(a));
        if (word[i].text) draw_text(d, b.at + V2(0, r + 0.029f * screen.y), 0.042f * screen.y, word[i].text, a);
    }

    if (mode == Mode::Walk) {
        char time[16];
        std::snprintf(time, sizeof time, "%s %02d:%02d", morning ? "AM" : "PM", hours, minutes);
        // the full overlay fills the corner: then below the gear
        const V2 at = app::Get().debug_overlay >= 2 ? V2(0.15f, 0.225f) : V2(screen.x / screen.y - 0.17f, 0.1f);
        draw_text(d, at * screen.y, 0.055f * screen.y, time, clear);
    }

    if (mode == Mode::Settings) {
        for (const auto& [left, right, y] : arrows) {
            for (const float side : {-1.0f, 1.0f}) {
                const V2 at = from_game({side < 0 ? left : right, y}), r = V2(side, 1) * 0.014f * screen.y;
                d->AddTriangleFilled(at + V2(r.x, 0), at - V2(r.x * 0.6f, r.y), at + V2(-r.x * 0.6f, r.y), IM_COL32(130, 44, 20, 255));
            }
        }
    }

    if (mode == Mode::Walk) { // the stick: under the thumb, or where one could be
        const auto f = std::find_if(fingers.begin(), fingers.end(), [](const Finger& g) { return g.role == Role::Stick; });
        const bool held = f != fingers.end();
        const V2 at = stick_at();
        const V2 knob = held ? at + push(*f) * stick_reach() : at;
        const float a = (held ? 1.0f : 0.6f) * clear, r = stick_reach();
        d->AddCircleFilled(at, r, plate(a), 64);
        d->AddCircleFilled(knob, r * 0.45f, white(0.93f * a), 48);
    }
}
