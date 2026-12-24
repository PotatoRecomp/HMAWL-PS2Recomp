# Harvest Moon: A Wonderful Life - PS2 Recomp Status

| Area | Status | Notes |
|---|---|---|
| Boot, title screen & opening story | ![works](https://img.shields.io/badge/-works-brightgreen) | The whole prologue plays through to chapter 1, "The Beginning" |
| Gameplay | ![partial](https://img.shields.io/badge/-partial-yellow) | Days 1 to 4 of chapter 1. Crops: till, plant, water, sprout, harvest. Animals: milking, feeding, letting the cow out to pasture, ordering a rooster, its delivery, naming, carrying and petting it. Village: seed shop, bar, order book, talking to villagers, doors and their opening hours. Also the bag, map, ledger and diary. Not played: a planted crop up to its harvest, the dig site, Van's shop, festivals and later chapters |
| Movies (Sofdec) | ![works](https://img.shields.io/badge/-works-brightgreen) | Title demo (to the end, and skipped with Start), the first dream, staff roll (to the end; started from the title screen for the test, not by finishing the game). The other two dreams are the same format but have not been seen |
| Save & load | ![works](https://img.shields.io/badge/-works-brightgreen) | From the diary: new save, overwrite, and load after a restart |
| Keyboard | ![works](https://img.shields.io/badge/-works-brightgreen) | Arrow keys / WASD drive both the d-pad and the left stick |
| Gamepad | ![untested](https://img.shields.io/badge/-untested-lightgrey) | Handled by the SDK, not tried with this game |
| Music & voices (ADX) | ![works](https://img.shields.io/badge/-works-brightgreen) | Decoded by the SDK's ADX voices |
| Sound effects (`MODSD.IRX`) | ![partial](https://img.shields.io/badge/-partial-yellow) | Own implementation of the disc's sound driver. Notes, loops and volume follow the driver's code; not compared by ear with a PS2 |
| Vulkan | ![works](https://img.shields.io/badge/-works-brightgreen) | Full prologue, the farm, and the village. Three full 24000-vblank prologue runs without errors or white textures (Intel UHD) |
| Direct3D 12 | ![works](https://img.shields.io/badge/-works-brightgreen) | Boot, load, house, farm, movies, ledger, village doors. Shorter sessions than Vulkan |
| Direct3D 11 | ![partial](https://img.shields.io/badge/-partial-yellow) | One short session: load, farm, an evening in the bar. No errors |
| Widescreen | ![partial](https://img.shields.io/badge/-partial-yellow) | 4:3 to 32:9 on the farm, in the village, in rooms and the bar, with the sun, moon, stars, rain and snow. Mostly on Vulkan; the bar, the coast and the bag also on Direct3D 12 and 11. The HUD stays in the middle 4:3 of the picture. Small rooms end before a wide picture does, so there is black past the walls, a little at 16:9 and a lot at 32:9. Wider pictures draw more: on an Intel UHD at 2x the slowest 10 seconds of the prologue ran at 49 FPS in 16:9 and 29 in 32:9. Later chapters and festivals not seen |
| Picture accuracy | ![untested](https://img.shields.io/badge/-untested-lightgrey) | No visible errors in the scenes above, but not compared with a real PS2. Distance fog is drawn on all three renderers |
| In-game settings menu | ![works](https://img.shields.io/badge/-works-brightgreen) | Opened at the title, the diary screens, in the house, on the farm, in the bag and the order book, over the game's own choice boxes, and all through room changes. Every setting changes and is saved, including the renderer and resolution; fullscreen was not tried, only borderless and window. Seen on all three renderers, 4:3 to 32:9. L3 + R3 was tested with keys standing in for them, not with a gamepad. During movies and loading F10 opens the SDK's menu instead |
| Cheats | ![partial](https://img.shields.io/badge/-partial-yellow) | Each one checked on a day 4 save, against the game's own data. Infinite Gold with an order: placed, reopened, and cancelled; other shops use the same function but were not tried. Time: half speed over midnight, and a night's sleep with the clock stopped. Not seen: what they do to later chapters, and what full friendship does to the story |
| 60 FPS | ![unsupported](https://img.shields.io/badge/-unsupported-red) | Not started |
| Android | ![unsupported](https://img.shields.io/badge/-unsupported-red) | The SDK supports it, this project has no Android build yet |
| Other disc regions | ![unsupported](https://img.shields.io/badge/-unsupported-red) | NTSC-U (`SLUS_211.71`) only |
