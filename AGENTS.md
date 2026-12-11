# Notes for agents working on Ferdinator

- Target: **original Polyend Tracker (MK66, Cortex-M4F 180 MHz) only**. Never
  assume Tracker+ / Mini APIs.
- Read `docs/architecture.md` first. CE code is not in this repo: it is
  fetched at the commit in `firmware/ce.lock`; our changes are
  `firmware/patches/*.patch` + `firmware/overlay/` + `dsp/`.
- `make -C test` must pass before every push (host tests + demo WAVs).
  `make -C test arm-check` compiles `dsp/` for the M4F with `-Werror`.
- Full firmware: `tools/build_firmware.sh` (needs arm-none-eabi GCC 10.3, as
  in CI). `SETUP_ONLY=1` prepares the patched CE tree without building.
- To change a CE file: edit it in a prepared tree, then regenerate the patch
  with `git -C build/tracker-ce diff -- <files> > firmware/patches/...`.
  Keep patches small; prefer new overlay files.
- Audio path rules: no heap, no locks, no SD access, no `double`
  (`-Wdouble-promotion` is on in arm-check).
- Internal SRAM is nearly full on the MK66 (SRAM_L boundary assert). Put
  large, rarely touched data in `__NOINIT(EXTERNAL_RAM)`, tables in flash.
- One display frame holds ~2040 words; the ring view is capped at 32 steps per
  ring for that reason.
- `.ptf` names must start with `PolyendTrac` and be at most 31 characters.
- Nothing is verified on hardware until the owner reports it; say so.
