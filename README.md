<p align="center"><img src="docs/media/banner.png" alt="Savage Wind" width="640"></p>

<p align="center">
  <a href="#dualsense-fork-start-here"><b>DualSense fork: start here</b></a> ·
  <a href="https://github.com/Revivedx/SavageWindRecomp/releases/latest">Download the original</a> ·
  <a href="docs/STATUS.md">Status</a> ·
  <a href="docs/FAQ.md">FAQ</a> ·
  <a href="https://github.com/Revivedx/SavageWindRecomp/issues">Issues</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

## DualSense fork: start here

This is a fork of **[Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp)** by Revivedx and its contributors,
who made everything described from [the next section](#savage-wind-recomp) on. It adds full support for the PlayStation 5
DualSense controller:

- **Real haptics over USB:** the game's own HD rumble, left and right, on the controller's haptic actuators.
- **New vibrations** the game never had: footsteps by type of ground, sword, shield, bow, horse, runes, explosions and more.
- **Adaptive triggers:** L2 pushes back behind a shield, and R2 pulls like a bow string.

Any other controller works as in the original.

| | |
|---|---|
| **Tested** | Mac with Apple Silicon, DualSense by USB |
| **Not tested** | Windows with the new effects and triggers; Linux; anything over Bluetooth; the DualSense Edge |

### What you need

- **Your own copy of the game** for Nintendo Switch, updated to **1.9.0** and extracted from your own console. It isn't
  included, and we can't help you find or extract it. The folders it has to have: [Game files](docs/game-files.md).
- **A DualSense and a USB cable** that carries data, not only power.
- A computer that runs Savage Wind ([requirements](#get-started)), with about 40 GB free.

This fork has no downloads: you build it. The original's releases don't have any of this.

### Mac (Apple Silicon)

1. Install the Xcode command line tools (`xcode-select --install`) and [Homebrew](https://brew.sh).
2. In Terminal:

   ```sh
   brew install sdl3 ffmpeg python@3.12 molten-vk vulkan-loader vulkan-headers shaderc
   git clone https://github.com/darivnu/SavageWindRecomp.git
   cd SavageWindRecomp
   python3.12 -m venv tools/venv
   tools/venv/bin/pip install lz4 capstone unicorn
   mkdir extracted
   ```

3. Copy your game's `exefs` and `romfs` folders into `extracted` (and `aoc1` and `aoc2`, if you have the DLC).
4. Build it, once:

   ```sh
   make gen
   make -j$(sysctl -n hw.ncpu)
   ```

5. Connect the DualSense by USB and play. This is also how you start it from then on, from the same folder:

   ```sh
   ./build/savagewind extracted
   ```

The first start prepares the shaders and takes longer. More in [macOS](docs/macos.md).

### Windows

1. Install [Git](https://git-scm.com/download/win). In PowerShell:

   ```powershell
   git clone https://github.com/darivnu/SavageWindRecomp.git
   cd SavageWindRecomp
   powershell -ExecutionPolicy Bypass -File tools\setup_windows.ps1
   mkdir extracted
   ```

2. Copy your game's `exefs` and `romfs` folders into `extracted` (and `aoc1` and `aoc2`, if you have the DLC).
3. Open **MSYS2 UCRT64** from the Start menu, go to the folder (`cd /c/Users/you/SavageWindRecomp`, for example), then
   build and play:

   ```sh
   make gen
   make -j$(nproc)
   ./build/savagewind.exe extracted
   ```

More in [Building on Windows](docs/BUILD-windows.md).

### Haptics and settings

There is nothing to turn on: with a DualSense connected by USB, haptics and triggers are on from the first start. They are
in the game's **Options > Controls**, and in the Savage Wind menu (F1, or Create and Options together on the controller):

| Option | Default | |
|---|---|---|
| Controller rumble | On | Off: no vibration at all |
| Vibration mode | DualSense haptics | Classic: the controller's motors, as in the original |
| Haptics strength | 100% | 0 to 200% |
| Haptics frequency | 160 Hz | 120 Hz feels stronger |
| Extra haptic effects | On | Off: only the game's own vibration |
| Step strength | 100% | Footsteps and hooves |
| Adaptive triggers | On | |

Finer tuning is in `savagewind.ini`, in the folder you cloned. Edit it with the game closed. The technical documents are
in [docs/dualsense](docs/dualsense/README.md), in Spanish.

### If something is wrong

- **It doesn't vibrate, or only a little.** Press F1 and look at Controls > Vibration mode: it says what is in use now, and
  why. If it isn't "DualSense haptics", try another USB cable or port, and close Steam and other programs that take over
  the controller. If it is, start the game once with `SAVAGEWIND_HAPTICS_TEST=1` before the command: you should feel a
  pulse on the left and then one on the right.
- **On Windows it doesn't vibrate, or only a little.** The haptics are sound for Windows, with its own volume. In Settings >
  System > Sound, choose "Speakers (DualSense Wireless Controller)" and set it to 100. Then choose your own speakers again
  as the output.
- **You used an earlier build of this fork.** Its `savagewind.ini` says `haptics_low_gain = 1`, and vibrates weakly.
  Change it to `16` with the game closed.
- **Bluetooth.** Haptics need the USB cable. Without it, the controller vibrates with its motors, as in the original.
- **Another version of the game.** Only 1.9.0 works. `tools/venv/bin/python tools/sw_probe.py` (on Windows,
  `tools/venv/Scripts/python.exe tools/sw_probe.py`) tells you which one you have.
- **Anything else:** the original's [FAQ](docs/FAQ.md). Please don't report this fork's problems to the original project.

## Savage Wind Recomp

**Savage Wind Recomp** is a work-in-progress static recompilation of *The Legend of Zelda: Breath of the Wild*
(Nintendo Switch, version 1.9.0) into a native application for Windows, Linux and macOS on Apple Silicon, built from
your own copy of the game.

<p align="center">
  <img src="https://i.imgur.com/BaTJyr9.jpg" alt="Screenshot of Savage Wind" width="24%">
  <img src="https://i.imgur.com/USibLkg.jpg" alt="Screenshot of Savage Wind" width="24%">
  <img src="https://i.imgur.com/z6dHHLP.jpg" alt="Screenshot of Savage Wind" width="24%">
  <img src="https://i.imgur.com/p12wEHG.jpg" alt="Screenshot of Savage Wind" width="24%">
</p>
<p align="center"><sub>Screenshots taken in Savage Wind. The game is © Nintendo; you need your own copy to run it.</sub></p>

<p align="center"><img src="docs/media/progress/overall.svg" alt="Overall progress" width="420"></p>

> [!IMPORTANT]
> **No game files are included.** You need your own legally obtained copy of the game, updated to **version 1.9.0**
> and dumped from **your own** Nintendo Switch. This project does not provide game files, keys, firmware, dumping or
> decryption tools, or instructions on how to obtain them. The game code is recompiled locally, on your machine,
> from your files.

> [!NOTE]
> **Made almost entirely with AI.** Nearly all of the code, tooling, reverse engineering and documentation is written
> by an AI (Anthropic's Claude, through Claude Code), directed, tested and reviewed by a human. It builds on
> [LAS Recomp](https://github.com/peiikai/LASRecomp), made the same way. If you don't trust code written by AI, you
> can simply ignore this project.

> [!WARNING]
> **This is a beta.** The whole game can be finished from start to end, and as of Beta 1 no known bug stops you
> from progressing, but expect bugs and crashes in some places, and some mechanics that break above 30 fps
> ([#425](https://github.com/Revivedx/SavageWindRecomp/issues/425)). If a cutscene freezes or breaks, lower the frame
> rate to 30 fps for that scene.
>
> **Please read the [FAQ](docs/FAQ.md) before asking** about game file formats, mod support or testing. Many great
> contributors help out, but every review, approval and release test is done by one person with limited hardware.

## Features

- The whole game and both DLC, from your own copy
- Frame rates from 30 to 360 fps, or your display's own rate
- Resolutions up to 4K and beyond, and ultrawide
- Upscaling with NVIDIA DLSS (and DLAA), Intel XeSS, AMD FSR 3, FSR 4 and FSR 1
- Frame generation with AMD FSR 3 or NVIDIA DLSS (RTX 40 and newer; 3x and 4x on RTX 50)
- Ray tracing (work in progress, off by default): traced sun shadows, reflections and indirect light, with RT
  presets, on graphics cards that have it
- Graphics presets from Potato, below console quality, to Savage, far beyond it
- Longer draw distance, sharper shadows, adjustable field of view, colour grading and HDR
- Keyboard and mouse with real mouse camera, and any controller, gyro included (Steam Input, DSU servers, handhelds)
- Button prompts that match your device, and Xbox and PlayStation button packs in one click through SWMM+
- Save profiles, backups, a custom save folder, and Wii U / Cemu save import
- Steam Deck and PC handhelds, and Add to Steam
- One-click updates from Savage Wind Configuration, with Stable or Nightly builds
- Mods: a mod loader with load order and conflicts, and [SWMM+](https://github.com/Revivedx/SWMMPlus), which ports
  Wii U and Switch 1.6.0 mods to 1.9.0 ([Mods](#mods))
- 85 achievements (off by default), many with a reward: the items only amiibo figures drop
- Photo mode, colour vision filters, accessibility options, cheats and a teleport
  ([Cheats and assists](docs/cheats-and-assists.md))
- Discord Rich Presence (off by default)
- Tilink Beats (experimental, off by default): a radio for the Master Cycle Zero, with the game's own music or your
  YouTube Music ([Tilink Beats](docs/tilink-beats.md))

## Get started

**You need:** your own game files (see [Game files](docs/game-files.md)), Windows 10 or later or Linux on x86-64, a
GPU with Vulkan 1.3, 8 GB of RAM (16 GB with integrated graphics), a 4-thread CPU with SSE4.2 (AVX2 runs faster) and
about 20 GB of free disk space. On a Mac: Apple Silicon (M1 or later) and macOS 15 or later; Intel Macs are not
supported.

1. Download the latest build from [Releases](https://github.com/Revivedx/SavageWindRecomp/releases/latest):
   - **Windows:** the file ending in `windows.zip`. Extract it to a folder you can write to, not Program Files.
   - **Linux and Steam Deck:** the file ending in `x86_64.AppImage`. Make it executable and run it
     ([docs/linux.md](docs/linux.md)).
   - **Linux on ARM:** the file ending in `aarch64.AppImage`. It is highly experimental.
   - **macOS (Apple Silicon):** the file ending in `macOS.dmg`. Open it and drag **Savage Wind** onto Applications.
     It isn't notarized, so the first time Control-click the app and choose **Open**
     ([docs/macos.md](docs/macos.md)). Experimental: the maintainers don't test macOS themselves.
2. Start it and choose the folder with your extracted game (`exefs/` and `romfs/`). Then choose **Set up game files**.
   It checks the version, copies the files and recompiles the game code once, about 15 minutes on a 12-thread CPU.
   Your own files aren't changed.
3. Play. Settings and languages are in the game's Options. **Savage Wind Configuration** has your game files and the
   rest of the settings.

**Updating:** from version 0.5.1 on, Savage Wind Configuration updates it in one click, on Windows and in the Linux
AppImages. Before that, extract the new zip over the old folder or use the new AppImage. On a Mac, drag the new
release's app over the old one. Your game files, saves and settings stay.

Something wrong? See the [FAQ](docs/FAQ.md), which also lists the known issues.

## Saves

Saves are in the `save` folder of Savage Wind's data folder: next to `savagewind.exe` on Windows, in
`~/.local/share/savagewind/save/` on Linux and the Steam Deck, and in
`~/Library/Application Support/local.savagewind/save/` on a Mac. To back them up or move them, close the game and copy
the whole folder. More in [Saves](docs/saves.md), including profiles and Wii U / Cemu import.

## Cheats, assists and amiibo

Colour vision for colour-blind players, god mode, infinite stamina, damage and weapon wear settings, items, rupees,
weather, teleporting and the virtual amiibo reader: how to use them in [Cheats and assists](docs/cheats-and-assists.md).

## Mods

Since Beta 1, Savage Wind loads mods from the `mods` folder next to it, with a **Mods** tab to turn them on and set
their order. Mods are other people's work: Savage Wind doesn't check, test or support them,
and isn't responsible for what they do, including if they break the game or your saves. Back up your saves before
trying one. Releases never include mods. In the future we may point to mods we've found to play well with Savage Wind.
More in the [FAQ](docs/FAQ.md#can-i-use-mods).

## Status

| Area | Share | Progress |
|---|---|---|
| Core game | 45% | ![Core game](docs/media/progress/area-core-game.svg) |
| Platforms and input | 15% | ![Platforms and input](docs/media/progress/area-platforms-and-input.svg) |
| Performance | 15% | ![Performance](docs/media/progress/area-performance.svg) |
| Graphics options | 12% | ![Graphics options](docs/media/progress/area-graphics-options.svg) |
| Player features | 13% | ![Player features](docs/media/progress/area-player-features.svg) |

Every part, what it means and how the average is calculated: [Status](docs/STATUS.md).

## Controls

Any controller SDL knows works. Keyboard and mouse defaults:

| Action | Key | Action | Key |
|---|---|---|---|
| Move | W A S D | Camera | Mouse |
| Jump | Space | Sprint / back | Left Shift |
| Interact | E | Attack | Left click |
| Shield | Right click | Bow | F |
| Rune | Q | Throw | R |
| Inventory | Tab | Map | M |

Every action can be rebound in the game's Options. All the keys: [Controls](docs/controls.md).

## Found a bug?

Read the [FAQ](docs/FAQ.md) first: issues about something it already covers are closed right away. Use the latest
release and game version 1.9.0, search the [existing issues](https://github.com/Revivedx/SavageWindRecomp/issues?q=is%3Aissue),
and [open one](https://github.com/Revivedx/SavageWindRecomp/issues/new/choose) with your `savagewind.log`. On a crash
or a cutscene bug, attach your zipped `save` folder too. Reports without these are closed after 24 hours. Turn every
mod off and check that the bug still happens. A bug that goes away without mods belongs in
[SWMM+'s issues](https://github.com/Revivedx/SWMMPlus/issues), where it's narrowed down to the mod at fault.

## Contributing and building

Open pull requests against the [`test`](https://github.com/Revivedx/SavageWindRecomp/tree/test) branch, which has
everything ahead of the latest release. See [CONTRIBUTING.md](CONTRIBUTING.md). To build from source:
[Windows](docs/BUILD-windows.md), [Linux](docs/linux.md) and [macOS](docs/macos.md).

## Respect copyright

- *The Legend of Zelda: Breath of the Wild* is © Nintendo. This is a fan project. It is not affiliated with,
  endorsed by or sponsored by Nintendo. *Nintendo Switch* and *The Legend of Zelda* are trademarks of Nintendo.
- This repository contains no game files, no game code (also not the C code the recompiler generates from it), no
  assets, no fonts, no keys - and release builds won't either.
- The game code you generate and the build made from it contain Nintendo's code. They are for your own use only:
  don't share them, upload them or ship them.
- Issues, pull requests or discussions that contain game files, keys, generated code or links to pirated copies
  will be removed. Piracy is not supported in any way.
- Follow the copyright laws of your country. Dumping a game you own for personal use is legal in some countries and
  not in others; that is your responsibility.

## Credits and license

Built on **[LAS Recomp](https://github.com/peiikai/LASRecomp)** by peiikai (MIT), with
[TotK Recomp](https://github.com/valentderah/totk-pc-recomp) by Valiantsin Dzerakh (MIT) and
[Ryujinx](https://github.com/Ryujinx/Ryujinx) (MIT) as references. Full list and the licenses of what releases bundle:
[Credits](docs/third-party.md).

Savage Wind Recomp's own code is under the [MIT License](LICENSE). The license covers this project's code only: it
grants nothing for Nintendo's game, which you must supply yourself.
