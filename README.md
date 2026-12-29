# Harvest Moon: A Wonderful Life - PS2 Recomp

An unofficial native PC (Windows x64) and Android (ARM64) port of the PlayStation 2 version of **Harvest Moon: A Wonderful Life - Special Edition**, with higher internal resolution scaling, anti-aliasing, three graphics backends, on-screen touch controls, rebindable keyboard controls, and other enhancements.

This port was created using the [PS2 ELF Recomp](https://github.com/PotatoRecomp/PS2-ELFRecomp) SDK.

> [!IMPORTANT]
> This project is in early development. The opening story and the first days on the farm are playable, with music, movies, and saves. Festivals and later chapters have not been played yet, so expect bugs. See [STATUS.md](STATUS.md) for what has been tested and what has not.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired NTSC-U copy of the game (`.iso` or `.chd`, `SLUS_211.71`) to build and play.

## Installation

There is no public release yet. Testers get a zip for Windows and an APK; to make them yourself, see [Building](#building).

### Windows
- Extract the whole zip to a folder you can write to, and put your NTSC-U game `.iso` or `.chd` in its `assets` folder.
- Run `HMAWL.exe`. The first start compiles the game code from your disc image. That takes a few minutes and happens only once.
- Settings can be adjusted at any time in the in-game menu, opened with <kbd>F10</kbd> or L3 + R3, or in `settings.toml` beside the exe.

### Android
- Install the APK, start it, and allow it to use its folder.
- Tap **Import** and pick your NTSC-U game `.iso` or `.chd`, or put it in the `HMAWL` folder of the phone's shared storage yourself.
- If something goes wrong, send `Settings > System > Report a Bug` from the phone it happened on.
- Settings can be adjusted at any time with the settings button at the top of the screen or the phone's Back button.

## Features

### Touch controls (Android)
The SDK's on-screen PlayStation 2 pad: the left stick, the D-pad and every button. It goes away while a gamepad is used.
- **Swipe for the camera** - Outdoors, draw a finger over the right half of the screen to look around, up and down too. Turn it off under `Settings > Controls` to have the right stick back, or change how fast it goes.
- **Layout editor** - Move, resize, and hide each button as well as the **Minimap**. `L3` and `R3` are hidden at first; show them to open the in-game settings menu with both.
- **Opacity, floating stick, vibration** - In the settings.

Touch controls made for this game, with buttons that say what they do and menus that are tapped, are on the [`android-touch-ui`](https://github.com/PotatoRecomp/HMAWL-PS2Recomp/tree/android-touch-ui) branch.

### Settings menu
- **In the game's own look** - Drawn by the game itself, with its window, cursor, font, and sounds, while the world stands still. Display, graphics, sound, and cheats.
- **FPS Overlay** - `Off`, `Minimum` (frame rate and speed), or `Full`, on the Display page.
- **More Settings** - Opens the SDK's overlay for the rest: keyboard setup, patches, textures, memory card import and export, and the debug overlay. The same overlay opens during movies.

### Language
- **English or Indonesian** - `Language` on the Display page of the menu, or `Settings > Gameplay` on a phone. It changes the game's own text: conversations, items, menus, diaries, and TV. Text already on screen changes the next time it is opened.
- Words that are pictures ("Check", "Help", "ALL"), the names of people, and this port's own settings stay in English.

### Cheats
All off by default, on the Cheats page of the menu. They are also under `Settings > Gameplay` on a phone and under `More Settings` on PC; `Time` is called `Stop or slow time` there.
- **Infinite Gold** - Keeps your gold at `9,999,999 G` and prevents purchases from reducing it (capped safely below the script engine's signed fixed-point limit so all shops accept it).
- **Never Tired / Never Hungry** - Stamina and fullness stay full.
- **Happy Animals** - Affection, condition, and health of all your animals stay full.
- **Run Speed** - `Normal`, `1.5x`, `2x`, or `3x` on foot, indoors and outdoors. Riding is not faster.
- **Time** - `Normal`, `Half` speed, or `Stopped`. A stopped day lasts until you go to bed.
- **R3 Stops Time, L3 Starts** - Changes `Time` without opening the menu, on letting go of the button. On a phone the two buttons appear while this is on. On PC it needs a gamepad: the keyboard has no `L3` or `R3`.
- **Get Max Gold, Get All Tools, Master All Tools, Befriend Everyone** - Done once, each time you choose them (works from both the in-game menu and Android `Settings > Gameplay`). `Get Max Gold` sets gold to `9,999,999 G`; `Befriend Everyone` maxes both friendship and bachelorette affection.

> [!WARNING]
> What a cheat has changed is saved with the game and stays after you turn it off. Keep a separate save if you want to go back.

Most display, graphics, and texture options come from the SDK. Not every combination has been tried with this game.

### Display
- **Display Mode** - Switch between Fullscreen, Borderless, and Windowed.
- **Widescreen** - The 3D camera shows more to the sides, up to 32:9, and the HUD keeps its shape. Follows the window by default, or pick `4:3`, `16:9`, `16:10`, `21:9`, or `32:9`. The bag, map, title, and other full-screen menus stay 4:3, except the one for typing a name, which is stretched to 16:9.
- **Render Scale** - Internal PS2 resolution from 0.75x to 6x.
- **60 FPS** - Shows 60 pictures a second instead of the game's 30 across all 3D scenes (title, indoors, outdoors, and 4:3 3D scenes), by making one halfway between every two. The game's speed does not change. On by default. Arms and legs still move at 30, and so do the HUD and other 2D parts. On a phone the switch is also under `Settings > Gameplay`. The picture comes one or two sixtieths of a second later, and the GPU has twice the work, so a phone gets warmer and its battery lasts less long.
- **Minimap** - An outdoor Forget-Me-Not Valley minimap in a rustic wooden frame matching the game's HUD. Uses a single static top-down map texture with real-time player position, camera view cone, nearby landmarks, and outdoor villagers; hides automatically indoors and in full-screen menus. On by default, toggleable in Settings, and movable/resizable in the Android touch layout editor.
- **V-Sync & Frame Skip** - Toggle V-Sync and frame skip. There is no higher frame rate limit to choose: the game counts its time in frames, so it would only run faster.
- **Debug Overlay** - FPS and speed, or a full view with frametime graph, VRAM, and GS/VU load.

### Graphics
- **Multiple Backends** - Native Vulkan, Direct3D 12, and Direct3D 11 hardware GS renderers on Windows, and Vulkan on Android, with distance fog on all of them.
- **Anti-Aliasing** - `Off`, `FXAA`, `SMAA`, `MSAA 2x`, `MSAA 4x`, `MSAA 2x + FXAA`, and `MSAA 4x + SMAA`.
- **Scaling Filter (AMD FidelityFX)** - `Nearest`, `Bilinear`, `CAS` (Contrast Adaptive Sharpening), and `FSR 1` (EASU + RCAS).

### Audio and Video
- **Music & Voices** - ADX streams decoded natively and mixed at 48 kHz.
- **Sound Effects** - The game's own IOP sound driver (`MODSD.IRX`) reimplemented on top of the SDK synthesizer.
- **Sofdec Movies** - Title demo, dreams, and staff roll, drawn where the game places them on screen.

### Textures and Modding
- **Custom Textures & Dumping** - Texture replacement and texture dumping.
- **Custom User Patches (`.pnach`)** - Import and toggle `patch=1,EE,...` patches from More Settings.

### Input
- **Camera** - Outdoors the right stick also raises and lowers the camera, from nearly straight above to the ground. The original game only turns it. `L1` puts it back behind you. Rooms, the barns and other places with a view of their own keep it.
- **Touch** - On Android, see [above](#touch-controls-android).
- **Keyboard** - Rebindable in More Settings.
- **Controller** - SDL3 support for Xbox, PlayStation, and Switch controllers. Not tested with this game yet.

| PS2 | Default keys |
|---|---|
| D-Pad and Left Stick | <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> or arrow keys |
| Right Stick (camera) | <kbd>Left Shift</kbd> with the same keys |
| Cross | <kbd>Z</kbd> or <kbd>Space</kbd> |
| Circle | <kbd>X</kbd> or <kbd>Backspace</kbd> |
| Square | <kbd>C</kbd> or <kbd>J</kbd> |
| Triangle | <kbd>V</kbd> or <kbd>K</kbd> |
| L1 / R1 | <kbd>Q</kbd> / <kbd>E</kbd> or <kbd>U</kbd> / <kbd>O</kbd> |
| L2 / R2 | <kbd>1</kbd> / <kbd>3</kbd> or <kbd>I</kbd> / <kbd>P</kbd> |
| Start | <kbd>Enter</kbd> |
| Select | <kbd>Tab</kbd> or <kbd>Right Shift</kbd> |

### General
- **Persistent Saves** - Memory card saves in `memcards/mc0/`, with memory card import and export.
- **Diagnostic Report** - <kbd>F9</kbd> saves logs, settings, and a screenshot to `reports/`. Nothing is uploaded.
- **Bug Reporter (Android)** - `Settings > System > Report a Bug` packs your note, the logs, the settings, a screenshot, and the phone's details into `reports/`. It is sent to the developers only if the APK was built with a report server. No saves or game files.
- **Pause On Focus Loss** - Pauses the game and audio when the window loses focus.

## System Requirements

### Windows (Minimum)
- **OS**: Windows 10 64-bit
- **CPU**: 64-bit x86-64 processor with SSE2 support
- **GPU**: Vulkan 1.1, Direct3D 12, or Direct3D 11 capable GPU
- **Memory**: 4 GB RAM
- **Storage**: 5 GB for the game disc image, compiled code, and saves

### Android (Minimum)
- **OS**: Android 10 (ARM64 `arm64-v8a`)
- **GPU**: Vulkan 1.1
- **Storage**: 2 GB for the game disc image and saves

## Building

> [!WARNING]
> This port needs SDK changes that are not part of the SDK repository yet (sound driver support, fog, the 60 FPS mode, and fixes for textures and Vulkan fullscreen). Until they are, the code in this repository does not build with an unmodified SDK.

### Windows
1. Place the `PS2-ELFRecomp` SDK inside this repository as `sdk/`.
2. Put your NTSC-U game `.iso` or `.chd` in the `assets/` folder.
3. Install Visual Studio 2022+ with **Desktop development with C++**, **C++ Clang tools for Windows** (or LLVM for Windows), and **C++ CMake tools for Windows** (plus Ninja).
4. Run `build.bat` (or `build.bat debug` for a debug build). It takes `SLUS_211.71` out of the disc image, checks its hash, recompiles it, and builds `out/build/release/HMAWL.exe`. After that, `build_pc.bat` is enough for later builds.

### Android
1. Do the Windows steps first: the Android build uses the game code they recompile into `generated/`.
2. Install JDK 17 or 21, Gradle, and the Android SDK with build tools 37.0.0, platform 36.1 and NDK 30.0.16138531.
3. Optional: for a report server, put `url=` and `key=` lines in `android/report-server.txt`. Without it, bug reports stay on the phone.
4. Run `build_android.bat`. The APK is `android/app/build/outputs/apk/release/app-release.apk`.

### Release
`release.bat` builds both and packs them into `out/release/`. The zip for Windows holds no game code: it brings the compiler, and `HMAWL.exe` makes `HMAWL.dll` from the player's own disc image. The APK does hold the recompiled code.

With `ORG_GRADLE_PROJECT_testBuild=1` set, `build_android.bat` makes an APK for testers: it always shows "Test build by PotatoRecomp Team. Do not share this build." at the bottom of the screen.

### Layout

| Path | Contents |
|---|---|
| `config/game.toml` | Recompiler input: symbols, extra functions, jump table hints |
| `src/common/game_info.cpp` | Title, disc check, and hooks into the SDK app |
| `src/common/minimap.cpp` | Outdoor minimap overlay and its static valley map texture |
| `src/common/modsd_sound.cpp` | The game's sound driver on top of the SDK synthesizer |
| `src/game/movie.cpp` | Sofdec movies: FFmpeg, or libmpeg2 on Android, behind the game's own movie library calls |
| `src/game/widescreen.cpp` | Widescreen: the camera, what it culls, and the 2D sky effects |
| `src/game/settings_menu.cpp` | The in-game settings menu |
| `src/game/smooth.cpp` | 60 FPS |
| `src/game/offscreen.cpp` | Leaves out what lies outside the picture |
| `src/game/language.cpp` | The game's text in another language |
| `lang/id/` | The Indonesian text, a file for each of the game's. After a change, run `python tools/lang.py pack`; its notes say how the lines are written |
| `src/game/cheats.cpp` | The cheats |
| `src/game/camera.cpp` | The outdoor camera: up and down, and by a finger |
| `src/game/walking.cpp` | Running in every direction with a round stick, and the run speed cheat |
| `android/` | The Android app around the SDK's |
| `tools/` | Disc extractor, symbol finder, smoke test, and text packer |

## Community & Support

- **Donate / Support**: https://sociabuzz.com/chizuui/tribe
- **Discord (Potato Recomp)**: https://discord.gg/QUMGWeJDbr
- **Telegram Chat**: https://t.me/indonesiarecompcomunity
- **Telegram Channel**: https://t.me/potatorecomp

## Credits

- [PS2 ELF Recomp](https://github.com/PotatoRecomp/PS2-ELFRecomp): the recompiler and runtime this port is built on.
- [FFmpeg](https://ffmpeg.org/) (LGPL): Sofdec movie decoding.
- libmpeg2 (GPL): Sofdec movie decoding on Android.

## License

GPL-3.0, see [LICENSE](LICENSE). The SDK under `sdk/` keeps its own license.

This is an unofficial project, unaffiliated with Marvelous or Natsume.
