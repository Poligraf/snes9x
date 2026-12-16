# Pandory DX build of Snes9x. Linaro GCC 6.3.1 from the toolchain checkout (the default for every port), the toolchain's
# glibc sysroot, a static libstdc++ from the same toolchain, and the device's own SDL 2.0.7 and zlib.
# usage: make -C ports/pandory -j4 [SDK=/opt/pandorydx] [SDL_INC=<SDL 2.0.7 include folder>] [ZLIB_INC=<folder with zlib.h>]
# Test build with key injection and screenshots: add TEST=1
CORE_DIR := ../..
include $(CORE_DIR)/libretro/Makefile.common

SDK ?= /opt/pandorydx
TC := $(SDK)/existing_toolchain_gcc_6.3.1_linaro
SR := $(TC)/arm-linux-gnueabihf/libc
DEVLIBS := $(SDK)/libraries_from_pandoradx
SDL_INC ?= $(SDK)/ports/.cache/sdl207/include
ZLIB_INC ?= /usr/include
CC := $(TC)/bin/arm-linux-gnueabihf-gcc
CXX := $(TC)/bin/arm-linux-gnueabihf-g++
STRIP := $(TC)/bin/arm-linux-gnueabihf-strip
OUT := build$(if $(PGO),-pgo,$(if $(TEST),-test))$(if $(filter 0,$(DRAWTHREAD)),-one)
# Profile-guided build of the emulator core (pgo.sh does both steps). The front end is never instrumented.
PGOFLAGS_gen := -fprofile-generate
PGOFLAGS_use := -fprofile-use -fprofile-partial-training -fprofile-correction -Wno-coverage-mismatch -Wno-missing-profile
PGOFLAGS := $(PGOFLAGS_$(PGO))

ARCH := -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
DEFS := -D__LIBRETRO__ -DRIGHTSHIFT_IS_SAR -DALLOW_CPU_OVERCLOCK -DHAVE_STDINT_H -DHAVE_STRINGS_H $(if $(TEST),-DPANDORY_TEST) $(if $(filter 0,$(DRAWTHREAD)),,-DPANDORY_DRAW_THREAD) -I$(CORE_DIR)
BASE := $(ARCH) -O3 -DNDEBUG -fsigned-char -fomit-frame-pointer $(DEFS) $(INCFLAGS) --sysroot=$(SR)
CFLAGS := $(BASE)
CXXFLAGS := -std=gnu++14 -fno-rtti -fno-exceptions $(BASE)
FRONT := $(CXXFLAGS) -Wall -Wno-psabi -I$(SDL_INC) -idirafter $(OUT)/zlib -D_GNU_SOURCE=1
LDFLAGS := $(ARCH) --sysroot=$(SR) -B$(SR)/usr/lib/ -L$(SR)/usr/lib -L$(SR)/lib -Wl,-rpath-link,$(SR)/lib \
           -Wl,-rpath-link,$(DEVLIBS) -Wl,--allow-shlib-undefined -static-libstdc++ -static-libgcc
LIBS := $(DEVLIBS)/libSDL2-2.0.so.0 $(DEVLIBS)/libz.so.1 -lm -lpthread -ldl

OBJS := $(patsubst $(CORE_DIR)/%.cpp,$(OUT)/%.o,$(SOURCES_CXX)) $(patsubst $(CORE_DIR)/%.c,$(OUT)/%.o,$(SOURCES_C))

all: $(OUT)/snes9x

$(OUT)/zlib/zlib.h:
	mkdir -p $(OUT)/zlib && cp $(ZLIB_INC)/zlib.h $(ZLIB_INC)/zconf.h $(OUT)/zlib/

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
