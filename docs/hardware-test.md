# Hardware test build — Ferdinator 0.3b

For the **original Polyend Tracker (MK66)** only. This is a stripped base
firmware: the Tracker application is gone, the device boots straight into the
drum machine. Polyend's low-level layer (boot, audio, pads, SD, display,
bootloader hand-off) is kept unchanged.

## Before flashing

Put a known-good firmware next to Ferdinator in `/Firmware/` on the SD card,
e.g. the official firmware or a Tracker CE release (`PolyendTracker_*.ptf`).
That is your way back.

## Flashing

1. Download `PolyendTracker_FERD_0.3b.ptf` (artifact `ferdinator-firmware` of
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

Pads (row 1 = top):

| Pads | Function |
| :--- | :--- |
| rows 1–2, columns 1–4 | KICK SNARE HIHAT CLAP / RIM TOMS CYMBAL PERC: hit + select. SHIFT + pad = alternate sound (open hat, high tom, crash, conga) |
| rows 3–4, columns 1–4 | pattern length 1–8 bars |
| columns 5–6 | row 1 HITS −/+, row 2 ROTATE −/+, row 3 LENGTH −/+, row 4 MUTE / EUCLID on-off |
| columns 7–12 | distortion matrix of the selected instrument: DRIVE GAIN FOLD WARP FM CRUSH; bottom row subtle … top row maximum; press the lit pad again = off |

The pads are not velocity sensitive on the original Tracker; a pad hit uses
the track's VELOCITY.

The Tracker's buttons keep their meaning. Each page puts its fields on the 8
screen buttons; the encoder changes the selected field.

| Button | Function |
| :--- | :--- |
| PATTERN | rhythm page: LENGTH HITS ROTATE EUCLID PROB SWING BARS BPM |
| PARAMS | sound page: LEVEL TUNE DECAY TONE CHAR PAN VELOCITY ACCENT |
| FX | effect page: DRIVE GAIN FOLD WARP FM CRUSH (0–4, same as the pad matrix) |
| VOL | step page: velocity, probability, accent and alt sound of the cursor step |
| MASTER | BPM, MASTER LEVEL, VOLUME, BARS |
| FILE | SYSTEM screen at the pattern slots |
| CONFIG | SYSTEM screen (volume, slots, firmware switch) |
| PERFORMANCE | mute mode on/off: instrument pads mute/unmute instead of playing |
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

## Known limitations of 0.3b

- Nothing has run on a Tracker yet; built with GCC 10.3 in CI, linked locally
  with GCC 13.
- No MIDI, no USB audio, no audio input, no radio.
- Clap, rim, toms, cymbal, perc are first versions.
- Live recording quantises to the step that is playing.
- The pad map is a proposal (pad = row × 12 + column, from the CE source).
