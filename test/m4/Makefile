# Ferdinator DSP on a Cortex-M4F in QEMU (mps2-an386), built with the
# firmware's compiler flags:
#   make -C test/m4 run      executed instructions per sample (SysTick + -icount)
#   make -C test/m4 cycles   cycle estimate: QEMU trace weighted with Cortex-M4
#                            timings (cycles.py); LINES_FOR=<function> breaks a
#                            function down by source line
# Instruction counts and cycle estimates, not a hardware measurement: flash
# wait states are not modelled. The Tracker's own DSP meter has the last word.
ARM ?= arm-none-eabi-
CPU := -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb
FLAGS ?= -g -O2 -fno-builtin -ffp-contract=off -freciprocal-math -fno-math-errno -fno-trapping-math -fno-signed-zeros
# (-ffreestanding as in the firmware breaks GCC 13 <cmath>; -fno-builtin is the one that matters)
DSP := ../../dsp
SRCS := $(wildcard $(DSP)/*.cpp) ../out/fd_rom909.cpp bench.cpp
CSRCS := $(wildcard $(DSP)/*.c) start.c
OUT ?= out

.PHONY: run clean cycles
$(OUT)/bench.elf: $(SRCS) $(CSRCS) m4.ld ../out/fd_rom909.cpp $(wildcard $(DSP)/*.h $(DSP)/nh/*.h)
	@mkdir -p $(OUT)
	for f in $(abspath $(SRCS)); do $(ARM)g++ $(CPU) $(FLAGS) -std=gnu++20 -fno-rtti -fno-exceptions -I$(abspath $(DSP)) \
	  -c $$f -o $(OUT)/$$(basename $$f .cpp).o || exit 1; done
	cd $(OUT) && for f in $(abspath $(CSRCS)); do $(ARM)gcc $(CPU) $(FLAGS) -I$(abspath $(DSP)) -std=c99 -c $$f -o c_$$(basename $$f .c).o || exit 1; done
	$(ARM)g++ $(CPU) --specs=rdimon.specs -T m4.ld -nostartfiles $(OUT)/*.o -Wl,--gc-sections -lrdimon -o $@ \
	  $$($(ARM)gcc $(CPU) --specs=rdimon.specs -print-file-name=rdimon-crt0.o) \
	  $$($(ARM)gcc $(CPU) -print-file-name=crti.o) $$($(ARM)gcc $(CPU) -print-file-name=crtn.o)

run: $(OUT)/bench.elf
	timeout 600 qemu-system-arm -M mps2-an386 -nographic -icount shift=0 \
	  -semihosting-config enable=on,target=native -kernel $< 

clean:
	rm -rf out

# Cycle estimate (Cortex-M4 timings over a QEMU trace): make cycles
CASES ?= 0 1 2 3
BLOCKS ?= 6
../out/fd_rom909.cpp:
	$(MAKE) -C .. out/fd_rom909.cpp

cycles: $(OUT)/bench.elf
	@for c in $(CASES); do \
	  $(ARM)g++ $(CPU) $(FLAGS) -std=gnu++20 -fno-rtti -fno-exceptions -I$(DSP) -DCASE=$$c -DBLOCKS=$(BLOCKS) -c cyc.cpp -o $(OUT)/cyc.o.tmp && \
	  $(ARM)g++ $(CPU) --specs=rdimon.specs -T m4.ld -nostartfiles $$(ls $(OUT)/*.o | grep -v bench.o) $(OUT)/cyc.o.tmp -Wl,--gc-sections -lrdimon -o $(OUT)/cyc$$c.elf \
	    $$($(ARM)gcc $(CPU) --specs=rdimon.specs -print-file-name=rdimon-crt0.o) $$($(ARM)gcc $(CPU) -print-file-name=crti.o) $$($(ARM)gcc $(CPU) -print-file-name=crtn.o) && \
	  timeout 900 qemu-system-arm -M mps2-an386 -nographic -semihosting-config enable=on,target=native \
	    -d in_asm,exec,nochain -D $(OUT)/trace$$c.log -kernel $(OUT)/cyc$$c.elf >/dev/null && \
	  ARM=$(ARM) python3 cycles.py $(OUT)/trace$$c.log $(OUT)/cyc$$c.elf $$(( $(BLOCKS) * 128 )) "case $$c" && rm -f $(OUT)/trace$$c.log || exit 1; \
	done
