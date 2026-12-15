####################
# Makefile for Frog Feast
####################

.DEFAULT_GOAL := all

## General Flags
PROJECT = FRGFEAST
GAME= FRGFEAST
MCU = atmega644
TARGET = $(GAME).elf
CC = avr-gcc
INFO=../gameinfo.properties
UZEBIN_DIR ?= ../build/bin
PYTHON ?= python3
MIDICONV ?= $(UZEBIN_DIR)/midiconv
MCONVERT ?= $(UZEBIN_DIR)/mconvert

## Escape spaces in mixer path (due to custom sounds.inc)
EMPTY:=
SPACE:= $(EMPTY) $(EMPTY)
SPACE_ESC:= \\$(SPACE)
MIX_PATH:= $(realpath ../data/sound/sounds.inc)
MIX_PATH_ESC:= $(subst $(SPACE),$(SPACE_ESC),$(MIX_PATH))

## Kernel settings
KERNEL_DIR ?= ../vendor/kernel

KERNEL_OPTIONS = -DVIDEO_MODE=3 -DINTRO_LOGO=0 -DMAP_COMPRESSION=1 -DSOUND_MIXER=1 -DSOUND_CHANNEL_5_ENABLE=1 -DMUSIC_ENGINE=STREAM
WITH_UZENET ?= 1
INPUT_DELAY ?= 2
ROLLBACK_BLANK ?= 0
UZENET_FIRMWARE ?= ../vendor/uzenet
KERNEL_OPTIONS += -DWITH_UZENET=$(WITH_UZENET)
# FrogFeast polls pads/mice itself with UzeVBP timing; never enable stock kernel mouse polling.
MOUSE_DEADZONE ?= 2
KERNEL_OPTIONS += -DCONTROLLERS_VSYNC_READ=0 -DFROG_MOUSE_DEADZONE=$(MOUSE_DEADZONE)
ifeq ($(WITH_UZENET),1)
# Same UART v4 firmware/client as SFA2; saved Wi-Fi/Room provisioning stays on ESP.
# UART=2 selects the half-duplex UART path so channel-5 PCM/audio timing can coexist
# with UzeNet serial I/O. UART=1 increases HSYNC work enough to exceed Mode 3's
# available cycle budget when SOUND_CHANNEL_5_ENABLE=1.
KERNEL_OPTIONS += -DFF_INPUT_DELAY=$(INPUT_DELAY) -DFF_ROLLBACK_BLANK=$(ROLLBACK_BLANK) -DSPIRAM_RELAX_GUARD
KERNEL_OPTIONS += -DUART=2 -DUART_RX_BUFFER_SIZE=32 -DUART_TX_BUFFER_SIZE=8
endif
RAM_TILES ?= 39
RAM_TILE_PROFILE ?= 0
KERNEL_OPTIONS += -DRAM_TILES_COUNT=$(RAM_TILES) -DMAX_SPRITES=22
KERNEL_OPTIONS += -DRAM_TILE_PROFILE=$(RAM_TILE_PROFILE)
# Live FrogFeast patches use tremolo, but no pitch-slide or patch-loop commands.
KERNEL_OPTIONS += -DNO_PC_SLIDE=1 -DNO_PC_LOOP=1
KERNEL_OPTIONS += -DSCREEN_TILES_V=25 -DVRAM_TILES_V=26 -DFIRST_RENDER_LINE=32
KERNEL_OPTIONS += -DNO_CHAN_EXPRESSION=1
KERNEL_OPTIONS += -DMIXER_WAVES=\"$(MIX_PATH_ESC)\"

## Options common to compile, link and assembly rules
COMMON = -mmcu=$(MCU) -mrelax
# AVR-GCC 5.4 (common in Uzebox toolchains) can produce very large/broken
# links for this kernel with LTO. Keep the known-good non-LTO path default.
# LTO remains available as an explicit experiment: `make LTO=1`.
LTO ?= 0
LTO_FLAGS =
ifneq ($(LTO),0)
LTO_FLAGS += -flto
endif

## Linker flags
LDFLAGS = $(COMMON) $(LTO_FLAGS)
LDFLAGS += -Wl,-Map=$(GAME).map 
LDFLAGS += -Wl,-gc-sections
##LDFLAGS += -Wl,--section-start,.noinit=0x800100 -Wl,--section-start,.data=0x800500

## Compile options common for all C compilation units.
CFLAGS = $(COMMON) $(LTO_FLAGS)
CFLAGS += -Wall -gdwarf-2 -std=gnu99 -DF_CPU=28636360UL -Os -fsigned-char -ffunction-sections -fno-toplevel-reorder
CFLAGS += -fdata-sections -ffreestanding -fomit-frame-pointer -fmerge-all-constants -mcall-prologues
# Keep AVR-GCC 5.4's loop/dominator transforms from growing this near-full ROM.
CFLAGS += -fno-move-loop-invariants -fno-tree-dominator-opts -maccumulate-args
CFLAGS += -MD -MP -MT $(*F).o -MF dep/$(@F).d 
CFLAGS += $(KERNEL_OPTIONS)


## Assembly specific flags
ASMFLAGS = $(COMMON)
ASMFLAGS += -Wall -gdwarf-2 -DF_CPU=28636360UL -fsigned-char
ASMFLAGS += $(KERNEL_OPTIONS)
ASMFLAGS += -x assembler-with-cpp -Wa,-gdwarf2

## Intel Hex file production flags
HEX_FLASH_FLAGS = -R .eeprom

HEX_EEPROM_FLAGS = -j .eeprom
HEX_EEPROM_FLAGS += --set-section-flags=.eeprom="alloc,load"
HEX_EEPROM_FLAGS += --change-section-lma .eeprom=0 --no-change-warnings


## Objects that must be built in order to link
NETWORK_OBJECTS =
ifeq ($(WITH_UZENET),1)
NETWORK_OBJECTS += uzenet_pipe.o un_minimal.o spiram.o
endif
# Keep the wave-table alignment padding small; link order affects AVR relaxation.
OBJECTS = uzeboxSoundEngineCore.o uzeboxVideoEngineCore.o uzeboxCore.o uzeboxSoundEngine.o uzeboxVideoEngine.o frog_input.o $(NETWORK_OBJECTS) $(GAME).o

## Objects explicitly added by the user
LINKONLYOBJECTS = 

## Include Directories
INCLUDES = -I"$(KERNEL_DIR)" 
ifeq ($(WITH_UZENET),1)
INCLUDES += -I. -I"$(UZENET_FIRMWARE)/client" -I"$(UZENET_FIRMWARE)/include"
endif

## Generated resources
SOUND_DIR = ../data/sound
GRAPHICS_DIR = ../data/graphics
TITLE_MIDI = $(SOUND_DIR)/aetitle.mid
TITLE_STREAM = $(SOUND_DIR)/midiconv-output/titlesong.inc
MUSIC_CONFIG = $(SOUND_DIR)/music-compress.cfg
MUSIC_COMPRESSED = $(SOUND_DIR)/music-compressed.inc
OPT_GRAPHICS = $(GRAPHICS_DIR)/optimized.inc
RESOURCES = $(MUSIC_COMPRESSED) $(OPT_GRAPHICS)
GENERATED_RESOURCES = $(TITLE_STREAM) $(RESOURCES)

# KERNEL_OPTIONS is part of the ABI between FrogFeast and Mode 3.  In
# particular RAM_TILES_COUNT changes the RAM/flash tile-number boundary.
# GNU make does not normally rebuild objects merely because a command-line
# variable changed, so keep a content-stamped prerequisite for every object.
BUILD_CONFIG_STAMP = .frogfeast-build-config
.PHONY: FORCE_CONFIG
FORCE_CONFIG:

$(BUILD_CONFIG_STAMP): FORCE_CONFIG
	@printf '%s\n' '$(KERNEL_OPTIONS)' '$(CC) $(CFLAGS) $(ASMFLAGS)' > $@.tmp
	@if test -r $@ && cmp -s $@.tmp $@; then rm -f $@.tmp; else mv -f $@.tmp $@; fi

$(OBJECTS): $(BUILD_CONFIG_STAMP)

## Pinned host tools, built locally for a standalone checkout.
$(UZEBIN_DIR)/packrom: ../vendor/packrom/packrom.cpp
	@mkdir -p $(dir $@)
	$(CXX) -O2 $< -o $@

$(MIDICONV): ../vendor/midiconv/src-programs/midiconv.cpp $(wildcard ../vendor/midiconv/src-library/*.cpp) $(wildcard ../vendor/midiconv/include/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -O2 -I../vendor/midiconv/include ../vendor/midiconv/src-programs/midiconv.cpp ../vendor/midiconv/src-library/*.cpp -o $@

$(MCONVERT): ../vendor/mconvert/mconvert.c
	@mkdir -p $(dir $@)
	$(HOST_CC) -O2 $< -o $@

HOST_CC ?= cc

## Build
all: $(RESOURCES) $(TARGET) $(GAME).hex $(GAME).eep $(GAME).lss $(GAME).uze size

	
## Rebuild graphics resources
#../data/tileset.inc: ../data/tileset.png ../data/tileset.xml
#	$(UZEBIN_DIR)/gconvert ../data/tileset.xml

## Rebuild music resources: MIDI0 -> midiconv stream -> mconvert stream
.PHONY: music graphics-assets recover-title-midi validate-optimization validate-randomness validate-uzenet validate-mouse ram-profile ram38 ram37 local uzenet
music: $(MUSIC_COMPRESSED)
graphics-assets: $(OPT_GRAPHICS)
recover-title-midi:
	$(PYTHON) ../tools/recover_title_midi.py $(SOUND_DIR)/source/aetitle.midiconv-original.inc $(TITLE_MIDI)
validate-optimization: $(OPT_GRAPHICS)
	$(PYTHON) ../tools/validate_optimization.py
validate-randomness:
	$(PYTHON) ../tools/validate_randomness.py
validate-uzenet:
	$(PYTHON) ../tools/validate_uzenet_pipe.py
.PHONY: validate-uzenet-uart
validate-uzenet-uart: $(TARGET)
	$(PYTHON) ../tools/validate_uzenet_uart.py $(TARGET)
validate-mouse:
	$(PYTHON) ../tools/validate_mouse_input.py
.PHONY: validate-package
validate-package: $(GAME).uze
	$(PYTHON) ../tools/validate_package.py
ram-profile:
	$(MAKE) clean
	$(MAKE) RAM_TILE_PROFILE=1
ram38:
	$(MAKE) clean
	$(MAKE) RAM_TILES=38
ram37:
	$(MAKE) clean
	$(MAKE) RAM_TILES=37
local:
	$(MAKE) clean
	$(MAKE) WITH_UZENET=0
uzenet:
	$(MAKE) clean
	$(MAKE) WITH_UZENET=1

$(TITLE_STREAM): $(TITLE_MIDI) $(MIDICONV)
	@mkdir -p $(dir $@)
	$(MIDICONV) -f60 -vTitleSong $< $@

$(MUSIC_COMPRESSED): $(TITLE_STREAM) $(MUSIC_CONFIG) $(MCONVERT)
	$(MCONVERT) $(MUSIC_CONFIG)

## Lossless graphics optimization; maps use the kernel DrawMapRLE format.
$(OPT_GRAPHICS): $(GRAPHICS_DIR)/title.inc $(GRAPHICS_DIR)/stage.inc $(GRAPHICS_DIR)/numtiles.inc $(GRAPHICS_DIR)/menutiles.inc $(GRAPHICS_DIR)/highscore.inc $(GRAPHICS_DIR)/sprites.inc $(GRAPHICS_DIR)/frametable.inc $(GRAPHICS_DIR)/compfont.inc ../tools/build_optimized_graphics.py
	$(PYTHON) ../tools/build_optimized_graphics.py --graphics $(GRAPHICS_DIR) --output $@
	
## Compile Kernel files
uzeboxVideoEngineCore.o: $(KERNEL_DIR)/uzeboxVideoEngineCore.s
	$(CC) $(INCLUDES) $(ASMFLAGS) -c  $<

ifeq ($(WITH_UZENET),1)
# Generate a local mixer copy, leaving the shared kernel untouched. Both
# UART2 RX paths release PA7 in exactly the stock two-cycle padding slot.
.frogfeast-network-config: FORCE_CONFIG $(RESOURCES) $(BUILD_CONFIG_STAMP)
	$(PYTHON) ../tools/build_uzenet.py --kernel $(KERNEL_DIR) --output . --settings '$(KERNEL_OPTIONS)'

# Explicit empty recipe prevents GNU make's .S -> .s rule from overwriting
# this generated file on Windows' case-insensitive filesystem.
network_sound.s network_compat.h: .frogfeast-network-config ;

uzeboxSoundEngineCore.o: network_sound.s .frogfeast-network-config
	$(CC) $(INCLUDES) $(ASMFLAGS) -c $< -o $@
else
uzeboxSoundEngineCore.o: $(KERNEL_DIR)/uzeboxSoundEngineCore.s
	$(CC) $(INCLUDES) $(ASMFLAGS) -c  $<
endif

uzeboxCore.o: $(KERNEL_DIR)/uzeboxCore.c
	$(CC) $(INCLUDES) $(CFLAGS) -c  $<

# Requires the kernel patch-command table fix that preserves slots 9..14
# with dummy handlers when optional command families are disabled.
uzeboxSoundEngine.o: $(KERNEL_DIR)/uzeboxSoundEngine.c
	$(CC) $(INCLUDES) $(CFLAGS) -c  $< -o $@

uzeboxVideoEngine.o: $(KERNEL_DIR)/uzeboxVideoEngine.c
	$(CC) $(INCLUDES) $(CFLAGS) -c  $<

## Compile game sources
frog_input.o: ../input/frog_input.c ../input/frog_input.h
	$(CC) $(INCLUDES) $(CFLAGS) -c $< -o $@

uzenet_pipe.o: ../net/uzenet_pipe.c ../net/uzenet_pipe.h network_compat.h .frogfeast-network-config
	$(CC) $(INCLUDES) $(CFLAGS) -c $< -o $@

spiram.o: $(KERNEL_DIR)/spiram.s
	$(CC) $(INCLUDES) $(ASMFLAGS) -c $< -o $@

un_minimal.o: $(UZENET_FIRMWARE)/client/un_minimal_avr.S
	$(CC) $(INCLUDES) $(ASMFLAGS) -c $< -o $@

$(GAME).o: ../FRGFEAST.c ../net/uzenet_pipe.h ../input/frog_input.h $(OPT_GRAPHICS) $(MUSIC_COMPRESSED)
	$(CC) $(INCLUDES) $(CFLAGS) -c  $<

##Link
$(TARGET): $(OBJECTS) Makefile
	 $(CC) $(LDFLAGS) $(OBJECTS) $(LINKONLYOBJECTS) $(LIBDIRS) $(LIBS) -o $(TARGET)

%.hex: $(TARGET)
	avr-objcopy -O ihex $(HEX_FLASH_FLAGS)  $< $@

%.eep: $(TARGET)
	-avr-objcopy $(HEX_EEPROM_FLAGS) -O ihex $< $@ || exit 0

%.lss: $(TARGET)
	avr-objdump -h -S $< > $@

%.uze: $(TARGET) $(GAME).hex $(INFO) ../tools/package_rom.py $(UZEBIN_DIR)/packrom
	$(PYTHON) ../tools/check_rom_size.py $(TARGET)
	$(PYTHON) ../tools/package_rom.py --packrom $(UZEBIN_DIR)/packrom --hex $(GAME).hex --info $(INFO) --output $@

UNAME := $(shell sh -c 'uname -s 2>/dev/null || echo not')
#AVRSIZEFLAGS := -A ${TARGET}
#ifneq (,$(findstring MINGW,$(UNAME)))
#AVRSIZEFLAGS := -C --mcu=${MCU} ${TARGET}
#endif

size: ${TARGET}
	@echo
	@avr-size -C --mcu=${MCU} ${TARGET}

## Clean target
.PHONY: clean
clean:
	-rm -rf $(GENERATED_RESOURCES) $(OBJECTS) $(GAME).* dep/* *.uze obj $(BUILD_CONFIG_STAMP) $(BUILD_CONFIG_STAMP).tmp
	-rm -f .frogfeast-network-config network_sound.s network_compat.h un_minimal.o uzenet_pipe.o


## Other dependencies
-include $(shell mkdir dep 2>/dev/null) $(wildcard dep/*)

