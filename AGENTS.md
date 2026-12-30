# Geardox — work log and upstream-PR notes

This file records everything added or changed in this workspace, with extra
detail on the WebAssembly MT-32 playback path.

## Branch layout

| Branch | Purpose |
| --- | --- |
| `main` | Mirrors `drhelius/Geardox` exactly. No Emscripten host, no PoC code. |
| `wasm` | The WebAssembly test bench: Emscripten host, MT-32 GoD flow, Pages workflow. |

`main` is kept fast-forward-identical to upstream, so `git log main` is a clean
upstream history and a diff against `drhelius/main` is always empty. All PoC
work lives on `wasm`, which is rebased or merged from `main` whenever upstream
moves. The GitHub Pages demo is deployed from `wasm` only.

Base commit: upstream `02bb4c3` with the entire PoC squashed into a single
commit on top of it (`wasm` is exactly one commit ahead of `main`). `main` stays
fast-forward-identical to `drhelius/main`.

**Upstream sync.** Last synced with `drhelius/main` at `02bb4c3`
(2026-12-30), 3 commits after `7091885`: SDL `gamecontrollerdb.txt` mapping
refresh via PR #32 (`6e7b617`, `8107648`) and the controller database watcher
cron changed from every 2 weeks to monthly on the 15th (`02bb4c3`). No core or
emulator changes and `platforms/emscripten` does not use `gamecontrollerdb.txt`,
so no rebuild was needed. Merged conflict-free before the final squash.

Previous sync at `7091885` (2026-12-29), 13 commits after `8195d05`: Voodoo2 SLI with two cards
(`36bea3e`, `f2c7705`, `fc40c7b`), version 1.1.0 and libretro core info sync
(`bb4795a`, `7091885`), dynarec memory/FPU/dividend speedups
(`25ef60f`, `7ae3824`), sparse hard disk images and zero-block skips
(`ab570bd`, `4d14504`), nine more DOS releases plus extra revisions and
regional variants (`bb09aa4`, `d3407a9`, `494654f`), and removal of the
Libretro macOS Actions job (`f801116`). The only merge conflict was in
`.github/workflows/geardox.yml`: upstream deleted `libretro-macos`, so the
fork drops that job-specific guard and keeps only the `macos` job's fork-only
`workflow_dispatch` guard. `shell.html` exposes the new `voodoo2_sli` option,
which shares the `/geardox/3dfx_voodoo2` driver folder with Voodoo2. Rebuilt
cleanly and squashed into one commit.

Previous sync at `8195d05` (2026-12-28), one commit after `0992591`: `8195d05`
(speed up recompiled FPU code on Pentium processors — 9 files under `src/i386/`,
dynarec x87 code only; no effect on the wasm build where
`GDOX_DISABLE_DYNAREC` is forced). Merged conflict-free before the final squash.

Previous sync at `0992591` (2026-12-28). 150 commits arrived after `f7585d3`, including `b46f58f` (3dfx
Voodoo2 emulation, 12 MB + dual TMUs, `geardox_voodoo = voodoo2`,
`/geardox/3dfx_voodoo2` → `GLIDE2X.OVL` scanned, saved as `VOODOO2.OVL`), Sound Blaster AWE32 and its ROM menu
import (`/geardox/awe32/awe32.raw`), Disney Sound Source, Hercules graphics,
Pentium MMX / II models and dynarec refinements. The frontend sync exposes the new hardware
options and driver folders in `shell.html`. `serve.py` also bootstraps the
official Glide 2.56 Voodoo2 overlay (CRC32 `0x80ec452a`, the exact driver in
`GlideImport::k_glide_known`) as `dist/3dfx_voodoo2/GLIDE2X.OVL`, so both cards
have a server-provided driver behind an explicit **Use** press.

Previous sync at `f7585d3`
(2026-12-16). Nine commits arrived after `f709a2b`: `9b5103e` (per-game MT-32
ROM and SoundFont paths), `dfc6434` (third-party copyright/license notices),
`b99ba5e` (auto save/load state options for games), `d979b2b` / `37c48d4`
(bundled Sound Blaster IRQ per release & Conquest Deluxe memory), `d8fac04`
(paste as Keystrokes hotkey), `b8a08b8` (MCP HTTP connection debug logging),
and `af6f9df` / `f7585d3` (gamecontrollerdb update, PR #28). Only
`platforms/libretro/libretro.cpp` and `src/drive/game_disk.cpp` overlapped our
touchpoints (`retro_reset()`/`geardox_libretro_core()` and `GetConfigSys()`
XMS/UMB lines), in non-overlapping hunks, so the rebase was conflict-free.

Previous sync at `f709a2b`
(2026-12-13): `7827153` (defer rarely used paged blocks during dynarec
compilation bursts), `1be3627` (spread disassembler list updates across frames),
and `f709a2b` (recover missed VSync frames when audio runs low). The dynarec
change does not affect the wasm build because upstream forces
`GDOX_DISABLE_DYNAREC` there.

Previous sync at `dcda98a`
(2026-12-13). That pull brought in the debugger/GDB, folder-disk journal,
floppy staging, gamepad mouse and MT-32 interpolation overflow fixes, plus the
merge of our own `retro_init()` PR. The only conflict was the `retro_init()`
line itself: our PoC had it with an explanatory comment, upstream merged it
without one, so the merge keeps upstream's comment-free form. Rebuilt cleanly
as `0.0.8-45`.

**Upstream outcome (issue #21, PR #23).** The `retro_init()` defaults fix was
accepted and merged upstream. Upstream confirmed that `memory = xms` loading
only HIMEMX is intentional (real-mode games), that Munt timestamps are counted
at the synth's internal 32000 Hz rather than the 48000 Hz output rate, and that
proprietary ROM/driver binaries will not be bundled. User-supplied files are the
accepted model, and the official web build lives in a separate private project,
so `platforms/emscripten` stays a downstream PoC and is not proposed for
upstream. Because this is a downstream fork, its own Pages build **does** bundle
a bootstrapped MT-32 ROM set and the Glide driver so the demo works with no
setup; upstream ships neither, and nothing proprietary is ever committed to git.

---

## 1. What was built

Geardox already ships a libretro core with a working `platform=emscripten`
target, and MT-32 is compiled into that target. What was missing was a **host**
to replace RetroArch and a way to deliver ROMs in the browser. So this is a thin
frontend, not a port.

Deliverables:

| Path | Purpose |
| --- | --- |
| `platforms/emscripten/host_wasm.cpp` | Minimal libretro host: environment callbacks, stdio VFS, video/audio/input, exported C API |
| `platforms/emscripten/shell.html` | Browser UI: canvas, ROM picker, game picker, machine settings, logs, stats |
| `platforms/emscripten/build.sh` | Builds the libretro core and links host + core into `dist/` |
| `platforms/emscripten/serve.py` | Static server with automatic MT-32 ROM and Glide driver bootstrap |
| `platforms/emscripten/run.bat` | Windows one-click launcher |
| `platforms/emscripten/make_test_floppy.py` | Generates a bootable floppy that plays an MT-32 arpeggio |
| `platforms/windows/Makefile.mingw` | MinGW-w64 desktop build (MSVC v145 toolset was unavailable) |
| `.github/workflows/deploy-pages.yml` | Build + publish the wasm page to GitHub Pages |
| `platforms/emscripten/catalog/` | MT-32 game catalog data and English-only UI (see §11) |

Modified:

- `platforms/libretro/libretro.cpp`
- `.gitignore`

---

## 2. Core changes (`platforms/libretro/libretro.cpp`)

### 2.1 Seed machine defaults in `retro_init()`

`default_machine_settings(&machine_settings)` was only called in
`retro_deinit()`. RetroArch always answers `RETRO_ENVIRONMENT_GET_VARIABLE` for
every option, so the omission was invisible there. With a minimal host that
answers "no" to unknown options, `machine_settings` stayed zero-initialized:

- `sound_card = GDOX_SOUND_CARD_NONE` (0)
- `mpu = GDOX_MPU_OFF` (0)

Result: the MPU-401 was not decoded at all, no MIDI reached the synth, and
`in al,330h` never returned the `0xFE` ACK. Fix: call
`default_machine_settings(&machine_settings)` at the start of `retro_init()`,
so options the frontend does not know about keep sane defaults.

### 2.2 Debug hook

```cpp
extern "C" GeardoxCore* geardox_libretro_core(void) { return core; }
```

The core pointer is file-static; the browser host uses this to expose MIDI
diagnostics (`gdox_midi_status`, `gdox_debug_mpu`) in the UI.

### 2.3 Apply machine options in `retro_reset()`

`check_variables()` copies the frontend options into the file-static
`machine_settings` struct, but `core->SetMachineSettings(machine_settings)` was
only called from `retro_load_game()`. So `check_variables()` alone updated a
local copy that the core never saw:

- `GeardoxCore::SetMachineSettings()` stores the struct and resolves the
  **pending** machine config; `GeardoxCore::Reset()` is what commits pending to
  live (`ApplyMachineConfig()`, which is also where the Voodoo gets registered
  on the PCI bus).
- `retro_reset()` called `check_variables()` and then `PowerOn()`/`ResetMedia()`
  — both end up in `Reset()` — but the pending config was never refreshed, so
  the board came back up with the *old* hardware.

The visible symptom in the browser host: changing Model or 3dfx Voodoo did
nothing until the whole page was reloaded, because only `retro_load_game()`
pushed the options through. Fix: `retro_reset()` calls `set_machine_config()`
right after `check_variables()`. Reset (or Stop → Start) is now enough to apply
a hardware change.

This is arguably an upstream bug too — a RetroArch user who edits the core
options and presses Restart hits the same stale pending config — but it is only
fixed on this branch for now.

---

## 3. Browser host design (`host_wasm.cpp`)

- Implements `RETRO_ENVIRONMENT_GET_VFS_INTERFACE` with a **full stdio VFS**
  (`open/close/read/write/seek/stat/mkdir/opendir/readdir/...`, interface v3).
  Without it, `MediaFileLibretro::ListDirectory()` dereferences a NULL
  interface and ROM/game scanning silently returns nothing.
- Implements `RETRO_ENVIRONMENT_GET_VARIABLE` and `GET_VARIABLE_UPDATE` over a
  small key/value table, filled from the page via `gdox_set_option(key, value)`.
  This is what makes sound card / MPU / model / MIDI engine selectable.
- Exposes: `gdox_init/load/unload/run/reset`, `gdox_video_*`, `gdox_audio_*`,
  `gdox_key`, `gdox_fps`, `gdox_sample_rate`, `gdox_core_name/version`,
  `gdox_midi_status`, `gdox_set_option`, plus `gdox_debug_*` helpers.
- `int main(void) { return 0; }` is required: without `main`, Emscripten does
  not mark the runtime as running and `Module.calledRun` stays false.
- Strings must be marshalled with `Module.ccall("gdox_load", "number",
  ["string"], [path])`; direct wasm exports do not convert JS strings.
- The libretro core is emitted as `geardox_libretro_emscripten.bc` by `emar`,
  but that suffix makes clang parse it as LLVM bitcode. `build.sh` copies it to
  `geardox_core.a` before linking.

Build flags of interest: `-sALLOW_MEMORY_GROWTH=1`, `-sINITIAL_MEMORY=256 MB`,
`-sSTACK_SIZE=1 MB`, `-sFORCE_FILESYSTEM=1`, `-lidbfs.js`,
`-sENVIRONMENT=web`. Dynarec is disabled by upstream for `__EMSCRIPTEN__`, so
the wasm build is interpreter-only.

---

## 4. MT-32 Web playback: the lag bug (most important part)

### 4.1 Symptom

Music in the browser stuttered, dropped notes and had an unstable tempo —
noticeably worse than DosWasmX. It looked like an expensive MT-32 emulator.

### 4.2 Measurement first

`MidiSynth_Status::render_ms` was exposed through `gdox_midi_status`, and
`gdox_run()` timings were measured in headless Chrome over many frames:

| Metric | With MT-32 | Without MT-32 |
| --- | --- | --- |
| MT-32 synth render | 0.10–0.50 ms/frame | 0 |
| Full emulated frame | 1.22 ms | 1.09 ms |

So the synth costs about **0.13 ms/frame**, roughly 10% of one frame. It is
*not* the bottleneck.

### 4.3 Actual root cause

The page snapshotted the core FPS once, at load time:

```js
state.fps = Module._gdox_fps() || 60;     // ran while core reported 60
const step = 1 / state.fps;               // then used forever
```

But once the VGA video mode settled, the core actually ran at **70.09 fps**
(70.09 Hz, 44100 Hz audio). The main loop kept driving 60 emulated frames per
second. Each frame produced 629 samples, i.e. `60 * 629 = 37,740 samples/s`,
while the AudioContext consumed 44,100 samples/s — a **14% deficit**.

`pumpAudio()` responded with its starvation guard:

```js
if (state.nextTime < now + 0.02) state.nextTime = now + 0.06;
```

That fired roughly **three times per second**, jumping the schedule forward by
60 ms each time. Those jumps are the audible stutter.

A second, independent problem made it worse: the AudioContext was created at
48 kHz while the core runs at 44.1 kHz, and each tiny 629-frame buffer was
resampled separately.

### 4.4 Fix

In `shell.html`:

1. Read the core FPS **live** in the main loop, instead of using a stale value:
   ```js
   const step = 1 / (Module._gdox_fps() || state.fps || 60);
   ```
2. Create the AudioContext at the core's rate and use the same rate for
   `createBuffer()`:
   ```js
   state.actx = new AudioContext({ sampleRate: state.sampleRate, latencyHint: "interactive" });
   const buf = state.actx.createBuffer(2, frames, state.sampleRate);
   ```
3. Added `audioStats` counters (`starve`, `backlog`, min/max headroom) to the
   stats object so this can be measured again in the field.

### 4.5 Verified result (20 s run, headless Chrome with autoplay)

| Metric | Before | After |
| --- | --- | --- |
| Audio schedule resyncs | 61 | **1** (startup only) |
| Sample production | 37.9 k/s | **44.1 k/s** |
| Backlog events | 0 | 0 |
| Headroom | 0.014–0.20 s | 0.020–0.10 s |
| Rendered rAF rate | 60 | ~70 |

User confirmed in a real browser: **no more lag**.

### 4.6 Related test-image bug (not a Geardox bug)

The first MT-32 test floppy was silent for two reasons in the *test data*:

- It sent notes on MIDI channel 1. An MT-32 maps parts 1–8 to channels 2–9 by
  default; channel 1 has no part and is silent.
- Its Roland sysex set master volume to 0 instead of sending an all-parameters
  reset. Correct checksum: `(0x80 - (sum(address + data) & 0x7F)) & 0x7F`.
  - All parameters reset: `F0 41 10 16 12 7F 00 00 01 00 00 F7`
  - Master volume 100: `F0 41 10 16 12 7F 00 00 64 1D F7`

`make_test_floppy.py` now uses channel 2, volume 100, a proper reset and a
six-note arpeggio. It produces `voices=5–14/32`, audio peak 830–4100.

### 4.7 Suspected issue worth upstream review (NOT changed)

In `src/audio/mt32_engine.cpp`, `MT32Engine::Render()` computes event
timestamps with:

```cpp
timestamp = start + (position * MT32Emu::SAMPLE_RATE) / GDOX_AUDIO_SAMPLE_RATE;  // 32000 / 44100
```

but the synth is opened in `AnalogOutputMode_ACCURATE`, i.e. **48000 Hz**, and
`k_mt32_engine_rate` is 48000. `getInternalRenderedSampleCount()` counts 48 kHz
samples. For immediate messages (`position == 0`) this has no effect, but
sample-offset MIDI could be scheduled about 1.5x too early. This was not
modified here because it needs real hardware / game verification.

---

## 5. Keyboard mapping (`shell.html`)

`retroKey()` had no entry for `Space` (`e.code === "Space"`), returned 0, and
the keydown handler dropped the event — so DOS could not receive a space.

Fix:

- Added `Space: 32` (`RETROK_SPACE`).
- Completed the **US physical layout**: numpad operators (`. / * - + Enter =`),
  `PrintScreen`, `ContextMenu`, `IntlBackslash` (`RETROK_OEM_102`).
- Mapping uses `e.code`, so it is independent of the browser/OS keyboard
  language; the core ignores the `character` argument anyway and converts
  RETROK → USB usage id.
- `blur` now releases only keys in `pressedKeys`, instead of sending key-up for
  every possible keycode.

Verified via CDP events:
`[[1,32,32],[0,32,0],[1,97,97],[0,97,0],[1,270,43],[0,270,0]]`
(space, A, numpad +).

### 5.0 All modifiers dropped every frame — the real root cause

Symptom: **every** modifier combination was broken — Shift+a printed `a`
(not `A`), Shift+8 printed `8` (not `*`), Shift+2 printed `2` (not `@`), Alt and
Ctrl were ignored. A first attempt worked around two symbols with keypad
usages (`SHIFT_SYMBOL` for Digit8/Equal), but that only masked the real bug.

Investigation chain (all ruled out):

- Event trace to `gdox_key()` was correct: `[[1,304,0],[1,97,97],[0,97,0],[0,304,0]]`
  for Shift+a — shift down, `a` down/up, shift up.
- `gdox_debug_keys()` and a BIOS Data Area dump showed the guest Keyboard
  state (`lshift=1`) and BIOS shift flag (`0x417 = 0x02`) were **0** before the
  fix and correct after — proving the host was losing the modifier before it
  ever reached the guest.
- Geardox's raw `core->KeyPressed(0x2A)` + `KeyPressed(0x1E)` produced a
  correct uppercase `A`, and so did a direct `_gdox_key(1,304)` / `_gdox_key(1,97)`
  pair — so the core, keymap, guest BIOS and SeaBIOS were all fine.

**Root cause:** the core's `poll_input()` (in `libretro.cpp`) re-queries
`input_state_cb(0, RETRO_DEVICE_KEYBOARD, 0, i)` for every key every frame and
synthesises key-ups for any key the frontend reports as released. `gdox_key()`
drove keys through the `keyboard_event()` callback but the host's
`cb_input_state()` returned **0** for `RETRO_DEVICE_KEYBOARD`, so on the very
next frame `poll_input()` cancelled every held modifier. Only keys whose
keydown/keyup happened within a single frame sometimes survived — hence the
flaky "Shift+z worked once" observations.

**Fix** (in the host, no core change): mirror the keyboard state and report it
to `input_state_cb`, so `poll_input()` sees the same state `keyboard_event()`
set:

```cpp
static bool g_key_down[RETROK_LAST];

EMSCRIPTEN_KEEPALIVE void gdox_key(int down, unsigned keycode, unsigned character)
{
    if (keycode < RETROK_LAST)
        g_key_down[keycode] = down ? true : false;
    if (g_keyboard && keyboard_cb)
        keyboard_cb(down ? 1 : 0, keycode, character, 0);
}

static int16_t cb_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if ((port == 0) && (device == RETRO_DEVICE_KEYBOARD) && (index == 0))
        return (id < RETROK_LAST && g_key_down[id]) ? 1 : 0;
    ...
}
```

`g_key_down` is cleared on `gdox_load`/`gdox_unload`. The `SHIFT_SYMBOL` /
`keyByCode` workaround was **removed** — it is unnecessary once the modifier
state is reported correctly, and it risked stuck keys. `shell.html` now maps
keys straight through `retroKey(e)` with no symbol hacks.

Verified end-to-end with real browser keyboard events at the DOS prompt
(`C:\>echo ...`):

| Combo | Result |
| --- | --- |
| Shift+a / Shift+z | `A` / `Z` |
| Shift+2 / Shift+3 / Shift+4 | `@` / `#` / `$` |
| Shift+1 / Shift+8 / Shift+= | `!` / `*` / `+` |
| Shift+- / Shift+` | `_` / `~` |

This is the correct long-term behaviour and needs **no** core patch. Note for
upstream: `keyboard_event()` still ignores `character`/`key_modifiers`, but that
is fine as long as the frontend mirrors key state into `input_state_cb`; a
minimal frontend that only uses the callback will keep losing modifiers.

### 5.1 Mouse input

`cb_input_state()` originally returned 0 for everything and the page had no
mouse handlers at all, so DOS never saw a mouse.

- `shell.html`: pointer lock on canvas click (Esc releases it), dragging on the
  canvas as a fallback, `mousedown/up` button bits (1 left, 2 right, 4 middle),
  `contextmenu` suppressed, buttons released on blur/stop.
- `host_wasm.cpp`: `gdox_mouse(dx, dy, buttons)` accumulates deltas;
  `cb_input_poll()` snapshots them once per frame; `cb_input_state()` answers
  `RETRO_DEVICE_MOUSE` X/Y/LEFT/RIGHT/MIDDLE from that snapshot. This is needed
  because the core queries `input_state()` several times per frame.
- Added a **Mouse sensitivity** setting (`geardox_mouse_sensitivity`, 7 default).
- `gdox_debug_mouse()` reports the exact `input_state()` values the core reads.

Verified: a direct injection of `(48, 37, left)` is reported by the core as
`dx=48 dy=37 left=1 right=0 middle=0`, and clearing returns all zeros. Browser
drag events were also confirmed to call `gdox_mouse(48, 37, 1)`.

**Button-bit bug fixed later:** the page used `1 << e.button`, but DOM
`MouseEvent.button` is `0=left, 1=middle, 2=right` while `cb_input_state()` reads
libretro order `1=left, 2=right, 4=middle`. That silently swapped right and
middle in the guest. `MOUSE_BUTTON_BIT = [1, 4, 2]` now translates DOM → libretro
before calling `gdox_mouse()`. Verified in headless Chrome: pressing DOM right
gives `right=1 middle=0`.

### 5.2 Joystick / keyboard emulation

Games with a joystick calibration screen (e.g. Wing Commander: Privateer) hung
because the web host never plugged in the DOS game port. The core already had
the full path, but only when port 0 is `RETRO_DEVICE_PC_JOYSTICK`:
`apply_joystick()` reads RetroPad buttons and analog axes, converts them with
`Input::ApplyDPad()`, and feeds `GamePort` at I/O port 201h.

- `host_wasm.cpp`: `gdox_set_joystick(enabled)` sets controller port 0 to
  `RETRO_DEVICE_PC_JOYSTICK` (or `RETRO_DEVICE_GAMEPAD_KEYS` when off).
  `gdox_pad(x, y, buttons, throttle)` stores axes/buttons, and
  `cb_input_state()` answers `RETRO_DEVICE_JOYPAD` (including MASK) and
  `RETRO_DEVICE_ANALOG` queries from it. Without the subclass call, every
  game-port axis and button stays at zero.
- `shell.html`: **Joystick** select writes `geardox_joystick`
  (`none` / `standard` / `gamepad` / `flightstick`) and plugs/unplugs port 0.
  **Joystick source** selects Web Gamepad, keyboard, or auto (gamepad first).
  Keyboard mapping uses the **numpad** so WASD/letters stay free for typing:
  `8/2/4/6` = up/down/left/right, `0/. /-/ +` = buttons 1-4,
  PageUp/PageDown = flightstick throttle. Arrow keys also move the stick.
  Mapped numpad keys are consumed by the joystick (`capturedByJoystick()`)
  instead of being sent to DOS; `7/9/1/3` are deliberately free for diagonals.
  A connected Web Gamepad is used without configuration; standard button
  1/2/3/4 map to RetroPad B/A/Y/X, which is how `apply_joystick()` maps them
  to DOS buttons 1-4.
- `gdox_debug_pad()` reports the exact values the core can read.

Verified in headless Chrome at `localhost:8765`: after choosing `standard`
and source `keyboard`, holding Numpad4+Numpad0 reports
`buttons=0x41 mask=0x41` (left + button 1) and releasing reports `0x0`;
`capturedByJoystick("Numpad0")` is true while `"KeyA"` and arrows are false.
The core log shows `Controller 0: PC Joystick`.

Rebuild note: `Makefile.common` injects `EMULATOR_BUILD` at compile time but
does not track it as a dependency, so changing commits (or wanting a fresh
version string) requires touching `libretro.cpp` before `build.sh --core`;
otherwise a stale `libretro.o` keeps reporting an older hash.

---

## 6. Automatic MT-32 ROM and 3dfx driver delivery

Modeled on `DosWasmX/run.bat`. `serve.py::bootstrap_roms()` runs before the
server starts:

- checks `dist/roms/`;
- if missing, downloads
  `https://archive.org/download/mame-versioned-roland-mt-32-and-cm-32l-rom-files/MT-32_v1.07_legacy_ROM_files.zip`;
- extracts `MT32_CONTROL.ROM` + `MT32_PCM.ROM`;
- writes `roms/manifest.json` describing available sets;
- failure only warns — the server still starts and the page falls back to
  manual upload.

This bootstrap is for local development only. The public GitHub Pages build
does not run it (see §8); the page then shows only the manual upload boxes.

In local development, the page lists server-provided sets in the "MT-32 ROM"
panel with a **Use**
button; pressing it copies the files into `/geardox/mt32` (IDBFS). The manual
upload box is shown as a secondary option and is the only path when there is no
manifest. ROM files are **not** committed to git.

For local development, the same bootstrap handles the 3dfx DOS driver.
`bootstrap_glide()` downloads the Glide 2.42 `glide2x.ovl` plus its
license/readme from a pinned `dosbox-staging` commit into `dist/3dfx/`, writes
`3dfx/manifest.json`, and the page offers it in a "3dfx drivers provided by the
server" box. Pressing **Use**
copies the bytes to `/geardox/3dfx/GLIDE2X.OVL` (the exact name the core scans
for, because the host reports system dir `/`) and persists it in IDBFS. Manual
upload / drag-drop of `GLIDE2X.OVL` or `GLIDE2X.OV_` remains the fallback when
the download failed. The driver binary is **not** committed to git.

`bootstrap_voodoo2()` handles the second card the same way: it downloads the
PureDOS/DAT `glide2x.ovl.versions.zip` archive (SHA256-pinned), extracts only
`glide2x v2.56.00.0458.ovl` (last official 3dfx Voodoo2 driver, CRC32
`0x80ec452a`, SHA256-pinned) to `dist/3dfx_voodoo2/GLIDE2X.OVL`, copies the 3dfx
license, and writes `3dfx_voodoo2/manifest.json`. `loadBundledGlide()` reads
both manifests and `useBundledGlide()` writes to the set's `folder`, so pressing
**Use** on the Voodoo2 entry installs `/geardox/3dfx_voodoo2/GLIDE2X.OVL` — the
exact name `GlideImport::SearchFolder` scans (`VOODOO2.OVL` in that folder is
silently ignored; it is only the saved-import filename under `<save>/System`).
Drivers are still never auto-installed:
browsing the catalog or selecting a card does not change machine settings, and
no 3dfx boot logo appears until the user explicitly enables the card and uses a
driver.

**Game-on-Demand (GoD).** The target UX is that the player only picks a game.
In local development, after IDBFS sync, `autoProvision()` silently installs the
server-provided MT-32 pair if it is missing; the **Use** buttons and upload boxes
remain as advanced overrides/fallbacks, not required steps. The 3dfx driver is
**not** part of that: it is an executable overlay that changes how a game
renders, so it is installed only when the user presses **Use** in the driver
panel. On the public GitHub Pages build there are no bundled assets, so
`autoProvision()` is a no-op and the upload boxes are the only path. Catalog
import still writes the `.gdox` descriptor (EMS size, MIDI, folder/exe fixups)
and applies the machine options automatically. The game itself always comes
from outside, via the catalog's online ZIP links, because those files are
copyrighted and cannot be bundled.

---

## 7. Build and run

 Requirements: Python 3, GNU make, Emscripten (6.0.13 used here), MSYS2 MinGW
 for the optional Windows build.

```bash
# wasm page
cd platforms/emscripten
./build.sh --core          # rebuild libretro core + link host
python serve.py            # http://127.0.0.1:8765/
# or on Windows: run.bat
```

```bash
# Windows exe (MSYS2 shell, SDL3 dev package via pkg-config)
make -f platforms/windows/Makefile.mingw -C platforms/windows
```

Note: `platforms/windows/Makefile.mingw` adds
`src/net/net_socket_win32.cpp`, which `Makefile.sources` omits but the MSVC
project includes. Without it, linking fails with undefined `net_socket_*`.

Test image:

```bash
python platforms/emscripten/make_test_floppy.py platforms/emscripten/test/mt32test.img
```

Load it as content; the screen should show `XY` and play the arpeggio.
`gdox_debug_mpu()` should report `mpu=1 card=6 ack=FE`, and
`gdox_midi_status()` should show `engine=1 mt32=1 voices=5..14/32 dropped=0`.

---

## 8. GitHub Pages deployment

`.github/workflows/deploy-pages.yml` (push to `wasm`, or manual dispatch):

1. checkout, Python 3.13, `setup-emsdk@v14` with version `6.0.13`;
2. `bash platforms/emscripten/build.sh --core`;
3. `python -c "... import serve; serve.bootstrap_roms()"` (also bootstraps Glide);
4. `touch dist/.nojekyll`;
5. `configure-pages@v5` with `enablement: true`;
6. `upload-pages-artifact@v3` → `deploy-pages@v4`.

This fork's Pages build **does** run `serve.bootstrap_roms()`, so the published
site carries the MT-32 ROM pair and `glide2x.ovl` under `dist/roms` and
`dist/3dfx`. The MT-32 pair is installed on first load by `autoProvision()`; the
Glide overlay stays on disk until the user presses **Use**. The binaries are
downloaded at build time and never committed. Upstream Geardox deliberately does
not do this; on this fork the upload boxes remain as overrides.

Live site: <https://anomixer.github.io/Geardox/>.

**Fork setup, both required before the first successful deploy.** Neither can be
done from the workflow file alone:

1. **Default branch must be `wasm`.** The workflow only exists on `wasm`, and
   GitHub only registers a `push`-triggered workflow from the default branch.
   With `main` as default, `wasm` pushes create no run at all
   (`actions/runs?branch=wasm` returns 0).
2. **`github-pages` environment must allow `wasm`.** Changing the default branch
   does not rewrite this policy. A leftover `main`-only branch policy rejects the
   deploy job before it starts, which shows up as a `deploy` job with **0 steps**
   and no logs. Fix in **Settings → Environments → github-pages → Deployment
   branches and tags**. Check it with
   `GET /repos/{owner}/{repo}/environments/github-pages/deployment-branch-policies`.

`enablement: true` covers the other fresh-fork trap: Pages starts disabled, so
`GET /repos/{owner}/{repo}/pages` returns 404 and `deploy-pages` fails with
"Get Pages site failed" even though the build job is green.

**Upstream `geardox.yml` note (`wasm` only).** The upstream `Build and Release`
workflow also runs on every push here, and its two `macos-15` jobs regularly get
`cancelled` after exactly 15 minutes with zero steps executed — GitHub's hosted
macOS runner pool cannot always be acquired, which marks the whole run failed
and skips `MCPB` / `Release` (upstream `drhelius/Geardox` sees the same
intermittent failures). `continue-on-error` does not help because the state is
`cancelled`, not `failure`. On `wasm`, `libretro-macos` and `macos` therefore
carry `if: github.event_name == 'workflow_dispatch'`, so macOS native builds run
only on a manual **Run workflow**; pushes and weekly schedules stay green, and
`mcpb` (which needs the macOS `.app` artifact) is skipped along with them.

---

## 9. Suggested PR split for upstream

1. **Core fix (small, safe)** — `retro_init()` defaults and the debug export in
   `libretro.cpp`. Fixes a real bug for any frontend that does not answer every
   core option.
2. **Emscripten host (new directory)** — `host_wasm.cpp`, `shell.html`,
   `build.sh`, `serve.py`, `run.bat`, `make_test_floppy.py`.
3. **Timing fix in the browser UI** — the live-FPS step and matching
   AudioContext sample rate. This is the actual "lag-free MT-32" change;
   keep it in its own commit with the measurement table from §4.5.
4. **Keyboard fix** — `Space` + US layout completion.
5. **CI / Pages workflow and `.gitignore`** — optional, downstream-specific.
6. **Desktop MinGW Makefile** — optional, only if upstream wants it.

## 9.1 Notes on the official drhelius.com web build

Investigated while answering why games on the official page have no MT-32 sound:

- Built-in MIDI synths were added in commit `dee017b` (20 Nov 2026), which is
  already contained in tag `0.0.1`; tags `0.0.5` (4 Dec) and `0.0.7` (8 Dec)
  both contain it. So this is **not** a 0.0.5 vs 0.0.7 issue.
- The official frontend's JS bundle (v0.0.5 UI) declares `geardox: []` in its
  per-system BIOS/ROM requirements and has no MT-32 ROM picker. The only
  Geardox core option it overrides is `geardox_aspect_ratio`.
- Without an MT-32 control + PCM ROM pair in `<system>/geardox/mt32`, the
  built-in synth cannot open even though `geardox_midi` defaults to `builtin`.
  That explains silent MIDI music on that page.

The "Gear Emulators" web frontend itself is **not** a public repository — the
site only links to the individual emulator repos (Gearboy, Gearsystem,
Gearcoleco, Geargrafx, Gearlynx, Geartowns, Geardox). Reproducing its exact UI
therefore requires reimplementing the frontend, not forking another emulator
repo. Our wasm page is a standalone test bench; a pixel-identical clone would
need the private frontend's CSS/assets.

### MT-32 options in the right panel

Added a dedicated **MT-32** section with `geardox_mt32_model` (Auto / MT-32 old /
MT-32 new / CM-32L) and `geardox_mt32_volume` (0–200), plus a live status line
showing engine, ROM name, voices, dropped messages and render time. ROM set
selection stays in the section above. Verified: `model=auto`, `volume=100`.

---

## 10. Cross-project notes: why Geardox is smooth while DosWasmX skips on slow PCs

This section is written so the same findings can be picked up when working on
the neighbouring project at `C:/dev/DosWasmX`. That project has its own
`AGENTS.md` with a detailed history of its audio fixes; a pointer there leads
back to this section.

### 10.1 The two audio pipelines are structurally different

**Geardox (lag-free after §4):**

```
libretro core, retro_audio_sample_batch_t
  (629 samples/frame x 70.09 fps = 44.1 k samples/s)
  -> host_wasm.cpp audio batch buffer        (no long-lived ring buffer)
  -> shell.html pumpAudio() inside rAF
       createBuffer(2, frames, 44100)
  -> AudioBufferSourceNode.start(nextTime)   (browser schedules on its own clock)
```

Production and consumption are the *same rate* and there is no queue that can
drift for seconds. If the schedule ever falls behind, the starvation guard
resyncs once; after the §4 fix it fires only at startup.

**DosWasmX (skips mid-song, worse on slow machines):**

```
SDL mixer callback  (ScriptProcessor, 1024 frames, 43.07 calls/s)
  -> resampled_out_buf[64000] ring buffer
  -> project ScriptProcessor (AUDIOBUFFSIZE=4096, 10.77 calls/s)
  -> gainNode -> destination
```

Both callbacks run on the **main thread**. A missed consumer callback does not
reschedule itself, so the read pointer stays behind permanently. Occupancy
grows one-way until the producer laps the reader, at which point up to ~0.7 s of
audio is dropped at once.

### 10.2 Root causes found in each project (they are different bugs)

| | Geardox | DosWasmX |
| --- | --- | --- |
| Symptom | MT-32 note drops, unstable tempo | Choppy MT-32, then sudden mid-song jumps |
| Rate mismatch | Page snapshotted 60 fps while core settled at 70.09; 37.7 k/s produced vs 44.1 k/s consumed. AudioContext also 48 kHz vs core 44.1 kHz. | AudioContext 48 kHz vs SDL's actual 44.1 kHz; 88.2 k/s produced vs 96 k/s consumed (8.16 % underrun). |
| Buffer behaviour | No ring buffer; tiny per-frame buffers with a starvation resync ~3x/s. | 64,000-sample ring with no read-pointer recovery; a single wrap discards up to 0.7 s. |
| Fix | Live `Module._gdox_fps()` for the step + 44100 for both AudioContext and `createBuffer()`. | 44100 AudioContext + delay server (TARGET=16384, DEADBAND=3000) + fractional read position with linear interpolation; hard resync only above 60000. |
| Verified | Resyncs 61 -> 1, production 37.9 -> 44.1 k/s. | Occupancy 15k-24k, resyncs/jumps 0 over 150 s. |

Both projects independently hit the same first-order rule: **the AudioContext
sample rate must equal the rate the emulator actually produces**. Geardox's
second-order bug was a stale FPS snapshot; DosWasmX's was an unbounded ring
buffer.

### 10.3 Why Geardox cannot reproduce the DosWasmX "skip"

1. `AudioBufferSourceNode.start(t)` hands samples to the browser with an
   absolute start time. Once queued, playback no longer depends on the next rAF
   or on main-thread load. A slow frame costs latency headroom, not audio data.
2. There is no long-lived `read`/`write` pair that can be lapped, so there is no
   state where "one lost callback" becomes "0.7 s discarded later".
3. MT-32 render cost was measured at 0.10-0.50 ms/frame (§4.2), so even on a
   slow PC the synth is not what starves the audio clock.

DosWasmX uses ScriptProcessor on both sides, so its audio quality is coupled to
main-thread scheduling. That is why it degrades on slow machines while Geardox
does not.

### 10.4 Portable checklist (apply when improving DosWasmX)

1. **Match rates at runtime, not at page load.** Read the value the
   core/SDL actually obtained (`Module._gdox_fps()` in Geardox,
   `obtained.freq` in SDL) every frame or on every device change. A hardcoded
   `48000` is wrong for both projects here.
2. **Measure before touching the synth.** Expose production rate, consumption
   rate, resync count and occupancy/headroom counters. Geardox's MT-32 was
   blamed for 0.13 ms/frame of work; the real fault was a 14 % sample deficit.
3. **Prefer push scheduling (`AudioBufferSourceNode`) over pull callbacks
   (`ScriptProcessor`) when the front end can be changed.** If pull callbacks
   must stay, every missed callback has to be recoverable — never let the read
   pointer fall behind permanently.
4. **If a ring buffer is unavoidable**: target a short occupancy (~180 ms),
   use a deadband so normal jitter does not change output, and correct drift
   with a fractional read position + linear interpolation (inaudible) instead
   of dropping samples (audible jump). Reserve a hard resync for a real
   overflow.
5. **Never snapshot FPS/sampleRate once at load.** The VGA mode switch moved
   Geardox from 60 to 70.09 fps after initialization.
6. **Beware Chrome throttling when measuring.** A backgrounded window throttles
   rAF to 1 fps and the AudioContext clock to ~0.69x, which produces completely
   false conclusions. Use a visible window with
   `--disable-background-timer-throttling
   --disable-backgrounding-occluded-windows --disable-renderer-backgrounding
   --disable-features=CalculateNativeWinOcclusion`. A healthy baseline is
   `rafP50 ≈ 15 ms` and `audioClockRatio ≈ 1.0`.

### 10.5 Where the DosWasmX side already stands

`C:/dev/DosWasmX/AGENTS.md` already documents its own fixes in detail: the
48000-vs-44100 rate mismatch, the 64,000-iteration no-op loop in
`AudioProcessRecurring()`, the producer-lap-reader skip, and the
TARGET/DEADBAND/fractional-read solution with A/B measurements. Its remaining
open item is the *slow-PC* case. The transferable ideas from Geardox are §10.4
items 3 and 5: confirm the emulator's production rate is still sampled live,
and check whether any long queue can still accumulate drift on a slow machine.

---

## 11. MT-32 game catalog and online import (ported from DosWasmX)

DosWasmX has a 512-game MT-32 catalog with search / filters / sorting and an
"online source import" that streams a DOS game ZIP from an external library
(`chinese-dos-games-web`, 137 games with CORS enabled). This was ported to the
Geardox wasm page, in English only, as a standalone test-bench feature.

### 11.1 New files

| Path | Purpose |
| --- | --- |
| `platforms/emscripten/catalog/mt32-games.js` | 512 games from the VOGONS MT-32 list (copied verbatim) |
| `platforms/emscripten/catalog/mt32-sources.js` | 137 online ZIP sources: URL, size, `exe`, SHA (copied verbatim) |
| `platforms/emscripten/catalog/mt32-descs.js` | Wikipedia descriptions (copied verbatim) |
| `platforms/emscripten/catalog/mt32-hints.js` | 23 curated compatibility hints (copied verbatim) |
| `platforms/emscripten/catalog/geardox-catalog.js` | English-only catalog UI logic, adapted from DosWasmX's `mt32-catalog.js` |
| `platforms/emscripten/catalog/3dfx-games.js` | 37 DOS Glide/3dfx games + 6 Windows-only references, with API type, notes and suggested Glide exe |
| `platforms/emscripten/catalog/3dfx-catalog.js` | 3dfx catalog UI logic (separate overlay, same card styling) |

`build.sh` copies the whole `catalog/` folder into `dist/catalog/` so both
`serve.py` and the GitHub Pages artifact pick it up.

### 11.2 UI and behaviour

- A **MT-32 Game Catalog** button in the Game content panel opens a full-page
  overlay: search, category filters (Featured / Native / GM / New / Old /
  CM-Series / Intelligent), five sort orders, 60-card pagination and a source
  footer.
- Each card has up to three actions: **Local import** (shows the selected game
  banner then opens the native file picker), **Online import** (only for the
  137 games with a source), and **Info** (MobyGames search).
- English-only: the upstream data contains Chinese text in a few `en`
  description fields and in most `tip` fields. `geardox-catalog.js` has a
  `CJK` test and drops those fields instead of falling back to Chinese; the
  featured tips are authored in English in `TIPS_EN`. Verified with a headless
  DOM scan: no CJK characters in the rendered catalog.
- Undated games sort last in both year directions, matching DosWasmX's fix.

### 11.3 Why the import path is different from DosWasmX

DosWasmX writes the downloaded ZIP into its FS, then builds a DOS `startupScript`
(`exe [args]`) so DOSBox-X auto-runs the program. Geardox's core has a different,
more useful convention: `GameDisk::Find()` treats a `.exe` / `.com` / `.bat`
path as a game, builds a DOS hard disk from the containing folder, sets the
program, and powers on. So the port does:

```
fetch(src.url)
  -> writeFile('/games/<id>.zip', bytes)
  -> Module.ccall('gdox_unzip', [zipPath, '/games/<id>'])
  -> locate src.exe inside the folder (case-insensitive fallback to any
     executable at the root, for archives whose names differ in case)
  -> startContent('/games/<id>/<exe>')
```

The **unzip runs inside wasm**, via a new `gdox_unzip(zip_path, folder)` export
in `host_wasm.cpp` that uses the core's existing `MediaZip` (miniz). This avoids
adding a JS ZIP library and keeps the GitHub Pages deployment dependency-free.
`MediaZip::ExtractAll()` already filters unsafe entry names; the export returns
the number of files written (or -1 on failure).

### 11.4 Verified end-to-end

Headless Chrome, smallest source (`populous`, 176 KB, `exe=pop.bat`):

- 512 games / 137 sources loaded; 60 cards on the first page; search
  `monkey island` narrows to 1 card; overlay opens and closes; zero
  `pageerror` / console errors.
- Download → 25 files unpacked into `/games/populous` → ZIP removed →
  `POP.BAT` found by the case-insensitive fallback → core reports
  `Hard disk from folder /games/populous`, `Game populous on FreeDOS 1.4`,
  `Machine: 386SX-20 ... game: populous`, `running=true`.

Note: the ZIP source library is external and the games are **not** redistributed
by Geardox. The catalog cards make that explicit in the overlay.

### 11.5 Full machine options, gamedb descriptors and EMS

The first port only exposed 7 core options. It now exposes all machine settings
that matter, in three collapsible groups (System / Drives / Sound):

- **System**: model (12), CPU clock (auto + 15), main RAM (1–128 MB), FPU,
  video card (CGA/EGA/VGA/Cirrus ISA/VL-Bus/PCI), 3dfx Voodoo, Turbo (On/Off),
  drive timing.
- **Drives**: floppy A/B (auto, 360k…2880k), CD-ROM IDE position (none/PM/PS/SM/SS),
  CD-ROM speed (1x/2x/4x/8x). A CD-ROM position closes that IDE slot to hard disks.
- **Sound**: card, IRQ (5/7), DMA (1/3), MPU-401, Gravis UltraSound, mouse type,
  MIDI output, mouse sensitivity, plus the MT-32 controls.

All values were taken verbatim from `libretro_core_options.h`. `applyOptions()`
sends 22 options through `gdox_set_option()`. Verified in headless Chrome that
every select exists and a distinctive value for each (`cpu_clock=33`,
`main_ram=16`, `voodoo=enabled`, `cdrom_speed=8x`) reaches the core log.

**Hardware options need a power-on.** The 16 selects in `HARDWARE_OPTS`
(model, CPU clock, RAM, FPU, video card, Voodoo, both floppies, CD-ROM position
and speed, sound card, IRQ, DMA, MPU, GUS, MIDI engine, MT-32 model) only reach
the emulated board when it powers on. Each one has a `change` listener that
calls `applyOptions()` and, if a game is running, shows the `#hw-note` banner
and highlights **Reset**. Turbo, drive timing, mouse sensitivity and the
joystick are excluded because they take effect immediately. Without this the
selects silently did nothing until the page was reloaded — see §2.3 for the core
half of the fix.

The 3dfx Voodoo is the real core implementation (`video/voodoo*.cpp` listed in
`platforms/libretro/Makefile.common`), not a stub. It is gated on a PCI-capable
(Pentium) model. Games that load `GLIDE2X.OVL` additionally need the 3dfx DOS
driver. Like the MT-32 ROMs, `serve.py` bootstraps a known-compatible **Glide
2.42** driver from a pinned `dosbox-staging` commit (with license and readme)
into `dist/3dfx/` at build time. The page lists it in a server-provided box:
pressing **Use** writes `/geardox/3dfx/GLIDE2X.OVL`, the exact path the core
scans (`<system>/geardox/3dfx`, system dir `/`), and persists it in IDBFS. The
manual upload field and drag-drop of `GLIDE2X.OVL` / `GLIDE2X.OV_` remain as
fallback when there is no manifest. Without a driver, a Glide game only reports
that the driver is missing.

**EMS / game database.** Geardox's gamedb is *built in*: `platforms/shared/gamedb/`
has `gamedb.ini` (filename + size + CRC32 per release) and one `.gdox` per game;
`build.sh` compiles them into `src/media/game_db.h`, linked into the core. The
core normally looks a game up by CRC. Catalog ZIPs come from a different source,
so their CRCs don't match and no descriptor is applied — which is why A-10 Tank
Killer asked for 2700 KB EMS even though the core has an `a_10_tank_killer.gdox`.

Two additions:

1. `gdox_db_descriptor(id)` in `host_wasm.cpp` returns the built-in descriptor
   text for a gamedb id (`GameDatabase::FindEntry` + `GetDescriptor`). Unknown
   ids return an empty string.
2. `writeGameDescriptor()` in `shell.html` builds a `.gdox` for an imported game:
   it prefers the built-in descriptor, rewrites `folder` to `C:\` and `exe` to
   the file actually found (catalog ZIPs unpack flat, unlike the original
   `C:\A10` layout), and appends `[dos] memory = ems / ems_kb = N` when the user
   picks an EMS size. An **Expanded memory** select (Auto, 512 KB … 8 MB, with
   a 2700 KB A-10 preset) drives this. Remote import now loads the `.gdox`
   instead of the raw exe path, so EMS/MIDI settings take effect.

Note: the built-in A-10 descriptor itself has no `ems_kb`, so the EMS select is
what supplies it. `GameDisk` only raises RAM automatically when a descriptor
names `ems_kb`; with no descriptor the core generates one containing just
`[game]` + `[run]` — that was the actual reason EMS was missing.

### 11.6 Screen zoom

Added a zoom bar under the canvas: **− / +** (10% steps, 0.1x–4x), **1x**, **2x**
and **Fit**. Fit clears the inline size and uses the CSS limits; fixed
multipliers set explicit pixel dimensions and disable the max-width/height cap.
`#screen-wrap` uses `overflow:auto` so enlarged frames stay reachable.
`applyZoom()` is re-run when the video mode changes, so a chosen multiplier
survives a resolution switch. Verified: Fit → 2x (1280 px) → 2.1x (1344 px) →
2x → Fit, with no console errors.

**Fit means fill the stage**: it computes the scale from the live video size
and the stage's available area (minus the zoom bar and stats), keeping the
aspect ratio, and re-runs on `resize`. Verified: stage 1020×950 → canvas
988×548. Fixed multipliers set explicit pixels and remove the CSS caps;
`#screen-wrap` has `overflow:auto` so enlarged frames stay reachable.

### 11.7 EMS: making sure the driver is really loaded

Two gaps were found after the first EMS pass:

1. **Local upload and drag-and-drop bypassed the descriptor path** — they
   called `startContent(path)` directly, so the EMS select did nothing for
   manually supplied games. Added `localDescriptor(folder, label, exe)`:
   when an EMS size is selected (and an executable is known), it writes a
   `.gdox` and loads that instead. Applied to both the file picker and the
   drop handler. Verified: uploading an `A10.COM` folder with 2700 KB selected
   produces a descriptor and the core loads `Game A10 on FreeDOS 1.4`.
2. Needing proof the driver is actually installed, added
   `gdox_debug_descriptor(path)` to `host_wasm.cpp`. It runs the core's own
   `GameDescriptor::Load()` and reports `name / ems_kb / memory`. Verified on
   the generated descriptor: `name=A10 ems_kb=2700 memory=3`, where 3 is
   `GDOX_GAME_MEMORY_EMS`. In `GameDisk::GetStartupFile()` that enum selects
   the branch that writes `DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS` (or EMM386
   for MS-DOS) into the game disk's CONFIG.SYS — so the EMS driver is loaded,
   not just requested on paper. `ems_kb` is also fed to `GameDescriptor::GetEMSRAM()`
   by `GetGameSettings()`, which raises machine RAM when 8 MB would not fit
   the requested EMS.

JEMMEX is compiled into the core from
`platforms/shared/dependencies/freedos/packages/jemm.zip`; no external DOS
files are needed.

### 11.8 1830: Railroads & Robber Barons — shipped CONFIG.SYS wins over EMS

The game that actually needed 2700 KB EMS was **1830: Railroads & Robber
Barons**, not A-10 (the UI presets now say 1830). It has a catalog source
(`1830.exe`, 4.1 MB) but no entry in the core's built-in gamedb.

First attempt — descriptor with `[dos] memory=ems / ems_kb=2700` — still
failed. Root cause: the ZIP ships its own `CONFIG.SYS`:

```
FILES=30
BUFFERS=40
DOS=HIGH,UMB
DEVICE=C:\DOS\HIMEM.SYS
DEVICEHIGH=C:\DOS\EMM386.EXE 3000 RAM
```

That's an **MS-DOS 6** setup. Geardox boots FreeDOS, where `C:\DOS\EMM386.EXE`
does not exist. `GameDisk::GetStartupFile()` uses a shipped CONFIG.SYS verbatim
when there is no `BASE\` backup of the generated one, so the descriptor's
JEMMEX line was discarded and no EMS driver was loaded.

**Final fix:** `normalizeShippedConfig(folder, memory)` (formerly
`injectEMSConfig`) **rewrites the shipped `CONFIG.SYS` in place on every
catalog import, including Auto** (backup → `CONFIG.SYS.orig`):
every `DEVICE(HIGH)=...HIMEM.SYS/EMM386.EXE` line is commented out and
`DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS` is appended (plus `DOS=HIGH,UMB` if
missing). Renaming the file away was tried first but is not sufficient — the
game re-reads `C:\CONFIG.SYS` at runtime, so the shipped copy itself must carry
the working driver. End-to-end verification on 1830:

- injected CONFIG.SYS on disk:
  ```
  DOS=HIGH,UMB
  REM DEVICE=C:\DOS\HIMEM.SYS ...
  REM DEVICEHIGH=C:\DOS\EMM386.EXE 3000 RAM ...
  DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS
  ```
- descriptor: `ems_kb=2700 memory=3` (`GDOX_GAME_MEMORY_EMS`)
- 41 files unpacked, `Game 1830: Railroads & Robber Barons on FreeDOS 1.4`,
  no console errors.

#### The "no EMS driver in CONFIG.SYS" follow-up, and the double-JEMMEX trap

The first fix also appended an explicit `[config_sys]` line
(`DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS`). Direct inspection from inside the
guest (boot a tiny descriptor that runs `type C:\CONFIG.SYS` then `mem`) showed
that this produced the JEMMEX line **twice**:

```
DOS=HIGH,UMB
DOSDATA=UMB
DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS
DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS   <-- duplicate
SHELL=C:\FREEDOS\BIN\COMMAND.COM ...
```

and FreeDOS printed `An EMM is already installed` at boot — which is what
looked like "the driver is not being loaded". Root cause:
`GameDisk::GetConfigSys()` in `src/drive/game_disk.cpp` already emits
`DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS` for `GDOX_GAME_MEMORY_EMS`; the host
must not add it again. **Final fix:** `writeGameDescriptor()` sets only
`[dos] memory=ems / ems_kb=N`, no `[config_sys]`.

Verified after the fix, from inside the guest:

```
DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS     <-- exactly one
Total Expanded (EMS)  7,264K
Free Expanded  (EMS)  6,880K
```

So 1830's 2700 KB requirement is satisfied with room to spare, and the guest
CONFIG.SYS is generated correctly. `ems_kb` still flows to
`GameDescriptor::GetEMSRAM()` via `GetGameSettings()` to raise machine RAM where
8 MB would not fit the request.

Final guest verification with the real 1830 files, after in-place injection:

```
DOS=HIGH,UMB
DOSDATA=UMB
DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOVDS     <-- exactly one, no EMM386/HIMEM
SHELL=C:\FREEDOS\BIN\COMMAND.COM ...
```

`GameDisk::merge_lines()` merges the shipped JEMMEX line with the one the core
generates from `memory=ems` into a single line — no duplicate, so no
`An EMM is already installed`. `mem` reports **7,264K total / 6,880K free EMS**.
`ems_kb` still flows to `GameDescriptor::GetEMSRAM()` via `GetGameSettings()` to
raise machine RAM where 8 MB would not fit the request.

General lesson: catalog ZIPs are ports of original MS-DOS releases, so their
CONFIG.SYS/AUTOEXEC.BAT are used verbatim by `GetStartupFile()` and override the
descriptor's DOS setup. To add EMS to such a game you must **edit the shipped
CONFIG.SYS itself** (comment out MS-DOS HIMEM/EMM386, add JEMMEX) — renaming it
away is not enough because the game re-reads it. Do not also add `[config_sys]`
to the descriptor; the core already emits the driver line from `memory=ems`.

### 11.9 Auto memory: catalog ids vs gamedb ids, and known presets

1830 still failed after the in-place CONFIG.SYS fix whenever the EMS select was
left at **Auto**, and **Betrayal at Krondor** also reported insufficient memory.
Two independent causes:

1. `dbDescriptor(id)` looked up the catalog id verbatim. Catalog ids are
   hyphenated (`betrayal-at-krondor`) but gamedb ids use underscores
   (`betrayal_at_krondor`). `GameDatabase::FindEntry()` is an exact `strcmp`, so
   it returned -1 and the host wrote a bare `[game]+[run]` descriptor. Krondor's
   built-in `ems_kb = 1024` was silently lost. The ZIP has no CONFIG.SYS, so
   there was nothing to override — the guest simply booted without EMS.
2. `injectEMSConfig()` returned early when the EMS select was 0, so 1830's MS-DOS
   `HIMEM.SYS`/`EMM386.EXE` lines survived in Auto mode.

Fix in `platforms/emscripten/shell.html`:

- `gamedbId()` normalises `-` to `_`; `dbDescriptor()` tries the original and
  normalised ids. Krondor now gets the real gamedb descriptor.
- `CATALOG_MEMORY` holds presets for games absent from gamedb:
  `1830-railroads-robber-barons` → 2700 KB EMS, `betrayal-at-krondor` →
  1024 KB EMS.
- `resolveMemory()` picks user selection > descriptor `ems_kb`/`memory` > catalog
  preset > auto, so Auto is no longer a no-op.
- `normalizeShippedConfig()` runs for **every** catalog/local import: it comments
  out MS-DOS HIMEM/EMM386, removes any previously injected FreeDOS driver (so
  re-imports stay idempotent), and adds JEMMEX (EMS), JEMMEX NOEMS (UMB) or
  HIMEMX (XMS/auto) as appropriate.
- `writeGameDescriptor()` uses `setDosValue()`/`removeDosValue()` to write one
  authoritative `[dos] memory` / `ems_kb`, avoiding duplicate keys when a gamedb
  descriptor already had them. No `[config_sys]` line is added — the core still
  emits the actual driver from `memory=ems`.

Verified with the real catalog ZIPs: 1830's CONFIG.SYS becomes one JEMMEX line;
Krondor's descriptor contains `[dos] memory = ems / ems_kb = 1024` and the core
generates JEMMEX even though its ZIP has no CONFIG.SYS.

**Upper memory.** The built-in `DosDisk::GetConfigSys()` already had UMBs, but
game disks generated by `GameDisk::GetConfigSys()` used `HIMEMX.EXE` with only
`DOS=HIGH` in the default XMS branch. `mem` therefore reported no upper memory
and `LH` / `DEVICEHIGH` had nowhere to load. XMS and UMB now share
`DOS=HIGH,UMB`, `DOSDATA=UMB`, `DEVICE=C:\FREEDOS\BIN\JEMMEX.EXE NOEMS NOVDS`:
per `DOC/JEMM/Readme.txt`, `NOEMS` still provides XMS and UMBs (it only hides
the EMM device name, removes the page frame and caps the EMS pool at 8 MB).
Only explicit EMS uses `NOVDS` with the page frame. The web host's shipped-CONFIG
normaliser uses the same driver, so HIMEMX and JEMMEX never both load after the
merge.

---

Known limitations to disclose in the PR:

- Emscripten build is interpreter-only (upstream disables dynarec when
  `__EMSCRIPTEN__` is defined).
- The bootstrap downloads MT-32 ROMs from archive.org and the Glide 2.42 DOS
  driver from a pinned dosbox-staging commit at build time; upstream may prefer
  to leave ROM/driver acquisition entirely to the user for licensing reasons.
- `gdox_debug_*` exports are diagnostic helpers; upstream may want them behind
  a build flag.

### 11.10 3dfx / Glide catalog

A second catalog overlay, opened from **3dfx / Glide Game Catalog**, lists 37
DOS games with Glide or 3dfx support plus 6 Windows-only reference entries kept
in a separate filter. It is deliberately metadata-only: no game images, no full
game archives and no 3dfx drivers are hosted.

- `3dfx-games.js` records `api` (`glide` = ships a Glide renderer, `patch` =
  needs a 3dfx build or the official patch), `v2: 1` for titles with explicit
  Voodoo2 support or a dedicated Voodoo2 patch, `v2ready: 1` for Glide 2.x demos
  that ship no Voodoo1-only `GLIDE2X.OVL` and therefore run with whichever
  driver the core injects, `ref: 1` for Windows-only entries, an optional
  suggested Glide executable, a note and a tip. `3dfx-catalog.js` derives a
  single availability badge (**Online demo** / **Bring your own files** /
  **Windows-only reference**) plus an optional **Voodoo2** / **V2 driver test**
  badge, and renders each card as Requirement → Version → Executable → How to
  run. Filters are **All DOS titles**, **Online demos**, **Native DOS Glide**,
  **Needs 3dfx patch**, **Voodoo2 / V2 ready** and **Windows-only reference**;
  the default sort puts the four online demos first. This reorganisation
  replaced the earlier mix of `Glide` / `3dfx patch` / `Featured` badges and
  reference-only entries inside the main list.
- Famous Voodoo2-era titles such as Quake II, Unreal, Forsaken, Heretic II,
  Half-Life, GTA2 and Tomb Raider II/III were Windows 9x releases and are
  excluded; the six Windows-only 3dfx entries already in the data (GLQuake and
  its two mission packs, Hexen II and its expansion, Turok) are flagged `ref`
  and hidden from the main list. Voodoo2-added DOS entries include **The Elder
  Scrolls Adventures: Redguard** (Glide `RGFX.EXE`), **Archimedean Dynasty**,
  **Screamer Rally**, **Grand Theft Auto (3dfx build)** and **Incoming** (1998
  Rage Software DOS release; a 1998 OEM/bundle edition was explicitly optimised
  for Voodoo2 and Riva 128, metadata-only with no online import); existing
  Carmageddon, Descent II and Blood entries are flagged `v2` based on soggi's
  patch index.
- Selecting a card calls `window.GearCatalog.voodooProfile()` before opening the
  file picker, and **that function never changes a machine setting**. It only
  logs warnings when the Voodoo is off, the model is not a Pentium, or no Glide
  driver is installed. Enabling the card is an explicit act: the
  **Apply 3dfx profile** button in the catalog header calls
  `window.GearCatalog.applyVoodooProfile()`, which sets `model = pentium_133`
  (the emulated Voodoo 1 needs a Pentium and PCI), `voodoo = enabled`,
  `video = gd5446` when the card was auto/VGA, and at least 16 MB RAM, then calls
  `applyOptions()`. The profile is global, so switching back to an MT-32 game
  means lowering the model again if that game wants a 486.
- This split exists because an earlier version had `voodooProfile()` set
  `voodoo = enabled` on every card click. Browsing the catalog therefore
  re-enabled the card behind the user's back, and a Glide game kept drawing the
  3dfx boot logo even though the driver was never installed. Machine settings
  are user state; a catalog entry must not write them.
- The 3dfx driver itself is likewise never installed automatically.
  `autoProvision()` only handles the MT-32 ROMs; `GLIDE2X.OVL` in
  `/geardox/3dfx` and `/geardox/3dfx_voodoo2` appears only
  after an explicit **Use** press in the driver panel.
- Upstream Voodoo2 support is exposed as `voodoo2` in the `3dfx Voodoo` select.
  Voodoo2 reads its driver ZIP / `GLIDE2X.OVL` from `/geardox/3dfx_voodoo2`
  via a separate upload box and drag-drop routing, and `serve.py` bootstraps
  the Glide 2.56 driver to the same folder (see §6). Voodoo2 is heavier still
  in wasm. `voodooProfile()` checks `opt-voodoo === "disabled"`
  and `haveGlideDriver()` checks the folder matching the selected card, so
  selecting `voodoo2` does not produce a false "no driver" warning when
  `/geardox/3dfx` has a Voodoo 1 overlay.
- The same UI sync added the newer upstream hardware choices: Pentium MMX / II
  models, Hercules video, Sound Blaster AWE32, and `awe32.raw` upload routing
  to `/geardox/awe32`.
- Cards never promise that a given copy will run in Glide mode; the note field
  is where "needs the 3dfx patch" lives.
- Four freely redistributable demos have online sources: **Asteroids 3DFX**
  (public domain, Glide-only), the **official Tomb Raider 3Dfx demo**, the
  **Battle Arena Toshinden Demo (3Dfx)** (`image.dosgamesarchive.com/games/tsddem3d.zip`,
  4.6 MB, `TSD.EXE` with `args: "-fx"` written into `[run]` of the generated
  `.gdox` descriptor), and the **Grand Theft Auto 3dfx demo**
  (`image.dosgamesarchive.com/games/gta3dfx.zip`, 9.5 MB,
  `GTA3DFX/GTADOS/DEMOFX.EXE`, ships Glide 2.3 `GLIDE2X.OVL`). Neither
  archive.org nor dosgamesarchive sends `Access-Control-Allow-Origin`, so
  `remoteImport` wraps a source in `https://proxy.corsfix.com/?<url>` when
  `src.proxy` is `"corsfix"`. The free proxy tier echoes the caller origin and
  is rate limited (60 per window), which is enough for demos. Asteroids 3DFX is
  the quickest smoke test: it is Glide-only, 1.4 MB, and runs `GAME.EXE` straight
  from the archive root.
- **Voodoo2 / Glide 2.56 driver test**: `GameDisk::Create()` calls
  `image->LeaveOutMatching(k_dos_glide_overlay, IsUnusableOnVoodoo2)` and then
  injects `m_glide_paths[GDOX_VOODOO_2]` (`/geardox/3dfx_voodoo2/GLIDE2X.OVL`,
  Glide 2.56). Asteroids 3DFX, the Tomb Raider 3Dfx demo and the Toshinden 3dfx
  demo ship **no** `GLIDE2X.OVL` at all, so selecting `voodoo2` + **Use** on the
  Glide 2.56 driver is enough to exercise the full Voodoo2 import path with a
  one-click online import. GTA's bundled Glide 2.3 overlay is Voodoo1-only
  (`SST96_`, no `Voodoo2 InitCode`) and is the exception that needs Voodoo
  Graphics.
- **GTA 3dfx demo verified on Voodoo Graphics** (with the bundled Glide 2.42
  driver): `DEMOFX.EXE` loads `C:\GLIDE2X.OVL`, enumerates the Voodoo1 card and
  reaches gameplay ("Southwest Park", 512×384, ~22 fps / Core 44.10 ms /
  Blit 0.39 ms — again confirming the interpreter, not video out, is the
  bottleneck). With Voodoo2 + Glide 2.56 the DLL loads but the game's
  "What 3DFX Card?" menu is empty: this 1997 Glide 2.3 build only recognises
  Voodoo1, so the catalog tip and note explicitly specify Voodoo Graphics.
- These DOS/4GW demos need extended memory. Auto memory left no XMS driver
  loaded, so
  `TOMB.EXE` aborted with "could not allocate enough memory". A source can pin
  the DOS memory mode, so both demos ship `memory: "ems"` with
  `ems_kb: 8192`: that makes the core emit `DOS=HIGH,UMB`, `DOSDATA=UMB` and a
  `JEMMEX.EXE NOVDS <frame>` line, which gives the extender XMS *and* EMS.
  Pinning `memory: "xms"` alone (`JEMMEX.EXE NOEMS NOVDS`) was not enough for
  `TOMB.EXE` on a 64 MB Pentium, so EMS is the safer default for these demos.

---

## 12. Follow-up hardening pass

A review of the squashed tree found and fixed several real issues that were
not visible in the happy-path tests:

- **Mouse right/middle swap** — see §5.1. DOM button order differs from the
  libretro bitmask the host reads; `MOUSE_BUTTON_BIT = [1, 4, 2]` translates it.
- **AudioContext sample-rate mismatch across content** — `ensureAudio()`
  created the context once. A second game reporting a different core rate
  (e.g. 44100 → 48000) then had its buffers resampled by the browser, which is
  the exact stutter the §4 fix removed. `ensureAudio()` now closes and rebuilds
  the context whenever `state.sampleRate` changes.
- **Audio tail after Stop** — `stopContent()` now clears the core audio queue
  and closes the AudioContext, so already-scheduled WebAudio sources (up to
  ~0.4 s) do not keep playing after the game stops.
- **Online import froze on big ZIPs** — `catalogRemoteImport()` switched from
  a single `arrayBuffer()` to a `ReadableStream` reader that reports MB
  progress in the UI while downloading. A `#status-overlay` on the emulator
  screen now shows `Downloading <title>` with MB / percentage, then
  `Unpacking` / `Preparing`, and an error banner on failure; it clears on
  successful load or Stop. The sidebar `#picked` message alone was too small
  and easy to miss while the canvas sat on a frozen frame.
- **Subdirectory executables** — when `src.dir` is set, the descriptor exe must
  keep the relative directory (`SUB\GAME.EXE`), not just the basename, because
  the descriptor folder is `C:\`. The fallback path also now updates `exe`
  before deriving the descriptor, so a missing declared exe no longer yields a
  descriptor pointing at the wrong file.
- **Download integrity** — `serve.py` now pins SHA256 for both MT-32 ROMs and
  `glide2x.ovl`. A changed/corrupt upstream file is withheld from the manifests
  (page falls back to manual upload) instead of being installed into the core.
  Hashes are constants in `EXPECTED_SHA256`; update them only with a deliberate
  version/URL change.

Verified: `py_compile` and inline-script `node --check` pass; `bootstrap_roms()`
succeeds with SHA256 verification enabled; 19 Node-vm assertions cover the
button mapping, context rebuild, stop cleanup and exe fallback; headless Chrome
confirms the minified shipped page reports `right=1 middle=0` for a DOM right
click and that all five shell changes are present after Emscripten inlining.

## 13. The WebAssembly 3dfx performance ceiling

Measured in a real browser with the **Core** and **Blit** rolling-average
readouts in the stats bar (`gdox_run()` timing vs. the JS canvas conversion):

| Scene | Core | Blit | Resolution |
| --- | --- | --- | --- |
| FreeDOS prompt | 0.8–2.3 ms | 0.5–1.5 ms | 720×400 |
| Asteroids 3DFX, Voodoo On | 53–55 ms | 0.5–0.6 ms | 640×480 |
| Tomb Raider 3Dfx demo, Voodoo Off | ~50 ms | — | — |
| Tomb Raider 3Dfx demo, Voodoo On | ~82 ms | — | — |

`cb_video()` in the host only stores the framebuffer pointer; there is no copy
inside `retro_run()`. The JS `blit()` does a per-pixel BGR→RGB conversion and
`putImageData()`, but it costs well under 1 ms. So **video output is not the
bottleneck**: FreeDOS renders 720×400 in about 1 ms of core time. The 50–80 ms
is guest i386 execution plus the software Voodoo rasterizer (~32 ms of it),
interpreted instruction by instruction.

The cause is `GDOX_DISABLE_DYNAREC` in `src/i386/dynarec_platform.h`: Emscripten
has no executable memory, so upstream disables the dynarec for
`platform=emscripten`. 3dfx games are x86 binaries and need a JIT to run fast,
which standard WebAssembly cannot provide.

Dead ends already tried and reverted (do not redo):

- `-msimd128` on the core and link flags. Disassembling the final 3.7 MB wasm
  showed only ~128 `v128` instructions out of 1.75 M lines of WAT, all from
  libc memcpy; no hot loop was vectorized.
- Extra `wasm-opt` passes: `em++ -O3` already runs Binaryen during the link.
- WebGPU: it can only touch the rasterizer, not the interpreted guest CPU, and
  even a free Voodoo would still leave ~50 ms/frame.

Practical positioning: MT-32 and 2D titles run full speed in the browser;
Glide titles run at roughly **12–20 fps** and demonstrate that the Voodoo +
Glide driver path works. The driver picker and the 3dfx catalog both carry a
visible "wasm limitation" warning. Use `platforms/windows/Makefile.mingw` for a
native build with `GDOX_DYNAREC_WINDOWS` to actually play 3dfx games.

The Core/Blit stats readouts are kept so the numbers can be reproduced after
any future core or build change.
