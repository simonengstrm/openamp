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

Gate, drive, filter, delay, a tube amp, speaker cabinets and a looper are built in. Cabinets
can also be loaded from WAV files (impulse responses).

## Getting it

Packages for Windows, Linux and macOS are on the
[releases page](https://github.com/simonengstrm/openamp/releases). Unpack one and start
`amp_playground`, or Amp Playground on a Mac. On Windows you will want to
[build it yourself](#latency) with ASIO, because without it the sound comes too late to
play well.

macOS refuses to open the app the first time, because it isn't signed by a registered
developer. Go to System Settings, Privacy & Security, and click "Open Anyway". Then allow
it to use the microphone, which is how macOS calls every audio input. If the input meter
stays silent after that, start the app again.

## Building

Requires CMake 3.24+, Git, and a C++23 compiler: Visual Studio 2022, GCC 14, or Xcode 16.
PortAudio, raylib, Dear ImGui and rlImGui are fetched at configure time. Linux also needs
a few libraries, which on Ubuntu 24.04 are

```sh
sudo apt install g++-14 cmake git libasound2-dev libgl1-mesa-dev libx11-dev \
  libxcursor-dev libxi-dev libxinerama-dev libxrandr-dev
export CXX=g++-14 CC=gcc-14
```

Then, on any system:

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

On Windows the first line is `build\amp_playground --list`. To give options to the Mac
app, type `open -a "Amp Playground" --args --device scarlett`.

With Focusrite's driver installed on Windows, a Scarlett is listed as "Focusrite USB ASIO"
or "Focusrite USB Audio", so `scarlett` finds nothing.

It starts muted, because a microphone passed straight to speakers howls. Press
**space** to mute and unmute.

Set the level on the interface first. Press **L** or click "Level", and it tells
you how far to turn the interface's gain knob: first it listens for three seconds
while you keep the strings still, then to a few seconds of your hardest strumming.
That should peak between -12 and -6 dB, the lighter band of the input meter. It
also suggests a threshold for the Gate. After that, use the volume slider: it
comes after the input, so it doesn't change how hard the guitar drives the pedals.

Too little gain makes the distorted presets sound clean and thin, and notes die
early. Too much cuts off the peaks, which sounds harsh; on a Focusrite Scarlett,
the ring around the gain knob lights up red when that happens.

### The board

Drag pedals from the library at the bottom left onto the board, as many of each as
you like, or double-click one to put it where it usually goes. The board has as many rows as the
pedals need, and the cables show the way of the signal: left to right, then on to the
next row. Drag a pedal by any part that isn't a knob to move it, also to another row,
and drop it on the library or click its x to take it off. The footswitch turns it on
and off.

Choose between **knobs** and **sliders** at the top right; the app remembers it. Drag a
knob up or down. Hold Shift to turn it more finely, double-click to type a value,
and right-click to reset it. All of that works for sliders as well.

| pedal | what it does | setting it |
| --- | --- | --- |
| Gate | silences pickup hum between notes | note the input level while not playing, and set the threshold a few dB above it |
| Drive | distortion | `gain` is how much, `level` evens out the loudness, `tone` removes fizz |
| Filter | resonant low-pass | |
| Delay | echo | turning `time` bends the pitch, like a tape echo |
| Amp | a tube amp, from clean to high gain | see below |
| Cabinet | the speaker and the microphone in front of it | see below |
| Looper | records what you play and repeats it, on four tracks | see below |

#### Which order

The signal goes from the guitar through every pedal in turn, and the order changes the
sound. The usual one, from the guitar on:

1. **Gate**, while it is the guitar alone. After an echo or reverb it would cut off their tails.
2. **Wah and filter**, before anything distorts, so that they hear how hard you pick.
3. **Distortion:** Drive, overdrive, fuzz. An overdrive right in front of the amp
   pushes it harder.
4. **Amp**, and right after it a **cabinet**. Without the cabinet an amp sounds harsh
   and fizzy, as a real one would without its speaker.
5. **Chorus, phaser, vibrato, tremolo**, where a real amp has its effects loop.
6. **Delay and echo**, after the distortion, so that the repeats stay clear.
7. **Reverb**, which hears the echoes too, as a real room would.
8. **Looper**, last, to record the sound you hear.

Point at a pedal in the library, or at an empty part of one on the board, to see what
it does and where it goes. When something about the order looks like a mistake, such
as an amp without a cabinet, a tip below the board tells you. Other orders are fine
to try: a phaser in front of the amp sounds like the seventies, and a delay before a
distorted amp makes a wall of noise that some people love.

Your own pedals come from the folder `pedals` where you start the app, or else next to
it. `--pedals` chooses another. The same goes for `presets` and `cabinets` below. The Mac
app keeps all three in `Music/Amp Playground` in your home folder.

### Tuner

Press **T** or click "Tuner" to swap the board for a tuner, and again to go back. Pick a
tuning from the menu (standard, drop, open and more, also for 7 strings, bass and
ukulele), play one string at a time, and turn until the pointer is in the green. A
string that stays there gets a check mark.

The tuner finds out which string it is by itself. When one is far off, as on the way
from standard to drop C, click the string you are tuning. "Any note" at the end of the
menu tells the nearest note of whatever you play.

It listens to the guitar before the pedals, so it doesn't matter what is on the board.
It also works while muted: press space first if you want to tune in silence.

#### Retune

To play along with a song in E♭ or D without touching the strings, use the arrows next to
"Level", or pick from the list between them. At -1 a guitar in standard tuning sounds
like one tuned to E♭, at -2 like D, and so on, a semitone at a time up to an octave
either way. It works on chords too. Right-click goes back to the pitch as played. The
setting stays when you change presets or start the app again.

It costs some delay: a note comes out up to 20 ms later a step or two down, up to 25
further down, and up to 15 when tuning up. At 0 there is none. The tuner still hears the strings as they are,
so tune the guitar as usual. Over a semitone or two it sounds most natural; further
away, chords start to warble a little.

### Amp and cabinet

An electric guitar sounds the way it does because of the speaker, which lets
through hardly anything above 5 kHz. Distortion without one is fizzy and thin. So
put a **cabinet** after the **amp**, or after the Drive or a fuzz of your own. The
presets that start with "Amp" are a place to begin, and the ones that start with
"Phaser" add a phaser and a reverb, both of them scripts.

On the amp, `gain` is how much the preamp distorts. `bass`, `mid` and `treble`
behave like the ones of a British amp: they influence each other, and none of them
is neutral in the middle. `master` pushes the power amp, which adds a softer
distortion and some sag. `level` is nothing but volume. Put a gate in front at high
gain, because the amp turns up the hum as well.

Three cabinets come with the app. They follow the typical curve of their kind, but
aren't measurements of real ones. For those, put **impulse responses** into the
folder `cabinets`, or the one given with `--cabinets`. They are short WAV files, sold
and given away by many makers, and subfolders are fine. Step through them with the
arrows on the cabinet while you play. All are made equally loud, so that you compare
the sound and not the volume. Only the first 4096 samples count, which is 85 ms at
48 kHz.

### Looper

Put it at the end of the board to record the sound as you hear it. The keys **1** to
**4** are the buttons of the four tracks, so that you can stay at the guitar:

1. Press 1 and play. Press 1 again where the loop should start over. That sets its
   length, up to a minute.
2. Press 2 and play along. You can start anywhere; it stops by itself after one round,
   or earlier if you press 2 again. The same goes for 3 and 4.
3. Press the key of a track that is playing to record on top of it, and once more to
   stop. This can't be undone, so use a free track for anything you aren't sure about.

**0** or the footswitch stops the loops, and starts them from the beginning. Each track
has a level, a mute button and a cross that clears it. "Clear all" also makes room for a
loop of another length.

The loops go on playing when you load another preset, so you can record a rhythm with
one sound and play lead over it with another. They are gone when you close the app, take
the looper off the board or clear the board.

You hear a loop a little late, and what you play over it arrives late as well. The
looper makes up for both, going by the latency that the driver reports.

### Presets

A preset is the whole board: the pedals, their order and settings. The Volume at the
top is not part of it, and stays where you put it from one preset to the next.

Click a preset to load it, also while playing. "Save" updates the current one, "Save
as" makes a new one, and a right-click renames or deletes.

Loading a preset never asks whether to save first. If the board had changes that
weren't saved, a button below the list brings back the last such board. That goes
for "Clear" as well. The board is also as you left it when you start the app again.

The list is folded up by the first word of the names, so "Rock lead" is under Rock, and so
is one of your own if you call it "Rock mine". Or type part of a name in the search box;
Enter opens the first one found.

Presets are small text files in the folder `presets`, or the one given with
`--presets`, so you can copy, share and edit them. Pedals are looked up by name: a
preset that uses `echo.pedal` sounds the way that file does now.

Some to begin with, by style:

| | |
| --- | --- |
| Rock rhythm, Rock lead | Classic rock: a British amp turned up, with a lot of middle. The rhythm one cleans up when you turn down the guitar. |
| Metal rhythm, Metal lead | An overdrive pushes the amp, which keeps the low strings tight. The gate of the rhythm one closes fast, for palm mutes. |
| Pop-punk rhythm, Pop-punk clean | Bright power chords in the manner of Green Day and blink-182, and a clean one with chorus for picked intros. |
| Blues Texas | After Stevie Ray Vaughan: an overdrive pushes a small amp, gritty but still following how hard you pick. |
| Blues clean, Blues lead | After John Mayer: round and almost clean with a bit of room, and a singing overdrive for solos. |
| Numb lead | After David Gilmour's long solos: a fuzz into a clean, loud amp for sustain, then echo and a room. Try the neck pickup. |
| Spacey clean | Like the intro of Def Leppard's Hysteria: bright and clean, with a wide chorus, echoes and a big reverb, for picked chords. |
| Slacker clean, Slacker wobble, Slacker lead | After Mac DeMarco: a clean combo through a vibrato, with no dry sound under it, so the pitch itself wobbles. The second is as seasick as a worn tape, the third has a little crunch. Best on single coils. |

How hot your pickups are and how far up the input is change how much they distort. If
one is too dirty or too clean, turn the `gain` of the amp first. If it cuts off notes
that fade, lower the `threshold` of the gate; if it hisses between notes, raise it.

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

Linux and macOS need no extra driver, but nobody has measured them yet. On Windows this needs
**ASIO**: install the interface maker's driver and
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
- `src/text/` has two small things that not every standard library can do yet.
- `src/audio/` is the PortAudio layer: device selection and one full-duplex
  stream.
- `src/script/` is the effect language: `parser.cpp` turns text into a tree,
  `compiler.cpp` turns that into bytecode, `script_pedal.cpp` runs it, and
  `script_folder.cpp` watches the files.
- `src/board/` is the pedal library and presets: what can be on the board, and
  saving and restoring what is.
- `src/cabinet/` makes the built-in cabinets and reads others from WAV files.
- `src/tuner/` finds the pitch of a string and compares it to a tuning. To add a
  tuning, add a line to `tunings.cpp`.
- `src/gui/` is the window. `board_view.cpp` arranges the pedals in rows,
  `pedal_card.cpp` draws one, `widgets.cpp` has the knobs and switches, and
  `theme.cpp` the colors and fonts.
- `src/main.cpp` reads the options and connects the rest.
- `tests/` runs the engine, the amp, the language, presets, the looper and the
  tuner offline, examples included. `window_test` opens the window as well, so it only runs when asked.
- `.github/workflows/build.yml` builds and tests all of it on Windows, Linux and macOS.
  Pushing a tag such as `v0.1.0` publishes the packages, with the part of `CHANGELOG.md`
  for that version.

Code on the audio thread must not allocate, lock or do I/O. At 64 frames and
48 kHz it has 1.3 ms per buffer, and being late once is an audible click.

## Roadmap

1. **Passthrough**. *Done. Feels immediate on a Scarlett Solo over ASIO; the
   exact round trip is not measured.*
2. **Pedal chain in C++**: gate, drive, filter, delay; bypass and reordering.
   *Built.*
3. **The effect language**, reloaded whenever a file is saved. *Built.*
4. **Pedal library, drag and drop, presets**. *Built.*
5. **Amp and cabinet**: a tube amp, cabinets with impulse responses, and oversampled
   distortion. *Built.*
6. **A window that looks the part**: pedals with knobs, in rows. *Built.*
7. **Seeing the sound**: spectrum and waveform before and after each pedal.
   Also running a script over a WAV file, to work on it without an instrument.
8. **Faster and better scripts**: oversampling for them too, and native code
   generation if the bytecode gets too slow.

## Why not real Python

Python's garbage collector and global lock pause at unpredictable moments, and a
pause of a millisecond is a click. This language has neither, by leaving things out:
the top of a file does all the allocating, functions are inlined and loops unrolled,
so the bytecode only jumps forwards and its worst case is known before it runs. The
heaviest script the compiler accepts takes about 10% of real time.

## License

[MIT](LICENSE). The libraries it uses have licenses of their own, which are in the folder
`licenses` of every package.
