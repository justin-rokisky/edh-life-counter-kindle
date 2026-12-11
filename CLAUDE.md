# Agent brief

You are building an ARM binary for a 2011 Kindle Touch, inside this container.

## The goal

Produce `out/edhlife-kual.zip`, containing a statically-linked ARM binary that
runs on a Kindle Touch (D01200). You are done when `./scripts/verify.sh`
passes. Nothing in this task requires a Kindle to be attached — the device is
elsewhere and the human will install the zip by hand.

## The one command

```sh
./scripts/build-all.sh
```

It builds the cross toolchain, then FBInk, then the app, then verifies. Run it
and read what it tells you. The scripts are the specification; this file
explains the parts you could otherwise get wrong.

## Things that will waste your time if you don't know them

**The toolchain build takes 30–60 minutes and looks hung.** It compiles
binutils, GCC and glibc from source. Long silences are normal. Do not kill it,
do not restart it, do not decide it has failed and try a different approach.
If you need to run it in the background and poll, poll on a scale of minutes.

**crosstool-ng refuses to run as root.** The Dockerfile creates a `builder`
user for this reason. If you are root, you are in the wrong shell — the build
will refuse immediately with a message about not building as root. Do not try
to patch around this by forcing it; switch user.

**You need ~10 GB of free disk.** Check before starting. If the toolchain build
dies partway with an unhelpful error, disk is the first thing to rule out.

**The target name is genuinely ambiguous and the script resolves it at
runtime.** Published sources disagree on whether the Kindle Touch's
koxtoolchain target is `kindle` or `kindle5`. `scripts/build-toolchain.sh`
inspects `gen-tc.sh` and picks the one tuned for the oldest glibc. Do not
hardcode either name. Do not "simplify" that detection away.

**The toolchain prefix is discovered, not assumed.** Whatever lands in
`~/x-tools/` is the prefix. Every script derives it. Do not substitute
`arm-linux-gnueabi` or any other plausible-looking name.

**Soft-float, not hard-float.** This device's userland is armel. A hard-float
binary will not run. The Makefile sets `-mfloat-abi=softfp` — leave it.

**Do not pass `LEGACY=1` to FBInk.** It sounds like it applies to an old
Kindle. It means a firmware 2.x build and is wrong here.

## Verification

`./scripts/verify.sh` checks:

1. `make test` passes — rotation maths, per-seat hit testing, hold and undo
   semantics, the save format. Runs natively, needs no cross compiler.
2. `out/edhlife` exists and `file` reports `ELF 32-bit LSB`, `ARM`, `EABI5`.
3. The binary is not dynamically linked against anything the device lacks.
4. `out/edhlife-kual.zip` exists and contains `edhlife/bin/edhlife`,
   `edhlife/bin/launch.sh`, `edhlife/config.xml` and `edhlife/menu.json`.

All four must pass. Report the actual `file` output in your summary — the human
wants to see it.

## Rules

**Do not edit anything under `src/` or `tools/` to make a test pass.** The
tests encode real invariants about screen rotation and touch mapping; a
failure means the build is wrong, not the test. If a test fails, report it and
stop.

**Do not substitute a different toolchain** (Debian's `gcc-arm-linux-gnueabi`,
musl, Zig) because koxtoolchain is slow or awkward. They target newer glibc
and produce binaries that fail at runtime on glibc 2.12 in ways that will not
show up here. If koxtoolchain genuinely cannot be built, stop and report why.

**Do not commit, push, or alter git history.**

**If you get stuck, stop and write up where.** A clear account of the failing
step is more useful than a creative workaround that produces a binary nobody
can trust. Say what you ran, what it printed, and what you ruled out.

## Target reference

| | |
| --- | --- |
| Device | Kindle Touch, D01200, "K5" |
| SoC | Freescale i.MX508, ARM Cortex-A8, ARMv7-A |
| ABI | armel, soft-float |
| Kernel | 2.6.31 |
| glibc | 2.12 |
| Display | 600×800, 8bpp grayscale |
| Toolchain | koxtoolchain, target resolved at build time |
| Graphics | FBInk, static |

C++17 is fine despite the ancient runtime, because the Makefile links
libstdc++ and libgcc statically. That is deliberate; do not remove those flags
to fix a linker error — a linker error there means something else is wrong.
