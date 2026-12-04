# Amp Playground

A pedalboard for people who like to program: write effects in a small
Python-style language, chain them, and play through them live.

```python
speed = knob(0.5, 15, default=5, unit="Hz")
depth = knob(0, 1, default=0.6)

def process(x):
    wave = 0.5 + 0.5 * sine(speed)
    return x * (1 - depth * wave)
```

Save that as `pedals/tremolo.pedal` and it is in the pedal library, knobs
included. Drag it onto the board and play. Change the file and save again, and you
hear the difference while playing. See
[Writing pedals](docs/writing-pedals.md) for the whole language.

Gate, drive, filter and delay are built in.

## Building

Requires CMake 3.24+, Git, and a C++23 compiler with `<print>` (Visual Studio
2022, GCC 14, Clang 18). PortAudio, raylib, Dear ImGui and
rlImGui are fetched at configure time.

```sh
cmake -B build
cmake --build build --config RelWithDebInfo
ctest --test-dir build -C RelWithDebInfo --output-on-failure
```

To use checkouts you already have instead of downloading, add
`-DFETCHCONTENT_SOURCE_DIR_PORTAUDIO=<path>` (likewise `_RAYLIB`, `_IMGUI`,
`_RLIMGUI`) to the first command.

## Running

```sh
./build/amp_playground --list
./build/amp_playground --device focusrite
```

With Focusrite's driver installed, a Scarlett is listed as "Focusrite USB ASIO"
or "Focusrite USB Audio", so `scarlett` finds nothing.

It starts muted, because a microphone passed straight to speakers howls. Press
**space** to mute and unmute.

Set the level on the interface first: strum hard and turn its gain knob until
the input meter peaks in the lighter band (-12 to -6 dB). The thin line and the
number hold the highest recent peak. After that, use the volume slider.

### The board

Drag pedals from the library at the bottom left onto the board, as many of each as
you like, or double-click one to add it at the end. The signal runs from left to
right. Drag a pedal by any part that isn't a knob to move it, and drop it on the
library or click its x to take it off.

Right-click resets a knob, Ctrl+click lets you type a value.

| pedal | what it does | setting it |
| --- | --- | --- |
| Gate | silences pickup hum between notes | note the input level while not playing, and set the threshold a few dB above it |
| Drive | distortion | `gain` is how much, `level` evens out the loudness, `tone` removes fizz |
| Filter | resonant low-pass | |
| Delay | echo | turning `time` bends the pitch, like a tape echo |

Your own pedals come from the folder `pedals` where you start the app, or the one
given with `--pedals`.

### Presets

A preset is the whole board: the pedals, their order and settings, and the volume.
Click one to load it, also while playing. "Save" updates the current one, "Save as"
makes a new one, and a right-click renames or deletes.

Loading a preset never asks whether to save first. If the board had changes that
weren't saved, a button below the list brings back the last such board. That goes
for "Clear" as well. The board is also as you left it when you start the app again.

Presets are small text files in the folder `presets`, or the one given with
`--presets`, so you can copy, share and edit them. Pedals are looked up by name: a
preset that uses `echo.pedal` sounds the way that file does now.

Use one device for both input and output if you can. Two devices run on two
clocks, which drift apart until samples are dropped or repeated. `--help` lists
the remaining options.

## Latency

The target is a round trip below about 10 ms. The figure printed at startup is
what the driver claims; to measure the real one, connect an output of the
interface to its input with a cable and run

```sh
./build/amp_playground --device focusrite --measure
```

On Windows this needs **ASIO**: install the interface maker's driver and
configure with

```sh
cmake -B build -DPA_USE_ASIO=ON
```

which makes PortAudio download Steinberg's SDK into `build/` (it has its own
license and may not be redistributed). The app then prefers ASIO for any device
that has it and uses WASAPI for the rest; `--api` overrides that.

Round trips reported by the driver for a Scarlett Solo. None has been confirmed
with `--measure` yet:

| API | buffer | reported round trip |
| --- | --- | --- |
| ASIO, 44.1 kHz | 32 | 5.8 ms |
| ASIO, 44.1 kHz | 64 (default) | 8.2 ms |
| ASIO, 44.1 kHz | 128 | 15.1 ms |
| WASAPI shared, 48 kHz | 64 | 45 ms |
| WASAPI `--exclusive`, 48 kHz | 64 | 45 ms |

Exclusive mode doesn't help because PortAudio runs two-way exclusive streams by
polling, with large host buffers. On a wireless headset it also fails to open.

## Layout

- `src/engine/` turns samples into samples. It knows nothing about devices or
  UI, so tests and offline rendering run the code a live guitar does.
- `src/audio/` is the PortAudio layer: device selection and one full-duplex
  stream.
- `src/script/` is the effect language: `parser.cpp` turns text into a tree,
  `compiler.cpp` turns that into bytecode, `script_pedal.cpp` runs it, and
  `script_folder.cpp` watches the files.
- `src/board/` is the pedal library and presets: what can be on the board, and
  saving and restoring what is.
- `src/gui/` is the window.
- `src/main.cpp` reads the options and connects the rest.
- `tests/` runs the engine, the language and presets offline, examples included.

Code on the audio thread must not allocate, lock or do I/O. At 64 frames and
48 kHz it has 1.3 ms per buffer, and being late once is an audible click.

## Roadmap

1. **Passthrough**. *Done. Feels immediate on a Scarlett Solo over ASIO; the
   exact round trip is not measured.*
2. **Pedal chain in C++**: gate, drive, filter, delay; bypass and reordering.
   *Built.*
3. **The effect language**, reloaded whenever a file is saved. *Built.*
4. **Pedal library, drag and drop, presets**. *Built.*
5. **Seeing the sound**: spectrum and waveform before and after each pedal.
   Also running a script over a WAV file, to work on it without an instrument.
6. **Amp realism**: cabinet simulation, oversampled distortion, and native code
   generation if the bytecode gets too slow.

## Why not real Python

Python's garbage collector and global lock pause at unpredictable moments, and a
pause of a millisecond is a click. This language has neither, by leaving things out:
the top of a file does all the allocating, functions are inlined and loops unrolled,
so the bytecode only jumps forwards and its worst case is known before it runs. The
heaviest script the compiler accepts takes about 10% of real time.
