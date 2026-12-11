# EDH Life Counter — build for the host (simulator) or the Kindle.
#
#   make sim                       desktop simulator, writes PNG-able PGMs
#   make kindle FBINK_DIR=../FBInk cross-compiled ARM binary
#   make package FBINK_DIR=...     the above, zipped as a KUAL extension
#
#   LOG=1 (default)  debug build: diagnostic logging compiled in, written to
#                    edhlife/log.txt while the edhlife/debug marker exists
#                    (toggle it from the KUAL menu). Ships with logging ON.
#   LOG=0            release build: logging compiled out, no debug menu items,
#                    no marker. `make package FBINK_DIR=... LOG=0`
#
# Cross toolchain: build NiLuJe's koxtoolchain with `./gen-tc.sh kindle`
# (that target covers the K4/Touch/PW1 generation), then put
# ~/x-tools/arm-kindle-linux-gnueabi/bin on PATH.

CROSS_PREFIX ?= arm-kindle-linux-gnueabi-
FBINK_DIR    ?=
LOG          ?= 1

SRC      := src/gfx.cpp src/app.cpp
DEV_SRC  := $(SRC) src/device.cpp src/main.cpp src/log.cpp
SIM_SRC  := $(SRC) tools/sim.cpp

WARN     := -Wall -Wextra -Wpedantic
COMMON   := -std=c++17 -O2 -ffunction-sections -fdata-sections $(WARN)

# ARMv7-A, soft-float: the Kindle Touch's userland is armel. Hard-float only
# arrived on much later firmware, and a hardfp binary will not run here.
ARMFLAGS := -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp -mno-unaligned-access

# Carry our own C++ runtime: the device's libstdc++ predates C++17 by a decade.
LINKFLAGS := -static-libstdc++ -static-libgcc -Wl,--gc-sections

# glibc 2.12 keeps clock_gettime in librt (it only moved into libc in 2.17).
# librt.so.1 is part of the device's glibc, so linking it dynamically is safe.
LDLIBS   := -lrt

.PHONY: all sim test kindle package clean fonttest FORCE

all: test sim

# Rotation, hit testing, hold/undo semantics and the save format. Runs on the
# host in well under a second, so there is no excuse not to.
test: out/selftest
	@./out/selftest

out/selftest: tools/selftest.cpp $(SRC) src/gfx.hpp src/app.hpp | out
	g++ $(COMMON) -o $@ tools/selftest.cpp $(SRC)

# ---------------------------------------------------------------- simulator
sim: out/sim
	@./out/sim out
	@echo "wrote out/*.pgm"

out/sim: $(SIM_SRC) src/gfx.hpp src/app.hpp | out
	g++ $(COMMON) -o $@ $(SIM_SRC)

fonttest: tools/fonttest.cpp src/gfx.cpp | out
	g++ $(COMMON) -o out/fonttest tools/fonttest.cpp src/gfx.cpp && ./out/fonttest

# ------------------------------------------------------------------- device
ifeq ($(FBINK_DIR),)
kindle:
	@echo "FBINK_DIR is not set."
	@echo "  git clone --recursive https://github.com/NiLuJe/FBInk"
	@echo "  cd FBInk && make CROSS_TC=arm-kindle-linux-gnueabi \\"
	@echo "       KINDLE=1 MINIMAL=1 DRAW=1 OPENTYPE=0 INPUT=1 static"
	@echo "  make -C .. kindle FBINK_DIR=\$$PWD"
	@false
else
kindle: out/edhlife

# Rebuild when LOG flips: the stamp's contents change only when its value does.
out/logflag: FORCE | out
	@echo "$(LOG)" | cmp -s - $@ || echo "$(LOG)" > $@

out/edhlife: $(DEV_SRC) src/gfx.hpp src/app.hpp src/device.hpp src/log.hpp out/logflag | out
	$(CROSS_PREFIX)g++ $(COMMON) $(ARMFLAGS) -DEDH_USE_FBINK=1 -DEDH_LOGGING=$(LOG) \
	  -I$(FBINK_DIR) -o $@ $(DEV_SRC) \
	  $(FBINK_DIR)/Release/libfbink.a $(LINKFLAGS) $(LDLIBS)
	$(CROSS_PREFIX)strip $@
	@echo "built $@"
endif

# ------------------------------------------------------------------ package
package: kindle
	rm -rf out/pkg && mkdir -p out/pkg/edhlife/bin
	cp kual/config.xml out/pkg/edhlife/
	cp kual/bin/launch.sh out/pkg/edhlife/bin/
	cp out/edhlife out/pkg/edhlife/bin/
ifeq ($(LOG),0)
	cp kual/menu.json out/pkg/edhlife/menu.json
else
	cp kual/menu.debug.json out/pkg/edhlife/menu.json
	cp kual/bin/log.sh out/pkg/edhlife/bin/
	chmod +x out/pkg/edhlife/bin/log.sh
	touch out/pkg/edhlife/debug
endif
	chmod +x out/pkg/edhlife/bin/launch.sh out/pkg/edhlife/bin/edhlife
	rm -f out/edhlife-kual.zip
	cd out/pkg && zip -qr ../edhlife-kual.zip edhlife
	@echo "wrote out/edhlife-kual.zip (LOG=$(LOG)) — unzip into /mnt/us/extensions/"

out:
	@mkdir -p out

clean:
	rm -rf out
