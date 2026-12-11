# EDH Life Counter — build for the host (simulator) or the Kindle.
#
#   make sim                       desktop simulator, writes PNG-able PGMs
#   make kindle FBINK_DIR=../FBInk cross-compiled ARM binary
#   make package FBINK_DIR=...     the above, zipped as a KUAL extension
#
# Cross toolchain: build NiLuJe's koxtoolchain with `./gen-tc.sh kindle`
# (that target covers the K4/Touch/PW1 generation), then put
# ~/x-tools/arm-kindle-linux-gnueabi/bin on PATH.

CROSS_PREFIX ?= arm-kindle-linux-gnueabi-
FBINK_DIR    ?=

SRC      := src/gfx.cpp src/app.cpp
DEV_SRC  := $(SRC) src/device.cpp src/main.cpp
SIM_SRC  := $(SRC) tools/sim.cpp

WARN     := -Wall -Wextra -Wpedantic
COMMON   := -std=c++17 -O2 -ffunction-sections -fdata-sections $(WARN)

# ARMv7-A, soft-float: the Kindle Touch's userland is armel. Hard-float only
# arrived on much later firmware, and a hardfp binary will not run here.
ARMFLAGS := -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp -mno-unaligned-access

# Carry our own C++ runtime: the device's libstdc++ predates C++17 by a decade.
LINKFLAGS := -static-libstdc++ -static-libgcc -Wl,--gc-sections

.PHONY: all sim test kindle package clean fonttest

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

out/edhlife: $(DEV_SRC) src/gfx.hpp src/app.hpp src/device.hpp | out
	$(CROSS_PREFIX)g++ $(COMMON) $(ARMFLAGS) -DEDH_USE_FBINK=1 \
	  -I$(FBINK_DIR) -o $@ $(DEV_SRC) \
	  $(FBINK_DIR)/Release/libfbink.a $(LINKFLAGS)
	$(CROSS_PREFIX)strip $@
	@echo "built $@"
endif

# ------------------------------------------------------------------ package
package: kindle
	rm -rf out/pkg && mkdir -p out/pkg/edhlife/bin
	cp -r kual/config.xml kual/menu.json out/pkg/edhlife/
	cp kual/bin/launch.sh out/pkg/edhlife/bin/
	cp out/edhlife out/pkg/edhlife/bin/
	chmod +x out/pkg/edhlife/bin/launch.sh out/pkg/edhlife/bin/edhlife
	cd out/pkg && zip -qr ../edhlife-kual.zip edhlife
	@echo "wrote out/edhlife-kual.zip — unzip into /mnt/us/extensions/"

out:
	@mkdir -p out

clean:
	rm -rf out
