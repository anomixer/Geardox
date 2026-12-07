# Munt (libmt32emu) for Geardox

Munt (https://github.com/munt/munt), the Roland MT-32 and CM-32L emulation library, release `libmt32emu_2_8_6` at commit `91d2205eb8f2591d177b257b92e2c75f830508de` (November 2026).

The library is the MT-32 and CM-32L synth at the far end of the MIDI cable. It needs the machine's own control and PCM ROMs, which are never part of Geardox: the user provides them.

## License

LGPL-2.1 or later, see `COPYING.LESSER.txt` ("Copyright (C) 2003-2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev"). The SHA-1 code in `src/sha1/` is Micael Hildenborg's, under the 3-clause BSD license, and keeps its notice in its files.

## Files

`src/` holds 28 headers and the 18 `.cpp` files Geardox builds, including `src/sha1/` (`sha1.cpp`, `sha1.h`): `Analog`, `BReverbModel`, `Display`, `File`, `LA32FloatWaveGenerator`, `LA32Ramp`, `LA32WaveGenerator`, `Part`, `Partial`, `PartialManager`, `Poly`, `ROMInfo`, `Synth`, `TVA`, `TVF`, `TVP`, `Tables` and `sha1/sha1`. `Display`, `sha1`, `File` and `LA32FloatWaveGenerator` have to stay because `Synth` references them.

The library depends only on the C and C++ standard headers, and uses no threads, no RTTI and no `throw`, `try` or `catch`. All 18 files build with `-std=c++11 -fno-exceptions -fno-rtti -Wall -Wextra -Wshadow` without a warning.

Left out:

- `c_interface/` and `mt32emu.pc.in`: the C API, not used.
- `FileStream`: the only user of `<fstream>`. The ROMs come from memory through `ArrayFile`.
- `SampleRateConverter` and `srchelper/`: Munt's own resampler. Its output rate is used as it comes.
- `MidiStreamParser`: it turns a byte stream into messages and Geardox already has whole messages.
- `VersionTagging`: shared libraries only.
- `test/`, `config.h.in`, the CMake files, the documentation and the other COPYING files.

## Configuration

Upstream generates `config.h` with CMake. Here `src/mt32emu_config.h` is written by hand:

- version 2.8.6;
- a static library with the C++ API only (`MT32EMU_EXPORTS_TYPE 0`) and no version tagging;
- `MT32EMU_WITH_SNPRINTF` and `MT32EMU_WITH_EXP2F`, which CMake detects from the C library;
- `MT32EMU_FASTER_MATH` at its default.

Geardox includes the library with `#include "mt32emu.h"`, from the include directory `mt32emu/src`. Geardox also has its own `config.h` in a directory that is on the include path, so the configuration is not called `config.h`. The two files that include it, `globals.h` and `mt32emu.h`, name `mt32emu_config.h` instead, which sits in `src/` next to them.

On Windows, `Display.cpp` has the same name as Geardox's `display.cpp`, and the project puts every object in one folder, so the project names this object `mt32emu_Display.obj`.

## Changes

`geardox.patch` holds every change against the files of the release:

- `TVP.cpp`, `Synth.cpp` and `Synth.h`: deterministic pitch jitter. The pitch timer of each partial adds `rand() & 3` samples of jitter to its period, imitating the jitter of a real unit. Upstream takes it from the C library's generator, which nobody seeds, so the same input gave different output on different platforms and on every run.

  Now `Synth::nextPitchJitter()` takes the value from a 32-bit xorshift generator owned by the synth (`Extensions::pitchJitterState`), and `Synth::open` seeds it with the same value (2463534242) every time. The jitter stays; only its source changes. The 16-bit renderer gives the same output on every platform and in every run, while the float renderer still depends on the platform's floating point.
- `Structures.h`: the MSVC packing declaration is used only when the compiler is not clang (`defined(_MSC_VER) && !defined(__clang__)`), so clang-cl builds.
- `globals.h` and `mt32emu.h`: `mt32emu_config.h` instead of `config.h`, as described above.
- `mt32emu.h`: the three includes of files that are left out (`FileStream.h`, `MidiStreamParser.h` and `SampleRateConverter.h`) are removed, so the umbrella header works.

## Using it

- `ROMImage::makeROMImage(&ArrayFile)` identifies a ROM by its size and SHA-1.
- `Synth::open(control, pcm, partialCount, analogMode)` copies both ROMs.
- `Synth::playMsg(message, timestamp)` and `Synth::playSysex(data, size, timestamp)` queue MIDI.
- `Synth::render(Bit16s*, frames)` produces interleaved stereo.

Timestamps count native 32 kHz samples since the synth opened (`getInternalRenderedSampleCount()`), whatever the output rate.

## Updating

Check out the new release, copy the same files into `src/` and `src/sha1/`, apply `geardox.patch` with `patch -p1` from this folder, and check the patched lines and `mt32emu_config.h` against the new `config.h.in`.
