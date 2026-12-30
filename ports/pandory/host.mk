# Host (PC) test build of the Pandory front end + core, for ThreadSanitizer / ASan runs (playbook 12.14). Not for the device.
# usage: make -f host.mk -j12 SAN=thread|address|none [DRAWTHREAD=0] [FASTCORE=0: without the speed-ups] [MUTANT=1: S9xDrawSync disabled, tests must fail]      output: build-host-<SAN>[-one]/snes9x
CORE_DIR := ../..
include $(CORE_DIR)/libretro/Makefile.common
SAN ?= thread
OUT := build-host-$(SAN)$(if $(filter 0,$(DRAWTHREAD)),-one)$(if $(filter 0,$(FASTCORE)),-oldcore)$(if $(MUTANT),-mutant)
CC := gcc
CXX := g++
SANF := $(if $(filter none,$(SAN)),,-fsanitize=$(SAN) -fno-omit-frame-pointer $(if $(filter address,$(SAN)),-fsanitize=undefined))
DEFS := -D__LIBRETRO__ -DRIGHTSHIFT_IS_SAR -DALLOW_CPU_OVERCLOCK -DHAVE_STDINT_H -DHAVE_STRINGS_H -DPANDORY_TEST \
        $(if $(filter 0,$(DRAWTHREAD)),,-DPANDORY_DRAW_THREAD) $(if $(filter 0,$(FASTCORE)),,-DPANDORY_FAST_CORE) -I$(CORE_DIR)
BASE := -O1 -g -fsigned-char $(SANF) $(DEFS) $(INCFLAGS) $(shell sdl2-config --cflags) $(if $(MUTANT),-include tests/mutant_nosync.h)
CFLAGS := $(BASE)
CXXFLAGS := -std=gnu++14 -fno-rtti -fno-exceptions $(BASE)
OBJS := $(patsubst $(CORE_DIR)/%.cpp,$(OUT)/%.o,$(SOURCES_CXX)) $(patsubst $(CORE_DIR)/%.c,$(OUT)/%.o,$(SOURCES_C))
all: $(OUT)/snes9x
$(OUT)/%.o: $(CORE_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/%.o: $(CORE_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(OUT)/front.o: pandory_main.cpp start_filter.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Wno-psabi -D_GNU_SOURCE=1 -c $< -o $@
$(OUT)/drawthread.o: drawthread.cpp drawstate.h drawsync.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/snes9x: $(OBJS) $(OUT)/front.o $(if $(filter 0,$(DRAWTHREAD)),,$(OUT)/drawthread.o)
	$(CXX) $(SANF) $^ -o $@ $(shell sdl2-config --libs) -lz -lpthread -ldl
