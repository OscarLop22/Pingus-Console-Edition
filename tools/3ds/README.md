# Pingus for Nintendo 3DS (work in progress)

Current state: **bring-up**. The game renders with citro2d on the top
screen, mirrors it on the touch screen and plays sound through NDSP. The bottom
screen shows a debug console with a frame counter and heap usage.

## Renderer (src/engine/display/n3ds)

Based on the citro2d renderer of the SuperTux 3DS port.

- The game keeps a logical 800x480 layout, drawn at 0.5 scale on the
  400x240 top screen (640x480 also works, with black bars).
- Textures are downscaled 2x on upload (alpha-weighted box filter,
  `n3ds_texture_encode.hpp`, shared with SuperTux): same look at 0.5 scale,
  a quarter of the memory. Opaque images use RGB565, the rest RGBA8; VRAM
  first, then linear memory. Max. texture size 1024x1024.
- Sprites loading the same image share one texture (cache in
  `sprite_impl.cpp`).
- Images loaded as sprites are pre-converted at build time into `.n3t`
  files next to each PNG in RomFS (`tools/3ds/make-romfs.sh`,
  `tools/3ds/n3t_convert.cpp`, both from SuperTux): loading them is a plain
  copy, without PNG decoding on the 3DS CPU. Ground pieces and fonts are
  read as CPU surfaces and always use the PNG.
- Not implemented: screenshots.
- `--renderer sdl` (SDL software renderer, slow) and `--renderer null`
  still work for comparison.

## Requirements

- devkitPro with devkitARM, libctru, `3ds-cmake`, `3ds-pkg-config`, `3dstools`
- Host: cmake ≥ 3.15, ninja, pkg-config, curl, git

devkitPro only packages SDL 1.2 for the 3DS, so `build-deps.sh` builds SDL2
(3DS support upstream since 2.28), SDL2_image (stb backend), zlib, libpng,
fmt, glm and libsigc++ 2.x into `3ds-deps/`. Nothing is installed into
`$DEVKITPRO/portlibs`.

## Build

```sh
git submodule update --init --recursive
tools/3ds/build-deps.sh     # once, ~2 min
tools/3ds/build.sh          # -> build-3ds/pingus.3dsx
```

`build.sh` applies the patches from `mk/3ds/patches/<submodule>/` to the
submodules in `external/` before configuring.

## Run

Copy `build-3ds/pingus.3dsx` to `sdmc:/3ds/` and start it from the Homebrew
Launcher, or send it with `3dslink build-3ds/pingus.3dsx`.

- Game data is embedded in RomFS (`romfs:/data`).
- User data (config, savegames) goes to `sdmc:/3ds/pingus/`.
- Hold START (or close from the HOME menu) to quit.

## Controls (data/controller/n3ds.scm, src/n3ds/n3ds_driver.cpp)

| Button | Action |
| --- | --- |
| Touch screen, A | click |
| B | right click |
| Circle Pad | cursor |
| D-pad, C-stick | camera |
| L + D-pad, L + C-stick | in a level: move the zoomed area (touch screen) |
| R + D-pad (left/up, right/down) | previous / next ability |
| ZL / ZR, L or R tapped alone | previous / next ability (page in the menus) |
| L + R | in a level: the cursor changes screens |
| X (held) | fast forward |
| Y | armageddon |
| START | pause |
| SELECT | give up the level / back |

In a level the cursor is either on the top screen (it reaches everything,
HUD included) or on the zoomed touch screen (only the game world can be
pointed at and clicked, `GroupComponent::component_at()` skips the HUD;
the zoomed area follows the cursor near its edges, and L + D-pad /
L + C-stick move the area with the cursor kept in its middle). Each level
starts with the cursor in the middle of the top screen; L + R switches (going down, the zoom centers on the
cursor), touching the touch screen goes down too. The cursor is only drawn
on its screen.

ZL, ZR and the C-stick work on the New 3DS and, through ir:rst, with a
Circle Pad Pro on the Old 3DS (`hidShouldUseIrrst()` in `src/n3ds/n3ds.cpp`).
Quit from the main menu or with HOME. To change the controls without
rebuilding, copy `data/controller/n3ds.scm` to
`sdmc:/3ds/pingus/controller.scm`. Extra command line arguments go into
`sdmc:/3ds/pingus/args.txt` (e.g. `--renderer sdl` or `-D`).

## Touch screen

The game is drawn once; the renderer records the draw calls and replays
them for both screens:

- main menu: laid out for two screens. The top screen has the
  background, logo and copyright, the touch screen the background again
  and the buttons. The buttons live in the logical area below the screen
  (y 480..960); the bottom screen shows its middle 640x480 at 0.5 scale
  (`n3ds::BottomMode::SPLIT`), and the cursor stays in that area.
- Levelsets: 4 levelsets on the top screen and the next 4 on the touch
  screen (same SPLIT trick), on one tall blackboard; the arrows (bottom row) and L/R scroll a whole
  screen. The Circle Pad cursor can go up onto the top screen too
  (`n3ds::set_pointer_spans_top()`).
- worldmap: the top screen shows a 1600x960 part of the worldmap around
  the pingu at 0.25 scale (the worldmap is drawn a second time off to the
  right of the screen and shown with `n3ds::top_set_view()`); the touch
  screen shows a 640x480 camera view at 0.5 scale
  (`n3ds::bottom_set_view()`), with the original Leave button drawn 2x
  (`DrawingContext::draw_region()`) in its bottom-left corner.
- level start screen: level name and description on the top screen, the
  numbers, author, Back and Play on the touch screen.
- result screen (Success / Failure): level name, verdict and message on
  the top screen, the numbers and the buttons on the touch screen.
- the level list of a levelset: header and 9 levels on the top screen, 11
  more on the touch screen; the arrows move 9 levels.
- stories: title and picture on the top screen (the picture at 2x, its
  texture at full resolution: `make-romfs.sh` converts `images/story/`
  with `n3t_convert --full`), the text and a 2x "next" button on the
  touch screen.
- Options: one tall blackboard over both screens
  (`src/pingus/screens/split_screen.cpp`), title on the top screen, the
  controls on the touch screen; fullscreen, mouse grab, resolution,
  renderer and software cursor are hidden on the 3DS.
- other menus: the whole screen, at 0.4 scale (320x192, centered)
- in a level: a 2x zoom (1:1 logical pixels) around the cursor, to pick
  pingus by touch; it shows only the game world and the cursor, the HUD
  stays on the top screen (`n3ds::world_begin()` / `world_end()`). The view follows the Circle Pad cursor once it gets
  near an edge and stands still while the screen is touched.

Everything outside the zoomed area is culled. The debug console is gone
from the bottom screen once the renderer starts (the log file has
everything); if the game ends with an error, the console comes back with
the last messages.

## Sound (src/engine/sound/sound_n3ds.cpp)

- Effects (16 bit WAV) are loaded once into linear memory and played on
  NDSP channels 0-21.
- Music (Pingus only has IT/S3M modules) is rendered by libxmp-lite at the
  DSP's native 32728 Hz in its own thread, on the second core when the
  system allows it (`APT_SetAppCpuTimeLimit(30)`), else on the main core.
- NDSP needs the DSP firmware at `sdmc:/3ds/dspfirm.cdc` (dump it on the
  console with DSP1). Without it the game runs silently and logs
  `ndspInit() failed`.

## CIA

When `makerom` and `bannertool` are found (in `~/3ds-tools`, set with
`-DPINGUS_3DS_TOOLS_DIR=...`, or in `$DEVKITPRO/tools/bin`), the build also
makes `build-3ds/pingus.cia` (install it with FBI). It has the same RomFS as
the 3dsx, the icon from `mk/3ds/icon.png`, and a banner with the menu's
Pingus logo (`mk/3ds/banner.png`) and the "let's go" sound
(`mk/3ds/banner.wav`). Settings in `mk/3ds/pingus.rsf` (unique ID 0xF7A15):
64 MB on the Old 3DS; 124 MB, 804 MHz and L2 cache on the New 3DS.

## Stereoscopic 3D

With the 3D slider up the top screen is drawn once per eye. Draw calls of
the game world are pushed behind the screen plane by the z of their drawing
request (`depth_from_z()` in the renderer): backgrounds (z -150) deepest,
then objects, ground and pingus; the HUD, texts and buttons stay on the
screen plane. In the menus the wood, the blackboard and the main menu's
landscape go behind the screen (`draw_depth_begin()` / `draw_depth_end()`
in `split_screen.cpp`), and the worldmap overview gets depth from its
layers.

## Log

Everything written to stdout/stderr (including all logmich messages) is
saved with timestamps to `sdmc:/3ds/pingus/pingus.log`; the previous run is
kept as `pingus.old.log`. The log also records the 3DS model, firmware,
arguments, heap usage every 300 frames and uncaught exceptions. The
on-screen console hides INFO/DEBUG lines; they are only in the file.

Profiling lines:

- `[LOAD ]` after the first frame and after every stall over 0.5 s (a
  screen loading): time spent decoding PNGs, encoding textures, loading
  `.n3t` files and sound files, and the rest ("other": parsing, logic...).
- `[FPS  ]` every 300 frames, without loading stalls, with the slowest frame.
- `[AUDIO]` share of a CPU core spent decoding music.

The default level is INFO (`--verbose`); pass `-D` via 3dslink for DEBUG.

Default arguments are `--renderer n3ds --geometry 800x480 --disable-sound
--disable-music --datadir romfs:/data --verbose`. Arguments given through 3dslink come later and take
precedence.
