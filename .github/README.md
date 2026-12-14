# Portal 2 on Nintendo Switch 2 (kaiHEN homebrew)

Play **Portal 2** natively on a Nintendo Switch 2 running the
[kaiHEN](https://github.com/ouncebrew/kaihen) homebrew environment.

This is not an emulator. The game's own Linux x86 binaries are **statically
recompiled**: [source-recomp](https://github.com/kanapitsas/source-recomp)
translates every function to C ahead of time, and that C is compiled for the
Switch 2's ARM64 CPU. Rendering is OpenGL on OunceVK (Mesa/Zink over Vulkan).
The result is one `.nro` file that you start from the homebrew menu.

> **This repository contains no game files and no game code.** You build the
> `.nro` yourself from your own copy of Portal 2 (Steam). The `.nro` you build
> contains Valve's code translated from your copy: keep it for yourself, do not
> share it.

## Download only `installer.py`

> [!CAUTION]
> **From the [latest release](https://github.com/pirobut/portal2-switch2/releases/latest),
> download only `installer.py`. Do not download `build.py` or the source
> code archives: the installer fetches everything it needs by itself.** Run it with `python3 installer.py` and follow
> [How to use](#how-to-use).

## Features

- The full single-player campaign and the DLC, in every language of your copy
  (texts, subtitles, and voices if you copy the language folder).
- **Pre-game menu** (English, French, Spanish, German, Italian, Portuguese):
  language, mod, resolution (up to 1920 × 1080), subtitles, frame limit,
  portal recursion depth, FPS counter, CPU boost. Hold **−** at launch to open
  it again.
- **Local co-op with two controllers** on one console (split screen), from the
  game's Co-op menu.
- **Controller rumble** (Joy-Con, Pro Controller, handheld mode).
- **Shaders of every map precompiled** on the first loading screen, so there
  are fewer stutters in game.
- **CPU boost** during loading screens (or for the whole game), game code
  spread over 4 CPU cores.
- **Mods** without their own code (maps, textures, scripts) in
  `sdmc:/switch/portal2/mods/<name>/`.
- **Safe for the console:** every file access is confined to
  `sdmc:/switch/portal2/`, and the network is off (no Steam, no online play).

## What you need

- A Nintendo Switch 2 running kaiHEN, and an SD card with about 15 GB free.
- Portal 2 on Steam (any platform's install is fine for the game data).
- A computer running **macOS, Linux or Windows** to build the `.nro` (tested on
  macOS; Linux and Windows use the same script but are untested). On Windows,
  install devkitPro first; the installer (or `build.py --setup`) installs the
  rest through devkitPro's MSYS2, because the Switch 2 SDK's `install.sh` does
  not run in cmd or PowerShell. WSL with the Linux instructions also works.

## How to use

**Quick way (graphical installer):** once the build tools of step 2 are
installed and the Linux files of step 1 are in your Portal 2 folder, download
**only** `installer.py` from the
[latest release](https://github.com/pirobut/portal2-switch2/releases/latest)
(not `build.py` or the source archives: the installer gets them itself) and run `python3 installer.py` (or `python3 switch2/installer.py` in a clone).
Pick your Portal 2 folder and an output folder (`Portal2-Switch2-SD` next to
the sources by default, or the SD card itself), then **Install everything**: it
checks the tools, builds `portal2.nro` and puts step 4's files in
`<output folder>/switch/portal2/` (a second run skips the files already there).
Then copy that `switch` folder to the root of the SD card. It needs tkinter: included
in the python.org installers; Linux `sudo apt install python3-tk`, Homebrew
`brew install python-tk`. On Windows, install only Python (python.org) and
[devkitPro](https://github.com/devkitPro/installer/releases/latest) (keep
"Switch Development" ticked): step 1 of the installer installs the rest of
step 2 by itself (the Switch 2 SDK and the Switch libraries with devkitPro's
MSYS2, LLVM with winget; Windows may ask for permission).

The steps below do the same by hand.

### 1. Get the game files

1. Install Portal 2 with Steam. Its folder holds `portal2/`, `platform/`,
   `bin/`, `update/`, `portal2_dlc1/`, `portal2_dlc2/`...
   (Steam: right-click Portal 2 → Manage → Browse local files).
2. Download the **Linux binaries** (about 90 MB), even if you are not on Linux:
   open the Steam console (type `steam://open/console` in a browser, or
   `open steam://open/console` on macOS), enter
   `download_depot 620 661`, and wait for "Depot download complete". Steam
   prints the folder it saved to (`depot_661`).
3. Copy the content of `depot_661` **into** your Portal 2 folder (it only adds
   `bin/linux32/` and `portal2/bin/linux32/`). The folder now has
   `bin/linux32/engine.so`.

### 2. Install the build tools

- **Python 3.9 or newer.**
- **devkitPro** with devkitA64:
  [getting started](https://devkitpro.org/wiki/Getting_Started). On Windows,
  run every command below from devkitPro's **MSYS2** shell.
- **The Switch 2 SDK** ([ounce-devkit](https://github.com/ouncebrew/ounce-devkit):
  libounce, OunceVK, libkaihen): clone it and run `sh install.sh`. It is a
  shell script: on Windows run it in devkitPro's MSYS2 shell (Start menu →
  devkitPro → MSYS2), not in cmd or PowerShell, or let
  `python switch2/build.py --setup` do this and the two items below for you.
- **The Switch libraries** the game uses:

  ```bash
  dkp-pacman -S switch-sdl2 switch-freetype switch-harfbuzz switch-libpng switch-bzip2 switch-zlib switch-openal-soft
  ```

  (`sudo` on Linux and macOS.)
- **LLVM**, with `clang` and `llvm-objdump`:
  - macOS: `brew install llvm`
  - Linux: `sudo apt install clang llvm` (or your distribution's packages)
  - Windows: the LLVM installer from
    [llvm-project releases](https://github.com/llvm/llvm-project/releases)

### 3. Build the `.nro`

```bash
git clone https://github.com/pirobut/portal2-switch2.git
cd portal2-switch2
python3 switch2/build.py --game-dir "/path/to/Portal 2"
```

Or download only `build.py` from the
[latest release](https://github.com/pirobut/portal2-switch2/releases/latest) and run
`python3 build.py --game-dir "/path/to/Portal 2"`: it downloads the sources into
`portal2-switch2/` next to it, then builds there.

The script finds devkitPro, LLVM and `make` by itself, translates the game to C
(about 1.4 GB of C, a few minutes), compiles it and writes
**`build/switch2/portal2.nro`**. The first build takes from 10 minutes to an
hour, depending on your computer. The folder is remembered in
`config/local.json`, so later builds are just `python3 switch2/build.py`.

Options:

| Option | Use |
| --- | --- |
| `--jobs N` | Parallel compiles. Each large file needs 4-5 GB of RAM: lower `N` if your computer runs out of memory. |
| `--donk` | Also builds `portal2_donk.nro`, for host games without a system resource (see step 5). |
| `--llvm <folder>` | Folder holding `clang` and `llvm-objdump`, if it is not found. |
| `--devkitpro <folder>` | devkitPro folder, if it is not found. |
| `--skip-gen` | Reuses the generated C (after a runtime change only). |
| `--setup` | Windows: installs the missing build tools first (Switch 2 SDK and Switch libraries with devkitPro's MSYS2, LLVM with winget). |
| `--check` | Only checks the tools and the game folder. |
| `--pgo <file>` | Profile-guided build (profile from `switch2/pgo_mac.py`, same LLVM version). |

Without the script: `make -f Makefile.switch2 gen`, then
`make -f Makefile.switch2 -j6 portal2 GAME_CC=<path to clang>`.

### 4. Copy everything to the SD card

Create `sdmc:/switch/portal2/` and copy:

```
sdmc:/switch/portal2/
├── portal2.nro       build/switch2/portal2.nro (from step 3)
├── game/             your Portal 2 folder: bin/, platform/, portal2/, update/,
│                     portal2_dlc1/, portal2_dlc2/, and the language folders you
│                     want (portal2_french/, portal2_dlc1_french/, ...)
├── linux/
│   ├── bin/          bin/ of your Portal 2 folder (with bin/linux32/ from depot 661)
│   └── portal2/bin/  portal2/bin/ of your Portal 2 folder (with linux32/)
├── prep/             build/game/prep (made by the build in step 3)
├── fonts/            switch2/sd/fonts (DejaVu, needed by the menu), plus any
│                     other TTF (DejaVu, Liberation...) for the game
├── env.txt           optional: switch2/sd/env.txt (settings and diagnostics)
└── launch.args       optional: switch2/sd/launch.args (extra game arguments)
```

The DejaVu fonts are free: [dejavu-fonts](https://dejavu-fonts.github.io/).

What the game cannot start without (it shows which one is missing):
`game/portal2/gameinfo.txt`, `game/portal2/pak01_dir.vpk`,
`game/portal2/pak01_000.vpk`, `game/platform/`, `game/bin/`, `linux/bin/`,
`prep/layout.json`, `prep/launcher.so`, `prep/engine.so`.

### 5. Play

1. Start kaiHEN, then the homebrew menu **from a game, holding R** while you
   start that game (title override), so Portal 2 gets enough memory. Tested
   with Mario Kart World. Games without a system resource (Donkey Kong
   Bananza, for example) need `portal2_donk.nro` (`--donk`) instead.
2. Start **Portal 2** in the homebrew menu.
3. The pre-game menu opens: pick your settings and press **PLAY**. The first
   loading screen prepares the shaders (once, longer).

Saves, settings, the shader cache and logs stay in `sdmc:/switch/portal2/`.
If something goes wrong, `sdmc:/switch/portal2/stderr.log` says why.

**Tips:** a frame limit of 60 is synchronised with the screen (smoother, less
battery); "Portals in portals: 1 level" avoids big drops when two portals face
each other; "CPU boost: whole game" gives the most frames per second, but
uses more battery.

## How it works

- `switch2/build.py` + `Makefile.switch2`: devkitA64 GCC for the runtime,
  LLVM clang for the translated game code (optional PGO, hot functions first
  in the binary from `switch2/hot.order`).
- `switch2/sdmc_guard.c`: every file call is wrapped (`--wrap`) and confined to
  `sdmc:/switch/portal2/`; sockets are refused. The iOS Steam stub of
  source-recomp is linked in.
- `switch2/main_switch.c`: SD layout checks, `env.txt`, `launch.args`, logs.
- `switch2/launcher*.c`: the pre-game menu.
- `switch2/hostmem.c`: the 4 GiB address space of the 32-bit game.
- `switch2/switch_extras.c`: CPU boost, controller rumble through hid.
- `switch2/coop.c`: local split-screen co-op.
- `runtime/gl.c`: OpenGL fixes for OunceVK (Mesa/Zink), loading screen with
  shader progress.

## Credits

Switch 2 port by [pirobut](https://github.com/pirobut).

[64BitDev](https://github.com/64BitDev) made the SD card installer
(`switch2/installer.py`) work on Windows and was the project's first tester.

This port stands on two projects:

- **[kanapitsas/source-recomp](https://github.com/kanapitsas/source-recomp)**,
  the static recompilation of Portal 2 into native code for macOS (and iOS).
  Everything that translates the game comes from it; this repository is a fork
  that adds the Switch 2 target. Its own README is [README.md](../README.md).
- **[OverkillLabs3/halflife-switch2](https://github.com/OverkillLabs3/halflife-switch2)**,
  Half-Life on Switch 2 with the same SDK: the working reference for graphics
  on OunceVK and for starting homebrew under kaiHEN.

Also: [ouncebrew](https://github.com/ouncebrew) (kaiHEN, libounce, OunceVK,
[ounce-devkit](https://github.com/ouncebrew/ounce-devkit)) and
[devkitPro](https://devkitpro.org).

## License

GPLv3, like source-recomp. Portal 2 and its assets belong to Valve. This project
is not affiliated with Valve or Nintendo.
