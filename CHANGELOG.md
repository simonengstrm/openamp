# Changelog

## 0.2.0

Sounds in the style of players you know, and help with setting things up.

- **Presets by style:** classic rock, metal, pop-punk and blues, nine in all, plus a
  Gilmour-style lead, a spacey clean and three after Mac DeMarco
- **Presets are easy to find:** folded up by style, with a search box, in a taller list
- **A vibrato pedal**, `vibrato.pedal`, whose pitch can also drift like a worn tape
- **An overdrive pedal**, `overdrive.pedal`, that boosts the middle and pushes the amp
- **A level check** (press L) that tells how far to turn the gain knob of the audio
  interface, and where to set the gate
- **Advice on the order of pedals:** what each one does and where it usually goes, a tip
  when the order looks like a mistake, and a double-click puts a pedal where it belongs
- **Retune:** play in standard tuning and sound like E♭, D or anything up to an octave
  either way, a semitone at a time
- **The Volume stays put** when you switch presets. Presets no longer save it, and the
  one in older presets is passed over.

### Which file

| system | file | needs |
| --- | --- | --- |
| Windows | `amp-playground-windows-x64.zip` | Windows 10 or 11 |
| Linux | `amp-playground-linux-x64.tar.gz` | Ubuntu 24.04 or something as new (glibc 2.38) |
| macOS | `amp-playground-macos.zip` | macOS 13.3 or newer, Apple Silicon or Intel |

Unpack it and start `amp_playground`, or Amp Playground on a Mac. It starts muted: press
space to hear yourself, with headphones on.

### Good to know

- **Windows:** this package has no ASIO support, so there is a delay of about 45 ms, which
  is too much for playing seriously. Build it yourself with `-DPA_USE_ASIO=ON` to get below
  10 ms; the README has the two commands.
- **macOS:** the app isn't signed by a registered developer. The first time, go to System
  Settings, Privacy & Security, and click "Open Anyway". Then let it use the microphone.
- **Linux and macOS** are built and tested automatically, but nobody has played a guitar
  through them yet. Please report what you find.

## 0.1.0

The first release, for Windows, Linux and macOS. Plug a guitar into an audio interface and
play through a board of pedals, including ones you write yourself in a small Python-style
language.

- **Pedals:** gate, drive, filter, delay, a tube amp, speaker cabinets (also from WAV
  impulse responses), and a looper with four tracks
- **Pedals written in the app's own language**, to use and to take apart: auto wah, chorus,
  echo, fuzz, phaser, reverb and tremolo. Save a change and you hear it while playing.
- **Presets**, ten of them to begin with
- **A tuner** with 19 tunings for guitar, bass and ukulele

### Which file

| system | file | needs |
| --- | --- | --- |
| Windows | `amp-playground-windows-x64.zip` | Windows 10 or 11 |
| Linux | `amp-playground-linux-x64.tar.gz` | Ubuntu 24.04 or something as new (glibc 2.38) |
| macOS | `amp-playground-macos.zip` | macOS 13.3 or newer, Apple Silicon or Intel |

Unpack it and start `amp_playground`, or Amp Playground on a Mac. It uses the default
input and output and starts muted: press space to hear yourself, with headphones on. The
README in the package tells how to choose another device and how to use everything.

### Good to know

- **Windows:** this package has no ASIO support, because Steinberg's license doesn't let us
  hand it out just like that. Without it there is a delay of about 45 ms, which is too much
  for playing seriously. Build it yourself with `-DPA_USE_ASIO=ON` to get below 10 ms; the
  README has the two commands.
- **macOS:** the app isn't signed by a registered developer. The first time, macOS refuses
  to open it. Go to System Settings, Privacy & Security, and click "Open Anyway". It then
  asks for the microphone, which is how it calls every audio input.
- **Linux and macOS** are new. The app is built and tested automatically on both, but nobody
  has played a guitar through it there yet. Please report what you find.
