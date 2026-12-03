# Xbox build: nxdk, and the OpenGL ES 1.1 port nxdk-gles11 for the graphics. In a Linux
# shell (WSL on Windows) with clang and lld, nxdk built in NXDK_DIR (its tools cxbe and
# extract-xiso included) and a checkout of https://github.com/Ryzee119/nxdk-gles11 in
# GLES11_DIR:
#
#   make -C runtime/platform/xbox                 build/xbox/retro.iso, a disc image
#   make -C runtime/platform/xbox BOOT=island     the disc starts in that scene
#   make -C runtime/platform/xbox LOG=1 BUILD=../../../build/xbox_log
#                                                 a test build that prints to the serial port
#
# build/xbox/disc/ is what goes onto the disc: default.xbe and the scene packages in data/.
# They are read from there, so only the scene that is shown takes up memory. Export them
# first on the PC side (make packages), or point PACKAGES at another directory. The folder
# can also be copied to the hard disk of a console as it is.

ROOT       := ../../..
BUILD      ?= $(ROOT)/build/xbox
PACKAGES   ?= $(ROOT)/build/pkg/xbox
NXDK_DIR   ?= $(HOME)/nxdk/nxdk
GLES11_DIR ?= $(HOME)/nxdk-gles11
BOOT       ?= main_menu
DISC       := $(BUILD)/disc

ifeq ($(wildcard $(NXDK_DIR)/bin/nxdk-cc),)
$(error nxdk is not in NXDK_DIR ($(NXDK_DIR)): build it there, or set NXDK_DIR)
endif
ifeq ($(wildcard $(GLES11_DIR)/include/GLES/gl.h),)
$(error nxdk-gles11 is not in GLES11_DIR ($(GLES11_DIR)): clone it there, or set GLES11_DIR)
endif

# nxdk's compiler and linker scripts find the rest of nxdk through NXDK_DIR.
export NXDK_DIR
CC    := $(NXDK_DIR)/bin/nxdk-cc
LINK  := $(NXDK_DIR)/bin/nxdk-link
AR    := $(NXDK_DIR)/bin/nxdk-lib
CXBE  := $(NXDK_DIR)/tools/cxbe/cxbe
XISO  := $(NXDK_DIR)/tools/extract-xiso/build/extract-xiso

SRC := $(patsubst $(ROOT)/runtime/%,%,$(wildcard $(ROOT)/runtime/core/*.c $(ROOT)/runtime/game/*.c $(ROOT)/runtime/game/gen/*.c)) \
       main.c platform/xbox/xbox_system.c platform/xbox/xbox_gl.c
HEADERS := $(wildcard $(ROOT)/runtime/core/*.h $(ROOT)/runtime/game/*.h $(ROOT)/runtime/game/gen/*.h $(ROOT)/runtime/platform/xbox/*.h \
                    $(ROOT)/runtime/third_party/*/*.h)
# The packages, and the music files that are streamed next to them.
RPKS := $(wildcard $(PACKAGES)/*.rpk $(PACKAGES)/*.wav)

# nxdk's headers and SDL's are the system's: their warnings are not this program's.
CFLAGS := -O2 -std=gnu11 -Wall -Wextra -Wdouble-promotion \
          -isystem $(NXDK_DIR)/lib/sdl/SDL2/include -DXBOX -isystem $(GLES11_DIR)/include \
          -DRR_DATA_DIR='"D:/data"'

# Test builds: INPUT_SCRIPT='60:ui_accept,90:accelerate:2000' compiles scripted input in
# (see rr_input_set_script). Use a separate BUILD directory for them.
ifneq ($(INPUT_SCRIPT),)
CFLAGS += -DRR_INPUT_SCRIPT='"$(INPUT_SCRIPT)"'
endif

# START_SCENE=features starts with another scene than main_menu when data/boot.txt is
# missing; BOOT=features is the usual way.
ifneq ($(START_SCENE),)
CFLAGS += -DRR_START_SCENE='"$(START_SCENE)"'
endif

# FPS=1 prints the rate the game runs at every 120 frames. The counter of an emulator
# shows the emulator's rate, not the game's.
ifneq ($(FPS),)
CFLAGS += -DRR_PRINT_FPS
endif

# LOG=1 sends what the program prints to the first serial port (see xbox_log.h); xemu
# writes it into a file when it is started with
#   -device lpc47m157 -serial file:<file>
# Without it the output goes nowhere.
ifneq ($(LOG),)
SRC    += platform/xbox/xbox_log.c
CFLAGS += -include $(ROOT)/runtime/platform/xbox/xbox_log.h
endif

OBJS := $(patsubst %.c,$(BUILD)/obj/%.obj,$(SRC))

.PHONY: all xbe iso clean

all: iso

# The options of the last build of this BUILD directory. When they change (another
# INPUT_SCRIPT, FPS, LOG), everything is compiled again; make would not notice.
FLAGS_FILE := $(BUILD)/cflags.txt
ifneq ($(file <$(FLAGS_FILE)),$(CFLAGS))
$(shell mkdir -p $(BUILD))
$(file >$(FLAGS_FILE),$(CFLAGS))
endif

# Box2D, the engine behind RigidBody2D: it is C17 and has its own warnings, so it has a
# rule of its own. Its SIMD paths are off, and it runs on the one thread of the runtime.
# The compiler poses as Microsoft's for the Xbox's Windows-like target; Box2D would then
# want Microsoft's own headers and Windows' threads and timers, so it is told otherwise:
# it takes its fallbacks for an unknown system, which run without threads.
BOX2D      := $(ROOT)/runtime/third_party/box2d
BOX2D_OBJS := $(patsubst $(BOX2D)/src/%.c,$(BUILD)/box2d/%.obj,$(wildcard $(BOX2D)/src/*.c))
BOX2D_DEPS := $(wildcard $(BOX2D)/src/*.h $(BOX2D)/src/*.inl $(BOX2D)/include/box2d/*.h)

$(BUILD)/box2d/%.obj: $(BOX2D)/src/%.c $(BOX2D_DEPS)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu17 -O2 -w -U_MSC_VER -U_WIN32 -DNDEBUG -DBOX2D_DISABLE_SIMD -I$(BOX2D)/include -I$(BOX2D)/src -c $< -o $@

# nxdk-gles11, compiled here as its own CMake build would. The chip reads vertices from
# memory that the port copies them into for each draw, in a ring that has to hold two
# frames of them: 8 MB instead of its 2. The upstream port has its staging ring in
# lib/arena; an older one has cglm in lib/cglm. What a checkout does not have is skipped.
GLES11_SRC := $(wildcard $(GLES11_DIR)/*.c $(GLES11_DIR)/lib/swizzle/swizzle.c $(GLES11_DIR)/lib/arena/arena.c \
                         $(GLES11_DIR)/lib/cglm/src/*.c)
GLES11_OBJS := $(patsubst $(GLES11_DIR)/%.c,$(BUILD)/gles11/%.obj,$(GLES11_SRC))
GLES11_DIRS := $(GLES11_DIR) $(GLES11_DIR)/include $(GLES11_DIR)/lib/xgu $(GLES11_DIR)/lib/arena \
               $(GLES11_DIR)/lib/stb $(GLES11_DIR)/lib/swizzle $(GLES11_DIR)/lib/cglm/include
GLES11_DEFS := -DCGLM_STATIC -DARENA_DISABLE_VSNPRINTF -DARENA_ALIGNMENT_SIZE=31 \
               '-DGLI_STAGING_ARENA_SIZE=(8 * 1024 * 1024)'
GLES11_FLAGS := -O2 -std=gnu11 -w $(addprefix -I,$(GLES11_DIRS)) $(GLES11_DEFS)

# xbox_gl.c reaches into the port's context for its staging ring (see staging_room there),
# so it is compiled with the port's folders and settings: the struct has to be laid out
# as the port's own sources see it.
$(BUILD)/obj/platform/xbox/xbox_gl.obj: CFLAGS += $(addprefix -isystem ,$(GLES11_DIRS)) $(GLES11_DEFS)

$(BUILD)/gles11/%.obj: $(GLES11_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(GLES11_FLAGS) -c $< -o $@

$(BUILD)/libGLESv1_CM.lib: $(GLES11_OBJS)
	$(AR) -out:$@ $^

$(BUILD)/obj/%.obj: $(ROOT)/runtime/%.c $(HEADERS) $(BOX2D_DEPS) $(FLAGS_FILE)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# The libraries of nxdk that the program uses, as nxdk's own Makefile links an SDL
# program. D: is mounted before main (automount_d). The main thread gets a stack of 1 MB
# instead of nxdk's 64 KB.
NXDK_LIBS := $(addprefix $(NXDK_DIR)/lib/,xboxkrnl/libxboxkrnl.lib libpdclib.lib winmm.lib libwinapi.lib \
             libnxdk_hal.lib libnxdk.lib libnxdk_automount_d.lib libpbkit.lib nxdk_usb.lib libxboxrt.lib \
             libSDL2.lib)

$(BUILD)/main.exe: $(OBJS) $(BOX2D_OBJS) $(BUILD)/libGLESv1_CM.lib
	$(LINK) -include:_automount_d_drive -stack:1048576 -out:$@ $(OBJS) $(BOX2D_OBJS) \
	    $(BUILD)/libGLESv1_CM.lib $(NXDK_LIBS)

$(DISC)/default.xbe: $(BUILD)/main.exe
	@mkdir -p $(DISC)
	$(CXBE) -OUT:$@ '-TITLE:Retro Runtime' $<

xbe: $(DISC)/default.xbe

# Made every time, as BOOT may be another one.
iso: $(DISC)/default.xbe $(RPKS)
	@test -n "$(RPKS)" || { echo "no packages in $(PACKAGES); run 'make packages' on the PC side first"; exit 1; }
	rm -rf $(DISC)/data
	@mkdir -p $(DISC)/data
	cp $(RPKS) $(DISC)/data/
	@# The scene the game starts in.
	echo "$(BOOT)" > $(DISC)/data/boot.txt
	$(XISO) -c $(DISC) $(BUILD)/retro.iso

clean:
	rm -rf $(BUILD)
