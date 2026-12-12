# Notes for agents working on Ferdinator

- Target: **original Polyend Tracker (MK66, Cortex-M4F 180 MHz) only**.
- Ferdinator is a stripped base firmware: our own application
  (`firmware/base/src`) on Polyend's unchanged MK66 platform layer, fetched
  from the Tracker CE commit in `firmware/ce.lock`. Read `docs/architecture.md`.
- Never modify the platform layer or anything around the bootloader. The
  firmware switch must keep using `Platform::runBootloader()`.
- `make -C test` must pass before every push; `make -C test arm-check`
  compiles `dsp/` for the M4F with `-Werror -Wdouble-promotion`.
- Full build: `tools/build_firmware.sh` (GCC 10.3, as in CI).
  `SETUP_ONLY=1` prepares `build/tracker-ce/ferdinator-app` without building.
- Audio path: no heap, locks, SD access or `double`. Audio callbacks can come
  before `init()`. No divisions in per-sample loops (VDIV = 14 cycles on the
  M4F); check DSP changes with `make -C test/m4 cycles` (QEMU + M4 timings).
- `dsp/nh/*.c` are compiled only through `dsp/fd_chips.c` (one unit).
- One display frame holds ~2040 words (RAM_DL 8 KB); rings show at most 32
  steps each.
- `.ptf` names: `PolyendTrac*`, at most 31 characters.
- Pattern file format = raw `fd::Pattern`; bump `kPatternVersion` when it changes.
- Nothing is verified on hardware until the owner reports it; say so.
