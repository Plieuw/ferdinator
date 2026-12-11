# Architecture

```
dsp/                      platform-independent drum machine (C++20, no heap)
  fd_dsp.*                sine table (compile-time, in flash), SVF, one-pole, noise, soft clip
  fd_voices.*             8 synthesized voices, 6 uniform parameters each
  fd_dist.*               per-instrument 6-stage distortion chain
  fd_pattern.*            pattern model: 1-8 bars, Euclid + manual steps, p-locks
  fd_engine.*             sequencer + voices + chains + mixer, render() per block
test/                     host tests (make -C test) + demo WAVs, ARM compile check
firmware/
  ce.lock                 pinned Polyend Tracker CE commit
  patches/*.patch         the only changes to CE files (3 small hooks)
  overlay/                new files dropped into the CE tree
    core/AudioEngine/AudioFerdinator.*      audio-graph node + engine instance
    core/interface/ferdinator/*             the screen, pads, buttons, controls
tools/build_firmware.sh   CE checkout + patches + overlay + dsp -> .ptf
```

## Why an overlay instead of a fork

The CE tree is ~100 MB and moves fast. Keeping only our files plus three tiny
patches makes it obvious what Ferdinator changes, keeps CE code out of this
repository, and makes moving to a newer CE commit a one-line change in
`firmware/ce.lock` (plus re-checking the patches).

## Hooks into Tracker CE

1. `mtAudioEngine.cpp` — `ferdinatorAudioInit()` connects the drum engine to
   final-mixer input 6 (`kNesEmulatorSound`, unused since the NES emulator was
   removed) and sets its gain to 1.
2. `modulesBase.cpp` — `InputProcessor::processButtonsInput()` first offers
   every button event to `cFerdinator::handleGlobalButton()` (SHIFT + PERFORMANCE).
3. `interface.h` — two read-only accessors for that hook.

## Real-time rules

- `render()` runs in the audio interrupt every 128 samples (2.9 ms).
- No allocation, no locks, no file access in the audio path.
- UI → audio: single-byte/float stores into the pattern, plus a 32-entry
  single-producer queue for pad hits and transport.
- Sequencer timing is counted in samples inside `render()`; the display only
  reads status, so screen redraws cannot move a hit.
- When nothing plays, `AudioFerdinator::update()` returns without allocating
  blocks: zero CPU and the mixer treats the input as silence.

## Memory (original Tracker)

| What | Where | Size |
| :--- | :--- | ---: |
| `ferdEngine` (voice + chain state) | internal SRAM `.bss` | ~1.9 KB |
| `ferdPattern` | external SDRAM (`__NOINIT(EXTERNAL_RAM)`) | ~9.6 KB |
| sine table | flash (`constexpr`) | 4 KB |
| code | flash | ~20 KB |

`AudioMemory(70)` is unchanged: raising it overflows the SRAM_L region on the
MK66 link. The node needs 2 blocks per update and skips a block when none are
free.

## CPU

`AudioFerdinator` measures its own cycles with the DWT counter and shows the
load in the panel header (`DSP %`). Budget per block at 180 MHz: ~522k cycles.
Real numbers must come from the hardware test.
