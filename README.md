# EDH Life Counter — Kindle Touch (D01200)

A life counter for 2–5 player Commander games, running as a native C++ app on a
jailbroken Kindle Touch. Life totals only: no commander damage, no poison, no
counters.

Lay the Kindle flat in the middle of the table. Each player gets a panel turned
toward their seat. Tap the left half of your panel to lose 1, the right half to
gain 1. Hold either half to change by 5 at a time.

## Building

Build in the container. The toolchain compiles GCC and glibc from source
against a 2009-era kernel's headers, which is miserable on macOS and routine
on Linux.

```sh
docker build -t edh-build .
docker run -it --rm -v "$PWD":/work edh-build
# then, inside:
./scripts/build-all.sh
```

That builds the cross toolchain (30–60 minutes, mostly silent), then FBInk,
then the app, then verifies the result. Re-running it skips whatever is
already done. You want `out/edhlife-kual.zip` at the end.

The container runs as a non-root `builder` user because crosstool-ng refuses
to run as root.

Individual steps, if you need them:

```sh
./scripts/build-toolchain.sh   # koxtoolchain, target resolved at runtime
./scripts/build-fbink.sh       # static libfbink.a
./scripts/build-app.sh         # tests, cross-compile, package
./scripts/verify.sh            # arch, linkage and package checks
```

And on the host, with no cross compiler at all:

```sh
make test      # rotation, hit testing, undo, save format
make sim       # renders every layout to out/*.pgm so you can look at them
```

`CLAUDE.md` is the brief for an agent doing this unattended; it is also the
shortest list of the things that go wrong.

## Installing

Unzip `out/edhlife-kual.zip` into `extensions/` at the Kindle's USB root, eject,
and launch from KUAL. No `chmod` — the launcher sets its own execute bit.

## Before you build anything, check two hardware facts

The Kindle Touch's display driver is genuinely ambiguous in the public record.
FBInk's own sources and KOReader's device definition both treat it as an
**mxcfb** device with selectable waveforms, while a lot of older documentation
describes the **legacy einkfb** driver with an inverted grayscale palette. The
two imply different refresh behaviour and opposite pixel values.

Rather than guess, the code asks FBInk at runtime and adapts. But you should
still look, because it tells you what refresh quality to expect:

```sh
fbink -e          # check is_kindle_legacy, inverted_grayscale, bpp
evtest /dev/input/event3   # should report a device named "zforce"
```

If `bpp` is not 8 or 16, run `fbdepth -d 8` before launching.

If the palette probe is wrong on your unit, override it without recompiling:
`EDH_INVERT=1` or `EDH_NO_INVERT=1`.

## Building

The cross toolchain is NiLuJe's koxtoolchain. The target that covers the
K4/Touch/PW1 generation is `kindle` — soft-float armel, glibc 2.12, kernel
2.6.31 headers:

```sh
git clone --recursive --depth=1 https://github.com/koreader/koxtoolchain
cd koxtoolchain && ./gen-tc.sh kindle
export PATH="$HOME/x-tools/arm-kindle-linux-gnueabi/bin:$PATH"
```

Then FBInk, statically, for the same target:

```sh
git clone --recursive https://github.com/NiLuJe/FBInk
cd FBInk
make CROSS_TC=arm-kindle-linux-gnueabi KINDLE=1 MINIMAL=1 DRAW=1 INPUT=1 static
```

Then this app. The binary statically links libstdc++ and libgcc, so C++17 works
despite the device's decade-old runtime:

```sh
make package FBINK_DIR=/path/to/FBInk
```

Unzip `out/edhlife-kual.zip` into `/mnt/us/extensions/` and launch from KUAL.
No `chmod` needed — the launcher sets its own execute bit.

You do not need SSH for any of this. On every run the launcher writes
`log.txt` next to the binary, recording the framebuffer driver, palette, bit
depth, touch device and its axis ranges. If something misbehaves, replug and
read that file.

## Controls

| Action | Result |
| --- | --- |
| Tap left half of a panel | −1 |
| Tap right half of a panel | +1 |
| Hold either half | ±5 every 320 ms, applied when you lift |
| Tap the hub (centre) | menu |
| Menu → NEW GAME | reset everyone to 40 |
| Menu → UNDO | take back the last burst of changes |

A small signed badge in the corner of each panel shows the running change for
the current exchange and clears three seconds after the last tap. The player
count is set in the menu and takes effect on NEW GAME. Everyone always starts
at 40 (`app::kStartLife`). State is saved to `state.txt` next to the binary, so
an accidental exit or a crash mid-game resumes where you left off.

## How it is put together

| File | Responsibility |
| --- | --- |
| `src/gfx.*` | `Rect`/`Rot` geometry, an 8-bit `Canvas`, rotated blitting, and a scalable stroke font built from line segments and arcs rendered by distance field. No font file, no dependencies. |
| `src/app.*` | Seat layouts, the life model, hit testing, and all painting. Knows nothing about hardware. Owns a 600×800 canvas and reports which rectangles changed. |
| `src/device.*` | The only file that touches hardware: `/dev/fb0` mmap, FBInk refreshes, and the zForce evdev stream. |
| `src/main.cpp` | `poll()` over touch, a `timerfd`, and a `signalfd`. |
| `tools/sim.cpp` | Drives the real `App` on the host and dumps PGMs. |
| `tools/selftest.cpp` | Checks the fiddly invariants. |

### Things worth knowing if you change it

**Rotation.** FBInk cannot draw rotated text, and the framebuffer's rotation is
global, so mixed per-seat orientations have to be done by hand. Each panel is
rendered upright into its own `Canvas` and then rotate-blitted into place by
`Canvas::blitRotated`. `screenToReader` is the exact inverse and is what makes
"left half" mean the player's left rather than the screen's. The self-test
round-trips every pixel of several panels through both directions.

**Refresh discipline.** E-ink is slow, so the app never redraws more than it
must. A tap repaints one panel's digits and badge; a hold repaints only the
badge until you lift, because stepping the big digits at every hold interval
would queue several hundred milliseconds of updates behind each other and
smear. Fast updates are pushed as pure black and white (`push(..., pureBW)`),
since the non-flashing waveform leaves intermediate grays on screen as they
were and they accumulate as fuzz. Every 20 digit updates a panel spends one
flashing refresh to clear ghosting; `kPartialsBeforeFlash` is the knob, and the
right value is whatever looks clean on your panel.

**Touch.** The zForce frame is infrared, so card edges and shirt cuffs that
graze the bezel register as touches. Three defences: an 8 px dead margin inside
each panel, a 90 ms refractory period after a release, and a 12 second stuck
press timeout. The device is grabbed with `EVIOCGRAB`, without which the Kindle
framework also sees the taps and pops its own UI over the app. Axis ranges come
from `EVIOCGABS` rather than assuming 0–4095; if the orientation comes out
wrong, `EDH_TOUCH_SWAP`, `EDH_TOUCH_FLIPX` and `EDH_TOUCH_FLIPY` fix it without
a rebuild.

**The launcher matters as much as the binary.** `kual/bin/launch.sh` re-execs
under `setsid` before stopping the framework, because KUAL runs its actions
inside the framework's own process group and would otherwise kill the script it
just started. Restoring the UI and the screensaver happens in a `trap`, so a
segfault still gives you your Kindle back.

## Tuning

Most of what you would want to change is a named constant:

- `app::kHoldDelayMs`, `kHoldRepeatMs`, `kHoldStep` — hold feel
- `app::kBadgeLingerMs` — how long the running change stays up
- `App::kPartialsBeforeFlash` — ghosting vs. flashing trade-off
- `kDigitComfort` in `app.cpp` — how much of each panel the digits fill
- `seatLayout()` — panel rectangles and rotations; `make sim` shows the result
