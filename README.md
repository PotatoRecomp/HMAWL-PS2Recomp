# Harvest Moon: A Wonderful Life - PS2 Recomp

An unofficial native PC (Windows x64) and Android (ARM64) port of the PlayStation 2 version of **Harvest Moon: A Wonderful Life - Special Edition**, with higher internal resolution scaling, anti-aliasing, three graphics backends, touch controls made for this game, rebindable keyboard controls, and other enhancements.

This port was created using the [PS2 ELF Recomp](https://github.com/PotatoRecomp/PS2-ELFRecomp) SDK.

> [!IMPORTANT]
> This project is in early development. The opening story and the first days on the farm are playable, with music, movies, and saves. Festivals and later chapters have not been played yet, so expect bugs. See [STATUS.md](STATUS.md) for what has been tested and what has not.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired NTSC-U copy of the game (`.iso` or `.chd`, `SLUS_211.71`) to build and play.

## Installation

There are no prebuilt releases yet. See [Building](#building).

### Windows
- Put your NTSC-U game `.iso` or `.chd` in the `assets` folder.
- Run `HMAWL.exe`.
- Settings can be adjusted at any time in the in-game menu, opened with <kbd>F10</kbd> or L3 + R3, or in `settings.toml` beside the exe.

### Android
- Install the APK you built, and put your NTSC-U game `.iso` or `.chd` in the `HMAWL` folder of the phone's shared storage.
- Start the game and allow it to use that folder.
- Settings can be adjusted at any time with the gear button or the phone's Back button.

## Features

### Touch controls (Android)
Not a gamepad drawn over the picture: the game itself says what can be done, and only that is on the screen.
- **Buttons that say what they do** - `Talk`, `Pick Up`, `Harvest`, `Milk`, `Ride`, `Put Down`. They come and go with what is in front of you and in your hands. Each has its own picture, a solid black and white shape, and a small badge with its button on the PS2 pad, because the texts of the game call them by it.
- **Menus by touch** - Tap an item, a category, a shelf, what a shop sells, a line of a choice, a letter of a name, a page of the ledger, a day, a diary, or a place on the map, and it is chosen. Hold a finger on an item to read about it. How many to buy is set with `-10`, `-1`, `+1`, `+10`.
- **Fishing** - `Reel` grows and the phone vibrates when a fish bites. Hold it to bring the fish in.
- **Walk and look** - A stick at the lower left that stays where it is. Drag anywhere else to turn the camera.
- **At the top** - Settings, bag, map, look around, and a whistle each for the dog and the horse, once you have them.
- **Talking and scenes** - Tap anywhere to go on.
- **Gamepads and keyboards** - Use one, and the touch controls make way for the game's own button board until you touch the screen again.

### Settings menu
- **In the game's own look** - Drawn by the game itself, with its window, cursor, font, and sounds, while the world stands still. Display, graphics, sound, and cheats.
- **FPS Overlay** - `Off`, `Minimum` (frame rate and speed), or `Full`, on the Display page.
- **More Settings** - Opens the SDK's overlay for the rest: keyboard setup, patches, textures, memory card import and export, and the debug overlay. The same overlay opens during movies.

### Cheats
All off by default, on the Cheats page of the menu.
- **Infinite Gold** - Nothing you pay for takes gold. You still need enough to buy it.
- **Never Tired / Never Hungry** - Stamina and fullness stay full.
- **Happy Animals** - Affection, condition, and health of all your animals stay full.
- **Time** - `Normal`, `Half` speed, or `Stopped`. A stopped day lasts until you go to bed.
- **Get Max Gold, Get All Tools, Master All Tools, Befriend Everyone** - Done once, each time you choose them.

> [!WARNING]
> What a cheat has changed is saved with the game and stays after you turn it off. Keep a separate save if you want to go back.

Most display, graphics, and texture options come from the SDK. Not every combination has been tried with this game.

### Display
- **Display Mode** - Switch between Fullscreen, Borderless, and Windowed.
- **Widescreen** - The 3D camera shows more to the sides, up to 32:9, and the HUD keeps its shape. Follows the window by default, or pick `4:3`, `16:9`, `16:10`, `21:9`, or `32:9`. The bag, map, title, and other full-screen menus stay 4:3.
- **Render Scale** - Internal PS2 resolution from 0.75x to 6x.
- **V-Sync, Frame Skip & Frame Rate Cap** - Toggle V-Sync and frame skip, and set an FPS cap.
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
- **Touch** - On Android, see [above](#touch-controls-android).
- **Keyboard** - Rebindable in More Settings.
- **Controller** - SDL3 support for Xbox, PlayStation, and Switch controllers. Not tested with this game yet.

| PS2 | Default keys |
|---|---|
| D-Pad and Left Stick | <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> or arrow keys |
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
> This port needs SDK changes that are not part of the SDK repository yet (sound driver support, fog, and fixes for textures and Vulkan fullscreen). Until they are, the code in this repository does not build with an unmodified SDK.

### Windows
1. Place the `PS2-ELFRecomp` SDK inside this repository as `sdk/`.
2. Put your NTSC-U game `.iso` or `.chd` in the `assets/` folder.
3. Install Visual Studio 2022+ with **Desktop development with C++**, **C++ Clang tools for Windows** (or LLVM for Windows), and **C++ CMake tools for Windows** (plus Ninja).
4. Run `build.bat` (or `build.bat debug` for a debug build). It takes `SLUS_211.71` out of the disc image, checks its hash, recompiles it, and builds `out/build/release/HMAWL.exe`. After that, `build_pc.bat` is enough for later builds.

### Android
1. Do the Windows steps first: the Android build uses the game code they recompile into `generated/`.
2. Install JDK 17 or 21, Gradle, and the Android SDK with build tools 37.0.0, platform 36.1 and NDK 30.0.16138531.
3. Run `build_android.bat`. The APK is `android/app/build/outputs/apk/release/app-release.apk`.

### Layout

| Path | Contents |
|---|---|
| `config/game.toml` | Recompiler input: symbols, extra functions, jump table hints |
| `src/common/game_info.cpp` | Title, disc check, and hooks into the SDK app |
| `src/common/modsd_sound.cpp` | The game's sound driver on top of the SDK synthesizer |
| `src/game/movie.cpp` | Sofdec movies: FFmpeg, or libmpeg2 on Android, behind the game's own movie library calls |
| `src/game/widescreen.cpp` | Widescreen: the camera, what it culls, and the 2D sky effects |
| `src/game/settings_menu.cpp` | The in-game settings menu |
| `src/game/cheats.cpp` | The cheats |
| `src/game/touch_ui.cpp` | The touch controls |
| `src/game/touch_icons/` | Their pictures, as SVG. After changing one, run `python tools/make_touch_icons.py` and build again |
| `android/` | The Android app around the SDK's |
| `tools/` | Disc extractor, symbol finder, and smoke test |

## Community & Support

- **Donate / Support**: https://sociabuzz.com/chizuui/tribe
- **Discord (Potato Recomp)**: https://discord.gg/QUMGWeJDbr
- **Telegram Chat**: https://t.me/indonesiarecompcomunity
- **Telegram Channel**: https://t.me/potatorecomp

## Credits

- [PS2 ELF Recomp](https://github.com/PotatoRecomp/PS2-ELFRecomp): the recompiler and runtime this port is built on.
- [FFmpeg](https://ffmpeg.org/) (LGPL): Sofdec movie decoding.
- libmpeg2 (GPL): Sofdec movie decoding on Android.
- [Poppins](https://github.com/itfoundry/Poppins) (SIL Open Font License 1.1), reduced to a few letters: the labels of the touch controls.

## License

GPL-3.0, see [LICENSE](LICENSE). The SDK under `sdk/` keeps its own license.

This is an unofficial project, unaffiliated with Marvelous or Natsume.
