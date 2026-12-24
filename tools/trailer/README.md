# GoldenEye VR trailers

Two kinds live here:

- **Feature shorts** (24-30 s, vertical + widescreen, one feature each: On Your Wrist,
  Keep It, Your House, Pick Your Poison, Wrong Game, No Headset Required, The Gang's
  Back). Start with [PLAYBOOK.md](PLAYBOOK.md): the format, the capture recipes, the
  lessons and the publishing templates. The tools: `shoot.py` + `takes.json` (scripted
  PC takes), `short.py` + `shorts/*.json` (one spec per short), `sound.py` (narration,
  hits, music cues), `check.py` (decode + loudness + ZIP checks), `capture_kit.py` +
  `kits/*.json` (the volunteers' offline kit) and `contest_kit.py` + `contest/` (the
  Community Trailer Challenge).
- **The 1:52 master trailer**, below.

## The master trailer: "One mission. Every screen."

A 1:52 YouTube cut built entirely from code. `cut.py` holds the whole edit
(the `SEGMENTS` list), `score.py` synthesizes an original 120 BPM temp score,
and the narration is a scratch Mission Control read (Piper TTS through a radio
filter). Every cut lands on the music's two-second bar grid.

### Structure

| Time | Beat | Shot IDs |
|---|---|---|
| 0:00 | Cold open: one VR moment, Mission Control comes in | VR01, NET03 |
| 0:06 | "1997" / "Now you're inside it." | (key art) |
| 0:08 | Crossplay: the wall of screens grows 1 → 2 → 3 → 4 → 9 | NET01–05, PLAT |
| 0:22 | In your hands: watch, reload, aim, gadgets, force pull, big screen, ragdolls | VR02–05, LOOK03 |
| 0:36 | Squad up: co-op, 8-player DM, Horde, couch and online split-screen, 9-mode grid, the hat | COOP01, DM01, HORDE01, COUCH01–02, MODE01–03, HAT01 |
| 0:52 | Scale shift (music drops out): Diorama, mixed reality, Horde in your house | SPEC01, MR01, MR02 |
| 1:06 | Apple Watch, then the ghost race with a live clock that beats the ghost | WATCH01, SPEED01 |
| 1:16 | Looks: Original / HD / HD + AI wipe, Bean, GoldenEye X, lights | LOOK01–03 |
| 1:26 | Four campaigns, Mirror Mode as a live split, cheats/faces/mods | CAMP01–04, EXTRA02 |
| 1:36 | Every platform, 15 tiles popping on the beat | PLAT01–12 |
| 1:44 | End card: logo, GOLDENEYEVR.COM, ROM line | (none) |

### Dropping in real clips

1. Put clips in `build/trailer/shots/` named the way the capture kit names
   them (`VR01_T01_quest.mp4`). A file whose name starts with a shot ID fills
   that slot. `LOOK01#2` in `cut.py` means the second file for LOOK01.
2. Optional in-points: `build/trailer/shots/inpoints.json`, e.g.
   `{"VR01": 3.5, "NET02": 12.0}` (default 1.0 s).
3. `MUSIC.wav` / `VO.wav` (or .mp3/.m4a) in the same folder replace the temp
   score and the scratch narration. The VO file is a full-length 1:52 track.
4. Rerun. Amber `STAND-IN` slates mark what is still placeholder; filled slots
   show a green check. `build/trailer/slots.csv` lists every slot and source.

```sh
python tools/trailer/cut.py              # 1080p master, stems, SRT, slots.csv
python tools/trailer/cut.py --preview    # 640x360, about a minute
python tools/trailer/cut.py --clean      # without slates
python tools/trailer/cut.py --from 52 --to 66 --preview   # one section
```

Scratch VO needs Piper: set `GEVR_PIPER_PY` to a Python with `piper-tts` and
`GEVR_PIPER_VOICE` to a voice `.onnx` (the scratch read uses
`en_GB-alan-medium`). Lines are cached in `build/trailer/cache/`.
Stand-in footage comes from `GEVR_TRAILER_MARKETING` (default
`~/Pictures/GoldenEye VR Marketing`) and the website's media-src under
`GEVR_TRAILER_ASSETS` (default `~/Documents/other_projects`). None of it is
meant to survive into the final cut.
