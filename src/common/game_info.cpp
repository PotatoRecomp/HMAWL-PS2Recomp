#include "app/app.h"
#include "app/keys.h"
#include "app/menu.h"

void install_modsd_sound();
bool picture_4_3();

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
    .message = app::menu::HandleMessage,
    .ui = app::menu::Draw,
    .pad = app::menu::ApplyPad,
    .rumble = nullptr,
    .widescreen_2d = true,
    .picture_4_3 = picture_4_3,
    .storage_folder = "HMAWL",
    .choices = {{"aspect_mode", "ASPECT RATIO", "PICTURE", &app::Get().aspect_mode, 2,
                 {"4:3", "16:9", "WINDOW", "16:10", "21:9", "32:9"}}}, // in the SDK's order
};
