# Ferdinator base application -> libTracker.a for the MK66 platform layer.
# Run by tools/build_firmware.sh inside the prepared CE tree (src/ holds our
# sources, the DSP core and CE's small FT812 helper; include/ is CE's
# core/include, the platform <-> application contract).
TOOLCHAIN   ?= arm-none-eabi-
PRODUCT     ?= ORIGINAL
FERD_VERSION ?= dev
BUILD_DIR   := build-MK66-$(PRODUCT)
OBJ_DIR     := $(BUILD_DIR)/obj
TARGET      := $(BUILD_DIR)/libTracker.a

SRCS := $(wildcard src/*.cpp)
CSRCS := $(wildcard src/*.c)   # fd_chips.c includes the nh/ models (one unit)
OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(SRCS)) $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(CSRCS))
DEPS := $(OBJS:.o=.d)

DEFINES  := -D__NEWLIB__ -DKINETISK -D__MK66FX1M0__ -DF_CPU=180000000 -DCPU_MK66FX1M0VMD18 \
            -DFERD_VERSION_STRING=\"$(FERD_VERSION)\"
INCLUDES := -Isrc -Iinclude
CPUFLAGS := -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb
# FPU (Cortex-M4F timings): divisions by constants become multiplications
# (VDIV is 14 cycles), no fused multiply-add (VFMA is 3 cycles, VMUL + VADD
# 2), no errno/trap/signed-zero bookkeeping. Kept apart from CXXFLAGS so
# local overrides of CXXFLAGS keep it.
MATHFLAGS := -ffp-contract=off -freciprocal-math -fno-math-errno -fno-trapping-math -fno-signed-zeros
CXXFLAGS ?= -std=gnu++20 -O2 -g -fno-common -ffunction-sections -fdata-sections \
            -ffreestanding -fno-builtin -fno-rtti -fno-exceptions -felide-constructors \
            -specs=nano.specs -Wall -Wextra -Wno-unused-parameter -MMD -MP

.PHONY: build clean
build: $(TARGET)

$(OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(TOOLCHAIN)c++ $(DEFINES) $(INCLUDES) $(CPUFLAGS) $(MATHFLAGS) $(CXXFLAGS) -c -o $@ $<

CFLAGS ?= -std=c99 -O2 -g -fno-common -ffunction-sections -fdata-sections -ffreestanding \
          -specs=nano.specs -Wall -Wextra -MMD -MP

$(OBJ_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(TOOLCHAIN)gcc $(INCLUDES) $(CPUFLAGS) $(MATHFLAGS) $(CFLAGS) -c -o $@ $<

$(TARGET): $(OBJS)
	@rm -f $@
	$(TOOLCHAIN)ar -rcs $@ $(OBJS)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
