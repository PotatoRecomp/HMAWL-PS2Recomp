#include "app/app.h"
#include "app/keys.h"
#include "app/menu.h"
#include "cheats.h"
#include "settings_menu.h"
#include "touch_ui.h"

void install_modsd_sound();
bool picture_4_3();

static void draw_ui(double fps, int frame_w, int frame_h, const char* backend) {
    app::menu::Draw(fps, frame_w, frame_h, backend);
    touch_draw();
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
    .init = install_modsd_sound,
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
    .picture_4_3 = picture_4_3,
    .storage_folder = "HMAWL",
    .toggles = {{"infinite_gold", "INFINITE GOLD", "CHEATS", &cheats.infinite_gold, false},
                {"never_tired", "NEVER TIRED", "CHEATS", &cheats.never_tired, false},
                {"never_hungry", "NEVER HUNGRY", "CHEATS", &cheats.never_hungry, false},
                {"happy_animals", "HAPPY ANIMALS", "CHEATS", &cheats.happy_animals, false}},
    .choices = {{"clock", "TIME", "CHEATS", &cheats.time, 0, {"NORMAL", "HALF", "STOPPED"}},
                {"aspect_mode", "ASPECT RATIO", "PICTURE", &app::Get().aspect_mode, 2,
                 {"4:3", "16:9", "WINDOW", "16:10", "21:9", "32:9"}}}, // in the SDK's order
    .ui_active = touch_showing,
    .finger = touch_finger,
    .back = touch_back,
    .ui_fonts = touch_fonts,
};
