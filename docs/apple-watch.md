# Apple Watch

GoldenEye VR's iPhone app carries a watch app. In a game it shows what the
HUD shows (health, armor, the radar, ammo, objectives, the clock and the
score), taps your wrist when you are hit, and its Action Button opens the
watch in the game. Outside a game its first page is Bond's watch: an LCD
clock between GoldenEye's two arcs. It works with every version of the
game, not only the iPhone's: a Quest, a PC, an Apple TV or a Vision Pro
reaches the watch through the iPhone app on the same network.

## Pieces

| Where | What |
| --- | --- |
| `src/game/gevr_companion_game.c` | Reads the HUD at the local player's HUD pass (bondview2.c, beside the speedrun timer) into a `GevrCompanionState`. |
| `port/include/gevr_companion.h` | The packets: state, objectives, and the watch's answer. Little-endian, packed. |
| `port/src/gevr_companion.c` | At most ten states a second: to the platform's own watch first, else to the iPhone relay on the LAN (a thread of its own). |
| `port/ios/ios_watch.mm` | iPhone: WatchConnectivity to the watch, the LAN relay (UDP 27009, Bonjour `_gevr-watch._udp`), the mirrored workout. |
| `port/watchos/App` | The watch app (SwiftUI, watchOS 10): pages, settings, taps, workout, Action Button. |
| `port/watchos/Widgets` | The complications (WidgetKit). |
| `port/watchos/Shared` | The packet reader, Bond's drawing (arcs, LCD digits) and the snapshot the complications read. |
| `port/tests/test_companion.py` | The C layout against the Swift reader; the LAN way against a mock phone. |
| `port/tests/test_companion_pause.py` | The real PC game in Dam: a press pauses, the next press (watch up) carries on. |
| `port/tests/test_companion_model.py` | The real PC game in Dam: 3D models of a gun, an item and both controllers, whole; the ammo icons. |
| `port/tests/test_companion_icon_packs.py` | The real PC game with the HD pack and with Bean: the ammo icons are the pack's pictures. |
| `port/fast3d/gfx_pc.cpp` | `gevr_capture_*`: records a model drawn between two tags instead of drawing it. |
| `port/watchos/App/ItemModel.swift` | The watch's SceneKit model from those triangles, turning. |
| `port/watchos/App/GamePicture.swift` | The game's pictures (crosshair, radar disc, arena photos, portraits) put back together from their rectangles. |
| `port/watchos/App/GameFonts.swift` | The game's fonts as sent, kept and registered; the Font setting's `gameFont` modifier. |
| `port/tests/test_companion_pictures.py` | The real PC game in Dam with the N64's art, the HD pack and Bean: the pictures and both fonts. |

## The way to the watch

**iPhone game:** `gevrCompanionPlatformPost` (ios_watch.mm) sends each state to
the watch with `sendMessageData`: five a second, and at once when a hit, a
kill, a death or a mode change happened. At most two are in flight. The
watch replies to each with its own packet. The side packets (a model's,
picture's or font's parts, the lists) wait in a queue of their own, two in
flight at a time, so the states keep going while a 46 KB model crosses: sent
all at once, its parts held the states back for seconds and the watch left
the game (2026-12-08). The phone's log says when the watch app comes into
reach or goes out of it, and why a send failed (once per reason).

The watch takes a game that has said nothing for 6 s as gone. The fonts and
the asks' counts are forgotten only after 30 s without a word (or when the
game leaves its level), so a short gap never sends the fonts again.

**Any other device:** with Play > General > Apple Watch on, the game looks
for the iPhone app on the LAN.
- On Apple (Apple TV, Vision Pro, an iPad) it uses the system's dns_sd
  browse and resolve. Sending to the mDNS group from a socket of our own
  would need Apple's multicast entitlement.
- Elsewhere (Quest, PC, Linux) it sends one mDNS PTR question to
  224.0.0.251:5353 from an ordinary UDP socket. Because the source port is
  not 5353, this is a *legacy unicast* query (RFC 6762 6.7): the phone's
  responder answers that socket directly, so no multicast receive and no
  Android MulticastLock are needed. The answer's source address is the phone.
  The question goes out of every IPv4 interface that is up and multicasts
  (`compAskEveryInterface`). Left to the routing table, a PC with Hyper-V or a
  VPN adapter sent it out of one of those, and the LAN never heard it.

The game then sends its states to the phone's UDP 27009. The phone passes
them to the watch, and sends back the watch's packet at least twice a second,
and at once on a press. Ten seconds of silence and the game looks again.

**Beside the states** go the packets that change seldom, each when its hash in
the state changes and again now and then (for one lost on the way, or a phone
that came later): the objectives and the inventory every 5 s, the briefing
every 20 s (gevr_companion.c's `s_side`). The briefing is sent only up to its
text's end (`offsetof(text) + size`, some 3 KB). The phone passes each kind on
at once (ios_watch.mm `watchPacket`), and a turn of the game's watch page is
an event, sent at once like a hit.

**From the watch** comes one packet: the heart rate and the newest press,
resent with every answer until the next (the game runs each press once, by
its `commandSeq`). A press is the Action Button (`GEVR_COMP_CMD_WATCH`, the
input's START), or one for the game itself, run at the local player's HUD or
pause tick (gevr_companion_game.c `runCommands`): a page turn of the game's
watch (`PAGE`, only while it is up), an inventory line to equip (`EQUIP`: the
line and the item it held on the watch; a line that holds another item now is
refused), or the mission's abort (`ABORT`, missions only; in co-op the
host's ends it for the party, anyone else's leaves the party, as on the
game's own page). Each is logged ("watch: page 2 from the Apple Watch
(turned)").

**Older and newer:** every new field goes at the end of its packet, and
readers take what they get. A state before magSize is 152 bytes
(`GEVR_COMP_STATE_MIN`), one before the watch pages 156
(`GEVR_COMP_STATE_PAGES`), one before the pause music 188
(`GEVR_COMP_STATE_MUSIC`); an older watch app's answer is 12 bytes
(`GEVR_COMP_FROM_WATCH_MIN`, no `argItem`). test_companion.py holds them
all.

**3D models:** the Weapons page, the inventory sheet and the Controls page
show the models turning, as GoldenEye's watch draws them (owner,
2026-12-06). The watch asks for one with a press (`GEVR_COMP_CMD_MODEL`,
`argItem` the item; 0xFE `GEVR_COMP_MODEL_TOUCH` for the Touch pair;
`GEVR_COMP_MODEL_AMMO` 0x80 | item for an item's ammo icon). The
game draws it at its next HUD pass or at its own watch (paused, no HUD;
options.c `draw_watch_current_page`) in gevr_companion_game.c
`gevrCompanionModelDraw`:
- an item from a copy loaded into a buffer of its own (never the hand's
  slot), at the inventory page's angles, with the in-hand colours;
- the Controls page's controller in the page's view: the Touch pair
  (gevr_touch.c `gevrTouchRender`) in a headset, otherwise GoldenEye's N64
  controller (`ITEM_JOYPAD`), its parts placed as gunfire.c
  `watchRenderController`'s first pass places them.

The draw sits between two `G_NOOP` tags (`0x5743SSII` begins, serial and
item; `0x57440000` ends). fast3d records the triangles in between instead of
drawing them, decodes their textures natively (no HD pack), and puts its
state back at the end; a replay of the same serial records nothing.
Triangles collapsed to a point (a part hidden by a zero matrix) are left out.
`gfx_watch_model_take` hands the encoded model to gevr_companion.c, which
sends it in parts of up to 6000 bytes (`GevrCompanionModel`, up to 32 parts,
one hash). On the LAN the parts go a millisecond apart: 23 parts at once
overflowed a receiver's 64 KB buffer.

The model (version 1): item, the textures (RGBA5551, or 4444 with flag 16;
flags 1/2 clamp and 4/8 mirror s/t), then groups of triangles per texture
(0xFF none), each vertex 14 bytes: s16 xyz in the radius, s16 uv x512, RGBA,
the game's shading in the colours. A gun is 8-50 KB, the N64 controller
46 KB, the Touch pair 134 KB (3200 triangles, vertex colours only).

The game draws one model per 20 passes at most, counted by its draws (the
game's timer stops while paused); the watch asks for one at a time, again
after 3 s with none of its parts coming, and never within 0.6 s of a real press (the press slot holds only
the newest). The watch's camera fits the model's reach at every turn and
again when the view changes size; each model's brightening follows how
dark it is, so a black gun shows and a grey controller isn't blown white.

**Pictures and fonts** (owner 2026-12-08: the arena photos, the character
portraits, the radar, the crosshair, and the game's own font as an option):
the same ask with `arg` the kind (`GEVR_COMP_ASK_*`: 1 a picture, 2 a font,
3 a portrait; 0 the items as before), and the answer's
`GevrCompanionModel.reserved` the same kind, so an older game, which answers
every ask as an item, never passes one off as another. The watch keys them
kind << 8 | id and gives up on one after 8 asks. Pictures
(`GEVR_COMP_PIC_*`): the crosshair at the HUD's size, the radar's disc as
radar.c draws it (its palette's alpha the disc), a stage's photo as the map
grid has it (front.c `frontStageSelectPhoto`: every mission level's, Surface
too) and a character's portrait (`mp_chr_setup`'s row, 0xFF the "?") in its
four parts. The game draws each as its own screen does (gevr_companion_game.c
`companionOtherDraw`) and fast3d keeps the textured rectangles with the
texture pack's pictures, as for the ammo icons, up to 255 texels a side (a
portrait's parts to 128: the HD pack's four would not fit one answer). The
photos and portraits are intensity pictures (their alpha is their
brightness), so the watch draws them on black. Fonts: the game draws Bank
Gothic's (0) or Zurich's (1) letters '!' to '~' one at a time, each after a
tag with its character, and hands over their widths, tops, heights and
kerning; fast3d keeps each letter's coverage (`gevr_capture_font`) and
gevr_companion.c `compFontBuild` traces it into a TrueType font: enlarged 4x
(bilinear, as the screen filters it) before the cut, the outline's stairs
straightened, the game's own advance, kerning and line height. The N64's
letters are 8 rows; cut unenlarged, Bank Gothic's 4 lost its hole. A font
under 16 rows cuts at 100 of 255, not half cover: its one-texel strokes
reach 100 to 135 of the font's 238, and at half cover the slash of Bank
Gothic's % went (a degree sign over a small o). Its name carries a hash of
the letters and the builder's version (`GEVRTitle-XXXX`, `COMP_FONT_BUILD`),
so another art set, or the same letters built anew, is another font. N64 Bank Gothic draws nothing for
/ = _ ` ~, and neither does its font.

**Scoreboard** (`GevrCompanionScores`, `GEVR_COMP_SCORES`, 2026-12-08): a
match's players, best first (points, then fewer deaths), each with their
slot, character row (the portrait's ask), name, points, kills, deaths and
flags (this player, red or blue team, dead); sent beside the state when its
hash (`scoresHash`, at the state's end) changes and every 5 s. Online the
session's players less its spectators; GoldenEye's own split screen its
seated players, "Player 2" for a name.

**Pause music** (Settings -> Sound, owner 2026-12-06; on by default since
v0.6.1, muted in a game and at 80% Music volume, owner 2026-12-11: off, the
v0.6.0 watch showed no speaker, no Music volume and no theme at all):
GoldenEye's watch theme on the watch's speaker while the game's watch is up
(or, from a game without the pages, while it is paused). A speaker button
mutes and unmutes it: Bond's Watch's bottom right corner (the speaker alone,
the whole wedge between the armor arc and the screen's curve its touch; by
the status line it was too small, and a drawn wedge stood out too much,
owner 2026-12-08) and the pages' toolbar (in place of the gear) show it while
the game's watch is up. Outside a game the theme is the watch's own, never
the demo's (owner 2026-12-06): the corner's speaker (or Settings' Play the
theme) plays and stops it, never
on by itself, and the toolbar's speaker stops it while it plays; a game in a
level stops it and leads from then on. Leaving the screen fades it out in a
tenth of a second as the app turns inactive: without a workout watchOS
suspends the app before the scene says background, and audio still playing
crackles and cuts (owner 2026-12-06; a fade begun at background ran only on
the app's return, and a late fade is now dropped). With the game's workout
the app runs on, so the theme goes at background and the wrist lowered keeps
it; without one the wrist lowered stops it too. Back on the screen (settled
for half a second: the app flickers as it comes up) it starts again as it
was. The app carries none of the game's audio:
- The game renders the theme (M_WATCH, track 0x18) from the ROM once, on a
  synthesizer, sequence player and heap of its own beside the game's
  (src/game/gevr_watchmusic.c; `alGlobals` swapped round each call), six
  audio frames per drawn frame, so the game plays on (about 35 s on the PC).
- The repeat is the sequence's own: cseq.c's `gevrCSeqLoopHook` reports each
  track's loop starts, jumps and ends; once every track has ended or loops
  forever, the repeat is the least common multiple of their periods, from
  where the track that starts it starts. The watch theme: 6.00 s of intro,
  then 180.06 s (92160 ticks from tick 3072) that loop seamlessly.
- The music: a 24-byte header ("GEWM", format 1, rate 11025, the intro's and
  the loop's sample counts), then mono IMA ADPCM, low nibble first, from
  predictor 0 and step index 0, normalised to a peak of 29000. About 1 MB.
- The state's `musicHash` (the sequence's FNV hash, never 0) tells the watch
  whether the music it keeps is this ROM's. The menus' idle state carries it
  too (since v0.6.1, `gevrCompanionMenuFrame`; owner 2026-12-11: everything
  as the game opens, not when a mission starts: the v0.6.0 watch asked only in
  a level, and a mission shorter than the render never brought it), and the
  watch keeps the game's own apart from the demo's state. If not, it asks with
  `GEVR_COMP_CMD_MODEL`, item 0xFD `GEVR_COMP_MODEL_MUSIC` (again after 30 s);
  the game sends it as model parts (up to 255), and the iPhone collects them
  and hands the watch one file (`WCSession transferFile`, at most once a
  minute per hash). The watch keeps it in Application Support and plays the
  intro, then the loop, with AVAudioEngine; the theme starts from the top
  each time the game's watch comes up.

**Sound effects** (Settings -> Sound, on unless turned off; owner 2026-12-09:
"a more authentic feel when you're moving between the pages and tapping and
hitting things"): the sounds GoldenEye's own watch makes, here as this one is
used (WatchSounds.swift). The game's watch (options.c, bondview2.c) plays:

| The game's watch | Sound | On this watch |
|---|---|---|
| a page turned (`sub_GAME_7F0A5210`) | `CAMERA_BEEP1_SFX` (159) | a page turned here: a swipe, the crown, the strip, a reading's touch; not a turn that follows the game's watch or a game starting |
| one page turn in 32 (`D_80040B10` 0xF800 against the random number), with the green flash | `WATCH_STATIC_SFX` (236) | one turn in 32 here too (no flash) |
| a line chosen (`watch_play_beep_sound`), a gun equipped (`sub_GAME_7F0A8378`) | `CAMERA_BEEP1_SFX` | a page's button (Abort, Inventory, Briefing, Scores), an inventory line equipped, the abort confirmed |
| an option changed (`game_option_select_value`) | `OPTION_CHOOSE_SFX` (43) | a setting changed (any on the Settings page), the corner speaker |
| the watch raised, lowered (bondview2.c) | `WATCH_ON_SFX` (237), `WATCH_OFF_SFX` (238) | Bond's watch pressed in a game (the face's clock, the toolbar, a double tap): up or down as the game's watch is |

The static while the game's watch just stays up (`D_80040B0C`, about one
frame in 700) is not played: on the wrist it would crackle by itself. The
same sound twice within 80 ms plays once (a touch that also changes a
setting).

**Volumes** (owner 2026-12-09: the sounds "super loud"): Effects volume
under Sound effects and Music volume under Pause music, 10% to 100% in
tenths (the crown or - / +). Each plays at the square of its setting, so a
tenth is a like step to the ear. Effects start at 50% (a quarter, against
0.7 before), the theme at 80% (100% before v0.6.1). A running engine takes a change
at once, and the setting's own `OPTION_CHOOSE_SFX` plays at the new effects
level, so moving that slider previews it. The watch's own volume sits over
both.

As the theme, the sounds come from the player's ROM:
- The game plays each sound with its own sound player (snd.c `sndPlaySfx`:
  the envelope, the pitch, chained sounds, the reverb) on a synthesizer of
  its own beside the game's (src/game/gevr_watchmusic.c; `alGlobals` and the
  player's globals, `g_sndPlayerPtr`, its list and slot volumes, swapped
  round each call), one after another, each until the player lets it go and
  its reverb is quiet (6 s at most). Mono at the game's 22050 Hz, the silence
  before and after cut, one gain for all five (the loudest to 29000), so they
  keep the game's levels: the watch up and down are much quieter than the
  beep. The static fades out over 2.9 s. About 46 KB, rendered in a tick.
- The data: "GEWS", format 1, the count, the sounds' hash, the rate; then
  per sound its number and sample count; then each one's IMA ADPCM as the
  theme's (gevr_companion.h `GEVR_COMP_MODEL_SOUNDS`).
- The state's `soundsHash` (192, after the scoreboard's; an FNV hash of the
  format and each sound's bank entry and first sample bytes, never 0) says
  whether the watch's are this ROM's. If not, it asks with
  `GEVR_COMP_CMD_MODEL`, item 0xFC; at the game's menus (no hash there) it
  asks while it holds none, so the demo has them too. Again after 20 s, six
  times a game at most (an older game has none). They come as model parts
  (eight), passed on by the iPhone as any model's, and are kept in
  Application Support under the hash they carry.
- Played with AVAudioEngine and three players (the static over its beep),
  the engine up from the first sound until 8 s of quiet, and stopped at once
  when the app leaves the screen. Without the theme playing the session is
  `.ambient`, the app's own sounds; with it, the theme's playback session.

**Two games at once:** the watch follows one. The iPhone's own game wins while
it is in a level; otherwise a LAN game that is talking does (its menus say so
once a second), so the phone's menus never cut into a Quest's states
(`gevrCompanionPickSource`, gevr_companion.h). A LAN game the phone ignores
hears nothing and looks again after its ten seconds.

**Keeping the phone up:** the watch app's workout is mirrored to the iPhone
app (HealthKit, iOS 17). HealthKit launches the iPhone app in the background
for it and keeps it running while the workout lasts, so the relay works with
the phone locked in a pocket. On such a launch `gevrIosWatchWaitForeground`
(main.c) holds the game itself, with its SDL window and GL context, until
someone opens the app. Only the relay runs.

## The watch app

**Settings** (v0.6.1, owner 2026-12-11: the one long list scrolled too far)
is a short menu of screens: Bond's Watch (every reading), Pages, Look, Sound,
Taps, Workout and Demo; under them Link (the iPhone, the game's mode) and
From the game: what the watch keeps of the game's own, each Here, Coming
(asked; the sound effects with a percent as their parts come), Updating or
Another game's (another ROM's), Not yet, or Off with its setting
(`CompanionLink.assetStatus`): the pause music, the sound effects, the game
font, the demo's guns.

The pages sit side by side, as on GoldenEye's own watch (owner, 2026-12-06):
a swipe turns one, and so does each click of the Digital Crown (with the
watch's tick; RootView's `digitalCrownRotation`, since watchOS gives the crown
only to scrolling up and down). Along the bottom of every page runs the
pages' strip, as the game watch has its tabs under its screen: a segment a page, the current one lit with its
name under it (WATCH, STATUS, WEAPONS, CONTROLS, OPTIONS, BRIEFING, RADAR,
MATCH, HEART); a touch on a segment turns to that page, so the first is the
way home.

After Bond's Watch come GoldenEye's own watch's pages, in its order (owner,
2026-12-06), then ours. While the game's watch is up the two turn together:
the state says the game's page (`watchPage`), and the watch turns to it when
it changes; a game page turned on the watch asks the game to turn
(`turnGamePage`), and the game's states saying the old page for a moment
after don't turn it back (RootView's `asked`, a second). The game's watch
coming down brings the watch home to Bond's Watch. The pager is the
app's own (a paging ScrollView): watchOS's TabView draws page dots over the
arcs and has no public way to hide them. Every page fits the screen (a long
objectives list shrinks, RootView's `FitHeight`); only Settings scrolls. When
the mode's pages change (a game found), the page in view stays, else the
first. A game starting turns to the first page. On every page but Bond's
Watch the toolbar has Settings (the gear) and the in-game watch button,
under watchOS's clock. Bond's Watch hides all three and keeps
the whole screen: a touch on the clock presses the in-game watch, and a long
press opens Settings.
- **Bond's Watch** (always there): LCD digits between the two arcs. Outside
  a game they are the time and the date, "health" is today's Move ring and
  "armor" the watch's battery. The line over the digits says what stands
  between you and a game when something does (GAME READY: a game at its
  menus is talking to the watch; with a workout running, PHONE READY or NO
  PHONE for the relay), and otherwise the last mission: "DAM · AGENT · 0:52",
  "FACILITY · K.I.A." or "· ABORTED" when it was left with objectives to do.
  In a game the arcs are health (left) and armor (right), the digits are the
  game's clock (mission time, or the match's time left) and the line over
  them the stage's name (the game's own, net_match.c; "· PAUSED" while
  paused).

  The layout is the designer's (2026-12-06): a row of up to three readings
  above the LCD and one below it, inside the arcs, with thin lines between
  them (a middle slot set to Nothing closes the row up), a small pair of
  readings in the gap between the arcs' top ends and one between their bottom
  ends (the screen's corners at first; too cramped), the line over the LCD (the status
  above, or a crosshair, or nothing; standing by and in a game each), the
  date ("SUN • DEC 6") or, in a game, the weapon and its ammo under the LCD
  with the magazine as a bar of segments (the spent ones a ghost, like the
  LCD's unlit segments; at most 20, so a big magazine's segment is a few
  rounds; red when empty), and the top line over the arcs' top ends. The rows
  show a symbol and a value; the
  lower row in a game adds labels (KILLS, OBJ). Nothing may cross the
  screen's curve or the arcs: the rows shrink to the gap between the arcs,
  and the pairs clear the arcs' tips and the Ultra 3's curve (the
  simulator's framebuffer mask), a long value shrinking to fit (checked with
  1234 kcal, 12:57, 189 bpm and 100%). Everything is sized from the screen,
  so the face scales: checked 2026-12-06 on the Ultra 3 (422x514), Series 11
  42 mm (374x446) and SE 3 40 mm (324x394) against each one's framebuffer
  mask (the device type's Resources PDF, rasterised with `sips`). The LCD keeps its faint
  unlit segments and the small seconds. Every slot is picked on the Settings
  page (Bond's Watch section, in the face's order) for standing by and for a
  game. The choices: heart rate (the workout's, else the newest the watch
  measured by itself in the last hour), battery, Move, Exercise ("12m"),
  Stand, steps, today's active calories, the time, the date, the iPhone link
  (OFF in red), and in a game ammo, kills, deaths and the
  score (objectives done in a mission, points in multiplayer). By default:

  | Slot | Standing by | In a game |
  | --- | --- | --- |
  | top pair, left | nothing | calories |
  | top pair, right | nothing | time |
  | top row | heart rate, phone, battery | heart rate, (nothing), battery |
  | over the clock | status | status (the stage) |
  | bottom row | Move, Exercise, steps | kills, (nothing), score |
  | bottom pair, left | Stand | nothing |
  | bottom pair, right | calories | nothing |

  The top line, over the arcs' top ends, is the next timed calendar event
  of the coming 36 hours by default ("9:00 AM · DENTIST", "NOW · ..."; the
  watch asks for calendar access once), or the date, or nothing. A touch on a
  reading opens its page where it has one: the heart rate (heart rate), the
  match (kills, deaths, points), objectives, the weapon (ammo). The weapon
  line under the digits presses the in-game watch, as the clock does, so the
  middle of the face pauses and unpauses (owner, 2026-12-06: the Weapon page
  is a swipe away). Always On dims it and drops
  the seconds; the weapon line stays, dimmed. A swipe past the first or last
  page bounces over that page's own background. The background is the game
  watch's green by default (owner 2026-12-08), or plain black, or the first
  design's dark green gradient (Settings, Background). Font: Game is the
  default too; until a game has sent its letters the watch's own show.

  watchOS's own clock is hidden on this page, since the face shows the time
  itself. No public API hides it: an invisible `VideoPlayer` does in a bare
  view (the trick going round), but not inside the app's vertical TabView or
  its NavigationStack, and a NavigationStack per page crashes UIKit (watchOS
  27.2). So RootView uses SwiftUI's private `_statusBarHidden`, in every
  build; Apple's DTS says private API risks an App Review rejection
  (developer.apple.com/forums/thread/858061). If review objects, delete that
  one line and the clock comes back over the top line.
- **Radar** (multiplayer): the other players round you, in the game's own
  radar colours (radar.c `gevrPauseLocalRadar`; in GoldenEye's own offline
  split screen `gevrPlayerRadar(slot, 0)`, the seated players only). Once
  the game's disc has come it is GoldenEye's radar (owner 2026-12-08): the
  disc a see-through black (0xA0) over the arena's photo, each player a
  black square of 0x40 four units of the disc's 32 across round a square of
  their colour two across, you in the middle. Until then, or from an older
  game, the watch's own rings. The disc is a square as wide as the page (a
  bare GeometryReader under FitHeight measured ~10 points and drew the radar
  a dot); the N64's disc is 31 texels and keeps its stairs, as the N64's
  icons keep hard pixels; the HD pack's is round. As in the game, no radar
  while dead: the page says it is back on respawn.
- **Split screen and couch co-op** (every page): the watch is player 1's:
  its arcs, weapons, score, radar and pause. Another player's own watch or
  pause doesn't reach it.
- **Mission status** (missions; the game watch's first page): the mission and
  its difficulty, COMPLETE or INCOMPLETE (`objectiveIsAllComplete`, small,
  on the clock's line), the mission clock, and ABORT, which asks CONFIRM or
  CANCEL as the game does. Under it the gun in hand as the game's own page
  shows it (options.c `draw_current_hand_item_and_ammo`; owner, 2026-12-07):
  still, side on from the item's +x (a gun's barrel left, its grip right),
  and see-through (the scene, opaque on the page's background, drawn at 70%,
  so only its front faces show). Just under the gun, its name and the
  magazine, the ammo's icon and the reserve (`gunDrawWatchAmmoDisplay`: the
  reserve alone for a weapon without magazines). The icon is the game's own
  picture: the watch asks for it as a model (`GEVR_COMP_MODEL_AMMO` | item),
  the game draws it as its watch does (gevr_companion_game.c
  `companionAmmoIconDraw`) and fast3d keeps that capture's textured
  rectangle, so the picture is whatever the player sees: the N64's, the HD
  pack's (GOLDENEYE/UI/Ammo) or XBLA's with Bean on. A model's capture keeps
  the native picture; an icon's takes the pack's (gfx_pc.cpp
  `gevr_capture_texpack`, laid out as `gevr_texpack_upload` lays it), and
  while that picture is still decoding nothing is sent (the N64 one would
  stick): the watch's ask 3 s later gets it. The rectangle draws only part of the texture (padded: 5 texels of
  the rounds' 8, 14 of the grenade's 16; drawn whole, the round had a block
  beside it), its coordinates running up the screen (the icons are stored
  upside down): the watch crops and turns the picture as the rectangle's
  coordinates say (ItemModel `picture`; fast3d keeps a rectangle's
  coordinates whole, as gfx_sp_tri1 does, not halved as a triangle's), hard
  pixels for the N64's small ones. A slash stands in until it comes. The
  same icon goes between the counts wherever the watch shows them in a game
  (owner, 2026-12-08): Bond's Watch's weapon line under the LCD, its Ammo
  reading (the icon in place of the reading's symbol and slash; the symbol
  and "7 / 42" until the icon has come) and the Weapons page. With no counts
  (unarmed, or the gun's icon not here yet) the Ammo reading keeps a bullet:
  the held gun's icon or the PP7's 9 mm.
- **Weapons & gadgets** (the game watch's second page; every mode but
  spectating): each hand's weapon and its ammo as the HUD counter shows it
  (gunfire.c `generate_ammo_total_microcode`'s rules), and the magazine's bar.
  The game sends each hand's magazine size (`GevrCompanionState.magSize`,
  the weapon's `MagSize`) after the first 152 bytes, so an older watch app
  still reads a newer game and a newer one an older game (no bar).
  INVENTORY opens the game's inventory, line by line as its watch lists it
  (`GevrCompanionInventory`, bondinv.c's lines); a touch equips the line as
  A does there (options.c `gevrWatchEquipLine`, which also leaves the game
  watch's cursor on it), the line in hand ticked. Everywhere, multiplayer too
  (owner, 2026-12-06: equipping is only a weapon switch).
- **Controls** (missions): the controller style by the game's own name
  ("1.2 SOLITAIRE") and the controller turning in 3D: the Touch pair in a
  headset, GoldenEye's N64 controller otherwise.
- **Options** (missions, read only): the music and effects volumes as bars,
  and the game's switches (look up/down, auto-aim, aim control, sight on
  screen, look ahead, ammo on screen, screen, ratio).
- **Objectives & briefing** (missions; the game watch's last page): the list,
  ticked or failed, from objective_status.c `gevrPauseObjective`, and
  BRIEFING, which opens the mission's briefing (the background, M, Q and
  Moneypenny, as the game's page has them; `GevrCompanionBriefing`) in a
  sheet that scrolls. GoldenEye's spaced title ("B Y E L O M O R Y E  D A M")
  is closed up there, and the sections' numbers dropped.

Every page fits the screen. The two long lists, the inventory and the
briefing, open in sheets of their own, where the crown scrolls. The pages'
buttons are small, in the watch's LCD letters (`PageButton`): a full watchOS
button is a third of a 40 mm screen.
- **Match:** in a match the arena's photo with its name, the clock (time
  left or played), and the leaders with their portraits as the character
  select has them: the first three, the last of them you when you are
  further down, your row lit; Scores opens the whole board. A game without
  the scoreboard: your points, kills and deaths. In a mission: the mission
  clock, kills and objectives done.
- **The crosshair:** the KILLS reading's symbol, and the face's crosshair
  divider, is the game's own crosshair once a game has sent it.
- **Heart rate:** BPM, the workout's time and calories, Start/End.

**Look** (Settings, owner 2026-12-06): Black or Gradient behind Bond's
Watch, the other pages on black; or **Game watch**, the whole app on the
green screen of GoldenEye's own watch: every page, Bond's Watch too (the
whole screen; owner: no disc inside the arcs), and the sheets on that green,
the arcs' unlit segments dark on it, the lists green with the
line in focus white on a brighter bar (the game's 0xAA00B0 / 0x3000B0), the
models in the screen's green with their shading. The screen is one green
(0, 64, 4), the middle of the game's 54..74, because a model's SceneView
draws opaque on watchOS and takes it as its background; and the models are
opaque, as see-through ones showed their inner faces. `BondPalette.gameWatch`
holds the look (the complications never set it); a page is drawn anew when
it changes.

**Font** (Settings, Look; owner 2026-12-08): Watch, the system's crisp
letters, or Game, the letters the player's game draws now (the N64's, the
HD pack's or Bean's). With Game the watch asks any game that talks for both
fonts once a game, keeps them (Application Support/fonts) and registers them
for the app, so the last game's letters stay outside a game. Bank Gothic is
the pages' lettering (its lower case small capitals, as the game's objectives
and briefing are); Zurich the scoreboard's names. The seven-segment digits
stay; the complications keep the system font (another process).

**Demo data** (Settings, on by default since 2026-12-08; owner 2026-12-06): with no game
in a level the pages show a made-up mission in Dam instead of standing
empty (DemoData.swift): the PP7 in hand, an inventory, objectives, a
briefing that says it is the demo; and beside it a match in Temple (owner
2026-12-08), so the Radar and Match pages show too, whatever Only the mode's
pages says: four players on the board (you second, with the game's
portraits), the radar as radar.c draws a free-for-all (you white in the
middle, the others yellow, moving). Its radar disc, Temple's photo and the
portraits are asked of a game as the guns are. Bond's Watch stays the watch (the time,
the Move ring, the battery; owner 2026-12-06: it is a watch face outside a
game), so only a real game changes it (`CompanionLink.liveGame`). The
toolbar's watch button, page turns, equips and the abort work on the demo as
on a game. The guns and controllers come from a game (every model it sends is
kept in Application Support/models): the app carries none of the game's art.
With Demo data on, any game that is talking, at its menus or in a level, is
asked for each demo gun and the N64 controller the watch has no model of,
when the pages want nothing, five times each at most (`nextDemoModel`). At
the menus there is no HUD to draw at, so the title's draw (lv.c) takes the
ask and draws the item for capture (gevr_companion_game.c
`gevrCompanionMenuDraw`); test_companion_menu_model.py checks the menus send
them byte for byte as a level does, and test_companion_model.py that a level
sends a gun Bond doesn't carry. A game entering a level takes over at once;
leaving it brings the demo back.

Settings: each page on or off, its place (swipe a row), "Only the mode's
pages" (the game watch's pages in missions, radar and score in multiplayer;
Controls and Options only from a game that sends them); taps on hit,
low health (under 25%, once on crossing), a kill, being killed; Workout with
a game.

**Taps:** hits closer than half a second apart are one tap. A death replaces
the other taps. A tap costs far less battery than the screen and the heart
rate sensor; each kind can be turned off.

**Workout:** a Fitness Gaming workout keeps the app up with the wrist down,
measures the heart rate (sent to the game: `gevrCompanionHeartRate`, unused
there so far), saves to Fitness, and is mirrored to the iPhone, which keeps
the iPhone app running in the background: without it iOS suspends that app
as it leaves the screen, and the relay with it. Settings > Workout > Start
by itself (owner 2026-12-08: a game must not take the watch over unasked,
yet a Quest's Horde match lost the watch 12 s after the phone went to a
pocket):
- **Quest & PC** (the default): leaving the iPhone app while a LAN game is
  sending asks the watch for its workout (ios_watch.mm `relayKeepAlive`:
  HKHealthStore `startWatchAppWithWorkoutConfiguration`, a background task
  holding the app up until the mirroring comes, about a second on the
  owner's devices). watchOS starts the watch app for it
  (`GEVRWatchDelegate.handle`). The iPhone app has to be open when the
  Quest first finds it.
- **Every game:** a game starting with the app in front starts one too (the
  old Workout with a game switch, which carries over if someone set it).
- **Off:** only the Action Button and the Heart page start one.

Kept up this way, the iPhone's game logs one watchdog "no retrace" (it
draws nothing in the background); that is not a hang.

The workout ends by itself, however it started (owner 2026-12-07: it ran on
after the game was closed, left at its menus or sent to the background).
`WorkoutManager.gameTick` takes what the game is doing
(`CompanionLink.activity`): a level running, paused, at its menus, or gone.
The last sign of play is a level running, a press on the watch, or a page
turned in a paused game (from the headset too). The workout ends 5 minutes
after the last play with no game talking (closed, the phone away, or none
found after a start by hand), or 10 minutes with the game at its menus or
paused. A game sent to the background counts as its menus: its game thread
stops (the Quest parks it), the HUD with it, and the companion's worker says
idle once a second. A minute before the end the watch taps (also in the
background, which the workout allows) and a card over the pages counts down
with Keep going. Fitness saves the workout to the last play, without the idle
minutes; one with under a minute of play is discarded. The rules are
`WorkoutQuiet.swift` (Foundation only), checked second by second on a Mac by
`port/watchos/Tests/WorkoutQuietCheck.swift` (the command is in its header):
hand start with no game, closed, menus, paused, touches, Keep going, menus
then gone, gone then menus, play coming back. The simulator build is unsigned,
so HealthKit refuses its workout ("Missing com.apple.developer.healthkit
entitlement"); `GEVR_WATCH_DO=ending@3` shows the warning card without one, and
`SIMCTL_CHILD_GEVR_WATCH_WORKOUT_SCALE=0.1` shortens the waits on a signed build.

**Action Button** (Ultra): pick GoldenEye VR in the watch's Settings >
Action Button. The first press starts the workout (`StartGameWorkoutIntent`).
During it, each press opens or closes the in-game watch
(`OpenGameWatchIntent`, donated when the workout starts). The game takes it
as a START pulse (input.c `inputCompanionStart`), never in a cutscene, where
START would skip it. While the game is paused its HUD isn't drawn, so the
level's tick (lv.c, `gevrCompanionPauseTick`) keeps the watch in the game,
flagged paused ("DAM · PAUSED"); the next press closes the pause. GoldenEye locks the controls while its watch is up (bondview2.c), the lock that keeps the press out of cutscenes, so a paused game (`gevrCompanionGamePaused`) lets the press through; each press is logged ("watch: press -> START (controls locked 1, paused 1, watch 5)"). Double tap (Series 9 / Ultra 2 and later, watchOS 11)
presses the watch button: the clock on Bond's Watch, the toolbar's elsewhere.

**Complications** ("Bond's Watch", any face and the Smart Stack): round (both
arcs, kills or the battery in the middle), corner (a gauge), rectangular (both
arcs as bars, the mode, the weapon and its ammo) and inline. The app writes
their snapshot to the App Group `group.com.mrsco.goldeneyevr` and reloads them
when a game starts or ends; the battery they read themselves.

watchOS has no third-party watch faces. Bond's Watch page plus watchOS's
Settings > General > Return to Clock > GoldenEye VR (return to the app) is as
close as Apple allows; the complications put the arcs on Apple's faces.

## Building and signing

`tools/build_ios.sh` builds the watch app and its extension into the iPhone
app (port/ios/project.yml: `GoldenEyeVRWatch`, `GoldenEyeVRWidgets`; the watch
app goes in the bundle's Watch folder). The app build no longer passes `-sdk`,
which would force the iPhone SDK on the watch targets.

| Bundle id | Entitlements |
| --- | --- |
| com.mrsco.goldeneyevr | HealthKit (port/ios/gevr-ios.entitlements, or gevr-ios-icloud.entitlements with GEVR_ICLOUD=1) |
| com.mrsco.goldeneyevr.watchkitapp | HealthKit, App Group group.com.mrsco.goldeneyevr |
| com.mrsco.goldeneyevr.watchkitapp.widgets | App Group group.com.mrsco.goldeneyevr |

Development builds sign automatically (team 449Y259APN). The two watch App
IDs are registered (2026-12-05, through the App Store Connect API with the
team key) with HealthKit and App Groups on; the iOS App ID has HealthKit.

The App Group `group.com.mrsco.goldeneyevr` was made by hand in the developer
portal (2026-12-05) and ticked on both watch App IDs: the App Store Connect
API cannot create one, and Xcode's attempt with the API key fails
("Authentication failed ... bearer token"). With it there, automatic signing
makes both watch profiles with the group.

The TestFlight archive signs manually with one profile, so it needs a
profile for each of the two new ids. Those are for the release scripts.

## Tested

- port/tests/test_companion.py: the C packets against the Swift offsets, and
  the LAN way against a mock iPhone (question, rate, objectives, idle, press,
  heart rate, status).
- port/tests/test_companion_pause.py: the hidden PC game in Dam with its relay
  on loopback (`GEVR_WATCH_RELAY=127.0.0.1:port`, no mDNS): a press pauses,
  and five seconds later, with the watch all the way up and the controls
  locked, the next press carries on. It fails without the fix (2026-12-06).
- port/tests/test_companion_pictures.py (2026-12-08): the hidden PC game in
  Dam with the N64's art, the HD pack and Bean: the crosshair, the radar disc
  (a disc in its alpha), Dam's and Surface's photos, Bond's and the "?"
  portrait (four parts), and both fonts, each under its kind; the HD pack's
  pictures bigger than the N64's, Bean's Dam photo XBLA's; the fonts load in
  FreeType with every letter and digit, E F L T H D with their top-left
  corners inked, O and 0 with holes, the % with its slash through its
  middle, and the HD pack's under another name. It fails with the tracer
  dropping each loop's first corner (E and F 0.0), and with the N64 cut at
  half cover (the % middle 0.02).
- port/tests/test_companion_mp.py, step 7 (2026-12-08): the scoreboard of a
  Practice match with seven bots: eight players, this one flagged once with
  the state's own numbers, best first, every row with a character and a
  name; the arena's photo and this player's portrait asked and back. It
  fails with the self flag left out.
- port/tests/test_companion_icon_packs.py (2026-12-07): the hidden PC game in
  Dam with the HD pack, then with Bean: the 9mm round's, the rifle round's
  and the grenade's icons come back as the pack's pictures (bigger than the
  N64's), the rectangle over the same part and upright. It fails with the
  capture on the N64 pictures (the HD run sent the N64's 8x12 before).
- port/tests/test_companion_model.py: the hidden PC game in Dam: the hand's
  gun asked for while playing and back whole (every part, one hash, the
  layout, textured), the hand unchanged after; with the game's watch up, an
  inventory item, the N64 controller and the Touch pair (no collapsed
  triangles in any); the ammo icons (2026-12-07): the hand's gun's and the
  KF7's with the watch up and a grenade's while playing, each one textured
  rectangle of the N64 picture's size, its texture running up the screen,
  and none for the knife; the watch down again. The models are written
  beside the game (model-<item>.bin, icon-<item>.bin).
- port/tests/test_companion_music.py: the hidden PC game in Dam: the state's
  musicHash (one, nonzero, steady); asked for, the music back whole (171
  parts, 1025664 bytes), its header, 11025 Hz, a loop the sequence's own
  (6.00 s intro, 180.06 s loop), loud enough, the seam no bigger than the
  music's own steps; the game's states kept coming while it rendered; a
  second ask answered at once with the same bytes. It writes the watch's
  file and a WAV beside the game (watch-music.bin, watch-music.wav).
- port/tests/test_companion_menu_music.py: the hidden PC game left at its
  menus: the idle states carry one nonzero musicHash; asked for there, the
  theme back whole (GEWM header, 11025 Hz, its byte count); still at the
  menus after, and the idle states kept coming while it rendered.
- port/tests/test_companion_sounds.py (2026-12-09): the hidden PC game in
  Dam: the state's soundsHash (one, nonzero, steady); asked for, the sound
  effects back whole (46548 bytes, eight parts, in 0.4 s), their header, its
  hash the state's, 22050 Hz, the five sounds (beep 0.10 s, static 2.93 s,
  choose 0.29 s, watch up 0.41 s, down 0.48 s), each audible and the loudest
  at full range, the same bytes run after run; the game's states kept coming;
  a second ask answered at once with the same bytes. It writes the watch's
  file and a WAV of each sound beside the game.
- port/tests/test_companion_mp.py (2026-12-07): the hidden PC game in a
  Practice match (Bunker II, seven bots, 5 minutes; hosted on 127.0.0.1 at an
  ephemeral port, not 27007), the test playing the iPhone and the watch: mode
  multiplayer with the map's name, no difficulty, objectives or briefing; the
  radar flagged, this player at the centre and all seven bots (the eight
  blips the state carries), moving; the clock flagged as time left, falling
  60 a second; the inventory, the hand's item in it, and a gun's model (the
  KF7) captured mid-match; the Action Button pausing (GoldenEye's pause
  page) and the next press playing on; a death (DEAD, deaths and the death
  event up, no radar while dead). The round's first START is its "press
  START" (pressstart), the watch's press too: the test passes it first.
- port/tests/test_companion_spectate.py (2026-12-07): Practice with Watch
  bots (PracticeCheats 512): mode spectate, the map's name, nothing of a
  player's (no radar, blips, hand, health or inventory), and still a
  spectator after the Action Button's press.
- port/tests/test_companion_coop.py (2026-12-07): couch co-op of two in Dam
  (the online co-op party on loopback): mode co-op with the mission and
  difficulty the game logs, the objectives' texts, a briefing, the clock;
  player 2's own watch never reaches the Apple Watch; the Action Button
  raises player 1's watch, a page turn from the watch turns it, the next
  press lowers it; the PP7's model; the host's abort ends the mission.
- port/tests/test_companion_split.py (2026-12-07): GoldenEye's own versus
  (Local Multiplayer, two virtual pads, Temple): mode multiplayer, the radar
  with player 2 on it and the empty seats off it (it had no radar before:
  radar.c's view needed a session), the clock left, player 2's pause not the
  watch's, the Action Button pausing player 1, the KF7's model. The radar's
  offline rules are also in pause_radar_native.cpp (test_pause_ui.py).
- Shared by the play tests of the modes: port/tests/companion_rig.py (the
  phone and the watch on the relay, live pad presses through gevr_script.txt).
- Simulators (2026-12-06): demo data on the Ultra (the face, every page, the
  watch raised with a timed `GEVR_WATCH_DO` "watch" press); with Pause music
  on and the test's watch-music.bin in the app's Application Support, the
  speaker button over the pages and the audio engine started. The file's way
  through the iPhone (`transferFile`) and the speaker on a real watch are
  not run yet.
- Simulators (2026-12-06): the iPhone game in Dam to the Ultra: the PP7
  turning on the Weapons page and in the inventory sheet's header, the N64
  controller on the Controls page. The Touch pair on the watch is not seen
  yet (the PC capture renders right).
- port/tests/test_companion_pages.py: the hidden PC game in Dam, the test
  playing the iPhone and the watch on loopback: the state's pages fields, the
  inventory and the briefing; a page turn refused with the game's watch down;
  the Action Button raising it on mission status, turns from the watch to
  controls and briefing, the next press lowering it; an equip that changes the
  hand and a stale one refused; the abort taking the game to its menus.
- Simulators (2026-12-06): the hidden PC game through the iPhone app's relay
  to the Ultra watch: the game's watch raised and turned by the pad, the
  watch's pages following (status, weapons, controls, options, briefing) and
  coming home when it came down; then a turn from the watch (a timed
  `GEVR_WATCH_DO` touch, simulator builds only) turning the game's watch to
  controls, the game's own next turn followed, an equip (Unarmed) and the
  abort, each logged by the game.
- Simulators (2026-12-05): the iPhone game in Dam to the watch directly; the
  hidden PC game and the Quest (v0.6.0 batch + this branch) through the
  iPhone app's relay to the watch. The simulator's Bonjour record stays on
  the Mac, so a stand-in `dns-sd -R` record pointed the LAN at it.
- Hardware (2026-12-05, iPhone 16 Pro Max + Apple Watch Ultra, signed
  development builds): the iPhone game in Dam to the watch directly (the
  mission clock, PP7 and its ammo, the heart rate from the workout); the
  hidden PC game through the relay of a locked iPhone, whose app HealthKit
  had started in the background for the watch's workout (found in 0.5 s, the
  watch turned to Bond's Watch at the level and back to standby after it).
  With the workout ended, the suspended phone app's relay is silent, as
  expected. The Quest on the real phone's relay is not run yet (the same LAN
  way as the PC; on the simulators it worked).

## Not done

- No Wear OS app. The packets and the relay don't care which watch reads them.
- The game doesn't show the heart rate.
- The iPhone game doesn't open the watch app by itself
  (`HKHealthStore startWatchApp`). The workout starts from the watch.
