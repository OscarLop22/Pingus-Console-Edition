# Pingus Console Edition

A port of **[Pingus](https://github.com/Pingus/pingus)**, the free puzzle game inspired by Lemmings, to **Nintendo 3DS**, **Wii U** and **PS Vita**.

It is based on the current development version of Pingus (0.8, the `master` branch of the original repository) and adapts the game to each console: native renderers, hardware audio, button and touch controls, and on the 3DS a full dual-screen layout. The original README is kept in [`README.pingus.md`](README.pingus.md).

> ⚠️ **This project was developed with heavy use of AI.** See [AI use](#ai-use) before using or contributing to the code.

---

## Features

### Nintendo 3DS
- **Dual screen:** in a level the top screen shows the whole view with the HUD, and the touch screen a 2x zoom of the game world, without the HUD, to pick pingus with the stylus. The menus are laid out for two screens: title, logo, level names and descriptions on top; buttons, numbers and lists on the touch screen. Story mode shows the worldmap around the pingu on top and a closer view on the touch screen; the story pictures go on top and their text on the touch screen.
- **Switchable cursor:** in a level the cursor is either on the top screen (everything can be clicked, HUD included) or on the touch screen (only the game world). L + R switches; touching the touch screen also brings it down.
- **Stereoscopic 3D:** the background sinks deepest, then objects, ground and pingus, while the HUD and texts stay on the screen plane. It follows the 3D slider and costs nothing with the slider down.
- **ZL / ZR and C-Stick** (New 3DS, or Circle Pad Pro on Old 3DS): ZL/ZR change abilities, the C-Stick moves the camera.
- GPU renderer (citro2d) with pre-converted textures for fast loading on the Old 3DS. Hardware audio (NDSP) with tracker music in its own thread.
- Builds as `.3dsx` or as an installable `.cia` with icon, banner and banner sound.

### Wii U
- Rendered at the TV's resolution with a 1280x720 layout.
- **GamePad touch screen** and **Wii Remote pointer** as the cursor.
- Works with the GamePad, Pro Controller, Classic Controller, Wii Remote (+ Nunchuk) and **GameCube controllers** on the official USB adapter.
- Builds as `.wuhb` (Aroma) and `.rpx`.

### PS Vita
- Native 960x544, no scaling.
- Front touch screen as the cursor, sticks for cursor and camera.
- Builds as `.vpk`.

---

## Installation

The game data is included in all the builds.

- **3DS:** install `pingus.cia` with FBI, or put `pingus.3dsx` in `sdmc:/3ds/` and launch it from the Homebrew Launcher. Sound requires `sdmc:/3ds/dspfirm.cdc` (dumped with DSP1); without it the game runs silently. Settings, savegames and the log go to `sdmc:/3ds/pingus/`.
- **Wii U:** put `pingus.wuhb` in `sd:/wiiu/apps/` (Aroma) and start it from the Wii U menu. Settings, savegames and the log go to `sd:/wiiu/apps/pingus/`.
- **PS Vita:** install `pingus.vpk` with VitaShell. Settings, savegames and the log go to `ux0:data/pingus/`.

---

## Controls

| Action | 3DS | Wii U (GamePad / Pro) | PS Vita |
|---|---|---|---|
| Cursor | Circle Pad, touch screen | Left stick, touch screen, Wii Remote pointer | Left stick, touch screen |
| Click | A, touch | A, ZR, touch | Cross, touch |
| Right click | B | B | Circle |
| Camera | D-pad, C-Stick | Right stick, D-pad | Right stick, D-pad |
| Previous / next ability | R + D-pad, ZL / ZR, L or R tapped alone | L / R | L / R |
| Move the zoomed view (touch screen) | L + D-pad, L + C-Stick | — | — |
| Cursor to the other screen | L + R | — | — |
| Fast forward (hold) | X | X | Triangle |
| Armageddon | Y | Y | Square |
| Pause | START | + | Start |
| Give up / back | SELECT | − | Select |

The controls can be changed without rebuilding: copy `data/controller/n3ds.scm`, `wiiu.scm` or `vita.scm` to `sdmc:/3ds/pingus/controller.scm`, `sd:/wiiu/apps/pingus/controller.scm` or `ux0:data/pingus/controller.scm` and edit it there.

---

## Building

The dependencies of Pingus are git submodules:

```sh
git clone https://github.com/OscarLop22/Pingus-Console-Edition.git
cd Pingus-Console-Edition
git submodule update --init
```

**3DS** — [devkitPro](https://devkitpro.org/) with devkitARM, libctru, citro2d/citro3d, `3ds-cmake`, `3ds-pkg-config` and 3dstools. SDL2 and the other libraries are built from source into `3ds-deps/`:
```sh
tools/3ds/build-deps.sh     # once
tools/3ds/build.sh          # -> build-3ds/pingus.3dsx (and pingus.cia, see below)
```
The `.cia` is built too when `makerom` and `bannertool` are found (in `~/3ds-tools`, `$DEVKITPRO/tools/bin`, or `-DPINGUS_3DS_TOOLS_DIR=...`).

**Wii U** — devkitPro with devkitPPC, `wut`, `wiiu-cmake`, `wiiu-pkg-config`, `wiiu-sdl2`, `wiiu-sdl2_image`, `wiiu-sdl2_mixer`, `ppc-libpng`, `ppc-zlib`:
```sh
tools/wiiu/build-deps.sh    # once
tools/wiiu/build.sh         # -> build-wiiu/pingus.wuhb, pingus.rpx
```

**PS Vita** — [VitaSDK](https://vitasdk.org/) (`vdpm` packages: sdl2, sdl2_image, sdl2_mixer, libpng, zlib, fmt, glm, libsigc++-2.0):
```sh
tools/vita/build-deps.sh    # once
tools/vita/build.sh         # -> build-vita/pingus.vpk
```

More details for each console: [`tools/3ds/README.md`](tools/3ds/README.md), [`tools/wiiu/README.md`](tools/wiiu/README.md), [`tools/vita/README.md`](tools/vita/README.md).

---

## Credits

This project exists thanks to:

- **[Pingus](https://github.com/Pingus/pingus)**: the original game by Ingo Ruhnke and the Pingus team, including its code, graphics, levels, music and sounds. See [`AUTHORS`](AUTHORS).
- **[Pingus-Wii](https://github.com/DeltaResero/Pingus-Wii)**: the Wii port by r-win, continued by DeltaResero, used as a reference for the console ports.
- **The SuperTux 3DS port**: the citro2d renderer, the texture encoder (`n3ds_texture_encode.hpp`) and the texture converter (`n3t_convert.cpp`) come from it.
- The Pingus libraries by Ingo Ruhnke (argpp, geomcpp, logmich, priocpp, sexp-cpp, strutcpp, tinycmmc, tinygettext, uitest, xdgcpp, wstsound), included as submodules.
- **[SDL2](https://www.libsdl.org/)**, SDL2_image and SDL2_mixer, **[libxmp-lite](https://github.com/libxmp/libxmp)**, **[libsigc++](https://libsigcplusplus.github.io/libsigcplusplus/)**, **[fmt](https://fmt.dev/)**, **[glm](https://github.com/g-truc/glm)**, zlib and libpng.
- **devkitPro**, **libctru**, **citro2d/citro3d**, **wut** and **VitaSDK**, which make homebrew for these consoles possible.

---

## AI use

A large part of the new code in this project (the 3DS renderer and dual-screen layouts, stereoscopic 3D, the Wii U and PS Vita ports, input, audio and the build scripts) was **written with the help of an AI assistant (Claude, by Anthropic)**, under the maintainer's direction and testing.

What this means for you:
- Not everything has been tested on real hardware. Expect bugs, especially in features that are hard to test without a console (stereoscopic 3D, Circle Pad Pro, GameCube adapter, PS Vita).
- The code has been reviewed and compiles, but it has not had the scrutiny of a project written and audited line by line by experienced people.
- If you find a problem, please open an issue describing your console, the build you used and the steps to reproduce it. The log file (`pingus.log` in the folders listed under [Installation](#installation)) helps a lot.

---

## License

Pingus is free software, licensed under the **GNU General Public License v3 or later** ([`LICENSE.txt`](LICENSE.txt)); this project is distributed under the same license, and its source code is this repository. The libraries it uses keep their own licenses.

This is a **non-commercial fan project**. It is not affiliated with, nor endorsed by, Nintendo or Sony. "Lemmings" is a trademark of its respective owner. All trademarks belong to their respective owners.
