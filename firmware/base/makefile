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
OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

DEFINES  := -D__NEWLIB__ -DKINETISK -D__MK66FX1M0__ -DF_CPU=180000000 -DCPU_MK66FX1M0VMD18 \
            -DFERD_VERSION_STRING=\"$(FERD_VERSION)\"
INCLUDES := -Isrc -Iinclude
CPUFLAGS := -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb
CXXFLAGS ?= -std=gnu++20 -O2 -g -fno-common -ffunction-sections -fdata-sections \
            -ffreestanding -fno-builtin -fno-rtti -fno-exceptions -felide-constructors \
            -specs=nano.specs -Wall -Wextra -Wno-unused-parameter -MMD -MP

.PHONY: build clean
build: $(TARGET)

$(OBJ_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(TOOLCHAIN)c++ $(DEFINES) $(INCLUDES) $(CPUFLAGS) $(CXXFLAGS) -c -o $@ $<

$(TARGET): $(OBJS)
	@rm -f $@
	$(TOOLCHAIN)ar -rcs $@ $(OBJS)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
