# Writing pedals

A pedal is a text file ending in `.pedal` in the `pedals` folder. While the app
is running, a new file shows up in the pedal library under "Yours", from where you
drag it onto the board. Saving the file updates every copy on the board. Deleting
it takes it out of the library, but copies on the board keep playing.

If a file has a mistake, the window shows the line and what is wrong, and the last
version that worked keeps playing.

The language looks like Python, so tell your editor to treat `.pedal` files as
Python to get colors. In VS Code, add this to `settings.json`:

```json
"files.associations": { "*.pedal": "python" }
```

## The shape of a pedal

```python
speed = knob(0.5, 15, default=5, unit="Hz")
depth = knob(0, 1, default=0.6)

def process(x):
    wave = 0.5 + 0.5 * sine(speed)
    return x * (1 - depth * wave)
```

The **top of the file** runs once, when the file is loaded. This is where knobs,
delay lines, fixed numbers and starting values go.

**`process`** runs for every sample, 44,100 or 48,000 times per second. `x` is the
sample coming in, and what you return goes out. Samples lie between -1 and 1; hard
strumming should peak around 0.25 to 0.5.

## Remembering things

A name from the top of the file keeps its value from one sample to the next, and
any function can change it. (In Python you would need `global` for that.)

```python
level = 0

def process(x):
    level = max(abs(x), level * 0.9995)    # how loud the last moments were
    return x / max(level, 0.05) * 0.2      # evens out the volume
```

Other names only exist inside their function, and start over with each sample.

To remember sound, use a delay line:

```python
line = delay_line(max_ms=500)

def process(x):
    echo = line.read(300)    # what was written 300 ms ago
    line.write(x)            # once per sample
    return x + echo * 0.5
```

Writing `x + echo * 0.5` instead makes the echo repeat. Keep that factor below 1,
or it grows until the limiter holds it back.

## Everything there is

**At the top of the file**

| | |
| --- | --- |
| `knob(min, max, default, unit, log)` | Only `min` and `max` are required. `log=True` suits frequencies and times. |
| `delay_line(max_ms)` | Up to 10 seconds for all of a pedal's lines together. |

**Sound**, only inside functions. Each place one of these is used has its own
memory.

| | |
| --- | --- |
| `lowpass(x, cutoff, resonance)` | Removes what is above the cutoff, in Hz. Resonance is optional; around 5 it starts to sound like a wah. |
| `highpass(x, cutoff, resonance)` | Removes what is below. |
| `bandpass(x, cutoff, resonance)` | Keeps what is around it. |
| `x - 2 * bandpass(x, cutoff, 0.5)` | Not a function of its own, but handy: shifts the timing around the cutoff and leaves the loudness alone. See `phaser.pedal`. |
| `sine(frequency)` | A wave between -1 and 1. |
| `noise()` | Random values between -1 and 1. |
| `line.read(ms)`, `line.write(x)` | See above. The shortest delay is one sample. |

**Numbers**

`abs` `min` `max` `clip(x, low, high)` `sign` `floor` `ceil` `round` `sqrt` `exp`
`log` `sin` `cos` `tan` `atan` `tanh`, the constants `pi` and `sample_rate`, and
`from_db` and `to_db`. Use `x * from_db(gain)` to apply a gain in dB.

**From Python**

`+ - * / // % **`, comparisons, `and or not`, `a if condition else b`,
`if/elif/else`, `for i in range(...)`, your own functions with `def`, and
`+= -= *= /=`.

There are no lists, strings, classes or imports, no `while`, and functions can't
call themselves. This is deliberate: it means the app knows how much work a pedal
is before it runs, and can refuse one that would make the sound stutter.

## When something sounds wrong

- **"Stopped: the result was infinite or not a number"**: usually a division by
  zero, or feedback of 1 or more. The pedal passes its input through until you fix
  the file, or switch it off and on.
- **A click when a value changes**: knobs glide by themselves, but a jump in your own
  values doesn't. Pass it through `lowpass(value, 20)`.
- **A dull thump or a lopsided waveform**: add `highpass(y, 30)` at the end.
