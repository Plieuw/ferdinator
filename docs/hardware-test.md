# Hardware test build — Ferdinator 0.1b

First test build for the **original Polyend Tracker (MK66)** only. It is the
complete Tracker CE firmware with the Ferdinator drum machine added as an extra
screen; every normal Tracker function is still there.

## Flashing

1. Download `PolyendTracker_FERD_0.1b.ptf` from the `ferdinator-firmware`
   artifact of the latest green **Build Ferdinator** run (Actions tab).
2. Copy it to `/Firmware/` on the Tracker's microSD card. Keep a known-good
   official/CE `.ptf` there as well.
3. On the Tracker: **Config > Firmware > Firmware update**, pick the file.

**Recovery** if anything hangs: leave only the known-good `.ptf` in
`/Firmware/`, power on, press the recessed reset/bootloader pinhole on the
bottom with a paperclip. The bootloader runs on its own microcontroller and is
never touched by this firmware.

## Opening the drum machine

**SHIFT + PERFORMANCE** from any Tracker screen. Any module button (PATTERN,
SONG, FILE, ...) goes back to the Tracker; the drums keep playing.

## Controls

Pads are counted from the top-left (row 1 = top).

| Pads | Function |
| :--- | :--- |
| rows 1–2, columns 1–4 | the 8 instruments: KICK SNARE HIHAT CLAP / RIM TOMS CYMBAL PERC. Hit = play (velocity sensitive) + select. SHIFT + pad = alternate sound (open hat, high tom, crash, conga) |
| rows 3–4, columns 1–4 | pattern length 1–8 bars |
| columns 5–6 | selected track: row 1 HITS −/+, row 2 ROTATE −/+, row 3 LENGTH −/+, row 4 MUTE / EUCLID on-off |
| columns 7–12 | distortion matrix of the selected instrument: DRIVE GAIN FOLD WARP FM CRUSH; bottom row = subtle … top row = maximum; press the lit pad again to switch that stage off |

| Button | Function |
| :--- | :--- |
| PLAY | play / stop |
| REC | live recording of pad hits onto the grid |
| UP / DOWN | select field (right-hand list) |
| SHIFT + UP / DOWN | select instrument |
| LEFT / RIGHT | step cursor (SHIFT: jump a bar) |
| encoder | change the selected field |
| SHIFT + encoder | on a sound field (LEVEL…PAN): p-lock that parameter on the cursor step |
| INSERT | toggle the cursor step (also mutes a Euclidean hit) |
| SHIFT + INSERT | accent on the cursor step |
| COPY | alternate sound on the cursor step |
| DELETE | clear the cursor step (flags, velocity, p-locks) |
| 8 screen buttons | jump to LEVEL TUNE DECAY TONE (character) PAN HITS BPM |

## What to test and report

1. Does it boot, and does SHIFT + PERFORMANCE open the Ferdinator screen?
2. Pads 1–8 play sound; is the velocity response OK?
3. PLAY: the default groove (kick 4/4, backbeat snare, offbeat hats, one open hat).
4. Kick, snare and hi-hat sound (TUNE, DECAY, TONE, character knob).
5. Distortion matrix on kick and snare: each column, each row, and off again.
   Only the selected instrument may change.
6. Euclid: HITS / ROTATE / LENGTH pads, then INSERT on steps.
7. Bars pads 1–8 and the circle view (rings, playhead, cursor).
8. **DSP %** in the panel header: note the highest value you see while playing
   all eight voices with distortion on. Above ~70 % it turns red.
9. Leave to the PATTERN screen while it plays, and play a Tracker pattern at the
   same time: any clicks, dropouts or UI lag?

## Known limitations of 0.1b

- **Patterns are not saved**: everything is lost at power-off.
- Clap, rim, toms, cymbal and percussion are first versions (the milestone's
  focus is kick, snare and hi-hat).
- Live recording quantises to the step that is currently playing (no
  "nearest step" rounding yet), and records only while playing.
- The Ferdinator has its own tempo; it does not follow the Tracker's tempo,
  MIDI clock or the Tracker's transport.
- Output goes straight to the final mixer (after the Tracker's limiter); the
  master/headphone volume still applies.
- The pad map and SHIFT + PERFORMANCE shortcut are a proposal; they are not yet
  checked on hardware (the pad index layout `row * 12 + column` is taken from
  the CE source).
- Built and linked locally only with a newer GCC; the official build uses GCC
  10.3 in CI. Nothing has run on a Tracker yet.
