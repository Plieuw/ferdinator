# Architecture

Ferdinator is a **stripped base firmware**: the whole Polyend Tracker
application is gone. What remains of the original firmware is Polyend's
platform layer for the original Tracker (`platforms/mk66` in Tracker CE),
linked unchanged:

- boot, clocks, external SDRAM, power button and sleep
- SGTL5000 codec and the I2S audio interrupt
- buttons, pads, pad LEDs, encoder (I2C)
- SD card (FatFs), USB
- FT812 display driver
- `runBootloader()`: hand-off to the separate bootloader chip (firmware switch)

The platform talks to "the application" through `core/include/Tracker.h` and
a few input callbacks. Ferdinator implements that contract itself
(`firmware/base/src/app.cpp`) instead of linking CE's 900 KB Tracker app.

```
dsp/                        drum machine core (C++20, no heap, host-testable)
dsp/nh/                     909 kit + Sherman component models (C99, from Plieuw/nanohardcore f2f4455)
firmware/
  ce.lock                   pinned Tracker CE commit (platform layer + contract headers)
  base/makefile             builds the application as libTracker.a
  base/src/
    app.cpp                 Tracker contract, input callbacks, power-off
    AudioFerdinator.*       I2S callback -> engine.render() -> int16, DSP load meter
    gfx.*  display.h        minimal FT812 renderer (raw display list, ROM fonts)
    ui.*  input.h           drum screen, system screen, pads/LEDs
    storage.*               /Ferdinator/*.fdp patterns, settings, /Firmware listing
test/                       host tests + demo WAVs, Cortex-M4F compile check
tools/build_firmware.sh     CE checkout -> app lib -> CE platform link -> .ptf
```

Copied from CE at build time (not stored here): `core/include/*` (contract
headers) and `core/libs/FT812/{FT812,DisplayList}.*` (display-list helper).

## Size (GCC 13 local link; CI uses GCC 10.3)

| Region | Ferdinator base | Full CE Tracker |
| :--- | ---: | ---: |
| FLASH | ~136 KB (13 %) | ~940 KB (90 %) |
| internal RAM | ~70 KB (27 %) | ~183 KB (70 %) |
| SDRAM | ~36 KB | ~15.3 MB |

## Firmware switching

Three ways back to any firmware, none of which depend on Ferdinator working
perfectly:

1. **SYSTEM screen** (CONFIG button): lists `/Firmware/PolyendTrac*.ptf`;
   INSERT twice writes `/Firmware/_fwinfo` and starts the bootloader, exactly
   like the Tracker's own *Config > Firmware update* (same platform code).
2. **Recovery pinhole** on the bottom: the bootloader runs on its own
   microcontroller and flashes the `.ptf` in `/Firmware/`. Ferdinator never
   touches it.
3. Any firmware flashed this way can flash Ferdinator again.

## Real-time rules

- The platform's I2S interrupt calls `updateAudioBuffers()` for 128 samples
  (2.9 ms); `render()` runs there. No allocation, locks or SD access.
- UI -> audio: single-byte/float stores into the pattern plus a lock-free
  queue for pad hits and transport.
- Sequencer timing is counted in samples; drawing cannot move a hit.
- DSP is written in "chip" form for the MK66 (see below): component models
  are kept as references (`*_tick`, `bd909_tick_ref`, `dsp/nh/sherman.c`,
  `BossDrive::process`, `MackieGain::process`) and the engine runs folded
  block versions. Host tests compare chip and reference.

## The MK66 as a DSP chip

- Cortex-M4F at 180 MHz: single-precision FPU (no double), VADD/VMUL 1
  cycle, VFMA 3, VDIV/VSQRT 14, VLDR/VSTR 2; DSP extension (USAT/SSAT,
  SIMD 16-bit). Budget at 44.1 kHz: ~4080 cycles per sample.
- Flags (`MATHFLAGS` in `firmware/base/makefile`, also used by the tests):
  `-ffp-contract=off` (no VFMA), `-freciprocal-math` (constant divisions
  become multiplications), `-fno-math-errno -fno-trapping-math
  -fno-signed-zeros`.
- `dsp/fd_chips.c` compiles the `nh/` voice models as one unit and gives
  each voice a block runner with its state in locals (= FPU registers);
  `Kit::run()` is one call per run between hits.
- Tables: shared saturator (`fd_sat_lut`), sine (`gSin`), SD-1/OD-1 feedback
  and Mackie transfer curves on the log-converter axis (`logTableLookup`),
  all in SRAM_U (`.bss` of libTracker, zero wait state). Code stays in
  flash behind the 8 KB code cache: block processing runs each loop 128
  times per fetch, so the misses cost ~1 % (estimate); SRAM_L (21 KB free,
  shared with the platform) is left alone.
- Measuring: `make -C test/m4 run` (instructions per sample with SysTick in
  QEMU mps2-an386) and `make -C test/m4 cycles` (QEMU trace weighted with
  M4 timings, per function; `LINES_FOR=fn` per source line). Not hardware:
  the Tracker's DWT meter on the SYSTEM screen is the real number.
- Audio callbacks can arrive before `init()`; they output silence until the
  engine is ready.

## Storage

`/Ferdinator/pattern_1..8.fdp`, `session.fdp` (saved at power-off and before
flashing, loaded at boot), `settings.bin`. Raw `fd::Pattern` + FNV-1a
checksum; written to a `.tmp` file and renamed, and every load is validated
into a staging buffer first, so a bad file is never loaded half.
