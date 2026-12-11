# EDH Life Counter — Kindle Touch

<p align="center">
  <img src="static/edhlife-kindle-touch.jpeg" alt="The life counter running on a Kindle Touch: three players, totals 41, 41 and 39, with the menu button and a battery gauge reading 96 in the middle" width="360">
</p>

A life counter for 2–5 player Commander games, running as a native app on a
jailbroken Kindle Touch (D01200). Lay the Kindle flat in the middle of the
table: each player gets a panel turned toward their seat. Life totals only — no
commander damage, poison or counters.

## Using it

| Action | Result |
| --- | --- |
| Tap the left half of your panel | −1 |
| Tap the right half | +1 |
| Hold either half | ±5 every 320 ms, applied when you lift |
| Tap the centre button | menu: player count, NEW GAME, UNDO, EXIT |

Everyone starts at 40. A small badge shows the running change for the current
exchange and clears three seconds after the last tap. The player count takes
effect on NEW GAME. The game is saved to `state.txt`, so an exit, crash or flat
battery resumes where you left off.

The gauge beside the centre button shows battery charge and turns black at 15%
or below. Expect roughly a day of continuous play; turn on airplane mode first.

## Installing

Unzip `edhlife-kual.zip` into `extensions/` at the Kindle's USB root, eject,
and launch **EDH Life Counter** from KUAL. Updating works the same way and keeps
your saved game.

## Debug log

Debug builds (the default) write `extensions/edhlife/log.txt`: firmware
version, display and touch detection, every tap, screen refreshes, battery
readings and crashes. If something misbehaves, plug in the Kindle and grab that
file. Turn it on or off from **KUAL → EDH debug log**. The log rotates at 512 KB.

Release builds (`LOG=0`, below) compile logging out entirely.

If the display or touch comes out wrong on your unit, these environment
variables fix it without a rebuild (set them in `bin/launch.sh`):
`EDH_INVERT` / `EDH_NO_INVERT` for the palette, and `EDH_TOUCH_SWAP`,
`EDH_TOUCH_FLIPX`, `EDH_TOUCH_FLIPY` for touch orientation.

## Building

Build on Linux, in the container. You need about 10 GB of free disk.

```sh
docker build -t edh-build .
docker run -it --rm -v "$PWD":/work edh-build
# inside:
KOX_TARGET=kindle5 ./scripts/build-all.sh
```

This builds the cross toolchain (30–60 minutes, mostly silent), then FBInk,
then the app, then checks the result. Re-running skips finished steps. The
output is `out/edhlife-kual.zip`.

`KOX_TARGET=kindle5` matters: koxtoolchain's `kindle5` target is the one for
the Touch (Cortex-A8, soft-float, glibc 2.12). The script would otherwise pick
`kindle`, which is for the Kindle 2/3.

For a release build without logging, after the first full build:

```sh
make package FBINK_DIR=~/FBInk CROSS_PREFIX=arm-kindle5-linux-gnueabi- LOG=0
```

On any machine, with no cross compiler:

```sh
make test   # rotation, hit testing, undo, save format
make sim    # renders every layout to out/*.pgm
```

## How it is put together

| File | Responsibility |
| --- | --- |
| `src/gfx.*` | Geometry, an 8-bit canvas, rotated blitting, and a built-in stroke font. No dependencies. |
| `src/app.*` | Seat layouts, the life model, hit testing and all painting. Knows nothing about hardware. |
| `src/device.*` | The only hardware code: `/dev/fb0`, FBInk refreshes, the touch stream, the battery. |
| `src/main.cpp` | Event loop: `poll()` over touch, a timer and signals. |
| `src/log.*` | The optional debug log. |
| `kual/` | KUAL menu and `launch.sh`, which stops the Kindle UI and restores it on exit, even after a crash. |
| `tools/` | Self-test, simulator, font test. |

A few design choices worth knowing before changing things:

- **Rotation.** Each panel is drawn upright, then rotated into place;
  `screenToReader` is the exact inverse, so "left half" means the player's left.
- **Refreshes.** E-ink is slow, so only what changed is redrawn, in pure black
  and white. Every 20 updates a panel does one flashing refresh to clear
  ghosting (`kPartialsBeforeFlash`).
- **Touch.** The infrared frame picks up card edges and sleeves, so the app
  ignores an 8 px margin inside each panel, bounces within 90 ms, and presses
  longer than 12 s. It grabs the touch device so the Kindle UI doesn't react
  to taps.

Tuning knobs are named constants: `kHoldDelayMs`, `kHoldRepeatMs`, `kHoldStep`
and `kBadgeLingerMs` in `app.hpp`, `kDigitComfort` in `app.cpp`, and
`seatLayout()` for the panel arrangement (`make sim` shows the result).
