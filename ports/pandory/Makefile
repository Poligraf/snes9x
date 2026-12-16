# Pandory DX build: GCC 13 front end, the toolchain's glibc, a static libstdc++ 13 (see cxxrt.sh) and the device's SDL2.
# usage: make -C ports/pandory -j4 SDK=/path/pandorydx-toolchain CXXRT=/path/cxxrt SDL_INC=/path/SDL-2.0.7/include
# Test build with key injection and screenshots: add TEST=1
CORE_DIR := ../..
include $(CORE_DIR)/libretro/Makefile.common

SR := $(SDK)/existing_toolchain_gcc_6.3.1_linaro/arm-linux-gnueabihf/libc
DEVLIBS := $(SDK)/libraries_from_pandoradx
CC := arm-linux-gnueabihf-gcc
CXX := arm-linux-gnueabihf-g++
STRIP := arm-linux-gnueabihf-strip
GX := $(shell dirname $$($(CC) -print-file-name=include))
OUT := build$(if $(PGO),-pgo,$(if $(TEST),-test))$(if $(filter 0,$(DRAWTHREAD)),-one)
# Profile-guided build of the emulator core (pgo.sh does both steps). The front end is never instrumented.
PGOFLAGS_gen := -fprofile-generate
PGOFLAGS_use := -fprofile-use -fprofile-partial-training -fprofile-correction -Wno-coverage-mismatch -Wno-missing-profile
PGOFLAGS := $(PGOFLAGS_$(PGO))

ARCH := -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
DEFS := -D__LIBRETRO__ -DRIGHTSHIFT_IS_SAR -DALLOW_CPU_OVERCLOCK -DHAVE_STDINT_H -DHAVE_STRINGS_H $(if $(TEST),-DPANDORY_TEST) $(if $(filter 0,$(DRAWTHREAD)),,-DPANDORY_DRAW_THREAD) -I$(CORE_DIR)
BASE := $(ARCH) -O3 -DNDEBUG -fsigned-char -fomit-frame-pointer $(DEFS) $(INCFLAGS) --sysroot=$(SR) -nostdinc
SYSINC := -isystem $(GX)/include -isystem $(GX)/include-fixed -isystem $(SR)/usr/include
CXXINC := -nostdinc++ -isystem $(CXXRT)/include/c++/13.3.0 -isystem $(CXXRT)/include/c++/13.3.0/arm-linux-gnueabihf \
          -isystem $(CXXRT)/include/c++/13.3.0/backward
CFLAGS := $(BASE) $(SYSINC)
CXXFLAGS := -std=c++17 -fno-rtti -fno-exceptions $(BASE) $(CXXINC) $(SYSINC)
FRONT := $(CXXFLAGS) -Wall -Wno-psabi -I$(SDL_INC) -idirafter $(OUT)/zlib -D_GNU_SOURCE=1
LDFLAGS := $(ARCH) --sysroot=$(SR) -L$(CXXRT)/lib -B$(SR)/usr/lib/ -L$(SR)/usr/lib -L$(SR)/lib -Wl,-rpath-link,$(SR)/lib \
           -Wl,-rpath-link,$(DEVLIBS) -Wl,--allow-shlib-undefined -static-libgcc -nostdlib++
LIBS := $(DEVLIBS)/libSDL2-2.0.so.0 $(DEVLIBS)/libz.so.1 -Wl,-Bstatic -lstdc++fs -lstdc++ -Wl,-Bdynamic -lm -lpthread -ldl

OBJS := $(patsubst $(CORE_DIR)/%.cpp,$(OUT)/%.o,$(SOURCES_CXX)) $(patsubst $(CORE_DIR)/%.c,$(OUT)/%.o,$(SOURCES_C))

all: $(OUT)/snes9x

$(OUT)/zlib/zlib.h:
	mkdir -p $(OUT)/zlib && cp /usr/include/zlib.h $(OUT)/zlib/ && cp /usr/include/x86_64-linux-gnu/zconf.h $(OUT)/zlib/ 2>/dev/null || cp /usr/include/zconf.h $(OUT)/zlib/

$(OUT)/%.o: $(CORE_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(PGOFLAGS) -c $< -o $@
$(OUT)/%.o: $(CORE_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(PGOFLAGS) -c $< -o $@
$(OUT)/front.o: pandory_main.cpp start_filter.h $(OUT)/zlib/zlib.h
	@mkdir -p $(@D)
	$(CXX) $(FRONT) -c $< -o $@

$(OUT)/drawthread.o: drawthread.cpp drawstate.h drawsync.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/pgo_shim.o: pgo_shim.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/snes9x: $(OBJS) $(OUT)/front.o $(if $(filter 0,$(DRAWTHREAD)),,$(OUT)/drawthread.o) $(if $(filter gen,$(PGO)),$(OUT)/pgo_shim.o)
	$(CXX) $(LDFLAGS) $(if $(filter gen,$(PGO)),-fprofile-generate) $^ -o $@.unstripped $(LIBS)
	$(STRIP) $@.unstripped -o $@

clean:
	rm -rf build build-test build-pgo build-one build-test-one build-pgo-one
.PHONY: all clean
