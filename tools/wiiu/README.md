# Pingus for Wii U (work in progress)

Current state: **playable**. Renders through SDL2's GX2 renderer: the
window has the TV's resolution (1080p/720p/480p from the system settings),
the game is laid out at 1280x720 and scaled (at 1080p everything was too
small), sound through SDL2_mixer, controls through the `wiiu:` input
driver.

## Controls (data/controller/wiiu.scm)

| Action | Input |
|---|---|
| Cursor | GamePad touch screen, Wii Remote pointer, left stick |
| Click | touch, A, ZR, left stick click (Wii Remote: A, Nunchuk Z) |
| Camera | right stick (Nunchuk stick), D-pad |
| Previous / next ability | L / R |
| Right click | B |
| Pause | + |
| Fast forward (hold) | X (Wii Remote: 1) |
| Armageddon | Y (Wii Remote: 2) |
| Give up / back | − |

Works on the GamePad, Pro Controller, Classic Controller and Wii Remote,
and GameCube controllers on the official USB adapter (WUP-028, read
natively over nsyshid in `src/wiiu/wiiu_gcadapter.cpp`):

| GameCube | Action |
|---|---|
| Main stick | Cursor |
| C stick, D-pad | Camera |
| A, R | Click |
| B | Right click |
| X | Fast forward (hold) |
| Y | Armageddon |
| Start | Pause |
| Z | Give up / back |
| L | Next ability |

To change the controls, copy `data/controller/wiiu.scm` to
`sd:/wiiu/apps/pingus/controller.scm` and edit it; it is used instead.

The controllers are read directly (VPAD, KPAD) in `src/wiiu/wiiu_input.cpp`,
since SDL's Wii U port only reads them for opened joysticks; the driver
(`src/wiiu/wiiu_driver.cpp`) provides `wiiu:button`, `wiiu:pointer` and
`wiiu:scroller`. Wii Remote pointer as in the Wii port: lost IR is
extrapolated for a few frames, a slightly smaller IR range covers the
screen so the edges are reachable.

## Sound (src/engine/sound/sound_sdlmixer.cpp)

SDL2_mixer (devkitPro `wiiu-sdl2_mixer`) at 48 kHz: WAV effects cached in
memory, music (`.it`/`.s3m`) through libmodplug.

## Requirements

- devkitPro with devkitPPC and `wut`, `wiiu-cmake`, `wiiu-pkg-config`,
  `wiiu-sdl2`, `wiiu-sdl2_image`, `ppc-libpng`, `ppc-zlib`, `wut-tools`
  (`sudo dkp-pacman -S wiiu-dev wiiu-cmake wiiu-pkg-config wiiu-sdl2 wiiu-sdl2_image ppc-libpng ppc-zlib`)
- Host: cmake ≥ 3.15, ninja, pkg-config, curl, git

`build-deps.sh` builds fmt, glm and libsigc++ 2.x (not packaged for the Wii U)
into `wiiu-deps/`. Nothing is installed into `$DEVKITPRO/portlibs`.

## Build

```sh
git submodule update --init --recursive
tools/wiiu/build-deps.sh     # once
tools/wiiu/build.sh          # -> build-wiiu/pingus.wuhb, build-wiiu/pingus.rpx
```

Wii U specific build settings are in `mk/cmake/WiiU.cmake`:

- argpp is built without `-fPIC` (elf2rpl rejects PIC relocations).
- `mk/wiiu/include/sys/ioctl.h` is a stub for argpp (no terminal on the Wii U).

## Run

- **Aroma (recommended):** copy `build-wiiu/pingus.wuhb` to
  `sd:/wiiu/apps/` and start it from the Wii U menu. The game data is inside
  the bundle (`fs:/vol/content/data`).
- **Plain .rpx:** copy `pingus.rpx` to `sd:/wiiu/apps/pingus/` and the
  `data/` folder to `sd:/wiiu/apps/pingus/data/`.
- **Cemu:** load `pingus.wuhb` (or the .rpx with the data next to it as above).

Leave with the HOME button (handled by SDL's Wii U driver, arrives as
SDL_QUIT).

## Logs

- `sd:/wiiu/apps/pingus/pingus.log` (previous run: `pingus.old.log`).
  Config and savegames also go to `sd:/wiiu/apps/pingus/`.
- UDP: run `udplogserver` (devkitPro tools) on the PC in the same network.
- Aroma logging module, and OSReport: in Cemu enable
  *Debug → Logging → OSConsole*.

Useful lines: `[WIIU ] main thread: ... stack N KiB`, `first frame reached`,
`[FPS  ]` and `[MEM  ]`.

## Next steps

1. Renderer: native GX2 renderer if SDL's turns out too slow.
2. Input: GamePad buttons/sticks, GamePad touch screen as mouse, Wii Remote
   pointer (KPAD).
3. Sound: SDL2_mixer (packaged by devkitPro) or AX.
4. Big-endian checks (the Wii U is PowerPC big-endian): pixel formats,
   WAV loading.
