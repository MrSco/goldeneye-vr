# Feature shorts playbook

How the GoldenEye VR feature shorts are made, so the next one starts from here and not
from a blank page. Eight shorts were cut in December 2026 (On Your Wrist, Keep It, Your
House, Pick Your Poison, Wrong Game, No Headset Required, The Gang's Back, plus the first
Watch cut) along with two capture kits and the Community Trailer Challenge kit. Their
scripts lived in temp folders that are gone. What is here was rebuilt from that work's
history. See [Reconstructed, not verbatim](#reconstructed-not-verbatim) for what changed.

The 1:52 master trailer (`cut.py`, `score.py`) is a separate piece. See `README.md`.

## The tools

| File | What it does |
|---|---|
| `shoot.py` + `takes.json` | Plays scripted PC takes on hidden, muted copies of the game and writes `captures/<take>.mp4` plus a contact sheet. Network takes run two clients on one PC. |
| `short.py` + `shorts/*.json` | Renders a short from its spec: vertical 1080x1920 and widescreen 1920x1080, 30 fps, captions, end card and mix. `--proof` renders contact sheets only. |
| `sound.py` | Builds a short's audio: edge-tts narration, synthesized hits and the music cues. `short.py` calls it, and it also runs on its own for auditioning. |
| `check.py` | Checks deliverables. It probes and decodes each file with `ffmpeg -xerror` and checks loudness (−16.5 to −13.5 LUFS, peak ≤ −1 dBTP). It tests ZIPs, compares them byte for byte (`--against`) and checks HTML for leaked paths and unfilled fields. |
| `capture_kit.py` + `kits/*.json` | Builds the offline capture-kit page, the shot card, the edit CSV and the ZIP that volunteers get. |
| `contest_kit.py` + `contest/` | Builds the Community Trailer Challenge: the Full and Discord ZIPs, organizer notes, the original "Night Shift" score, the banner and SHA256 sums. It checks its own output. |
| `trailer_paths.py` | Says where things are: the marketing folder, the assets folder, captures and fonts. Paths in specs use the prefixes `marketing:`, `captures:`, `assets:` and `repo:`. |

Nothing writes into the marketing folder by default. Output goes to `build/trailer/...`
(gitignored), or to `--out`. Copy the files you approve across by hand.

## Where things live

- **Marketing folder.** `GEVR_TRAILER_MARKETING`, default `~/Pictures/GoldenEye VR Marketing`.
  It holds the published shorts (`GEVR - <Title>/Vertical - <Title>.mp4`, `Widescreen - ...`,
  `Voice.wav`, `Effects.wav`, `<Title>.srt`), the logo `GoldenEye VR Reticle Logo.png`, the
  living-room art `Remember 1997_ GoldenEye Living Room.png`, the fonts
  `app-store/tools/fonts/barlow-sc-{600,700}.ttf`, the headset recording
  `com.gevr.port-20261016-131429-0.mp4`, the Horde MR trims, `house-scan-model.mp4` and the
  music `goldneye-metal.opus`. `GEVR Switch 060/` holds the 0.6.0 field kit, the clean PC
  takes and the original Switch cue.
- **Assets folder.** `GEVR_TRAILER_ASSETS`, default `~/Documents/other_projects`. This is
  where `goldeneyevr.com` (the roster art) and `goldeneye-vr-tools/notes/trailer-docs/`
  live. That folder has the original capture-kit page, the capture brief and the edit plan.
- **Test assets.** `GEVR_TEST_ASSETS`, default `~/OneDrive/GoldenEyeVR`. It has the ROMs
  (`007 - GoldenEye.z64`, `mirror.z64`, `goldfinger64.z64`, `tnd64.z64`, `mario.z64`) and
  the XBLA zip. These are inputs only and are never committed.
- **Captures.** `build/trailer/captures` (`shoot.py --out` / `short.py --captures`).
- **The Apple Watch screen recording** used by the Watch shorts is
  `~/Videos/GoldenEye VR watch demo.mp4` (844x1028, 60 fps). Copy it to
  `captures/watch-demo.mp4`.

Never committed: ROMs, game files, XBLA files, the HD pack, the metal remix and any capture
media.

## The series format

- **Hook.** "You used to X. Now Y." Every short opens on the 1997 memory and flips it in
  the first three seconds. On Your Wrist: you used to press Start, now you raise your
  wrist. Keep It: you used to pass the controller, now you keep it. Your House: you used
  to play in your living room, now it's the level. The later four use a two-voice joke
  instead ("I told him to try GoldenEye VR. He said, I haven't got a headset.").
- **Length.** 24.5 s (the four December "Next" shorts) to 29.5 s (Watch, Keep It, Your
  House) at 30 fps. Each one ships as a pair: Vertical (Shorts, Reels, TikTok) and
  Widescreen (YouTube). They are framed separately, not cropped from one master.
- **Picture.** Real captures only: PC takes from `shoot.py` and real headset recordings.
  Each beat has a kicker (small ivory caps) over a title (big gold caps, Barlow Semi
  Condensed 700). A beat lands on a hit with a short white flash. Off-duty or
  illustrative data gets an "ILLUSTRATIVE READINGS" label.
- **Narrator.** British, Microsoft's `en-GB-RyanNeural` through edge-tts (free, no key).
  Use dry understatement and one short line per beat. The voice reads "GoldenEye V R" and
  "Quest three", so use `say` for what it speaks and `text` for the caption.
- **Music.** Cues come from Andy Gillion's "Goldeneye – Full Metal Remix (feat. Grant
  Kirkhope)". The joke beat is a music drop, a switch to a different part of the song,
  and the last cue runs into the end card. The music ducks to 0.39 under the voice.
- **End card.** A blurred last shot behind the logo, the feature name in gold, a sub line
  (`FLATSCREEN / VIRTUAL SCREEN / VR`), `GOLDENEYEVR.COM` and the music credit.
- **Palette.** Gold `#FFDA3A` (Keep It used `#FFDC39`), ivory `#FFF1D5`, charcoal
  `#090D12`, cyan rules on boxed shots, gold corner brackets.
- **Mix.** `tanh((voice + effects + music) x 1.28)`, then the final encode is normalized
  with `loudnorm=I=-15:TP=-1.6:LRA=8` to stereo 48 kHz. The published Next shorts measure
  −15.1 to −15.6 LUFS, and Your House measures −16.0.

### The music map (`goldneye-metal.opus`, 589.99 s)

| Offset | Passage | Used in |
|---|---|---|
| 45.26 | Opening riff | Watch V2, Keep It, Wrong Game, Little World (draft) |
| 69.1 | Verse drive | Pick Your Poison |
| 122.4 | Bridge | Wrong Game |
| 171.18 | The pause-menu theme (found by matching the game's theme.wav spectrum) | Both Watch cuts ("it plays the pause music"), No Headset Required |
| 186.18 | Into the guitar entrance (~3:09) | Watch V1 ending |
| 244.3, 330.1 | Build and release | The Gang's Back |
| 410.2 | Late section | Pick Your Poison |
| 548.18 | Closing guitar riff, used for end cards | Watch V2, Keep It, No Headset Required, Little World |

**Music clearance is not confirmed.** The remix is a third-party work. The published
shorts credit it in the end card, the video metadata and the descriptions, but credit is
not permission. Ask Andy Gillion before anything is monetized, or swap in an original cue.
`contest_kit.py`'s Night Shift score and the Switch cue are cleared alternatives. The
remix is an external input only: `GEVR_TRAILER_MUSIC` or the marketing folder's copy.

## Making a new short

1. **Pick the feature and the hook.** Write the "You used to X. Now Y." line and the
   joke beat. One feature family per short. Don't lead with "VR" in titles when the
   feature works without a headset.
2. **Shoot.** Use an existing take (`python tools/trailer/shoot.py --list`) or add a line
   to `takes.json`. Scripts are the game's `--input-script` lines: `ms command`, with
   `burst NAME N` recording N frames. Then run
   `python tools/trailer/shoot.py four hd_36 --release v0.6.4`, or use `--build`. Look at
   every contact sheet before cutting. Headset footage is shot by the owner from a capture
   kit (`capture_kit.py`). Don't record it here.
3. **Spec.** Copy the nearest `shorts/*.json`. Beats are listed one per line. Each has
   `at` (cut time), `src`, `in` (source time) plus `speed`/`out`/`max`, `crop`
   `[top, bottom, left, right]`, `focus` (horizontal 0..1), `zoom`, `gain`, `layout`,
   `kicker`, `title` and `texts`. A `vertical` or `wide` dict overrides keys for one
   format. The layouts are:
   - `fill`: the source cropped to the frame
   - `room`: composited into the 1997 living-room TV
   - `scan`: the house scan with a sweep line
   - `boxed`: the source in a ruled box over its own blur
   - `tiles`: vertical only, the panes of a split-screen take stacked
   - `panels`: two or more sources side by side or stacked

   The audio has `lines` (`at`, `text`, `say`), `effects.impacts` (`[at, Hz]`) and
   `hits`/`risers`, and `music` (`at`, `offset`, `seconds`, `env` gain points).
4. **Proof.** `python tools/trailer/short.py tools/trailer/shorts/new.json --proof` gives
   16 frames per format. Fix framing until both sheets read at phone size.
5. **Render.** `python tools/trailer/short.py tools/trailer/shorts/new.json`. Narration
   needs edge-tts: `pip install edge-tts`, or `uvx`, or set `GEVR_EDGE_TTS`. Lines are
   cached in `build/trailer/voice-cache`.
6. **Check.** `python tools/trailer/check.py build/trailer/shorts/new/*.mp4`. Then watch
   both files once muted and once on a phone speaker.
7. **Publish.** Copy the files you approve to `<marketing>/GEVR - <Title>/` with
   `Credits and edit notes.txt`. Use the templates below for the title, description,
   pinned comment and thumbnail.

Re-rendering a published short exactly: `--voice-from "<marketing>/GEVR - <Title>"` reuses
its `Voice.wav` and `Effects.wav` (no network needed). Captions then end where the voice
falls silent.

## Capture recipes

All PC takes run on copies of the game in `build/trailer/takes/<take>` with
`--portable --hidden --no-launcher --input-script`, `SDL_AUDIODRIVER=dummy`,
`GEVR_TEST_LOOPBACK=1`, the online services pointed at `127.0.0.1:9`, `goldeneye.ini`
1920x1080 windowed with VSync off, and `FrameRate=60`. ROMs are copied in and deleted
after the run. Texture packs are linked in as junctions and removed as links, never
followed.

| Look | How |
|---|---|
| Solo Dam run | Base `interp` (the repo's interpolation-capture script up to 45 s), then run and turn |
| Third person | The same with `ThirdPerson=1` |
| Pause watch | Base `interp`, then `pad start` at 45.5 s; the `dial` take starts the burst earlier |
| Split screen | Base `to_dam` (gevr_split_playtest's two-player route). `join`/`squad`/`four` drop players 2-4 in with `padN start` mid-level |
| Looks | Base `menu` plus `gevr_level.txt` "33 0" (Dam) or "36 0" (Surface). HD: `texture-packs/ge007-hd` junction to the unpacked GLideN64 pack (`ge007-hd-v2025.12.30-gliden64-png-hd.zip` from evilgames.eu). Bean: `texture-packs/ge007-bean/files` junction to the XBLA files, `XblaVisualsMode=1`, `BeanFillTextures=0` |
| ROM hacks | `Campaign=` 1 Goldfinger 64, 2 TND 64, 3 Mirror, 4 Mario, with `<name>.z64` copied into `data/` |
| Watch companion | `companion_rig.Rig` relays the watch on a local socket. Cheats `hurt32`, `armor`, `hurt80` fire after the `shot mark`. It writes the readings as JSON for a sync panel |
| Two clients | Slate hosts a deathmatch with bots (`MpBotMode=2`, `MpWarmup=0`, optional `MpStage=33`). Ember joins `127.0.0.1` through the `gevr_net.txt` hooks (`host deathmatch`, `join 127.0.0.1`, `play`, `start`). Live input goes through `gevr_script.txt`. Wait for `vr: session driven`, `Multiplayer server hosted` and `Connected! Assigned local slot` in `gevr.log`. Uses UDP 27007: one host per PC, so `shoot.py` takes the test runner's `GamePort` lock |
| Headset | Owner-shot from a kit, recording one clean eye in landscape. The archive take `com.gevr.port-20261016-131429-0.mp4` has the screen-to-VR switch (42.8 s) and the tunnel (81.8 s) |

## Lessons (each cost a re-render)

- **Notifications cover shots.** A purchase popup sat over the first Your House reveal.
  Pick moments with a clean HUD. Kits tell volunteers to hide notifications.
- **Captions vs graphics.** The yellow corner brackets overlapped "DIBS ON TOP LEFT" in
  Keep It's widescreen (V2 moved them). In the Watch close-up the title overlapped the
  watch face. Check every beat in both proof sheets.
- **Portrait crops miss the subject.** Keep It clipped menu text, and The Gang's Back
  missed the tunnel entrance. Set `focus` per beat (or a `[start, end]` pan) for
  vertical, then proof.
- **Two-client stalls.** The first networked match sat in the lobby (retry with fresh
  profiles and click the lobby's own start). The next stopped at the match's
  "Press Start" (send `pad start` before the burst). A port clash with another host on
  27007 made a join fail, which is why the lock exists.
- **Split screen.** The first couch run landed in the online menu, so redo the route.
  Guests stuck on character select need `padN a` confirmations after their `start`.
- **Diorama.** Spectator pickup lifts a *copy* of the player, not the live player. Write
  shot directions and VO to match ("pick them up" shows the copy; the original keeps
  running below).
- **Watch.** Stray text and a clock running backwards across cuts needed fixing. Captions
  for radar and scores came early, so time them to the swipes. Use one continuous clock.
- **Honesty.** Label illustrative readings. Don't imply crossplay from two PC clients.
  Archival headset footage isn't proof of the current UI.
- **SRT captions.** The Next shorts' published SRTs say "GoldenEye V R" because the
  spoken text went into the captions. `say` and `text` are now separate.
- **Feedback that shaped the series.** A mixed-feature Watch video read as a list, so
  each short does one feature. Health and armor sync and the off-duty face had to be
  shown, not narrated (V2). The music changes before and after the pause-music reveal.

## Publishing templates

Each short needs a widescreen YouTube title and description, a Short title and
description, a pinned comment and a thumbnail line. The structure:

- **Title:** the impossible thing in plain words, with "GoldenEye 007" early. Shorts add
  one emoji. Lead with the feature, not "VR".
- **Description:** the 1997 memory as the hook → the one-line flip → "Introducing
  ___ in GoldenEye VR." → 4-6 bullet features → a question → `https://goldeneyevr.com`
  → music credit block → fan-project disclaimer → hashtags.
- **Pinned comment:** a nostalgia joke or a "tag the friend who..." line.
- **Thumbnail:** 2-4 words in caps over the most impossible frame.

Always include the music credit and disclaimer blocks:

```text
🎵 Music:
Goldeneye - Full Metal Remix (feat. Grant Kirkhope)
By Andy Gillion
https://www.youtube.com/watch?v=pUbQjQqZjnA

GoldenEye VR is an independent, fan-made project. Not affiliated with or endorsed by
Nintendo, Rare, Microsoft or the James Bond rights holders.
Requires your own compatible GoldenEye 007 (USA) ROM.
```

### Example: Keep It (couch co-op)

- YouTube: **GoldenEye 007 Finally Has 4-Player Split-Screen Campaign Co-op**
- Short: **We Added 4-Player Campaign Co-op to GoldenEye 007 🎮**
- Thumbnail: **WHAT WE WANTED IN 1997** (the living-room art). Pinned: "Tag the friend who
  always picked Oddjob and looked at your screen. 😂 They're finally on your team."

```text
Remember passing the controller every time you died?

Keep it. 🎮

Back in 1997, we crowded around a television to play GoldenEye 007 against our friends.

Now we can play through the missions together.

Introducing 4-player split-screen campaign co-op in GoldenEye VR.

🎮 FOUR PLAYERS. ONE SOFA. SAME MISSION.

• Play campaign missions together in split-screen
• Up to four local players
• Drop in mid-mission without restarting
• Pick your own character
• Share the action on a single screen
• No headset required for flatscreen play

Start a mission on your own. Hand your friends a controller. Watch the screen split as each new player joins.

No more waiting for your turn.
No more passing the controller.

And yes, you can still call dibs on the top left.

🌐 Get GoldenEye VR:
https://goldeneyevr.com

Who are you inviting over for a GoldenEye night?

(music credit + disclaimer blocks)

Gameplay captured on PC using GoldenEye VR.

#GoldenEye007 #GoldenEyeVR #CouchCoop #SplitScreen #Nintendo64 #RetroGaming
```

Short description: same hook, then `👤 Start a mission solo. / 🎮 Your friend presses Start.
/ 👥 The screen splits. / 👥 Two more friends join. / 📺 Four players. One sofa. Same
mission.`, then "Dibs on top left. 😂", the link, a one-line music credit, "Fan-made
project. Requires your own compatible ROM." and `#Shorts`.

### Example: Your House (mixed reality Horde)

- YouTube: **I Turned My REAL House Into a GoldenEye 007 Level**
- Short: **GoldenEye 007 But the Map Is My REAL House 🤯**
- Thumbnail: **IN MY HOUSE?!** (two guards in front of the real television). Pinned:
  "Mum: We have GoldenEye at home. / GoldenEye at home:"

```text
In 1997, we played GoldenEye 007 in our living rooms.

Now our living rooms ARE the level.

Introducing YOUR HOUSE — Mixed Reality Horde Mode in GoldenEye VR.

Using the Meta Quest 3, you can turn your actual home into a playable GoldenEye 007 environment and face waves of enemies in the rooms you live in.

Your hallway. Your furniture. Your living room.
Their problem. 😎

🏠 YOUR HOUSE. YOUR BATTLEFIELD.

• Scan your real-world environment
• Turn your home into a playable 3D level
• Experience GoldenEye through mixed reality passthrough
• Face waves of classic GoldenEye enemies
• Earn points and purchase equipment
• Experience a different arena in every home

From the Nintendo 64 to enemies standing in front of your actual television.

We don't think anyone saw this coming in 1997.

How many waves could YOU survive in your house?

🌐 Get GoldenEye VR:
https://goldeneyevr.com

🥽 Mixed reality gameplay captured on Meta Quest 3.
Includes a 3D visualization of the scanned environment.

Always play in a clear, safe area and remain aware of your physical surroundings.

(music credit + disclaimer blocks; add Meta to the not-affiliated list)

#GoldenEye007 #GoldenEyeVR #MixedReality #MetaQuest3 #VR #Nintendo64 #RetroGaming
```

Short description: "1997: Playing GoldenEye in my living room. / 2026: My living room IS
GoldenEye. 🤯", then `🏠 Scan your house. / 🥽 Start Horde Mode. / 🎮 Survive waves of
GoldenEye enemies.`, "They've even taken the telly. 😂", a question, the link and "Actual
Quest 3 mixed reality gameplay with a 3D house scan visualization."

### Other pairings

| Short | YouTube | Short title | Thumbnail |
|---|---|---|---|
| On Your Wrist | We Made GoldenEye 007's Watch Work on a REAL Apple Watch | We Put GoldenEye's Pause Menu on an Apple Watch 🤯 | IT'S REAL. |

The campaign tagline for the eventual supercut is **THE GAME YOU REMEMBER. THE THINGS YOU
ONLY IMAGINED.**

## The shorts

| Spec | Status | Sources |
|---|---|---|
| `shorts/on_your_wrist_v2.json` | Published (the one posted) | `dial`, `hud` takes and the watch screen recording |
| `shorts/on_your_wrist.json` | First cut, superseded | Same |
| `shorts/keep_it.json` | Published | `four` take and the living-room art |
| `shorts/your_house.json` | Published, re-render checked | `four` (TV), `house-scan-model.mp4`, the Horde MR trims |
| `shorts/pick_your_poison.json` | Published | `original`/`hd`/`bean` (+`_36`) takes |
| `shorts/wrong_game.json` | Published | `original`, `mirror`, `goldfinger64(_34)`, `tnd64_33/34`, `mario(_33)` takes |
| `shorts/no_headset_required.json` | Published | `bean(_36)`, `hd` takes and the headset recording |
| `shorts/the_gangs_back.json` | Published | `net_spawn`/`net_bunker`/`net_dam` takes, `four`, `original`, the headset recording, the website roster art |
| `shorts/little_world.json` | **Draft**: waiting on the owner's A01-A03 headset takes | `kits/little_world.json` |

## Roadmap

Done: On Your Wrist, Keep It, Your House, Pick Your Poison, Wrong Game, No Headset
Required, The Gang's Back, the Little World capture kit and the Community Trailer
Challenge kit.

| Next | Feature | Needs |
|---|---|---|
| **Little World** | Diorama: pick up a live player's miniature, dive into their view | Headset takes A01-A03 (the kit). The plan is 0-3 first person, 3-6 pull back to the miniature, 6-10 the hand reaches in, 10-14 pick up a live player, 14-18 their view, 18-22 rotate and scale, 22-26 back to full size, 26-30 DIORAMA MODE. Working title: "GoldenEye 007 But You're Basically God 🤯" |
| From Another Angle | Third person | `follow` take (PC) |
| Hands On | Gesture reloads, body slots, force pull, weapon wheel | Headset takes (field kit A07/A08) |
| That Wasn't in 1997 | Ragdolls, physics, opt-in dismemberment | PC takes, gore kept out of the public cut by default |
| Never Alone | Online campaign co-op, drop-in/drop-out | Two-client co-op takes (field kit C03) |
| Front Row Seats | Spectating | Spectator takes |
| Your Way | Teleport, smooth movement, snap turn, comfort | Field kit D01 |
| The Supercut | Everything, 90-110 s | All of the above |

The Gang's Back would gain the most from real Quest-to-PC crossplay and Discord invite
footage (field kit C01/C02/C06).

## Capture kits and the contest

- `python tools/trailer/capture_kit.py tools/trailer/kits/little_world.json` rebuilds the
  Little World kit. `kits/field_kit_060.json` is the 0.6.0 "Whose door is that?" field kit
  with its 96 s edit CSV. Both rebuild byte for byte what was published. A new kit starts
  from either: list the shots, rewrite the notice and the replacements.
- `python tools/trailer/contest_kit.py --footage-from "<marketing>/GEVR - Community Trailer Challenge/GEVR-Trailer-Challenge-Full.zip"`
  rebuilds the challenge. The Full ZIP is byte-identical to the published one. Without
  `--footage-from` it cuts the 16 clips from the `shoot.py` takes named in
  `contest/contest.json`. The organizer's announcement still has `[LINK]`, `[DATE...]`,
  `[CHANNEL]` and the other fields to fill in before posting. Suggested format: three
  weeks, a Director's Choice for the best trailer and a separate Community Choice by
  Discord reactions.

## Checks before handing over

- `check.py` on every MP4: it decodes cleanly, is 885 frames (29.5 s) or 735 (24.5 s),
  has stereo AAC, and sits at −15 ± 1.5 LUFS with peak ≤ −1 dBTP.
- Both proof sheets: no caption over a face, a HUD element or another graphic, and the
  subject inside the vertical crop.
- ZIPs: `check.py kit.zip --against folder/`, testzip, no user paths, no unfilled fields.
- No ROMs, game files, XBLA files, the remix, private house footage, names or codes in
  anything that leaves the PC.

## Reconstructed, not verbatim

The original scripts were one-off files in `%TEMP%` (`GEVR-Cut-0611`, `GEVR-Watch-Film`,
`GEVR-Couch-Film`, `GEVR-House-Cut`, `GEVR-Next`). They were rebuilt by replaying the
thread's commands and patches. These tools are cleaned-up versions of them:

- **Exact:** the narration lines, voices, rates, music offsets and envelopes, impacts and
  hit timings of every spec. Your House's beats, crops, speeds and end card. The four
  Next shorts' beats, which were transcribed from their own film scripts. The capture
  scripts for the solo, follow, watch, dial, couch, join, duo, looks and campaign takes,
  and `net_bunker`/`net_dam`. Both kit specs, which rebuild the published pages
  byte for byte. The contest texts, clip list and Night Shift synthesis (the Full ZIP
  rebuilds byte for byte).
- **Approximated:** Keep It's opener and end card (the original composited a custom
  living-room layout; the spec uses the shared `room` layout and text overlays). The
  Watch shorts' picture: the originals drew a procedural watch case, dial and LCD sync
  panel frame by frame from the companion readings. The specs box the real watch screen
  recording instead. Their sound is exact. The Watch V2 "HEALTH + ARMOR" beat after
  "MISSION TIMER" (7.94 s) is inferred.
- **Derived:** the `squad` and `four` scripts were made at runtime from `join` with
  extra confirmations and staggered pad timings. `takes.json` lists those additions and
  sorts by time. `net_spawn` (the first two-client take) went through several versions.
  Its moves here are the first version's, shifted behind the Press Start fix.
- **Changed on purpose:** captions now use `text` and the voice uses `say`, so the old
  "GoldenEye V R" captions can't recur. Single-player takes set
  `GEVR_TEST_NO_PRESS_START=1`. The contest's Discord previews are cut from the Full
  clips. The tools use numpy + Pillow + ffmpeg (the originals used OpenCV).
- **Not ported:** the Watch film's procedural renderer, the 0.6.0 "Switch" teaser edit
  (`edit.py`) and its synthesized Switch cue (the cue survives as
  `GEVR Switch 060/Switch - original cue.wav`).
- **Lost:** the capture media made in `%TEMP%`: `four.mp4`, the Next looks and campaign
  takes, the two-client takes, `intro`/`hud` and the watch `data.json`. `shoot.py`
  re-shoots them all except the headset footage. The contest's Full ZIP keeps 16 of them
  as clips, and `GEVR Switch 060/Clean PC takes` has 5 s couch, follow, solo and watch
  takes.
