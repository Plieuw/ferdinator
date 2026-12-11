# Host tests for the DSP core. Uses the system C++ compiler.
CXX ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Werror -I../dsp -ffp-contract=off
SRCS := host_test.cpp $(wildcard ../dsp/*.cpp)

.PHONY: test clean arm-check fw-frame
test: out/host_test
	cd . && ./out/host_test

out/host_test: $(SRCS) $(wildcard ../dsp/*.h)
	@mkdir -p out
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) -lm

# Compile the DSP core for the MK66 (Cortex-M4F) with the firmware's flags,
# so warnings and FPU issues show up without building the whole Tracker.
ARM ?= arm-none-eabi-
ARM_EXTRA ?= -ffreestanding
arm-check:
	@mkdir -p out/arm
	for f in ../dsp/*.cpp; do \
	  $(ARM)g++ -std=gnu++20 -O2 -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb \
	    $(ARM_EXTRA) -fno-rtti -fno-exceptions -Wall -Wextra -Werror -Wdouble-promotion \
	    -I../dsp -c $$f -o out/arm/$$(basename $$f .cpp).o || exit 1; \
	done
	$(ARM)size out/arm/*.o

# Base firmware UI on a PC with fake hardware: every screen must fit the
# FT812 display list. Needs the app tree from SETUP_ONLY=1 tools/build_firmware.sh.
APP ?= ../build/tracker-ce/ferdinator-app
fw-frame:
	@mkdir -p out
	python3 fw/gen_fakes.py $(APP)/include/Platform.h $(APP)/include/DisplayDriver.h > out/fakes.h
	$(CXX) -std=c++20 -O1 -w -Iout -I$(APP)/src -I$(APP)/include -DFERD_VERSION_STRING='"host"' \
	  -o out/frame_test fw/frame_test.cpp $(APP)/src/ui.cpp $(APP)/src/gfx.cpp $(APP)/src/storage.cpp \
	  $(APP)/src/FT812.cpp $(APP)/src/DisplayList.cpp $(wildcard ../dsp/*.cpp)
	./out/frame_test

clean:
	rm -rf out
