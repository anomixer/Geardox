# Geardox

[![GitHub Workflow Status](https://img.shields.io/github/actions/workflow/status/drhelius/Geardox/geardox.yml)](https://github.com/drhelius/Geardox/actions/workflows/geardox.yml)
[![GitHub Releases)](https://img.shields.io/github/v/tag/drhelius/Geardox?label=version)](https://github.com/drhelius/Geardox/releases)
[![commits)](https://img.shields.io/github/commit-activity/t/drhelius/Geardox)](https://github.com/drhelius/Geardox/commits/main)
[![GitHub contributors](https://img.shields.io/github/contributors/drhelius/Geardox)](https://github.com/drhelius/Geardox/graphs/contributors)
[![GitHub Sponsors](https://img.shields.io/github/sponsors/drhelius)](https://github.com/sponsors/drhelius)
[![License](https://img.shields.io/github/license/drhelius/Geardox)](https://github.com/drhelius/Geardox/blob/main/LICENSE)
[![Twitter Follow](https://img.shields.io/twitter/follow/drhelius)](https://x.com/drhelius)

Geardox is a very accurate, gaming oriented, cross-platform, MS-DOS PC emulator that runs on Windows, macOS, Linux, BSD and RetroArch, with an embedded MCP server for AI debugging and development.

It emulates 386, 486 and Pentium PCs, and runs MS-DOS 5.0-6.22, Windows 3.1, Windows 95 and Windows 98 games.

<img src="https://github.com/user-attachments/assets/7d225d80-7c81-493a-818d-5665b74e8123" />

This is an open source project with its ongoing development made possible thanks to the support by these awesome [backers](backers.md). If you find it useful, please consider [sponsoring](https://github.com/sponsors/drhelius).

Don't hesitate to report bugs or ask for new features by [opening an issue](https://github.com/drhelius/Geardox/issues).

## Downloads

<table>
  <thead>
    <tr>
      <th>Platform</th>
      <th>Architecture</th>
      <th>Download Link</th>
    </tr>
  </thead>
  <tbody>
    <tr>
      <td rowspan="2"><strong>Windows</strong></td>
      <td>Desktop x64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-windows-x64.zip">Geardox-1.1.0-desktop-windows-x64.zip</a></td>
    </tr>
    <tr>
      <td>Desktop ARM64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-windows-arm64.zip">Geardox-1.1.0-desktop-windows-arm64.zip</a></td>
    </tr>
    <tr>
      <td rowspan="2"><strong>macOS</strong></td>
      <td>Homebrew</td>
      <td><code>brew install --cask drhelius/geardome/geardox</code></td>
    </tr>
    <tr>
      <td>Desktop Apple Silicon</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-macos-arm64.zip">Geardox-1.1.0-desktop-macos-arm64.zip</a></td>
    </tr>
    <tr>
      <td rowspan="6"><strong>Linux</strong></td>
      <td>Ubuntu PPA</td>
      <td><a href="https://github.com/drhelius/ppa-geardome">drhelius/ppa-geardome</a></td>
    </tr>
    <tr>
      <td>Fedora RPM</td>
      <td><a href="https://github.com/drhelius/rpm-geardome">drhelius/rpm-geardome</a></td>
    </tr>
    <tr>
      <td>Desktop Ubuntu 26.04 x64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-ubuntu26.04-x64.zip">Geardox-1.1.0-desktop-ubuntu26.04-x64.zip</a></td>
    </tr>
    <tr>
      <td>Desktop Ubuntu 26.04 ARM64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-ubuntu26.04-arm64.zip">Geardox-1.1.0-desktop-ubuntu26.04-arm64.zip</a></td>
    </tr>
    <tr>
      <td>Desktop Ubuntu 24.04 x64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-ubuntu24.04-x64.zip">Geardox-1.1.0-desktop-ubuntu24.04-x64.zip</a></td>
    </tr>
    <tr>
      <td>Desktop Ubuntu 24.04 ARM64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-ubuntu24.04-arm64.zip">Geardox-1.1.0-desktop-ubuntu24.04-arm64.zip</a></td>
    </tr>
    <tr>
      <td><strong>BSD</strong></td>
      <td>Desktop x64</td>
      <td><a href="https://github.com/drhelius/Geardox/releases/download/1.1.0/Geardox-1.1.0-desktop-bsd-x64.zip">Geardox-1.1.0-desktop-bsd-x64.zip</a></td>
    </tr>
    <tr>
      <td><strong>MCPB</strong></td>
      <td>All platforms</td>
      <td><a href="MCP_README.md">MCP Readme</a></td>
    </tr>
    <tr>
      <td><strong>RetroArch</strong></td>
      <td>All platforms</td>
      <td><a href="https://github.com/drhelius/Geardox/wiki/Libretro-Core">Libretro core documentation</a></td>
    </tr>
    <tr>
      <td><strong>Dev Builds</strong></td>
      <td>All platforms</td>
      <td><a href="https://github.com/drhelius/Geardox/actions/workflows/geardox.yml">GitHub Actions</a></td>
    </tr>
  </tbody>
</table>

**Notes:**

- **Windows**: May need [Visual C++ Redistributable](https://go.microsoft.com/fwlink/?LinkId=746572) and [OpenGL Compatibility Pack](https://apps.microsoft.com/detail/9nqpsl29bfff)
- **Homebrew**: If Homebrew asks you to trust the third-party tap, run `brew trust --tap drhelius/geardome`
- **Linux**: May need `libsdl3`

## Features

- Very accurate 386, 486 and Pentium core, with MMX and Pentium II models, that passes [test386](https://github.com/barotto/test386.asm) and [SingleStepTests/80386](https://github.com/singlesteptests/80386), with dynarec and 80-bit x87 FPU.
- 386SX-20 and 386DX-33 (ISA), 486DX-33, 486SX-33, 486DX2-66 and 486DX4-100 (VL-Bus), Pentium 75 to 200 and Pentium MMX 166 to 233 (Intel 430FX PCI), and Pentium II 233 to 300 (Intel 440FX PCI) machines, with selectable CPU speed, RAM, FPU and Turbo.
- Built-in SeaBIOS, SeaVGABIOS and FreeDOS: no BIOS or DOS files needed. Optional import of [MS-DOS](https://github.com/drhelius/Geardox/wiki/Built-in-DOS-and-MS-DOS#importing-ms-dos) 5.0-6.22.
- [Game descriptors](https://github.com/drhelius/Geardox/wiki/Game-Descriptors) (`gdox`) and a built-in [database](https://github.com/drhelius/Geardox/wiki/Game-Database) with hundreds of games: open a game folder or ZIP and it runs on the right machine and DOS.
- IBM CGA, IBM EGA, VGA, Hercules Graphics Card, and Cirrus Logic GD5428 (ISA, VL-Bus) and GD5446 (PCI) SVGA.
- Windows 3.1, Windows for Workgroups 3.11, [Windows 95 and Windows 98](https://github.com/drhelius/Geardox/wiki/Windows-3.11-and-Windows-95) with the Cirrus Logic accelerated display drivers, and DirectDraw and Direct3D games under DirectX.
- [3dfx Voodoo](https://github.com/drhelius/Geardox/wiki/3dfx-Voodoo) Graphics (4 MB), Voodoo2 (12 MB) or two Voodoo2 cards in SLI, next to the main graphics card.
- PC speaker, AdLib, Sound Blaster 1.5, 2.0, Pro, Pro 2, 16 and [AWE32](https://github.com/drhelius/Geardox/wiki/Sound-Blaster-AWE32) (OPL2, dual OPL2, OPL3, EMU8000), [Gravis UltraSound](https://github.com/drhelius/Geardox/wiki/Gravis-UltraSound), [Disney Sound Source](https://github.com/drhelius/Geardox/wiki/Audio-and-MIDI#disney-sound-source), CD audio, and MPU-401 with built-in MT-32 and [General MIDI](https://github.com/drhelius/Geardox/wiki/Audio-and-MIDI#midi-music) (SoundFont) synths or MIDI out to host synths on Windows, macOS and Linux.
- ATAPI CD-ROM drive with `cue/bin`, `iso`, `chd`, `ins/gog`, `zip` and `m3u` playlists, and physical discs on Windows, macOS and Linux.
- Two floppy drives with `img`, `ima`, `vfd`, `flp`, `dsk`, `d77`, `d88`, `hdm`, `xdf`, HxC `mfm`, `zip` and `m3u`, write protection, optional change persistence and disks made from host files and folders.
- Four IDE positions for hard disks and the CD-ROM drive, with raw, fixed `vhd` and `chd` hard disk images, and blank disk creation.
- Host folders and ZIP files as FAT16 hard disks, read in place and written back.
- NE2000 network card with built-in DOS packet and IPX drivers, null modem and Hayes modem serial links, and [network sessions](https://github.com/drhelius/Geardox/wiki/Network-Play) of up to 8 machines over TCP and UDP or RetroArch netplay.
- Keyboard with DOS layouts, PS/2 and serial mice, game port joysticks (standard, Gravis GamePad, CH FlightStick Pro), and up to two gamepads as keyboard and mouse or joystick.
- [Automatic gamepad mappings](https://github.com/drhelius/Geardox/wiki/Gamepads-Joysticks-and-Mouse#automatic-gamepad-mapping) for hundreds of DOS games, with a visual editor for per-game controls.
- Per-game [keyboard mapper](https://github.com/drhelius/Geardox/wiki/Keyboard-Mapper), mouse capture, [Game Focus](https://github.com/drhelius/Geardox/wiki/Keyboard#game-focus) and clipboard paste as keystrokes.
- [Virtual keyboard](https://github.com/drhelius/Geardox/wiki/Keyboard#virtual-keyboard) with gamepad, mouse and touchscreen support, adjustable position and transparency.
- [Save states](https://github.com/drhelius/Geardox/wiki/Save-States-Rewind-and-Run-Ahead), rewind and run-ahead.
- AVI [video recording](https://github.com/drhelius/Geardox/wiki/Screenshots-and-Recording), screenshots and VGM recording (OPL2, OPL3).
- Standalone: Windows, Linux, BSD and macOS.
- [Libretro](https://github.com/drhelius/Geardox/wiki/Libretro-Core): Windows, Linux, macOS, Raspberry Pi, Android, iOS, tvOS, webOS, PlayStation 3, Nintendo GameCube, Nintendo WiiU, Nintendo Switch, Nintendo Switch 2, Emscripten, Classic Mini systems (NES, SNES, C64, ...), OpenDingux, RetroFW and QNX.
- Full [debugger](https://github.com/drhelius/Geardox/wiki/Debugger):
  - Just-in-time disassembler, call stack, debug symbols and automatic labels.
  - Execute, data, I/O and interrupt breakpoints.
  - Memory editor, trace logger and profiler.
  - i386 registers, descriptor tables, paging and x87 FPU.
  - VGA and Cirrus registers, BitBLT engine and hardware cursor, palettes, VRAM, 3dfx Voodoo registers, pipeline and buffers, OPL, Sound Blaster, AWE32 and Gravis UltraSound voices and memory, CD-ROM, floppy, IDE, interrupts, timers, DMA, system control, RTC, BIOS log, keyboard, mouse, joystick, serial and parallel ports, network card.
- [MS-DOS development](https://github.com/drhelius/Geardox/wiki/MS-DOS-Development): run programs built on the host through GDXDBG, read their output and exit code, debug them with gdb or VS Code, and test them headless.
- MCP server for AI-assisted debugging with Claude Code, Codex and similar.
- *[Portable Mode](https://github.com/drhelius/Geardox/wiki/Files-and-Folders#portable-mode)*, [programmable shader chain](platforms/shared/desktop/shaders/README.md), [command line](https://github.com/drhelius/Geardox/wiki/Command-Line) and drag & drop loading, and modern game controllers through [gamecontrollerdb.txt](https://github.com/mdqinc/SDL_GameControllerDB) beside the binary.

## Documentation

Read the [Geardox Wiki](https://github.com/drhelius/Geardox/wiki) for the full documentation.

- [Quick Start](https://github.com/drhelius/Geardox/wiki/Quick-Start)
- [Playing Games](https://github.com/drhelius/Geardox/wiki/Playing-Games)
- [Game Descriptors](https://github.com/drhelius/Geardox/wiki/Game-Descriptors)
- [Game Database](https://github.com/drhelius/Geardox/wiki/Game-Database)
- [Windows 3.11, 95 and 98](https://github.com/drhelius/Geardox/wiki/Windows-3.11-and-Windows-95)
- [Troubleshooting and FAQ](https://github.com/drhelius/Geardox/wiki/Troubleshooting-and-FAQ)

## MCP Server

Geardox includes a [Model Context Protocol](https://modelcontextprotocol.io/introduction) (MCP) server that enables AI-assisted debugging through AI agents like Claude Code, Codex and similar. The server provides tools for execution control, memory inspection, breakpoints, disassembly, hardware status, game descriptors, rewind and more. STDIO and HTTP transports are supported, with STDIO preferred.

For complete setup instructions and tool documentation, see [MCP_README.md](MCP_README.md).

## Agent Skills

Geardox provides [Agent Skills](https://agentskills.io/) that teach AI assistants how to effectively use the emulator for specific tasks:

- **[geardox-debugging](skills/geardox-debugging/SKILL.md)** — Game and program debugging, code tracing, breakpoint management, hardware inspection, and reverse engineering.
- **[geardox-romhacking](skills/geardox-romhacking/SKILL.md)** — Cheat creation, memory searching, data modification, text translation, and game patching.
- **[geardox-dosdev](skills/geardox-dosdev/SKILL.md)** — MS-DOS program development: build, run through GDXDBG, test headless, read output and exit codes, and debug with the MCP debugger or gdb.

Install with `npx skills add drhelius/geardox`. See the [skills README](skills/README.md) for details.

To install the skills together with the MCP server in Claude Code, Codex or GitHub Copilot CLI, use the [Geardox plugin](MCP_README.md#plugin).

## Build Instructions

### Windows

- Install Microsoft Visual Studio Community 2026 or later.
- Download the latest SDL3 VC development libraries from [SDL3 Releases](https://github.com/libsdl-org/SDL/releases) (the file named `SDL3-devel-x.y.z-VC.zip`).
- Extract the archive and rename the resulting folder (e.g. `SDL3-x.y.z`) to `SDL3`.
- Place the `SDL3` folder inside `platforms/windows/dependencies/` so that the include path is `platforms/windows/dependencies/SDL3/include/SDL3/`.
- Open the Geardox Visual Studio solution `platforms/windows/Geardox.sln` and build.

### macOS

- Install Xcode and run `xcode-select --install` in the terminal for the compiler to be available on the command line.
- Run these commands to generate a Mac *app* bundle:

``` shell
brew install sdl3
cd platforms/macos
make dist
```

### Linux

- Ubuntu / Debian / Raspberry Pi (Raspbian):

If you are using Ubuntu 26.04, you can install SDL3 directly. Use the following commands to build:

``` shell
sudo apt install build-essential pkg-config libsdl3-dev libgl-dev libasound2-dev
cd platforms/linux
make
```

For Ubuntu 24.04, you need to build SDL3 from source first. Use the following commands to build both SDL3 and Geardox:

``` shell
sudo apt install build-essential cmake git curl jq pkg-config libasound2-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev \
  libxi-dev libxss-dev libxkbcommon-dev libwayland-dev libdecor-0-dev \
  libdrm-dev libgbm-dev libgl1-mesa-dev libegl1-mesa-dev libdbus-1-dev libudev-dev libxtst-dev
SDL3_TAG=$(curl -s https://api.github.com/repos/libsdl-org/SDL/releases/latest | jq -r '.tag_name')
git clone --depth 1 --branch "$SDL3_TAG" https://github.com/libsdl-org/SDL.git /tmp/SDL3
cmake -S /tmp/SDL3 -B /tmp/SDL3/build -DCMAKE_INSTALL_PREFIX=/usr -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
cmake --build /tmp/SDL3/build -j$(nproc)
sudo cmake --install /tmp/SDL3/build
cd platforms/linux
make
```

- Fedora:

``` shell
sudo dnf install @development-tools gcc-c++ SDL3-devel alsa-lib-devel
cd platforms/linux
make
```

- Arch Linux:

``` shell
sudo pacman -S base-devel sdl3 alsa-lib
cd platforms/linux
make
```

### BSD

- FreeBSD:

``` shell
su root -c "pkg install -y git gmake pkgconf sdl3"
cd platforms/bsd
USE_CLANG=1 gmake
```

- NetBSD:

``` shell
su root -c "pkgin install gmake pkgconf SDL3"
cd platforms/bsd
gmake
```

- OpenBSD

``` shell
doas pkg_add gmake sdl3
cd platforms/bsd
LDFLAGS=-L/usr/X11R6/lib/ USE_CLANG=1 gmake
```

### Libretro

- Ubuntu / Debian / Raspberry Pi (Raspbian):

``` shell
sudo apt install build-essential
cd platforms/libretro
make
```

- Fedora:

``` shell
sudo dnf install @development-tools gcc-c++
cd platforms/libretro
make
```

## Contributors

Thank you to all the people who have already contributed to Geardox!

[![Contributors](https://contrib.rocks/image?repo=drhelius/geardox)](https://github.com/drhelius/geardox/graphs/contributors)

## License

Geardox is licensed under the [GNU General Public License, version 3 or later](LICENSE).

See [Third-party software and assets](THIRD_PARTY.md) for copyright and license information.
