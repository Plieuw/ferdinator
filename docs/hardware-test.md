# Hardware test build — Ferdinator 0.2b

For the **original Polyend Tracker (MK66)** only. This is a stripped base
firmware: the Tracker application is gone, the device boots straight into the
drum machine. Polyend's low-level layer (boot, audio, pads, SD, display,
bootloader hand-off) is kept unchanged.

## Before flashing

Put a known-good firmware next to Ferdinator in `/Firmware/` on the SD card,
e.g. the official firmware or a Tracker CE release (`PolyendTracker_*.ptf`).
That is your way back.

## Flashing

1. Download `PolyendTracker_FERD_0.2b.ptf` (artifact `ferdinator-firmware` of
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

| Button | Function |
| :--- | :--- |
| PLAY | play / stop |
| REC | live recording of pad hits |
| UP / DOWN | field; SHIFT: instrument |
| LEFT / RIGHT | step cursor; SHIFT: jump a bar |
| encoder | edit field; SHIFT on LEVEL…PAN: p-lock on the cursor step |
| INSERT | step on/off; SHIFT: accent |
| COPY | alternate sound on the step |
| DELETE | clear step |
| screen buttons 1–8 | LEVEL TUNE DECAY TONE (character) PAN HITS BPM |
| CONFIG | SYSTEM screen |
| power, hold 1.5 s | save session and switch off |

## SYSTEM screen

VOLUME (encoder), PATTERN SLOT 1–8 (encoder), SAVE / LOAD (INSERT), NEW
PATTERN (INSERT twice), the firmware list. CONFIG, PATTERN or screen button 8
returns.

## What to test and report

1. Boots into Ferdinator? Splash, then the drum screen, sound on headphones/out.
2. Pads, LEDs, buttons, encoder do what the tables say.
3. Kick / snare / hihat sound; distortion matrix per instrument.
4. Euclid pads, INSERT, bars, circle view.
5. **DSP %** at the top right: highest value with all voices + distortion.
6. SAVE to a slot, power off (hold), power on: session back?
7. **Firmware switch** from the SYSTEM screen to your original firmware, and
   back to Ferdinator.

## Known limitations of 0.2b

- Nothing has run on a Tracker yet; built with GCC 10.3 in CI, linked locally
  with GCC 13.
- No MIDI, no USB audio, no audio input, no radio.
- Clap, rim, toms, cymbal, perc are first versions.
- Live recording quantises to the step that is playing.
- The pad map is a proposal (pad = row × 12 + column, from the CE source).
