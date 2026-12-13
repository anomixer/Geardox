# Small suggestions from a WebAssembly MT-32 PoC

These are just small suggestions, not a formal report or a merge request. I built a small WebAssembly test bench for Geardox, mostly to evaluate MT-32 playback and a "Game on Demand" flow in the browser, and wanted to share what we learned. Please take only what is useful.

- PoC branch: https://github.com/anomixer/Geardox/commit/a6d51c5
- Current downstream main: https://github.com/anomixer/Geardox
- Demo: https://anomixer.github.io/Geardox/
- Base: `ada216b` (`Import the complete UltraSound software installation`)

**Outcome.** Upstream accepted the `retro_init()` defaults fix and merged it. The FreeDOS UMB behaviour and the MT-32 timestamp arithmetic were confirmed to be intentional. User-supplied ROM/driver files are the accepted model, and the official web build stays a separate private project, so this Emscripten host remains a downstream PoC. See §6.

## 1. The main finding: MT-32 can sound laggy for host-side reasons

This was the most useful thing we found, so it comes first.

### What we heard

In the first browser build, MT-32 music stuttered, dropped notes and had an unstable tempo. It was noticeably worse than DosWasmX, which made it look like the MT-32 emulation itself was too expensive for wasm.

### What was actually happening

The synth was not the bottleneck. Measured over many frames:

| Metric | With MT-32 | Without MT-32 |
| --- | --- | --- |
| MT-32 synth render | 0.10-0.50 ms/frame | 0 |
| Full emulated frame | 1.22 ms | 1.09 ms |

So the synth cost about **0.13 ms/frame**, roughly 10% of one frame.

The real problem was the host's pacing:

- The page snapshotted the core FPS once at load time (`60`), but once the VGA mode settled the core actually ran at **70.09 Hz**.
- The page therefore produced `60 * 629 = 37,740` samples/s while the `AudioContext` consumed `44,100` samples/s — a **14% deficit**.
- The starvation guard responded by jumping the audio schedule forward about **three times per second**. That was the audible stutter.
- A second, independent problem: the `AudioContext` was created at **48 kHz** while the core produced **44.1 kHz**, so every small buffer was resampled.

### How we fixed it

Two small host-side changes:

```js
// Read the core FPS live instead of using a load-time snapshot.
const step = 1 / (Module._gdox_fps() || state.fps || 60);

// Create the context at the core's rate, and use the same rate for buffers.
state.actx = new AudioContext({ sampleRate: state.sampleRate, latencyHint: "interactive" });
const buf = state.actx.createBuffer(2, frames, state.sampleRate);
```

We also rebuild the context if a different game reports a different core sample rate, so the same problem does not come back after loading new content.

### Result

Verified over a 20-second headless Chrome run, then confirmed in a real browser:

| Metric | Before | After |
| --- | --- | --- |
| Audio schedule resyncs | 61 | 1 (startup only) |
| Sample production | 37.9 k/s | 44.1 k/s |
| Backlog events | 0 | 0 |
| Rendered rAF rate | 60 | ~70 |

MT-32 games now run smoothly; the user confirmed there is no more lag.

### Why this may be worth a note upstream

This is **not a core bug**. It is a host-pacing trap that any browser frontend can fall into if it uses a fixed frame step or a mismatched `AudioContext` rate. Since Geardox already has an Emscripten target, a short note in the docs — or a reference implementation in an optional host — could save the next person the same investigation.

## 2. Suggestion: make the browser environment zero-setup

This part is only a product suggestion, not a request.

I think a browser-based retro platform should be as simple as possible. The user should only have to bring **the game**. If it already runs in the browser, then everything else — MT-32 ROMs, 3dfx driver, EMS/UMB, machine profile — should be prepared for the user whenever possible.

In the PoC we tried that:

- The MT-32 control/PCM ROM pair is fetched at build time from a pinned source, verified with SHA256, and installed into `/geardox/mt32` on first run. No ROM binaries are committed.
- The Glide 2.42 DOS driver is handled the same way and installed into `/geardox/3dfx/GLIDE2X.OVL`, the path the core already scans.
- The catalog import writes a descriptor and the right EMS/UMB setup automatically; the user does not have to edit `CONFIG.SYS`.
- If the download is unavailable or fails verification, manual upload remains as a fallback.

The obvious caveat is licensing: MT-32 ROMs and the Glide driver cannot simply be redistributed with the project. Upstream has confirmed that proprietary binaries cannot be bundled, which is completely reasonable. The idea here is only an optional user-supplied or user-triggered path, not shipping ROMs with the repo.

The principle is the important part: **except for the game itself, the environment should be handled for the user by default.** This is not something I expect upstream to implement as-is; it is just a direction that I think fits a browser-first platform.

## 3. What we changed locally

These are the changes in the PoC. Some are good upstream candidates; some are demo-specific.

### Core changes

- **`retro_init()` defaults.** `default_machine_settings()` was only called in `retro_deinit()`. A minimal frontend that does not answer every core option therefore started with `sound_card = NONE` and `mpu = OFF`; the MPU-401 never ACKed and no MIDI reached the synth. Calling it at the start of `retro_init()` fixes this for any frontend, not just ours.
- **FreeDOS upper memory.** `GameDisk::GetConfigSys()` used `HIMEMX.EXE` with only `DOS=HIGH` in the XMS/UMB branch, so `DEVICEHIGH`/`LH` had no UMBs in our catalog imports. The PoC uses `JEMMEX.EXE NOEMS NOVDS` with `DOS=HIGH,UMB` and `DOSDATA=UMB`. Upstream clarified that `memory = xms` intentionally loads only HIMEMX to keep the CPU in real mode, and that games needing UMB should set `memory = umb` or `ems`; so this is a PoC workaround, not a core change to propose.
- **Diagnostic hook.** A small `geardox_libretro_core()` export lets the host read MIDI/synth status. This is diagnostic only and could sit behind a build flag.

### Browser host

- Minimal libretro host with a full stdio VFS and IDBFS persistence. Without the VFS, `MediaFileLibretro::ListDirectory()` can dereference a NULL interface and ROM scanning silently returns nothing.
- MT-32 model/volume/status controls, all machine options, English game catalog, local/online ZIP import, EMS/UMB descriptors, screen zoom, and Sound Blaster/Glide/Voodoo provisioning.
- US keyboard layout and modifiers, mouse button mapping, keyboard/gamepad joystick emulation, audio teardown, large-ZIP progress, subdirectory executables, and SHA256 checks for downloaded assets.

### One thing that turned out to be fine

In `src/audio/mt32_engine.cpp`, `MT32Engine::Render()` computes event timestamps with:

```cpp
timestamp = start + (position * MT32Emu::SAMPLE_RATE) / GDOX_AUDIO_SAMPLE_RATE; // 32000 / 44100
```

At first this looked suspicious because the synth is opened in `AnalogOutputMode_ACCURATE` at 48 kHz. Upstream clarified that Munt counts MIDI timestamps at its internal 32000 Hz; 48000 is only the output rate in Accurate mode, which the core resamples to 44.1 kHz afterwards. No change needed.

## 4. Other small suggestions

- Keep the Emscripten host **optional** and isolated under `platforms/emscripten`; it does not need to affect existing targets.
- Document the live-FPS and sample-rate requirements for browser hosts. This is the difference between "MT-32 is too slow for wasm" and "MT-32 is fine".
- Consider a build flag for `gdox_debug_*` exports if they are not wanted in release builds.
- If any of this is useful, it can be split into small pieces: (1) `retro_init()` defaults, (2) optional Emscripten host, (3) browser pacing fix, (4) keyboard fix. No need to take the whole test bench at once.
- The catalog/EMS workarounds (for example, rewriting a shipped MS-DOS `CONFIG.SYS` for 1830) are demo-specific and probably not upstream material.

## 5. Limitations

- The wasm build is interpreter-only; upstream disables dynarec when `__EMSCRIPTEN__` is defined.
- The bootstrap downloads third-party ROM/driver files at build time. Upstream will not bundle them — user-supplied files are the accepted model — so this **downstream fork** chose to bootstrap them in its own Pages build for a zero-setup demo. Nothing proprietary is committed to git; the binaries are fetched during CI and the upload pickers remain as overrides.
- The PoC is a test bench, not a production frontend. It does not try to reproduce the official site's UI pixel-for-pixel.

## 6. How upstream answered

1. **`retro_init()` defaults** — accepted. Sent as a one-line PR without a comment and merged upstream.
2. **FreeDOS UMB** — intentional. `memory = xms` loads only HIMEMX to keep the CPU in real mode; games that need upper memory should set `memory = umb` or `ems` in their descriptor. The PoC's `JEMMEX` rewrite stays a downstream catalog workaround.
3. **MT-32 timestamps** — no change needed. Munt counts MIDI timestamps at its internal 32000 Hz; 48000 is only the Accurate-mode output rate, resampled to 44.1 kHz by the core.
4. **Zero-setup / bundled assets** — not accepted upstream, and reasonably so. Geardox ships only free and open source components.
5. **User-supplied files** — accepted. That is the same model the desktop and libretro builds already use; upstream may add MT-32 ROM and 3dfx driver pickers to the official web build at some point.
6. **A second web frontend inside Geardox** — not wanted. The official web build lives in a separate private project, so this Emscripten host stays a downstream PoC rather than an upstream target.

Thanks for Geardox. The MT-32 emulation is excellent once the host pacing is correct.
