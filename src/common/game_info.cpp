#include "app/app.h"
#include "app/keys.h"
#include "app/menu.h"
#include "camera.h"
#include "cheats.h"
#include "kernel/kernel.h"
#include "language.h"
#include "minimap.h"
#include "settings_menu.h"
#include "smooth.h"

void install_modsd_sound();
bool picture_4_3();
bool picture_stretched();

// The game waits for the next vblank in a loop, where it may have been given a function to run meanwhile (0x5C8A90).
static bool waits_for_vblank(ps2::CpuContext& c, uint32_t pc) {
    return pc == 0x107C40 && ps2::mem::read32(c, 0x5C8A90) == 0;
}

static void init() {
    install_modsd_sound();
    ps2::kernel::idle_loop = waits_for_vblank;
}

static void draw_ui(double fps, int frame_w, int frame_h, const char* backend_name) {
    app::menu::Draw(fps, frame_w, frame_h, backend_name);
    minimap_draw(fps, frame_w, frame_h, backend_name);
}

const app::GameInfo app::kGame = {
    .title = L"Harvest Moon: A Wonderful Life",
    .short_title = L"Harvest Moon AWL",
    .name = L"HMAWL",
    .log = "hmawl",
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"Put the Harvest Moon: A Wonderful Life - Special Edition US disc image (.chd or .iso) in the assets folder.",
    .images = {{"SLUS_211.71", "HMAWL"}},
    .load = app::keys::Load,
    .save = app::keys::Save,
    .init = init,
    .loaded = nullptr,
    .window = nullptr,
#ifdef _WIN32
    .message = settings_message,
#else
    .message = nullptr,
#endif
    .ui = draw_ui,
    .pad = settings_pad,
    .rumble = nullptr,
    .widescreen_2d = true,
    .fixed_rate = true,
    .picture_4_3 = picture_4_3,
    .picture_stretched = picture_stretched,
    .storage_folder = "HMAWL",
    .sliders = {{"night_brightness", "NIGHT BRIGHTNESS", "PICTURE", &night_brightness, 1.0f, 1.0f, 2.0f, 0.05f, true},
#ifdef PS2RECOMP_ANDROID
                {"swipe_speed", "SWIPE SPEED", "CONTROLS", &swipe_speed, 1.0f, 0.25f, 3.0f, 0.05f, true},
#endif
    },
    .toggles = {{"fps60", "60 FPS", "PICTURE", &sixty_fps, true},
                {"minimap", "MINIMAP", "PICTURE", &minimap_enabled, true},
#ifdef PS2RECOMP_ANDROID
                {"swipe_camera", "SWIPE FOR CAMERA", "CONTROLS", &swipe_camera, true},
#endif
                {"infinite_gold", "INFINITE GOLD", "CHEATS", &cheats.infinite_gold, false},
                {"never_tired", "NEVER TIRED", "CHEATS", &cheats.never_tired, false},
                {"never_hungry", "NEVER HUNGRY", "CHEATS", &cheats.never_hungry, false},
                {"happy_animals", "HAPPY ANIMALS", "CHEATS", &cheats.happy_animals, false},
                {"time_buttons", "R3 STOPS TIME, L3 STARTS IT", "CHEATS", &cheats.time_buttons, false}},
    .choices = {{"game_language", "GAME LANGUAGE", "LANGUAGE", &game_language, 0, {"ENGLISH", "INDONESIA"}},
                {"clock", "STOP OR SLOW TIME", "CHEATS", &cheats.time, 0, {"NORMAL", "HALF", "STOPPED"}},
                {"run_speed", "RUN SPEED", "CHEATS", &cheats.run_speed, 0, {"NORMAL", "1.5X", "2X", "3X"}},
#ifndef PS2RECOMP_ANDROID // Android already has Aspect Ratio in the Graphics tab
                {"aspect_mode", "ASPECT RATIO", "PICTURE", &app::Get().aspect_mode, 2,
                 {"4:3", "16:9", "WINDOW", "16:10", "21:9", "32:9"}}, // in the SDK's order
#endif
    },
    .actions = {{"GET MAX GOLD", "CHEATS", [] { ask_game(max_gold); }},
                {"GET ALL TOOLS", "CHEATS", [] { ask_game(all_tools); }},
                {"MASTER ALL TOOLS", "CHEATS", [] { ask_game(master_tools); }},
                {"BEFRIEND EVERYONE", "CHEATS", [] { ask_game(max_friendship); }}},
    .look = camera_swipe,
    .touch_buttons = settings_touch_buttons,
    .ui_fonts = minimap_load_fonts,
};
