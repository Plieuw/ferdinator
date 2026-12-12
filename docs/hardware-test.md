# Hardware test build — Ferdinator 0.10b

For the **original Polyend Tracker (MK66)** only. This is a stripped base
firmware: the Tracker application is gone, the device boots straight into the
drum machine. Polyend's low-level layer (boot, audio, pads, SD, display,
bootloader hand-off) is kept unchanged.

## 909 hat and cymbal samples

The TR-909's hi-hats and cymbals are samples, so Ferdinator plays the
original 909 ROM samples for them (built into the firmware, see
`firmware/samples/909/SOURCE.md`), like the machine does: a ROM player whose
clock follows TUNE, the 909 VCA with DECAY, closed hat choking the open hat,
accent from velocity, TONE as a low-pass below the middle position.

Optional: WAV files in **`/Ferdinator/909/`** on the SD card replace the
built-in ones. They are sorted by name (case does not matter): `crash`,
`ride`, `oh`/`open` (open hat), `hh`/`ch`/`closed`/`hat` (closed hat); the
longest file per kind is used. 16- or 24-bit PCM, any rate, up to 4 s.

## Before flashing

Put a known-good firmware next to Ferdinator in `/Firmware/` on the SD card,
e.g. the official firmware or a Tracker CE release (`PolyendTracker_*.ptf`).
That is your way back.

## Flashing

1. Download `PolyendTracker_FERD_0.10b.ptf` (artifact `ferdinator-firmware` of
   the latest green **Build Ferdinator** run, inside a zip).
2. Copy it to `/Firmware/`.
3. On the Tracker: **Config > Firmware > Firmware update**, pick the file.

## Going back to another firmware

- **From Ferdinator**: press **CONFIG** → SYSTEM screen → UP/DOWN to the
  firmware under *SWITCH FIRMWARE* → **INSERT**, then **INSERT** again to
  confirm. The pattern is saved first.
- **If Ferdinator does not start**: leave only the known-good `.ptf` in
  `/Firmware/`, power on, press the recessed pinhole on the bottom with a
  paperclip. The bootloader (its own chip) flashes it.

Your Tracker projects and samples on the SD card are not touched.

## Drum screen

Left: the circle, one ring per instrument (outer = kick). Right: the page
fields and the **step grid** of the selected instrument: 4 rows of 16 = one
row per bar. In the grid:

| Mark | Meaning |
| :--- | :--- |
| filled orange cell | gate from the Euclidean generator |
| filled white cell | gate set by hand |
| red top on a cell | accent |
| cyan foot | alternate sound |
| green corner | p-lock on that step |
| small dash | no gate (dark red: Euclidean hit muted by hand) |
| red frame / green frame | playhead / cursor |

On the circle, accents are larger red dots.

New patterns are **4 bars = 64 steps**.

### Pads

**Matrix layer (default)** — the whole 12 × 4 pad field is the distortion
matrix of the selected instrument, as in the first objective:

| Columns | 1–2 | 3–4 | 5–6 | 7–8 | 9–10 | 11–12 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| effect | SD-1 | MACKIE | FOLD | OD-1 | FM | CRUSH |

Row 1 (top) = subtle, row 4 (bottom) = maximum. Press the lit pad again to
switch that effect off. The LEDs show each effect's level as a bar from the top.

**Play layer** — hold **SHIFT**, or press **PERFORMANCE** to latch it:

| | columns 1–8 | columns 9–12 |
| :--- | :--- | :--- |
| row 1 | play + select instruments 1–8 | HITS − / HITS + / ROTATE − / ROTATE + |
| row 2 | the same with their alternate sound | LENGTH − / LENGTH + / EUCLID on-off |
| row 3 | pattern length 1–8 bars | |
| row 4 | mute 1–8 | |

The pads are not velocity sensitive on the original Tracker; a pad hit uses
the track's VELOCITY.

The Tracker's buttons keep their meaning. Each page puts its fields on the 8
screen buttons; the encoder changes the selected field.

| Button | Function |
| :--- | :--- |
| PATTERN | rhythm page: LENGTH HITS ROTATE EUCLID PROB SWING BARS BPM |
| PARAMS | sound page: LEVEL TUNE DECAY TONE CHAR PAN VELOCITY ACCENT |
| FX | press repeatedly: DISTORTION (SD-1 MACKIE FOLD OD-1 FM CRUSH, 0–4, same as the pads) → SHERMAN 1 → SHERMAN 2 |
| VOL | step page: velocity, probability, accent and alt sound of the cursor step |
| MASTER | BPM, MASTER LEVEL, VOLUME, BARS |
| FILE | SYSTEM screen at the pattern slots |
| CONFIG | SYSTEM screen (volume, slots, firmware switch) |
| PERFORMANCE | latch the play layer of the pads on/off |
| INSTR / UP / DOWN | next / previous instrument (SHIFT+INSTR = previous) |
| NOTE | alternate sound on the cursor step |
| LEFT / RIGHT | step cursor; SHIFT: jump a bar |
| INSERT | step on/off; SHIFT: accent |
| DELETE | clear step |
| COPY / SHIFT+COPY | copy / paste the selected track's steps |
| PLAY / REC | play-stop / live recording |
| SHIFT + encoder | on a sound field: p-lock on the cursor step |
| power, hold 1.5 s | save session and switch off |

## SYSTEM screen

VOLUME (encoder), PATTERN SLOT 1–8 (encoder), SAVE / LOAD (INSERT), NEW
PATTERN (INSERT twice), the firmware list (UP/DOWN, INSERT twice). CONFIG,
FILE, PATTERN, PARAMS or screen button 8 returns.

## What to test and report

1. Boots into Ferdinator? Splash, then the drum screen, sound on headphones/out.
2. Pads, LEDs, buttons, encoder do what the tables say.
3. Kick / snare / hihat sound; distortion matrix per instrument.
4. Euclid pads, INSERT, bars, circle view.
5. **DSP %** at the top right: highest value with all voices + distortion.
6. SAVE to a slot, power off (hold), power on: session back?
7. **Firmware switch** from the SYSTEM screen to your original firmware, and
   back to Ferdinator.

## Fixed in 0.3b

- No sound in 0.2b: the codec routed the DAC through its own DSP block,
  which was switched off. Now I2S goes straight to the DAC.
- Buttons follow the Tracker's labels (table above).

## New in 0.4b

- 64 steps (4 bars) by default.
- Step grid with gate, accent, alt and p-lock marks; clearer circle.
- Whole pad field = distortion matrix (top row subtle); instruments on the
  play layer (SHIFT / PERFORMANCE).

## New in 0.5b

- **909 kit, component models** from `nanohardcore` (built from the TR-909
  service notes): bass drum fully component-level (envelope capacitors with
  diode charge paths, integrator VCO + Schmitt, diode shaper, Q12 VCA,
  Sallen-Key attack); snare a simplified component model; hats, clap, rim,
  toms, ride/crash and cowbell as 909 voicings of a shared metal/noise core.
  Sound parameters follow the 909 knobs (KICK: TUNE DECAY ATTACK + sweep
  DEPTH; SNARE: TUNE TONE SNAPPY; "-" = not used by that voice).
  Velocity drives the 909 accent.
- **MACKIE** replaces GAIN in the matrix: the Mackie 1202-VLZ PRO line preamp
  (TRIM, two-step rail clipping of the U7 legs) and the GAIN amp U40A,
  component-level; level 1 = just clipping, 4 = TRIM and GAIN fully up.
- **Sherman Filterbank 2** on the master (FX → SHERMAN 1/2): two
  switched-capacitor filters, HARMONICS sync, resonance, ADSR gated by an
  instrument (GATE) or every hit. Cutoff ceiling 6 kHz for now (CPU).
- Patterns from 0.4b cannot be loaded (file version 2).

## New in 0.6b

- **SD-1** replaces DRIVE: the clipping stage of a Boss SD-1 Super
  OverDrive as a component model (gain leg 4.7k + 47n, DRIVE 1M(A) with
  51p, asymmetric 1SS133 diodes in the feedback loop: 2 one way, 1 the
  other), solved per sample. TONE is fixed at a middle low-pass (assumed
  value, not from a schematic).
- **TUBE** replaces WARP: a 12AX7 common-cathode stage (B+ 250 V, Ra 100k,
  Rk 1.5k bypassed, Koren triode model), load line solved at start-up.
  Grid conduction is a simplified soft clamp.
- Levels 1–4 are calibrated so a full-scale hit peaks around the dry level.

## New in 0.7b

- **OD-1** replaces TUBE: the Boss OD-1 clipping amp, same component model
  as the SD-1 (it is its predecessor) plus the RC3403A crossover distortion
  and a fixed output low-pass instead of TONE. OD-1 values that differ from
  the SD-1 are assumed; with an OD-1 schematic they can be made exact.

## New in 0.8b

- Hi-hats, ride and crash play 909 samples (see above).

## New in 0.9b

- The 909 ROM samples are built into the firmware; no SD card step needed.

## New in 0.10b

- **Crash on velocity**: on the CYMBAL track a step plays the ride, and an
  accented step whose velocity goes above full (velocity × accent > 127)
  plays the crash. ALT still forces the crash. Crash steps get the cyan foot
  in the step grid; on the STEP page the ALT field reads CRASH.

## New in 0.11b

- **Less DSP load** ("chip" forms instead of loose component models; the
  sound stays the same within measurement):
  - Bass drum: the component network folded into merged tables (pitch,
    gain and click per sample from one look-up) — ~3.5× cheaper, within
    ~78 dB of the component model.
  - Engine renders per 128-sample block (hits at their exact sample
    offset), distortion chain per block, settings glide once per block.
  - SD-1 / OD-1: the diode + DRIVE feedback is solved once at start-up into
    a table; per sample one look-up instead of a Newton solve. Harmonics
    match the old model within ~0.5 dB.
  - Mackie gain without the oversampling-free anti-alias (ADAA) step.
  - Sherman: one integrated filter chip (two state-variable filters at
    audio rate, sample-and-hold + clock bleed only where the real clock
    would drop below the sample rate) instead of the event-based
    switched-capacitor model — ~4–5× cheaper.
- PC measurement (x86 proxy, not the Tracker): worst case 8 voices with two
  distortion stages each + Sherman went from ~1590 to ~530 ns/sample;
  default groove ~160 → ~70 ns/sample. **Check the DSP % on the Tracker.**

## New in 0.12b

- **Written for the MK66 chip** (Cortex-M4F, 180 MHz, single-precision FPU,
  DSP instructions, 8 KB flash cache, SRAM_L/SRAM_U):
  - No divisions in the sample loops: VDIV costs 14 cycles on the M4F.
    Constant divisions become multiplications (compiler flag), the rest are
    precomputed or replaced by tables (the master saturator was two VDIVs
    per sample).
  - No fused multiply-add: on the M4F VFMA takes 3 cycles, VMUL + VADD 2.
  - Every voice is a "chip" that renders a run of samples with its state
    in FPU registers (one call per run instead of one per sample).
  - One shared saturator table for the master, the bass drum's IC11a and
    the Sherman's tube stage.
  - Table addresses in fixed point, clamped with the USAT instruction;
    sine as a DDS (phase bits masked to the table).
  - Log-converter tables: the SD-1/OD-1 diode feedback and the whole Mackie
    preamp (it has no memory) are one table read per sample, addressed by
    the float's bit pattern (exponent bits = log2).
  - Sherman: envelope, glide and filter coefficients at a control rate
    (every 8 samples), audio path per sample.
  - One DC blocker for the distortion bus instead of one per chain.
  - Hot tables in SRAM_U (zero wait state), not in flash: the 8 KB code
    cache stays for code. The internal SRAM_L is not touched.
- Cycle estimate on a Cortex-M4F in QEMU (`make -C test/m4 cycles`, M4 timings,
  no flash wait states): worst case (8 voices, two distortion stages each,
  Sherman) **~46 %** of the CPU; 0.11b ~119 % (would not keep up), 0.10b
  ~317 %. Default groove ~7.5 % (0.11b ~14 %). **Check the DSP % on the
  Tracker** (CONFIG/SYSTEM screen).
- Small sound differences: the toms share one noise sequence, the Sherman
  envelope moves in 8-sample steps (0.18 ms), the distortion's DC blocker
  works on the bus.

## Known limitations of 0.12b

- Nothing has run on a Tracker yet; built with GCC 10.3 in CI, linked locally
  with GCC 13.
- No MIDI, no USB audio, no audio input, no radio.
- Check the DSP % with the Sherman on and all voices playing; the Sherman
  ceiling and the kit levels are calibrated on a PC only.
- Live recording quantises to the step that is playing.
- The pad map is a proposal (pad = row × 12 + column, from the CE source).
