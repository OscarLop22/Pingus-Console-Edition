# Pingus for the PS Vita

## Building

1. Install VitaSDK (no root needed, default location `~/vitasdk`):

       git clone https://github.com/vitasdk/vdpm
       VITASDK=$HOME/vitasdk vdpm/bootstrap-vitasdk.sh

2. Install the dependencies (VitaSDK packages + tinycmmc into `vita-deps/`):

       git submodule update --init --recursive
       tools/vita/build-deps.sh

3. Build:

       tools/vita/build.sh            # -> build-vita/pingus.vpk

`VITASDK` can point to another SDK install (`/usr/local/vitasdk` is tried
if `~/vitasdk` does not exist).

## Installing and running

Install `build-vita/pingus.vpk` with VitaShell (or in Vita3K). The game data
is inside the VPK (`app0:data`).

- Config, savegames and the log: `ux0:data/pingus/` (`pingus.log`, the
  previous run in `pingus.old.log`). Platform lines also go to
  `sceClibPrintf` (Vita3K log, PrincessLog).
- Extra arguments: `ux0:data/pingus/args.txt`, whitespace separated, e.g.
  `--renderer null` to run without the GPU.
- Quit through the main menu (or close the app from the LiveArea).

## Controls

The Wii U layout adapted to the Vita (data/controller/vita.scm; copy it to
`ux0:data/pingus/controller.scm` to change it without rebuilding):

| Control           | Action                         |
|-------------------|--------------------------------|
| Touch screen      | move the cursor and click      |
| Left stick        | cursor                         |
| Cross             | click                          |
| Circle            | right click                    |
| Right stick/D-pad | camera                         |
| L / R             | previous / next ability        |
| Start             | pause                          |
| Select            | give up / back                 |
| Triangle (held)   | fast forward                   |
| Square            | armageddon                     |

## State

- Renderer: SDL2 with SDL's GXM render driver, 960x544, logical size 960x544
  (native, no scaling), vsync.
- Sound: SDL2_mixer (`sound_sdlmixer.cpp`, shared with the Wii U), 48 kHz;
  music is .it/.s3m (libmodplug/libxmp-lite), sounds .wav.
- Input: `vita:` driver (src/vita/vita_driver.cpp), reading sceCtrl and the
  front touch panel directly.
