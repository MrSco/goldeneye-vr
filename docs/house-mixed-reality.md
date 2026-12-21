# House mixed reality: GoldenEye guards in your home (plan)

Branch `t3/quest-spatial-mr-enemies`, planned 2026-12-03. Not started.

The game reads the player's scanned home (every room, its walls, doors, windows
and furniture). In passthrough, waves of life-size GoldenEye guards come into
the house, and you fight them as Bond on foot. Built on Horde (docs/horde-mode.md)
and on the Diorama's room reading (docs/mixed-reality.md).

## Owner decisions (2026-12-03)

1. **Real GoldenEye AI, everywhere.** The scan becomes a GoldenEye level's
   collision tiles (stan) and waypoint pads, so chrTick, the ailists, gunfire and
   line of sight run unchanged. The Diorama's plucked guards move to the same real
   AI, through **one shared module** (message sent to the in-game launcher thread,
   t3/mobile-safari-touch-support). Reuse code wherever possible.
2. **Horde waves.** Points, bosses on 10/20, Oddjob swarms on 5/15, wall buys and
   the mystery box.
3. **Walk only.** No stick movement or snap turn: the guards stay on your real
   floor.
4. **The whole house, stairs if we can.** Every Space Setup room. The fallback, if
   stairs fail, is every room on one floor. The Guardian is off (boundaryless).
5. **Occlusion:** the scan's walls and furniture hide guards on every headset, and
   the Depth API on Quest 3/3S hides them behind anything else (people, pets, a
   moved chair, your hands).
6. **Entrances, all four:** out of sight through doorways (GoldenEye's own hidden
   spawns), wall breaches, through windows, and boss entrances.
7. **Real cover both ways.** Real walls and furniture stop bullets from both sides.
   Bullet holes and blood land on the real surfaces.
8. **Safety:** for advanced users, behind a clear warning. A stairs warning if
   it's feasible. No other guards.
9. **Multiplayer:** solo first, with co-op designed in. Then two headsets in the
   same house, and browser and flat spectators.
10. **Platforms:** every passthrough headset (Quest, Vision Pro, Android XR, Pico,
    Steam Frame where it has a scene API).
11. **Breaches** show a real slice of the run's GoldenEye level (a corridor),
    world-locked. Guards come out of it. You can shoot into it but not walk in.
12. **Each run picks a level theme:** its guards, guns and music, and its corridor
    behind the breaches.
13. **Scan:** the mesh is preferred and boxes are fine. Ask the player to re-run
    Space Setup with a scan when the mesh is missing. Stairs only with a mesh.
14. **Menus:** our choice, in the new in-game folders (docs/in-game-launcher.md,
    below).
15. **Wall buys and the box** are placed automatically on clear walls and table
    tops, and can be grabbed and moved during the setup break.
16. **Frame rate** (our choice, below): the game's usual target for the art set.
17. **At most 8 guards alive at once.** The rest of the wave queues.
18. **House damage** (decals, breaches) lasts the whole run.

## Choices made for the owner

- **Menus.** Horde's map list in **Multiplayer > Host a Game** (the Online folder,
  `src/game/gevr_online.c`) gets **Your House**. It's listed only where the headset
  can read a room, with the theme level chosen beside it. Solo is a one-player host,
  as Horde is today. **Options > Mixed reality** gets the house rows: re-scan (it
  starts Space Setup), Depth occlusion, Stairs warning, the warning shown again.
  The first start shows the safety warning once and records that it was accepted.
- **Frame rate.** Quest 3 runs N64 and GE-X art at 120 Hz. Quest 3 runs Bean at
  90 Hz, because 120 still drops frames. Quest 2 runs Bean at 90 Hz, with grey
  passthrough and no Depth API. If measurements show a drop, cut in this order:
  first lower the depth occlusion's resolution, then make the breach corridor
  plainer, and only then lower the guard count.
- **Name** on screen: "Your House" in the map list. Use no other name until the
  owner picks one.

## How it fits together

```
Space Setup / ARKit / Android XR scene ──> HouseModel (platform-neutral)
                                              │
                    ┌─────────────────────────┼──────────────────────────┐
                    v                         v                          v
        house stan + pads (shared      occluders (depth-only        net snapshot (co-op,
        with the Diorama's plucking)   walls/boxes/mesh)            spectators, browser)
                    │
        theme level loaded as usual (setup, guards, guns, music, BG for breach slices)
        + its BG hidden, Bond = the head, Horde director with house spawn rules
```

### 1. HouseModel (platform-neutral)

`port/vr/vr_house.{h,cpp}` holds one struct: rooms, each with a floor polygon and
height. Walls are segments with their openings (DOOR_FRAME, WINDOW_FRAME).
Furniture is boxes with labels. The mesh, when there is one, is per room in the
existing 25 cm grid (vr_mr.cpp).
- Readers: Quest (`vr_openxr.cpp`'s scene pass, extended from "the nearest floor"
  to every room), visionOS (SceneReconstructionProvider and PlaneDetection),
  Android XR, and Pico. Headsets with no scene API get a manual room trace with the
  controller.
- The model serializes to bytes. The test fixtures are the owner's dumped house and
  hand-made houses. Joiners and spectators receive the same bytes.

### 2. House to GoldenEye level (the shared module)

- **Stan tiles:** the floor polygons, triangulated, minus the furniture footprints
  (a footprint can be crossed by line of sight but not walked). Each edge links
  to a neighbour tile or is a wall. Door frames link rooms. Gaps that are only
  windows stay walls.
- **Pads and waypoints:** reuse `gevr_arena.c`'s tile to waypoint graph (tile
  centre, shared edge midpoint). It already gives Horde guard navigation on
  maps without their own pads.
- **Scale and placement:** play space metres times the theme level's scale
  (docs memory: setup units x 1/levelscale = cm). Put the house in an empty part
  of the level's coordinate space, so the level's own geometry never touches it.
- **3D cover:** GoldenEye's line of sight (`stanTestLineUnobstructed`) is mostly
  2D over tiles. Add a ray test against the house's boxes and mesh to guard line
  of sight and to both sides' shot traces. Then a low couch blocks a crouching
  player and not a standing one. This has to be researched first.
- **Shared** with the Diorama: a plucked guard gets the same house level, at the
  Diorama's scale.

### 3. Horde in the house

- The theme level loads as Horde loads it: guards, weapons, music. Its BG is not
  drawn and its own pads aren't used. The house stan and pads replace them.
- **Bond is the head.** His position follows the head with no stan push-back, so
  a wrong scan never shoves the player. The floor height comes from the house.
  Moving and turning with the stick are off.
- **Spawns:** Horde's rules for hidden spawns, line of sight and distance from
  players run on house pads: another room, behind a door frame. Window and breach
  spawns are added as entrance pads. The cap is 8 alive at once.
- **Windows:** a guard appears in the slice outside the window, the glass breaks
  (GoldenEye's glass effect) and he steps in. Check Dab's Mod and PD VR for a
  climb or drop-in animation before making one up.
- **Breaches:** a blast decal and a hole on a scanned wall, with a short corridor
  of the theme level's BG drawn world-locked behind it. Its stan joins the house
  stan, so guards walk out of it. Bosses always arrive by a breach or a door
  entrance.
- **Wall buys and the box:** automatic on clear walls and tables, spread across
  the rooms. They can be moved with grip during the setup break.

### 4. Drawing

- Passthrough is behind everything, with guards, pickups and effects at 1:1.
- **Scan occlusion:** the house's walls, boxes and mesh are drawn before the
  level, clear and depth written (done, step 4).
- **Depth API** (`XR_META_environment_depth`, Quest 3/3S): a soft depth test in
  Fast3D's shader, for character, pickup and effect draws only.
- **Grounding:** blob shadows under the guards. Their light is matched to the
  passthrough brightness where the platform gives it.
- **Decals:** bullet holes, blood (PD splat port) and scorch marks go on house
  surfaces and stay for the whole run, oldest first when the budget is full.

### 5. Safety

- The warning screen on first start (advanced users, no Guardian).
- **Stairs warning:** from the mesh, a step down of more than ~15 cm ahead of the
  feet shows a floor-edge glow. Without a mesh, there's no warning and no stairs
  play.

### 6. Multiplayer and spectators (after solo)

- Every house fact goes in the Horde snapshot (HouseModel bytes and breach
  states), so late joiners and spectators get it.
- **Spectators:** the spectator Diorama draws the house as simple walls and
  furniture on the table, in a browser and on flat screens.
  The table frames the house alone: its stage is the house's floor plan
  (`gevrHouseStageBoundsXZ`; the house rooms have no BG bounds), and no room of the theme
  level is drawn on it (owner 2026-12-08: "it shows the facility map next to the model of my
  house"). Log: `diorama: the stage, x .. z ..`; test: `test_house_net_start` c.
- **Same house, two headsets:** colocation discovery and a shared anchor (Meta's
  shared spatial anchors), so both see the same scan. On Vision Pro, SharePlay or
  shared world anchors.

## Steps

0. **Headset spikes** (Quest 3, owner's house):
   - the boundaryless manifest flag;
   - the room query returning every room (tracking across rooms);
   - re-running Space Setup with a mesh scan;
   - the Depth API's availability and cost at 90 and 120 Hz.
   Then dump the house to a fixture.
1. HouseModel, the Quest reader for every room, serialization, fixture tests.
2. The house level: stan, pads, 3D cover. Tests: a guard paths room to room
   through a door; line of sight blocked by a wall, over a low box, by a tall box;
   no path through a window.
3. House Horde solo with real AI. Bond is the head. Spawns, cap, waves on the
   hidden PC build with a fixture house (`--hidden`), then the headset.
4. Drawing: scan occlusion, the Depth API, shadows, decals.
5. Entrances: windows, breaches with level slices, bosses.
6. Wall buys and the box, the stairs warning, stairs and several floors.
7. The Diorama's plucking moves to the shared house level and real AI (with the
   launcher thread).
8. Spectators, then same-house co-op.
9. Other platforms: visionOS, Android XR, Pico, the manual trace fallback. **On hold**
   (owner, 2026-12-04): the house mode is Quest only for now.

Every step adds class tests per the owner's rule, and a real-game play test on the
PC rig with a fixture house where one is possible.

## What the owner's Quest 3 offers (2026-12-03)

The runtime's extension list (`available:` lines in the log) shows:
- **Offered:**
  - `XR_META_environment_depth` v2 (the Depth API);
  - `XR_META_environment_raycast` (rays against the real room, no scan needed);
  - `XR_FB_scene` v4 and `XR_FB_scene_capture` (to start Space Setup from the game);
  - `XR_META_spatial_entity_mesh` and `_room_mesh`;
  - the cross-vendor `XR_EXT_spatial_entity` / `_plane_tracking` / `_anchor` / `_persistence`, which Android XR also has.
- **Not offered:** `XR_META_boundary_visibility`, the runtime switch that hides the
  boundary while passthrough shows. The other way is the manifest's
  `com.oculus.feature.BOUNDARYLESS_APP`, but it turns the boundary off for the whole
  app, VR included, and Meta's rules forbid immersive content in a boundaryless app.
  Until the switch appears, walking between rooms means turning the boundary off in
  the headset's own settings, which the warning screen explains.
- **Space Setup** has 114 entities: 43 furniture boxes and tops, 58 wall faces,
  DOOR_FRAME and WINDOW_FRAME, two floors about 3.4 m apart, and no GLOBAL_MESH.

### Step 1 (done): the house model and the Quest reader

- `port/include/gevr_house.h`, `port/src/gevr_house.c`:
  - the platform-neutral house;
  - its text form, one item per line;
  - questions: which room a point is in, area, floor levels;
  - the live scan.
- `vr_openxr.cpp`'s scene pass now also keeps the rooms apart:
  - each entity's room comes from the room containers;
  - each room's floor and ceiling come from `xrGetSpaceRoomLayoutFB`;
  - the floor outline comes from `xrGetSpaceBoundary2DFB`;
  - wall faces, door, window and gap openings, and furniture boxes with their labels
    (wall art skipped);
  - the mesh, appended per room.

  When the pass finishes it logs each room (`house: room N ...`) and saves
  `data/gevr_house.txt`.
- **Scan switch:** with `data/gevr_house_scan.txt` present, the scene pass runs
  without the Diorama, and house mode will ask for it the same way
  (`gevrHouseRequestScan`).
- **Tests:** `port/tests/test_house.py` checks:
  - building a house and every rejected input;
  - which room a point is in, across two floors, and floor levels;
  - meshes appending, and a deep copy;
  - the text form both ways, with nine bad files and the tolerated extras.
- **The owner's scan stays private:** it isn't committed to this repo. Fixtures in
  the repo are hand-made houses.

### Step 2 design: the house as GoldenEye collision tiles, pads and props

From a map of the engine (2026-12-03):

**Collision tiles (stan).** The house is added to the theme level's own stan while
it loads: `ob.c` `gevrConvertStan`, while the whole bank is still free.
- **Placement:** in an unused corner of the level's coordinates.
- **Room ids:** one contiguous run per house room id, each id between
  `g_MaxNumRooms` and 139.
- **Tiles are triangles.** The inside test, height and midpoint all use a tile's
  first three points.
- **Shading:** `mid.half` 0x0FFF, or guards are drawn dark.
- **Winding:** the interior is left of every edge.
- **Links:** stay within 512 KB of `standTileStart`.
- **The level keeps its own tiles and pads,** so its doors and glass stay valid.
- **The triangles** come from each room's outline, triangulated. Doorways join two
  rooms' outlines with a quad (the two rooms' frames of one door). A door into
  unscanned space gets a short stub out of its room.
  A doorway is dropped only where its strip of the room's edge overlaps one already put in
  (by more than a cm), not where its end lies near one: a door to the outside and a
  doorway side by side on one wall, a few cm apart, had cut the rooms apart (owner's
  scan 2026-12-08: the hall's stairs top lost the living room, and Horde found no way
  in; `house_tiles_native` `test_doors_side_by_side`). Each way in is logged:
  `house: way in pad P, a door out / a doorway / a window, in room R at x y z`.

**Tile edges are walls of infinite height** for line of sight and shots. So the
furniture is not cut out of the floor tiles: a couch would block shots up to the
ceiling. Instead, each piece of furniture becomes an invisible obstacle prop with its
real height, as GoldenEye's crates are. Then:
- guards walk round it (`stanTestVolume` tests props);
- shots and sight pass over a low couch and not through a tall shelf
  (`stanTestLineUnobstructed` tests props' heights).

**Pads and waypoints** come from the walkable grid (`gevr_house_nav.c`):
- rooms on one floor are walkable;
- furniture, grown by a guard's body, is not;
- rugs and wall shelves don't block;
- walls block steps except at door and gap frames;
- windows never link;
- a door to nowhere scanned is walkable 2 m out of it (`GEVR_HOUSE_STUB_DEPTH`; 0.6 m until 2026-12-06).

`gevr_arena.c`'s per-tile graph is not used: it would put waypoints inside
furniture, and a pad per tile and per edge would be thousands.

**Rooms and drawing.** Characters are drawn only in rooms the portal walk marks as
rendered, so each house room is forced onto the draw list. Hearing
(`bgRoomsSharePortal`) and sound paths (`gevrSndPathDistance`) need the house's own
room connections. `RoomPropListBlockIndices` must be sized to `MAXROOMCOUNT`.

**Unscanned space between rooms** (the owner's upstairs hallway is not a Space Setup
room) is handled the way GoldenEye handles unseen guards:
- a guard whose pads don't reach Bond goes round off stage, out of sight, and comes in
  by a way in on Bond's walk (built 2026-12-07 in Horde, not as waypoint links: see
  "Guards follow Bond from room to room" below);
- the same doors are where guards come in out of sight.

The scan screen asks for hallways to be scanned as rooms, for guards walking in
view.

**Bullets.** The player's shots test BG triangles first and the stan edge after, and
guards' shots test stan only. With no BG, house walls (unlinked edges) stop shots.
Decals on house surfaces need their own path, since there are no BG triangles.

**Thrown things** (2026-12-07, owner: a proximity mine thrown at a wall went through it). Every
throw and launch (gun.c `gunInitProjectileObject`, Bond's and guards') is a sticky projectile,
which moves in propobj.c `handles_projectile_motion`: it tests BG triangles and props, and walks
the stan only to keep its tile. The house has no BG, so a mine crossed a wall's tile edge, left the
stan, and fell into the level under the house. The house's surfaces as shots meet them
(`gevrHouseThrowHit`, the walls, floors, ceilings and furniture every machine has) are its BG
there: a mine sticks to a wall, floor or ceiling, a grenade or knife bounces, a rocket goes off.
A hit on a see-through floor (3 cm under the real one) goes up onto the real floor.
`test_house_throw` throws a mine at a wall and at the floor and a grenade at the wall.

On the owner's scan, the grid (25 cm) gives:
- **downstairs:** room 4 mostly connected (301 of 388 cells; furniture cuts off
  small pockets);
- **upstairs:** rooms 0 and 3 connected; room 1 has no scanned way in.

### Step 2 progress (2026-12-03)

Built and tested off the game (`python port/tests/test_house.py`; with
`GEVR_HOUSE_PRIVATE=<scan>` it also runs the owner's scan, kept in the private tools
repo):
- **Floor triangles** (`gevr_house_tiles.c`): each room's outline ear-clipped, the
  door frame ends put in by splitting triangles afterwards (ear clipping drops points
  on a straight edge); doorway quads between rooms, 2 m stubs out of doors to
  unscanned space (and breaches), whose entrance pad is 0.4 m in from the far end: a guard
  comes in from past the opening and walks in through it; links by exact shared edges. `gevrHouseTilesWalk` walks them as
  stan.c's tile walk does.
- **Collision tiles** (`gevr_house_stan.c`): the triangles go into the level's
  converted stan before its end marker: clockwise, links in 8-byte steps from 128
  bytes before the first tile, one run per room id. Room ids follow the level's
  (`max(stan rooms, BG rooms) + 1`); house rooms past 139 share the last id. The
  house sits beside the level's tiles, 20 m off. From the ROM, every level has 200+ m
  spare on one side; Dam (137 BG rooms) leaves one room id, the rest 40+. A stan unit
  is 0.8 cm on Facility and 11 cm on Runway.
- The test runs **GoldenEye's own stan code** (stanBuildRoomData,
  stanFindTileBelowPos, the tile walk, pasted from `src/game/stan.c`) on a level stan
  with the house added, at Facility's, Bunker's and Runway's scales. Our walk and
  GoldenEye's agree on every line that doesn't pass within a stan unit of a door
  jamb.
- **Pads and links** (`gevr_house_pads.c`): a pad per doorway and entrance, floor
  pads about 1.2 m apart, most open spots first, never in furniture. Links must be
  clear on the grid and walkable on the triangles along the line and 12 cm each side.
  Squeezes too tight for a pad get pads along the grid's shortest way. A door no link
  reaches (furniture in the way) is dropped. Rule: what the grid joins, the pads join.
  The owner's house: 39 pads, 60 links, 5 separate walks (room 1 has no scanned way
  in, and furniture closes off pockets).

**Overlapping rooms.** The owner's stairwell (room 2) is scanned over the downstairs
room (room 4). Its floor is 2 cm higher, so in the overlap GoldenEye stands guards on
the stairwell's tiles, and the two rooms' tiles don't link there. Fixing this needs the
rooms on one floor cut against each other (a planar overlay of the outlines). It
belongs with step 6 (stairs and several floors), since it's the stairwell.

**In the game (done, 2026-12-03).** `--house <file>` (PC build, tests) picks the
house for every stage until the menu exists (step 3).
- **Loading:** `bg.c` gives `gevr_house_level.c` the level's scale and BG room
  count before its stan loads; `ob.c` adds the house tiles after `gevrConvertStan`.
  The per-room prop tables (`initobjects.c`, `chrprop.c`) grow to the house's ids.
- **Setup** (`src/game/gevr_house_setup.c`, from `prop.c` after
  `gevrArenaPrepareSetup`): the house pads, one waypoint per group, appended.
- **Furniture:** each box is a bound pad and a standard object filling it on each
  axis (flags 0x20/0x40/0x80; 0x10 alone fits uniformly), collisions forced,
  invincible. The game stands such an object on the floor, so wall shelves (over
  0.5 m up) and rugs (under 0.2 m) are left out. The objects are drawn as
  cardboard boxes for now (useful flat and for spectators); step 4 stops drawing
  them in passthrough. The prop stream is copied whole, so arena's pointer to its
  own props moves with it (`gevrArenaPropsMoved`).
- **Drawing:** the house rooms have no BG, so the portal walk never marked them
  drawn, and their guards stayed off screen (not drawn, not animated). `bg.c` marks
  them drawn after the visibility pass. A spawn there is then on screen, so it
  needs spawn flag 0x10 or a spot out of view, as the game's own rule says.
- **Sound:** `gevr_sndpath.c` measured sound between rooms along portals; the house
  has none, so a shot in the next house room was silent. House rooms now use
  straight distance, as GoldenEye did. Guards' hearing was straight already.
- **Test** (`port/tests/test_house_walk.py`, hidden PC build, fixture house in
  Facility): `GEVR_HOUSE_WALK=auto` sends an idle guard 7.5 m between two rooms
  with `chrGoToPad`; he arrives without leaving the house tiles. Bond watches from
  the pad farthest off the way (standing in a doorway he blocks the guard).
  `GEVR_HOUSE_LINES` runs the game's line test: the wall blocks, the door is clear,
  the couch blocks at 40 cm and not at 150 cm, and only because of its object.
  Dam, Facility and Runway agree; so does the owner's scan (5 rooms, 70 tiles, 39
  pads, 28 of 38 furniture boxes solid).

**Not done in step 2:** the planar overlay for overlapping rooms (step 6). Crouching
behind a couch does not hide the player yet: guards' sight is one line at their eye
height (`chrCanSeeBond`), so it passes over anything lower. That is the "3D cover"
research item.

### Step 3 progress (2026-12-03)

**"Your House" is a switch, not a map.** Horde's list is the first 26 stages, and
tests pin those counts. So the house is a YOUR HOUSE ON/OFF row under HORDE MAP,
and the map above it is the theme: its guards, weapons and music. The row shows
once there is a scan (`--house` on the PC, the headset's own scan in VR). On the
pause window's Match tab, the ON/OFF value makes it a toggle by itself.
- **On the wire:** the stage code gets bit 0x80 (`NET_STAGE_HOUSE`, `net_match.h`).
  The level loaded is the code without the bit (`netStageLevelId`). Turning it on or
  off during a run waits for the retry, as a new map does.
- **Settings:** `HordeHouse` in the ini, beside `HordeStage`.
- **Solo from the folder (2026-12-06; a mode since 2026-12-07):** Online's
  **Practice** has **Mode: Horde** (the owner: "I like how we used to have the horde
  mode in multiplayer, not a separate option"; the first page's 4. Horde is gone).
  Its Level grid has a **Your House** tile first when there is a scan. Picking it
  turns the house on (the safety notice the first time), and its Theme row picks
  the map. START plays it alone on this machine (`net_core.c` netHordeSoloHost).
  Before this, the only way in was to host an online Horde.
- **Loading:** `gevr_house_level.c` puts the house in the level only for a Your
  House round (`netRoundHouse`), from `--house`'s file or else the headset's scan.
  Outside Horde, `--house` still puts every stage in the house, for the step 2 tests.

**Horde in it** (`gevr_horde.c`, with `gevrHouseHordePads`):
- Stations and wall buys go on the house floor pads. The start is the floor pad
  farthest from every way in, so guards walk in instead of crowding a door beside
  Bond. In VR, Bond is wherever the player stands.
- Guards come in at the entrance pads (doors out of the scan), or at the doorways
  between rooms if there are none. The least used way in this wave goes first (a newly
  blown breach has none yet), so a wave spreads over every door, breach and window
  (owner 2026-12-06: "they all also seemed to spawn from the same place").
- **The only door gets blocked.** A guard who sees Bond from the doorway stops
  there to shoot. In the fixture, the line from the front door runs through the
  inner door. When every way in is taken, the guard comes in on a floor pad just
  inside one instead.
- **8 alive at most.** This is checked with Horde's can-spawn test, not counted
  as a failed spawn.
- **The last resort** (owner 2026-12-08: no guard all wave). The player's rooms can
  join the rest only through unscanned space, with every way into them within the
  spawn's 2.5 m of him (a window's climb-in spot under the headset) or none open.
  After 5 s with no way in passing, a guard comes in on the spot of the player's walk,
  way in or plain floor, farthest from every player: unseen first, never within
  1.2 m (`horde_rules.h` `hordeLastResortPick`). A guard off stage whose ways in to
  Bond are all ruled out comes in the same way. Log: `horde: no way in passes: the
  last resort, pad P, D m from the nearest player`. Test:
  `port/tests/test_house_horde_cut_off.py` (Bond on the fixture bedroom's breach pad).
- **Sight decides.** The house rooms are always drawn, so the game's own
  off-screen test would see through walls. In the house, spawns pass flag 0x10, and
  Horde's own line-of-sight test decides instead.
- **Logs:** a spawn logs its pad, room and the number alive. After 5 s with no
  spawn, Horde logs why (near a player, in sight, no route, refused, free slots)
  and where the wave's guards stand.

**Test** (`port/tests/test_house_horde.py`, hidden PC build):
- The host's Horde is set to Facility, YOUR HOUSE on, starting at wave 5 (a swarm
  wave, whose one-player cap is normally 12). The `gevr_net.txt` word `wave` presses
  START WAVE, and the script clicks Resume on the pause window.
- Bond starts on a house pad. Every guard comes in on a house pad in a house room,
  8 alive at most, and a spawn pad is always found.
- With the house off, the same run is Facility as it is and reaches 12 alive.
- It hosts again if another test's host holds the port.

**Bond is the head in VR** (`bondview2.c` `gevrHouseHeadSeat`):
- In a Your House round, while Bond is alive and not spectating or downed, he is set
  each tick where the headset is in the room (`gevrHouseHeadWorld`: place origin
  + 100 × play-space metres). He is not walked there through collision, so a real
  step through a scanned wall or into a furniture box is not pushed back.
- Paused (the pause window, the watch), down or dead, the eye is the real head every
  frame, not the stopped body nor the menu's head offset (`gevr_house_eye.h`; owner
  2026-12-09: paused, "the windows and objects kind of float and move around with me";
  `house_native.c` `test_eye_is_head`).
- Stick, snap and smooth turns and the vv_theta feedback do not turn him; the
  body's yaw follows the play space's yaw offset, so the house never turns away
  from the room. His eye height is the head's.
- Horde's start is the floor pad under the headset, so its reachable stations and
  spawn pads count from his real room. Horde picks pads during the load, before the
  first stereo frame, so the test is the game's stereo test without the in-level
  frame.
- A house round shows passthrough with a clear eye and no sky on a headset that has
  passthrough (`vr_mr.cpp` `mr_house_round`); one without draws the house plain. Turning YOUR HOUSE on asks the headset for its
  rooms, and a house round without a scan asks too.
- A scope's image is its own picture, with no passthrough in it: there the see-through
  walls drew black (owner, 2026-12-09, the AK's scope "just all black" where the room
  is). Over passthrough each scope out takes the house drawn plain, the walls, floors
  and ceilings a screen without passthrough sees (`VR_SCOPE_ONLY`), and the
  see-through walls are the eyes' alone (`VR_SCOPE_SKIP`, `gfx_vr_scope_skip`;
  `gevr_house_setup.c` `gevrHouseOccludeDepth`). Its furniture boxes too, which the eyes
  never get over passthrough (`chrprop.c` chrpropRender: scope-only for each scope out;
  owner, 2026-12-09: plain walls alone were "not my room", the scope should show "exactly
  what the PC player would see").
- The off hand's watch arm sits on the real hand, over passthrough and in every other
  mode: its palm on the controller's grip, as the Diorama's arm. The gun's fit (GunOffZ)
  moves only the gun; until 2026-12-09 the arm took it too, and the owner's -12.35 cm put
  its wrist at the trigger finger, in the house and in solo VR. `bondview2.c` gevrOffWristBackCm, every off-hand
  site (the arm, the watch raised, the bat's and a two-handed gun's off palm). What the arm holds
  moves with it (gevrOffHandMovedCm): the hand-reload magazine in the off hand (Gun fit's held ammo),
  and so the places it grabs a magazine or racks the gun from; until 2026-12-14 those kept the old
  base and floated 14 cm ahead of the hand. `test_offhand_wrist`.

**Headset (Quest 3, owner's scan, 2026-12-03):**
- The round loads, "Bond is the head", and the real room shows through with
  life-size guards in it. Wave 1 spawned 6 guards at room 82.
- The cardboard furniture boxes still draw. A headset resting on the desk sees
  only the inside of the desk's box (step 4 hides them).
- Only 2 of 9 spawn pads are reachable from the ground floor. Rooms 2 and 4 are
  the lower floor (−2.97 m), and nothing joins the floors until stairs (step 6),
  so those rooms' ways in are probably most of the rest (not yet checked pad by
  pad). One ground-floor room has no scanned way in.

**A recentre keeps the house on the room** (`gevr_house.c` play-space frames):
- The play space is LOCAL_FLOOR, so a recentre (or a Guardian change) moves its
  origin. The reference-space-change event's pose (the new origin in the old
  space) is queued and applied from its changeTime, as the screen's is.
- Each scan keeps the frame it was read in, and so does the round's copy. The head
  maps into the house through both, and the head lock's yaw subtracts the turn
  between them. An event without a pose is logged; the house is then out of line
  until the next scan.
- `test_house` checks the math: a point fixed in the room keeps its house metres
  through two moves, a fixed direction keeps its heading, and the rotation turns
  the way OpenXR's yaw does.
- Not yet seen on the headset: a recentre needs the Meta button held, which adb
  cannot do.

Step 3 is done apart from that headset check.

### Step 4 progress (2026-12-04)

**The furniture boxes are gone.** In a house round, `chrprop.c` skips the props
`gevr_house_setup.c` placed for furniture (`gevrHouseHidesProp`). They still block
shots, sight and walking.

**Scan occlusion: the real walls and furniture hide the guards behind them**
(`gevr_house_occlude.c`, drawn by `gevrHouseOccludeDepth` in `lv.c` before the level):
- The surfaces are:
  - each scanned wall, with its doors, windows and openings cut out;
  - each floor 3 cm under the floor, and each ceiling 3 cm over the ceiling, so feet
    on the floor are not cut;
  - each furniture box's top and sides (a rug is too flat to count).
- Where the scan has a room mesh, the mesh is used too, less what lies on a scanned
  surface. The owner's Quest 3 scan: 163 000 triangles, 58 000 of them on the
  surfaces. The rest is merged on the finest grid that keeps the total within
  24 000 triangles (about 15 cm on that scan).
- The surfaces are drawn first, before the level, depth tested and depth written,
  with a multiplying blend of black at alpha 0: the eye stays clear (passthrough)
  there, and nothing behind a real wall or piece of furniture is drawn or shaded.
  In-between frame redraws record it as they record any eye draw.
  - The first version drew them last and blended, not depth written. Over the
    owner's scan that overdrew every wall layer at full resolution: house rounds
    were GPU-bound (about 96% busy, 57 to 120 fps). Drawn first: 120/120 fps,
    83% busy with the Depth API on, 86 to 90% with it off (2026-12-04).
- The list goes to the GPU once, as a static mesh (`gevr_static_mesh.h`
  `keepWithoutBean`, kept when Bean is off).
- On the PC, `GEVR_HOUSE_HOLES` turns it on outside a headset round (tests).
- The drawn-room list now holds every house room (`bg.c`). Before that, a guard in
  another house room did not draw at all.
- Tests:
  - `test_house` (`house_occlude_native.c`): the cut openings, floor and ceiling
    offsets, L-shaped floors in both windings, turned boxes, the rug, the mesh drop,
    and the budget merge (an 80 000-triangle sheet).
  - `test_house_holes` (hidden PC, fixture house in Facility, a still guard from
    `GEVR_HOUSE_STAND`):
    - across the wall with the surfaces off, 865 figure pixels;
    - with them on, 0;
    - through the door, 1000.
- Headset (Quest 3, owner's scan, Bean off):
  - The surfaces alone (6 000 triangles) held 120 Hz. The desk, monitor and tissue
    box cut a guard behind them.
  - With the mesh at 35 000 triangles it held 120 Hz, but the GPU was 91 to 96% busy
    (house rounds before this: about 80%). Hence the 24 000 budget. That budget is
    not yet measured on the headset.

**Marks on the house** (`gevr_house_decal.c`, drawn by `gevrHouseOccludeDraw` after
the world, before the name tags, gun and HUD): Bond's shot also tests the
see-through triangles, and the nearest one ends it. Its hole, the Blood patch's
splats and a blast's scorch go in a ring of 200 marks (the oldest replaced) that
lasts the run. `test_house` checks the ray (wall, door, floor) and the ring;
`test_house_holes` fires three shots at the wall: each marks it, the guard behind
stays cut.

**Depth API: real things the scan does not know hide the guards** (Quest 3/3S,
`XR_META_environment_depth`; `gevr_envdepth.c`, `vr_openxr.cpp`, the shader in
`gfx_opengl.cpp`):
- In a house round with **HouseDepth** on (`goldeneye-vr.ini`, default 1), the depth
  provider runs and the room's depth (320 x 320, a layer per eye) is acquired once
  per XR frame for its display time.
- Each world draw's fragment shader looks along its pixel's ray into the depth map.
  Where a real thing (a person, a pet, a moved chair, the player's hands) stands
  more than 8 cm nearer than the pixel, the pixel fades to passthrough. Four texels
  weighed bilinearly soften the map's steps.
- The gun hand, the body, the HUD, menus and the scope's other camera are not
  tested. In-between frames test against the latest depth.
- Hand removal is off: the owner wants real hands to hide guards.
- Tests: `envdepth_native` (the shader's math in C: straight, turned and moved
  views), `test_skin_shader` (a production shader on Mesa with a near and a far
  real surface).
- Headset: real headphones held up cut the near guard; the gun hand and HUD stay.
- A full-screen pass was tried first and dropped: it cost more.

**Shadows:** the guards keep GoldenEye's own shadow (real AI, `chr->ground` on the
house floor). It draws above the floor surface (3 cm down) and within the depth
test's 8 cm margin, so neither cuts it; on the PC rig it shows under the boots.
Not yet seen on the headset: the desk view never shows a guard's feet.

**Still to do in step 4:** see the shadows on the headset in a round where a guard
walks into view on the floor.

### Step 5 progress (2026-12-04)

**Breaches** (`gevr_house_breach.c`, `gevr_house_slice.c`):
- Up to six sites are chosen on outside walls, on stretches with:
  - nothing scanned 1.5 m behind them;
  - room clear of doors and windows (0.4 m each side) and of furniture standing within 1 m
    of the wall;
  - a breach's width of 1.1 m (it is 2 m high).
- A room with no way in comes first, then the floor the headset stands on (the scan's
  y = 0). Each next site is the one farthest from the doors and the sites already chosen,
  at least 2.5 m from them, one a wall. Only doors and sites on its own floor count: a
  first floor's lie under the second floor's in plan (owner's scan 2026-12-08: the first floor's
  two crowded out every ground-floor site, so the first waves blew walls a floor below the
  player and the guards seemed to pop in; `house_breach_native`, two floors).
- A breach is an opening of a new kind (`GEVR_HOUSE_BREACH`). The tiles, pads and walk treat
  it as a door out of the scan: a stub and an entrance pad.
- It starts shut. The see-through surfaces keep the real wall there, and Horde sends no guard
  through it (`gevrHouseSpawnPadShut`).
- Waves blow them open: one from the first wave (2026-12-06: none opened before wave 2,
  and the owner saw guards "appear out of nowhere"), one more every second wave from the
  fourth and one per boss wave (`gevrHouseBreachesForWave`). The wave alone decides, so every machine opens the same ones.
- The host's blast (GoldenEye's medium explosion) goes off just outside the wall, and
  scorches mark each side of the hole. The surfaces are rebuilt without it, and the old list
  is freed a few ticks later.
- **The slice.** The level's portals are its doorways.
  - Each breach takes an upright one a guard could walk through, whose room beyond reaches
    at least 3 m.
  - The portal's bottom middle sits on the hole's, its room turned out of the house.
  - That room and the neighbours lying wholly past the doorway are drawn with the turn in
    their matrix, using bg.c's room projection and fog. Through the hole you see the level's
    own geometry.
  - **Kept to its own hole by the stencil.** Depth alone does not do it: the see-through
    surfaces are cut open at every window, door, gap and blown breach, and nothing past the
    scanned walls has depth. The slice's rooms reach sideways for whole rooms of the level, so
    they showed through any opening looking out where they lie (owner, 2026-12-07: Streets'
    buildings as two tilted panels in a double window, a floating panel in a doorway). Each
    breach now draws its hole's quad first (a little wider than the cut, over the real wall)
    with the `VR_HOUSE_PORTAL_MARK` tag: depth-tested against the surfaces and furniture, it
    sets the stencil's portal bit (0x02; 0x01 is the decal band's) and draws nothing. Its
    rooms follow under `VR_HOUSE_PORTAL_TEST`, drawn only where the bit is set (their depth
    too), then `VR_HOUSE_PORTAL_CLEAR` draws the quad again untested to unset it for the next
    breach. Each eye rasterises the quad into its own stencil, so it is right per eye
    (multiview, emulated multiview, flat). `gfx_opengl.cpp` keeps each draw's mode with its
    record, so the in-between frames' redraws and the scope do the same; the room depth test
    skips the unmarking quad, and SpaceWarp's motion pass skips both quads.
- On the PC rig (Facility): a corridor with its tiled floor and wall shows through the hole,
  and the guard stands in the doorway.

**Windows.** A low window on an outside wall is a way in: the sill no higher than 1.3 m and
nothing scanned behind it. The floor pad just inside it joins the spawn pads. Spawns stay out
of sight as GoldenEye's do, so the player hears and sees the glass go: GoldenEye's own
shatter (`glass.c`, its sound and shards) over the real window. It breaks the first time a
guard comes in and stays broken for the run.
- No climb animation: neither Dab's Mod nor GoldenEye has one for a window, and the climb is
  never seen. GoldenEye's `ANIM_surface_vent_jump` is the candidate if one is wanted.

**Bosses** come in by doors and breaches, never windows. A boss wave blows one more breach.

**Horde's start outside VR** is in the part of the house the most ways in reach. The fixture's
upstairs room has no stairs and, with its own breach, had become the start.

**Tests:**
- `house_breach_native`: the fixture's sites (outside walls only, clear of the couch and the
  cabinet, the doorless upstairs room first), the same order again, the stubs and entrance
  pads, the wall shut and open, the text form, and the wave rule.
- `test_house_horde`:
  - wave 5 blows two open; guards come in by them, never by a shut one;
  - the kitchen window is a way in, and its glass breaks once;
  - wave 10 opens every breach; bosses come, none by the window.
- `test_house_holes`: shut, the breach is the real wall; blown open, Facility's grey tiles
  show through it; with both breaches open, the kitchen window (on the breach wall's plane)
  and the door between the rooms show no level at all.

**Headset** (Quest 3, owner's scan, wave 4): 5 breach sites and 3 climb-in windows; two
breaches blown; 117 to 121 fps at GPU 0.90. The breaches were not in the resting headset's
view, so the slice is seen on the PC rig only.

**Still to do in step 5:** see a breach's slice on the headset, and sync windows and breaches
for co-op clients (step 8). The blast already reaches them as the host's world blast; the
glass shatter does not yet.

### Step 6 progress (2026-12-04)

**Wall buys and the box** (`gevr_house_stations.c`, `src/game/gevr_house_station.c`):
- Every candidate spot in the house, in a fixed order:
  - walls: one every 2 m of a clear stretch (clear of the wall's ends, doors, windows and
    breaches, nothing standing within 0.6 m in front), at chest height (1.25 m), 0.3 m out;
  - table tops: furniture standing on the floor whose top is 0.55 to 1.15 m up, not a couch,
    bed, screen, lamp, plant or wall art;
  - the open floor: a 1.5 m grid, 0.8 m clear of the outline, furniture and doors.
- Horde's 4 box spots and 8 wall buys take spots in the rooms Bond can walk to: the box on a
  table, else the floor; a wall buy on a wall, else a table, else the floor. A room with no
  station yet comes first, then the farthest from those taken (1.2 m apart, then 0.6 m).
- They stand on 16 extra pads after the house's, so Horde's pad-based stations work as in a
  level. In the house each is its item's own size and still (a level's are 2.5x for the guns,
  1.5x for the other buys, turning, 60 cm up): a gun hangs along its wall, a buy on the floor
  or a table lies a few cm up (owner 2026-12-06: "the weapon pickups are huge"). A house's reach is shorter (1 m, the hand 0.5 m) so neighbours don't steal prompts.
- **Moving them:** in the setup break the host grabs one with grip (45 cm reach), carries it
  and lets go. It lands on the table top under the hand, on a wall within 0.45 m (a clear
  stretch), else the floor; outside every room it goes back. The markers move with it. The
  spots players moved are kept in `gevr_house_stations.txt` under a signature of the house's
  shape (rooms, walls, openings), so a re-scan of a changed house starts fresh.
- The prompt in the setup break reads "HOLD B; GRIP MOVES IT".

**Stairs warning** (`gevr_house_drop.c`, `houseDrawDrops` in `gevr_house_setup.c`):
- The mesh's upward faces go on a 10 cm grid, up to 6 surfaces per cell. The feet are the
  common floor at least 1 m under the head.
- Within 1.2 m of the feet, an edge is where the next cell's highest surface (up to 35 cm
  above the feet: a step up is no drop) lies more than 15 cm below them. Not:
  - behind a scanned wall or within 15 cm of one (its thickness, a door's threshold);
  - under furniture (a top up to 1.2 m above the feet: under a table the scan sees only the
    storey below);
  - a hole in the scan: under 0.1 m² anywhere; over a room's floor at the feet's height, under
    0.5 m² or more than 0.6 m deep.
- Each edge is an amber quad on the floor, pulsing, brighter nearer the feet, drawn after the
  world. No mesh, no warning.
- On the owner's scan (ground floor): only the real small steps, and the landing's edge at
  the top of the stairs to the first floor.
- `house_drop_native` (a synthetic stair of 13 treads, a stairwell, a hole, a table) and
  `test_house_drop` (the fixture with a 30 cm pit: the edge glows; no headset or the kitchen,
  nothing does).

**Options > Comfort & display > Mixed reality** (VR): House: depth (`HouseDepth`), House:
stairs warning (`HouseStairs`), House: safety warning (Show again) and House: room scan (Scan
now opens Quest's Space Setup through `XR_FB_scene_capture`; the rooms are read again when it
closes).

**Safety warning:** the first time YOUR HOUSE is turned on in the Horde lobby, the panel asks
(clear the floor, keep pets and people out, walk, the stairs glow, take the headset off when
unsure). I understand keeps it on (`HouseWarned=1`); Not now turns YOUR HOUSE off.

**Guards on stairs** (owner, 2026-12-04: "we should figure that out"). Space Setup has no
stairs label, so the stairs come from the mesh, by one rule for every house (no table per
house):
- **Finding them** (`gevr_house_stairs.c`, `gevrHouseFindStairs`): the mesh's upward faces
  on the drop warning's 10 cm grid. A walk starts on each upper floor inside a room and goes
  down surface to surface, at most a tread (`GEVR_HOUSE_STAIR_STEP`, 0.25 m) at a time,
  until it reaches the lower floor. The surfaces it reaches between the two floors are the
  treads and landings; a handrail, a table or the floor seen under the flight are more than
  a step from any tread. A stair is kept when it joins both floors and is at least 0.3 m²,
  as `GevrHouseStair` (0.3 m cells with their heights). The Quest (`vr_openxr.cpp`) and the
  PC (`--house` files with a mesh, `gevr_house_level.c`) find it the same way. The house's
  text form and its pack carry it, so a peer without the mesh builds the same tiles.
- **Which floor has a cell** (`gevrHouseStairLeaves`): the treads below the top tread's
  height belong to the lower floor, and the upper floor gives that area up (the stairwell's
  hole). The top tread belongs to the upper floor, and the lower floor gives up the area
  under it where an upper room covers it. The tiles and the walkable grid both use this rule.
- **Tiles** (`gevr_house_tiles.c`): a room over a stair is cut on the stair's grid, each
  piece clipped to its cell, and each corner takes its tread's height (the corners where
  treads and floors meet are joined: a tread to its own floor within 0.6 m, to the other
  floor within a tread). Neighbouring pieces link when their shared edge is at the same
  height. The two floors' tiles join edge to edge at the stair's top
  (`gevrHouseTilesCrossLink`), and the stan links them across (`xfloor`, `xlink`). A
  stairwell door at the landing joins the landing's floor (a kind 3 doorway).
- **Walkable grid** (`gevr_house_nav.c`): a stair cell stands at its tread's height and
  steps to the next tread (0.4 m) or a floor (0.6 m). Furniture and walls are tested at
  the height a guard walks there, so storage under a landing and the lower room's walls
  don't block the landing.
- **Pads** (`gevr_house_pads.c`): a pad stands at the height of the tile under it
  (`gevrHouseTileY`). Pads on two floors link when a body-wide walk crosses from one
  floor's tiles to the other's (`gevrHouseTilesWalkFloors`), both ways.
- GoldenEye's own walk does the rest: `chrGoToPad` routes over the links, and the guard
  climbs on the stan, the ground under him rising with the treads.

**The same stair at every angle** (owner, 2026-12-08: "my stairs are a mangled mess", guards
not climbing and the PC player stuck; the same scan joined its floors on one launch and not
on the next). The stair grid runs along the play space's axes, and the house comes in at
whatever angle the play space has that launch, so one stair made different cells each time.
Five rules, for every house:
- **Squared first** (`gevrHouseSquare`): before the stair is looked for, the house turns
  to line its walls up with the axes (the length-weighted angle of its walls and outlines, to
  a quarter turn). The Quest's reader does it (`vr_openxr.cpp`, logged "turned N deg") and
  the turn goes into the live frame (`gevrHouseSetLiveTurned`), so the house still sits on
  the room. The PC's `--house` file is squared the same way, and its frame turns back with it.
  A house with stairs but no mesh is left as it is, since its stairs couldn't be found again.
- **The bottom step stays a step**: the walk down could reach the floor under the bottom
  tread (the scan's floor runs under it) before the tread, and that cell went to the floor.
  The stair then began 0.6 m up, too high to step onto. A tread now keeps its cell.
- **Holes in the flight are filled** (`stairsFillHoles`): a cell or two the scan missed
  between treads takes the height between them, so no cliff is left under the upper floor's
  edge at the top.
- **Steep flights stay one walk**: two stair cells join within 0.5 m (two treads). A steep
  stair's 30 cm cells can be up to 0.47 m apart where a cell takes in half a tread.
- **Pads joined along the tiles** (`padsChain`): when straight links leave a group of pads
  apart from the biggest one (a steep stair's links clip a corner), a way along the tiles
  joins them, with pads where a straight link stops reaching.
- **The floor above keeps its floor over the stair's foot** (`gevrHouseStairLeaves`): the
  upper floor's hole is over the flight only, not over its bottom tread (a step off the lower
  floor). Once the bottom tread kept its cell, the stair's grid reached under the bedroom's
  floor beside the stairwell, and the bedroom lost a strip of floor there.

On the owner's three scans with stairs, each turned to 24 angles and moved three ways: the
floors join every time (without the squaring, at 60 or 61 of the 72).

Tests:
- `house_stan_native` (the fixture with a 13-tread stair at three level scales: the tiles
  walk from the living room to the bedroom, their heights the treads');
- `house_pads_native` (pads on the stair at their treads, links between the floors);
- `house_tiles_native` (each doorway strip, cut or not, joins a room);
- `test_house_stairs` (Facility with the stair house and no stair lines, so the game finds
  the stair in the mesh; `GEVR_HOUSE_WALK=floors` sends a guard from a ground floor pad to a
  bedroom pad by `chrGoToPad`, and he climbs to the bedroom's height, never off the house).

On the owner's scan with its stairs: 43 pads, 64 links, 1 link between the floors.

**Limits:**
- The lower floor under a stair is the stair's, so any room space under a landing is lost
  (a guard can't stand there).
- In a corridor narrower than about 0.5 m, the pads' repair links hug a wall (a pad can sit
  0.12 m from it), and a guard can stick there. This applies to any tight corridor, not only
  stairs. `GEVR_HOUSE_WALK=floors` picks the climb with the fewest links.
- The owner's stair foot has no door in the scan, so its first floor reaches the stair only
  where the rooms meet.
- Not yet checked on the headset.

**Breach blasts:** a just-blown breach's pad takes no guard while its blast burns
(`g_ExplosionTypes[EXPLOSION_MEDIUM2].duration` ticks). Before this, one that came in on it
as it blew died in the blast (`test_house_horde`: the alive count never falls).

### Step 7 progress (2026-12-04)

**The Diorama's figures go into the room's house** (`gevr_house_figures.c`):
- In a solo Diorama round (not online, not Horde), the level loads with the player's own scan at
  the figures' scale: `GevrHouseStanPlace.cm` is 600 world cm a real metre
  (`GEVR_HOUSE_FIGURE_CM`), so a 180 cm guard stands 30 cm tall on the real floor. A house
  round is still life size (`cm` 100).
- A guard let go over the real floor lands as his own level chr: the game's teleport
  (chrai.c's `AI_TRYTeleportingChrToPad` recipe) puts him on the house tile under the drop, and
  from there `chrTick` runs his own AI. He sees Bond, shoots, takes cover and dies with
  the level's rules. There is no room-only AI for him.
- `vr_mr.cpp` keeps his slot as a *real* actor: it draws him with the pose the game gives it
  each tick (`vr_mr_room_set_real_pose`), never moves him itself, and leaves him out of its
  own AI and its shot targeting. The game's shots find him because a live figure stays on the
  on-screen list (`headSwitchVisible`); the level pass leaves his drawing to the room pass.
- Bond plucked and let go over the floor warps in with bondview2.c's warp recipe and plays
  there as himself: his own controls and gunfire (playerTick runs again once he has landed);
  the table keeps showing where he was plucked from (`vr_mr_diorama_set_focus` holds), and his
  stick turns with the head in the house's axes.
- Picked up again, a figure is still until he lands. Put back on the table, or let go off the
  scanned floor, he warps home to where he was plucked from. A dead guard's slot frees after
  12 s. A stage change forgets them all.

**No room AI** (owner, 2026-12-04: "we want real enemy AI from the game to be used and reused
everywhere"). The Diorama's own room AI (Bond's twin-stick walk, the guards' strafe and fire,
tracers, room blood, hats, dropped guns and room ragdolls) is deleted. Every pluck lands as
his level chr:
- with a scan, in the scan;
- without one (Space Setup never run, a Quest 2 without it), in the play area: one room, a
  4 m square about the play space's origin on the floor, walled round
  (`gevrHousePlayArea`, `GEVR_HOUSE_PLAY_AREA_HALF`);
- where no figure house loads (online, Horde, a house too big for the stage), plucking is off
  (`gevrMrRoomTick` checks `gevrHouseLevelFigures`).

A figure in a hand, falling, or standing on a palm is still (`vr_mr.cpp`): he lands in the
house only once he reaches the floor.

**What a death leaves in the room** (owner, 2026-12-05: 0.5.34's room AI had them, so losing
them is a regression). The level's own systems make them in the house. The room pass draws
what lies in the house's rooms (`gevrHouseFiguresRoomDraw`, after the figures): the house's
world laid on the real floor, world cm to play metres (`figuresWorldToPlay`) to the view.
- **Ragdolls:** the house's walls, floors, ceilings and furniture go into the bodies'
  collision as one wall group under its first room (`gevr_ragdoll_house.c`). They are the
  occluder's surfaces, with blown breaches cut out, and are rebuilt when one opens. A body in
  any house room collides with all of them, since house rooms have no portals. This applies
  life size in a house round too. A body in the figures' house is drawn by the room pass, not
  the level's.
- **Hats and guns:** a gun dropped as a guard dies, a hat shot off, and a grenade thrown are the
  game's own objects. They fall and land on the house's tiles under its projectile rules. The
  room pass draws each free object in a house room as the level draws an object
  (`figuresDrawObjects`: its matrix through the view, `modelUpdateRelationsQuick`, then
  `sub_GAME_7F04AC20`'s two passes). It skips the furniture's stand-in boxes
  (`gevrHouseFurnitureProp`), because the real furniture is seen instead.
- **Blood, bullet holes and scorches:** the figures' house gets the house round's surfaces for
  shots, sprays and blasts (`houseBuildOccluders`), as rays only. It is never drawn in the
  level, plain or see-through. Its floors and ceilings sit on the real ones, not 3 cm off, so a
  pool does not show sunk into the carpet. A splat or pool that finds no level geometry lands
  on them (`gevr_blood.c` to `gevrHouseMarkAt`), as in a house round. Bond's shots stop on
  them too and leave holes (chrprop.c), so a wall is now cover there. The room pass draws the
  marks (`gevrHouseMarksDraw`). Metres from world units now go through `gevrHousePlaceCm`
  (600 here), not a fixed 100.

`test_house_figure_effects` (PC): a guard wearing a hat is let go in the room.
`GEVR_FIGURE_HAT` knocks his hat off the way a shot at it does. Bond, warped into the room and
turned to the guard before each shot, shoots him. `GEVR_FIGURE_ROOMPASS` runs the figures' part
of the room pass on the flat PC into a list that is thrown away, and logs what it drew.
Checked:
- the body dies in a room with walls, rests on the room's floor, and is drawn;
- the hat and gun are drawn lying on the floor;
- the stand-in boxes are not drawn;
- the blood pools on the floor under the body and is drawn.

**Stairs** (review R4, 2026-12-05): the surfaces are the walk tiles' house. Where a stair comes
up through a floor, that floor and the ceiling under it are cut on the stair's grid
(`roomSurface`: the cells under its top step and over its foot, as `gevrHouseStairLeaves` cuts
the upper floor's tiles; until 2026-12-20 the surfaces still cut over the foot, and a body fell
through floor a guard stood on), and the stair's walk is its tiles' own slope (`stairWalk`). The rooms' whole outlines
had left a slab no one sees over the stairwell: a body pushed off the landing lay on it, and a
shot or a spray down the stairwell stopped there. Stepped treads were tried and dropped, because
a guard stands on the tiles' slope with his feet inside the treads, and a body dying there was
thrown out of the stair. A body falling into the stairwell slides down the slope to its foot.
The floor under a stair stays whole. The bodies and the figures' rays take the surfaces with no
drop (`gevrHouseOccludersAt(h, 0)`); the see-through ones keep the 3 cm. In the game, a shot
down the stairwell still ends where the bedroom's walk tiles end: GoldenEye's own shot walk
stops at a tile edge with no neighbour, before it reaches the house's surfaces. Tests:
`house_occlude_native` `test_stairwell` puts rays down and up the stairwell, beside it and
along the stair's foot. `test_house_figure_stairwell` (PC) kills a guard at the stairwell's
edge; his body falls down it, and on the old surfaces it lay over the stairwell at 2.79 m.

**Thickness** (2026-12-20): the scan has a face on each side of a wall and a floor, and nothing
between. Two rooms' wall faces back to back, up to 60 cm apart (`NAV_PAIR_GAP`, the doorway
pairing), get the thickness's top and ends, and each opening through either face its sides,
head and sill or threshold across it (`wallGaps`). An upper room's floor over a room's ceiling
up to 1 m under it gets a face from that ceiling up to the floor along its outline and its
stairwell's sides, but not where the stair's walk comes up (`slabs`). A body thrown down the
stairwell toward the door had dropped through the 12 cm beside the door frame and out of the
house, and another lay inside the bedroom's floor, in from the stairwell's side. Shots and the
see-through mask take the same faces. Tests: `house_occlude_native` `test_thickness`;
`test_house_figure_stairwell` logs the body's path (`GEVR_RAGDOLL_PATH`), judges that it went
down through the stairwell to the ground floor wherever it ends there (a guard who stepped aside
before the kill may roll on through the door to the kitchen), and throws it the two ways that
found the gaps (`GEVR_FIGURE_THROW`).

**Cost while unused** (review R7, 2026-12-05): the figures' house goes in at every solo load
where the Diorama can be turned on, so it must cost nothing until a figure is put in it.
- At the load it keeps only what a live switch needs: the rooms, walls, doors, furniture and
  stairs, with their tiles, pads and stan. It does not keep the scan's mesh (`houseChooseBare`).
  The see-through surfaces and the stairs warning of a house round use the mesh. In the figures'
  house only blood sprays used it (shots never did); they now land on the walls, floors, ceilings
  and furniture, as the shots do.
- The surfaces for shots, sprays and blasts, and the bodies' walls (`rdHouseUpdate`), are made
  when a figure first lands (`gevrHouseFiguresUse`, `gevrHouseLevelUsed`).
- A ray tests the triangles only if it comes into their box (`houseRayNearSurfaces`). Shots in
  the level, far from the house, test none of them.
- The room pass does nothing until the house is first used. It draws loose objects from the
  house rooms' own prop lists, not the level's whole active list.

`test_house_figure_unused` (PC) covers both cases:
- With no figure: no mesh is copied, no surfaces or walls are made, the room pass draws
  nothing, and no ray tests the house.
- With a guard dropped in: the surfaces and walls are made when he lands, Bond's Facility shots
  pass the house's box by, and once Bond is in the house the rays test its triangles.

**Tests:** `house_stan_native` checks the figures' scale on Bunker and Runway, including the
"too big" refusal. `test_house_figures` covers the PC rig (`GEVR_HOUSE_FIGURES` loads the
fixture at figure scale, and `GEVR_FIGURE_DROP` stands in for the hand):
- a guard lands on a room tile, fights Bond with his own attack actions, hurts him, stays on
  the floor, and goes home when put back;
- Bond (flat third person standing in for the Diorama's body) lands, stands on the room's
  floor and goes home;
- without the figures' room, the house loads life size.

**Headset (2026-12-04, the owner's scan, Facility):** files/gevr_figure.txt (`<entity> <x> <z>
[floor]`, one drop a line) stands in for the hand. A guard landed in the office, drew at figure
size, and attacked a dropped Bond on his own AI, moving across the room as he fought. The table
focus first jumped to Bond's place in the house for a frame; a figure is now real from the
landing tick, and the table holds.

**Not yet (headset):** the pluck by hand, Bond's shots hitting a room guard (aiming needs the
controllers), and the stick direction.

### Step 8 progress (2026-12-04)

**The host's house to every peer** (`gevr_house_pack.c`, net_core.c `NET_MSG_HOUSE` = 75):
- While a Your House round is set, the host packs its scan (rooms, walls, openings, furniture;
  not the breaches, which every machine adds the same way, nor the mesh, which only the host's
  headset uses): the fixture is 615 bytes. After it, the stations as text (the save file's
  form): where they stand this round, else where a player put them in that house before.
- It goes to each peer once per change in net_photo.h's reliable chunks (the photos' code),
  and always before the match start on the same channel: a peer's load needs it (sent a
  second later, the joiner had loaded the level bare).
- The host repacks each second, so a wall buy or the box carried in the setup break moves
  on every screen (`gevrHouseStationsNetChanged`: the client's markers move, as the host's
  do). Only the host carries them; a client never saves the host's spots as its own.
- A client plays every Your House round in the host's house, never its own scan
  (`netHouseFromHost`), so the tiles, pads, breaches and stations are the same on every
  machine and the host's guards make sense there.
- `house_pack_native` (every field back, the same bytes packed again, cut-short and foreign
  packs refused) and `test_house_net` (two copies: the joiner, with a house of its own, plays
  in the host's: the same rooms, floor pads, spawn pads and station spots, and a wall buy the
  host carries to the kitchen wall lands there on the joiner's screen too).

**The house drawn plain** where no passthrough shows the real one (a flat screen, a headset
without passthrough, a spectator, the browser): its walls (less doors, windows and open
breaches), floors and ceilings, shaded by facing, opaque before the level; the furniture is
already the level's boxes. The ceilings are left off in the Diorama, so its table view looks
in. Rebuilt with the see-through list when a breach opens.

**Not yet:**
- same-house co-op in two headsets needs a shared anchor (Meta's shared spatial anchors) so
  both scans line up; until then a second headset plays the host's house over its own room;
- the spectator Diorama's house is the plain draw above, unchecked on a headset.

### Review fixes (2026-12-05)

One commit each, each with a test that fails without it:

1. The host's house is sent before a round reset. The round being played keeps it for late
   joiners when the next run is set without it (`netHousePack`, `netBeginRoundReset`).
2. A guest who comes back on the same ENet peer gets the house again (`netHouseSlotFresh`).
3. A scan with no floor outline of at least 0.5 m² is no house (`gevrHouseUsable`). A load with
   no tiles or pads leaves the level as it is.
4. A restart of the same stage forgets the plucked figures (`gevrMrStageReset`, from `boss.c`).
5. Shots stop only on the surfaces every machine has, never the host's room mesh alone
   (`gevrHouseShotHit`).
6. Stair heights round to whole millimetres, so a tread's floor does not change with float
   noise (`houseMm`).
7. A house round's passthrough, clear eye and see-through surfaces need a headset with
   passthrough. Without one (PC VR), the house draws plain.
8. A Diorama turned on mid-mission plucks at once. The stan cannot grow mid-mission (it is
   converted in place in the stage's pool, and props, pads and chrs point at its tiles), so the
   figures' room goes in behind the loading screen on every solo headset stage, not only when
   the Diorama is already on. Nothing of it draws or runs until a figure lands in it. With the
   owner's scan it adds no measurable load time on the PC.
9. A figure picked up again leaves the game's AI until he lands in the house again.
10. YOUR HOUSE turns on only from the warning's I understand. Nothing is on or saved before
    the warning is read, and the host and the net rule refuse it unread.
11. The re-scan row knows about `XR_FB_scene_capture` as soon as the instance is made.
12. The rooms' entities load 64 at a time until all are in, so a big house loses no rooms
    (`vr_scene_children_next`, `test_scene_query.py`).

### Owner's headset round fixes (2026-12-07)

The owner's solo Horde in their house showed five things wrong:

1. **The Guardian boundary showed.** A house round now asks the runtime to hide it
   (`XR_META_boundary_visibility`, `vr_boundary_tick`). It does so while passthrough is drawn
   and lets it back when the round or passthrough ends. The runtime offers the extension only
   to an app whose manifest asks for `com.oculus.permission.BOUNDARY_VISIBILITY`; without it
   the extension was hidden ("missing uses-permission" in logcat) and the boundary stayed.
   The vendored `openxr.h` predates the extension, so its names are declared in
   `vr_openxr.cpp`.
2. **A recenter threw the house off the room.** One recenter changes LOCAL and LOCAL_FLOOR,
   and the runtime sends an event for each. Both moved the house. Now the play space's own
   event moves it once. LOCAL's moves it only when no LOCAL_FLOOR event came for the same
   change, and then without its height (`gevrHouseMoveTaken`, `house_native.c`).
   **That was not enough** (owner, the same evening: "if I hold the right menu to recenter, it
   screws up all the positioning of the space; I have to exit Horde and restart it"). The
   house no longer trusts the event. The scan's own entities never move with the play space,
   so up to four of them (located as the scan goes live, `vr_house_anchor_take`) are located
   again every frame (`vr_house_anchor_tick`). The first one that locates gives the play
   frame outright (`gevrHouseFrameFromAnchor`: the anchor's spot and the yaw of its level
   axis then and now). A change over 3 cm or 1° is taken. Smaller ones are tracking's own and
   are left alone. While an anchor decides, the runtime's events are only logged, with their
   pose, beside the anchor's frame. They still move the house when no anchor locates. This
   does not depend on whether an event comes, or on what its pose means.
   Tests: `house_native.c` `test_anchor_frame` (also with GoldenEye's own `atan2f` linked) and
   `test_house_recenter.py`. The second one runs the production functions against a mock
   runtime whose play space moves with no event, through 180°, with an anchor lost and with
   tracking's centimetre.
   On the headset, `data/gevr_recenter.txt` `yaw x z [event]` moves the play space as a
   recenter does: it makes the play space again with its origin at that pose in the old one,
   and `event` also queues the runtime's event. It logs `recenter test before/after`, the
   head in the play space and in the house. The house figures must match while the headset
   keeps still.
3. **The hands looked hollow.** The scan's walls, furniture and room mesh are within arm's
   reach, and they cut the hands, guns and watch arm in their depth test. In a house round
   the hands are drawn on a cleared depth, as the flat game draws its guns.
4. **A guard's legs were cut out at the stairs.** The scanned treads were see-through
   occluders, and a guard walks the stair's ramp, which runs inside them. The mesh's
   triangles on a stair's treads and risers are now left out, and the walk stands in for
   them (`onStairTread`, `meshStair`, `house_occlude_native.c`).
5. **Things stood invisible and hid what was behind them** (an armor pickup over a guard's
   legs, a decapitated guard's body). The theme level's fog still reached the room: props and
   bodies faded out by distance, the smaller the sooner, and a fading draw writes depth for
   its solid pixels. Over passthrough the faded thing showed the room through it while still
   hiding what stood behind. A house round now has no fog and no fade at range
   (`gevrFogDepthColor`, `chrobjFogVisRangeRelated`; `test_house_no_fog`). A fade that is
   left (a body fading out with Bodies stay off) writes no depth over the room
   (`gevrHouseFadeNoDepth`).
6. **Scan now opened Space Setup with no panel in view.** `xrRequestSceneCaptureFB` put the
   headset into Space Setup's room edit (the blue mesh over passthrough), the game stopped
   drawing, and nothing the player could press was found; closing it left the headset stuck
   until a restart. `data/gevr_house_scan.txt` saying `setup` asks for it as the row does,
   for a headset check.
7. **Guards stayed in the room he started in** ("enemies only come from the room I started.
   They don't come to other rooms. If I go into another room, they kind of just stand still
   and wait until I come back"). See the next section.

### Guards follow Bond from room to room (2026-12-07)

Two mechanisms kept the guards in the start room; both are in `gevr_horde.c`.

**Rooms joined only through unscanned space are separate walks.** The owner's upstairs rooms
join through a hallway that is not a Space Setup room, and the downstairs stairwell overlaps
its room without linking. Where the scan has no floor between two rooms, the pads have no link,
so the rooms are separate walks (the owner's scan: 5). Two things followed:
- Horde kept only the spawn pads on the start's walk (`hordeFinalizePads`). With Bond in a
  room on another walk, no spawn pad reached him ("no route"), so no guard came.
- A guard on another walk had no way to Bond. The chase list's `TRYRunToBond` fails
  ("no go!"), so he stood until Bond came back, or until the stall check removed him (18 s).

Now:
- In the house every way in stays a spawn pad. `hordeSpawnFrom` already asks each spawn for
  a way to a player, so guards come in on the walk the player is on.
- `hordeHouseOffstage` checks each guard twice a second. If his pads don't reach the player
  he chases and no player sees him, he goes round off stage, as GoldenEye moves the guards
  nobody sees. After his straight way's time at a run (3 m/s, never under 2 s), he comes in
  at the nearest way in on the player's walk. Ways in that are shut, too near a player
  (2.5 m), or a window for a boss are skipped, and one no player sees comes first
  (`horde_rules.h` `hordeOffstagePick`). A way in that guards crowd is passed over for the
  next. The move is the AI's teleport to a pad (`AI_TRYTeleportingChrToPad`). A guard who
  climbs in by a window breaks its glass. Log: `horde: guard N goes round off stage from
  room R: in at pad P (room S), D m off, to Bond in room S`.

**Within 15 m the chase list waits.** `m_XblaRunToBondPersistent` (#393) keeps running only
past 15 m. Nearer, a guard who has lost sight of Bond runs for a second and then waits up to
10 s. The stall check counts that second's metre as moving, so it never stepped in. A house is
all within 15 m, so a guard in the next room stood and waited, ten seconds at a time. In the
house, a guard with a way to Bond who has stood unseen for 2 s gets the chase list again, as
the stall check does it (`chrlvMergeKneelToStand`, then the list from the top). Levels keep
the retail timing.

**Log:** `horde: guard N reaches Bond's room R`, once per room Bond is in.

**Tests:**
- `test_house_rooms`: two Horde rounds on the hidden PC build. In each, Bond starts in the
  living room and is then warped into the kitchen.
  - The fixture (the rooms joined by a door): three in four guards walk in within 20 s,
    and none goes off stage. Before the stand-unseen rule, two in four came in 30 s.
  - The fixture with that door replaced by a door out of the kitchen: every way in stays a
    spawn pad, and every guard comes into the kitchen within 15 s by going round off stage
    (2 s on the PC). Before the fix, none came and spawns failed with "no route".
- `horde_native` covers the way-in pick and the timing.
- The owner's 2026-12-03 scan on the PC: Bond warped from the downstairs room into an
  upstairs room on another walk. All six guards came in within 2 s, at three of that room's
  doorway pads.

**Not checked on the headset.** There, Bond is the head (`gevrHouseHeadSeat`). Stepping off
the scan (into the unscanned hallway) keeps his last tile, so the guards keep chasing him into
the room he left until he steps onto another room's floor.

### Online Horde in the house: the owner's report (2026-12-07)

Quest host, PC joiner. The host saw no guards once the PC joined, the guards ran only in the
PC's world, stuck in one room, and the players saw each other's radar dots but not each
other. The fixes:

1. **The joiner starts where the host starts.** The host picks Horde's start from its headset
   (`houseHeadPlay`). A joiner without a headset used to pick the most open floor, so the two
   copies counted the run from different rooms, and the joiner's guards went to its own start.
   The host's stations text now ends with `start N` (a house pad, counted from the house's
   first pad; `gevrHouseStationsText`). The joiner reads it at load (`gevrHouseLevelNetStart`
   in `gevrHouseHordePads`). If the host's start arrives later, `hordeHostStart` adopts it, and
   in the setup break a flat Bond moves there. Log: `house: the host's start is in house room
   R`, then `house: Horde's start, pad P, is in house room R`.
   For PC tests, `GEVR_HOUSE_START_ROOM=N` puts the start in house room N as a headset would.
2. **A teammate's tick no longer unseats the host's Bond.** `gevrHouseHeadSeat` ran for every
   player's tick, so a remote player's tick cleared the seat and pulled the host's Bond off
   the head each frame. Now it seats the local slot only (`test_house_recenter.py`).
3. **Watch and play switch at the break.** A player in a Horde run can ask to watch, and a
   watcher can ask to play. The host makes the change at the next break (the setup break or
   the intermission between waves), never mid-wave (`netHordeSwitchTick`,
   `netHordeAdmitPlayers`). See `docs/spectator.md`.
4. **One join at a time.** A second click while a join was under way started a second join
   and used a second host peer. When the PC left and came back, the host's peers were full
   of half-made joins, so it couldn't rejoin. Join rows now beep while a join is under way
   (`gevrJoinUnderWay`, `test_online_folder.py` case u).

`test_house_net_start.py` (three copies): the host starts in a room other than the one the
joiner would pick. The joiner in the lobby and a late joiner, who watches first and then plays,
both start in the host's room. The host sees each remote in that room. With
`gevrHouseLevelNetStart` returning -1, three of its checks fail.

**Stairs.** The owner's live scan logged no `house: stair` lines, so the first floor was a
separate walk, joined to the rest only off stage, and a teammate down there could not come up.
The headset's saved scan (`gevr_house.txt`, mesh included) showed three causes, each fixed in
`gevr_house_stairs.c` or `gevr_house_pads.c`:

1. **The mesh stops at a room's ceiling.** Between the first floor's ceiling (−0.56 m) and the second
   floor (0 m) the scan has nothing, so the stair's top 0.7 m is missing, and the finder's walk
   (25 cm steps) never got down. When the ordinary walk finds no way down and a lower room's
   ceiling is within 1 m of the upper floor, the finder walks again. This time it may step from
   the upper floor straight down to a tread at that ceiling (a step under it at most), over a
   lower room, if the climb from the lower floor reaches that tread a step at a time (not a duct
   under the ceiling). The stair's walk is then stretched from the lower floor to the upper
   one, so its top meets that floor and each step rises a little more.
2. **The floor above the flight passed for a landing.** The stair runs under the main floor,
   and the scan has that floor's top over the flight. Where no upstairs room covers it, the
   finder took it as a landing at the upper floor's height and mixed it into the stair's cells
   (−2.5 m and 0 m averaged to −1.7 m), which broke the walk into pieces 0.7 m apart. A tread
   now wins over such a landing.
3. **No pads at the stair's top.** The stair is narrow and turns, so no floor pad fit on it
   near the top, and no pad link crossed between the floors. Each stair now gets a pad at its
   foot and one on each side of its top: the cell the upper floor has, and the highest tread
   beside it, preferring one inside the flight.

With the owner's scan, the stair is found (−3.34 m to 0 m), three pad links cross between the
floors, and the first floor joins the second floor (2 walks, down from 4; the other split is the
upstairs hallway, which is not scanned).
Tests (`house_pads_native`): the test stair with its treads cut at the living room's ceiling,
and a stair under the bedroom's floor. Each must be found, climb evenly, and get a 0.3 m pad
link across its top. Each fails with its fix taken out. `GEVR_HOUSE_PRIVATE` runs the owner's
scan; its upstairs pairs fail the "walkable, not linked" check before these fixes too (the
hallway).

**The headset round (2026-12-07 22:00).** The Quest hosted a private Your House Horde with the
owner's live scan and a hidden PC joiner. The scan logged `house: 1 stairs, 1 joins between
floors`. The joiner started in the host's start room (house room 1), and the host's Bond stayed
on the head. The PC left and rejoined twice (`late join: JOINED IN PROGRESS`). The radar's new
log showed the host's feet at −83 cm: the headset sat 84 cm over the floor and the caret took the
eye less the eye height. The carets now stand each player on its ground (`gevrRadarFeetOf`).
Warped into the first floor, the PC shows the host's dot with a caret over it.

**The level through every way out** (owner, 2026-12-08: "the quest Mixed Reality view should
see the game map level through the doors and windows and cracks/holes not nothing at all").
Before, only a blown breach showed a slice of the level; a door or window out of the scan
showed the camera (Quest) or the clear colour (PC joiner's green doorways). Now every door and
window on an outside wall (`gevrHouseOpeningOutside`: nothing scanned behind it, the test the
entrance windows used) and every door with an entrance pad gets its own slice, a doorway of the
level placed on it (`gevr_house_slice.c`, `sliceWays`; logged "house: door N out shows the
level"). A breach's slice shows once it is blown open. On the PC, where the house is drawn
plain (no `GEVR_HOUSE_HOLES`), the slices draw too (`gevrHouseDrawnPlain`). Doorways between
rooms are not ways out and show the house.
Tests: `house_breach_native` (the fixture's front door and kitchen window are outside, the
doorway between its rooms is not; fails with the "nothing behind" test taken out) and
`test_house_holes` (the front door and the kitchen window each show Facility through a slice
of their own, both breaches open).

### The owner's third 12-08 round: Quest host, PC joiner (2026-12-08 18:08)

Reports and their fixes:

1. **Guards the PC never saw, shooting it.** "The enemies don't show on the radar or can be
   seen by the PC person, but they can shoot them." The PC's log said `coop: spawn rx: host slot
   4 body 2 head 57: could not be made here` for 8 of the first 9 guards. The joiner looks up
   the floor under the host's spawn spot itself, and GoldenEye's search (`stanFindTileBelowPos`)
   takes only floors at or under the spot. A guard set on a house floor stands on it exactly,
   a rounding under its tile (pads at 0.02 m, -0.01 m and -3.35 m failed; the one at 0.00 m was
   made). `coopTileUnder` (net_coop.c) looks at the spot, then 30 cm and 1 m above it, as the
   puppets' move already did. `test_house_net_guards.py` (two copies) plays the swarm wave in
   the test house with its floors at a scan's odd heights and checks the joiner makes every
   guard; `GEVR_HOUSE_PRIVATE` plays a real scan (the owner's: 7 of 8 lost before the fix).
2. **No way for the PC to switch to spectating.** The pause window's Player tab drops every
   row but CHARACTER under co-op rules, and Horde is co-op: WATCH NEXT ROUND and READY were
   gone, though Horde switches at its breaks. They stay in Horde now (`gevrPauseReadField`).
   The test hooks `watch` and `play` used to set the slot directly, so the tests passed where
   no player could; they now step the Player tab's rows (`gevrNetHookPlayerRow`), and
   `test_house_net_start` checks they did.
3. **No level through the Quest's windows.** The room depth (HouseDepth=1, `gevr_envdepth.h`)
   hides the game behind real surfaces, and a slice is the level metres past a real wall,
   window or blinds by design. The slice's own draws skip the test now; the hole's quad takes
   it with a 40 cm margin, so what stands well in front of the opening (a person, a hand)
   still covers the view (`gevrEnvDepthPortalRule`, `envdepth_native` test_slice). The quad
   writes only the stencil, so its hidden pixels are discarded, not faded (`uEnvOn` 2,
   `test_skin_shader`; review 2026-12-10: faded, they still marked the hole over the person).
4. **The pause header ran off the window.** Horde's end line ("HORDE OVER - 0 WAVES - 5 KILLS
   - ... PTS") ran under the friends list. The header's lines take smaller type when longer
   than their room (`gevrPauseHeaderLine`, `test_ingame_fit`).

### The owner's fourth 12-08 round: Quest host, PC joiner (2026-12-08 21:00)

1. **The PC walked out.** "The PC player that joined as a client can go through the windows and
   doors out into the level, and we shouldn't let that happen." Each door out of the scan (and
   each breach) has a 2 m stub of floor past it, where guards come in; a player's own move may
   not step onto one now (`gevr_house_level.c` gevrHouseLevelTileIsStub, `bondview2.c`; logged
   "stopped at a door out of the house"). Guards and their pads are as before. The headset's
   player has the real walls. `test_house_door_out` walks Bond at the fixture's door out.
2. **No Watch on joining, none in play.** The PC's click on the listed game joined it as a
   player; Watch was Enter, on the info line. A listed game now asks Play or Watch
   (docs/in-game-launcher.md). In play the PC looked with Escape, which only gave the mouse back;
   Escape is START in play now, so it opens the pause and its WATCH NOW (docs/pc-platforms.md).
   The host's Allow spectators was on throughout.
3. **The windows disagree, and show nothing from their own room.** Step 10's one view (below).

### Step 10 (parts 1 and 2 built 2026-12-08, part 3 2026-12-09): the house in the level (owner, 2026-12-08)

The owner, on the PC's view: "a window right next to another window ... would show a different
view of the level, and it looked disoriented and disjointed ... We should be taking the same
space from the Quest, the model of the house, and basically putting it in the middle of a map,
like cutting out a section of the map ... so that when you look out any of the stuff around
it, you see the level." Each way out has its own slice today, a different doorway of the level
turned onto it, so neighbouring windows disagree.

The owner's answers:

- **Where:** automatic. Each run the host picks the spot and turn where the outside doors and
  windows see the most open level; the same for every player (it travels with the house).
- **Floors:** the lowest floor stands on the level's ground; upper floors look out from their
  height.
- **Guards walk in from the level.** "If we look through the windows of the doors, we can see
  the enemies in the level and they can see us and they can come in ... it'll be less jarring
  and appear out of nowhere less if they spawn in the level and then come through from the
  level."

The parts, in order:

1. **Placement.** Score spots and turns on the level's stan: the lowest floor's footprint over
   level floor at one height, each outside door onto walkable level floor, each window's view
   open. Deterministic from the level and the house; the host sends it.
2. **One view.** The level is drawn as itself around the house, with one transform for every
   opening, and nothing of it inside the house's footprint (clipped there). Inside doorways show
   the house, as now.
3. **Walking in.** The level's floor under the footprint is taken out; the house's outside
   doors are linked to the level's floor outside them (stan links, pads, waypoints), so guards
   spawn in the level out of sight and walk in; windows and breaches keep their climb-ins from
   the level side.

Parts 1 and 2 as built (2026-12-08):

- **The spot** (`port/src/gevr_house_spot.c`, tested by `port/tests/house_spot_native.c`). A
  grid of 1 m cells over the level's stan, each with up to four floor heights and the top of
  any wall in it. The house's footprint is every floor's triangles, door stubs included, one
  cell wider all round. A spot is open when the whole footprint stands on one floor (within
  40 cm) with no wall or floor above it up to the house's height plus 50 cm. Among open spots
  the score counts the open cells round the footprint, with the cells 1 to 4 m out of each way
  out counted three times. When no spot is open, the least bad one is used (each bad cell costs
  40). Ties go to the spot nearer the middle. The search uses whole numbers and no fused
  multiply-add, so every player gets the same spot from the same level and house. Logged as
  "house: stands in the level at x y z cm (ground, score, open or the least bad, ways out,
  rooms)". On Facility, the fixture house stands in the bottling hall (rooms 66 to 68). Not
  yet: turning the house; it keeps the scan's heading.
- **One view** (`src/game/gevr_house_slice.c`). The level's rooms under the spot, and two
  doorways out from them (at most 24), are drawn moved by one translation: the house's place
  less its spot. Every open way out that is in view marks the stencil, the rooms are drawn once
  where it is marked, and the marks are cleared. Through any window, door or breach you see the
  same level, standing where the house stands. Level walls inside the footprint are not
  clipped. An open spot has none; the least bad one may.
- **The window that showed nothing.** In about half the runs the kitchen window showed only the
  fog colour. The house's rooms are numbered after the level's, past the end of the BG file's
  room list. Bond's model position (`bondviewUpdateCurrentRoomPosition`) was read from past the
  list, so it held a different garbage number each run (z -1.9e24 once). That made the
  window's quad fail its range check, and it was never drawn. The list now has empty entries
  for the house's rooms (`bg.c`, logged "bg: the room list holds the house's rooms too"), so
  Bond in the house stands at the origin ("house: Bond in its room N, model position 0 0 0").
  Every reader of a house room's entry gets no lists and the origin. `test_house_holes` checks
  both log lines and the grey of the level through every way out. Two mutations fail it:
  without the entries, and without the state given back after each mark.

Part 3 as built (2026-12-09): the house now stands at its spot, so the slice's translation is
0 0 0.

- **The cut** (`port/src/gevr_house_cut.c`, tested by `port/tests/house_cut_native.c`). It uses
  a grid of 1 m cells on whole stan units. A cell within 25 cm of any house triangle is the
  house's; the stubs of the doors that join the level are left out. Level tiles in the house's
  height band are cut on every grid line, and pieces in the house's cells are dropped. Tiles
  next to a cut tile take the cut's points into their shared edges. A piece over ten points is
  split into fans, and a tile wholly under the house keeps a zero-area piece so its name still
  finds a tile. The first piece of a cut tile keeps its name; the others get unused 0x7Exxxx
  names. The house's triangles follow, a run per room. Everything is whole numbers, so every
  player cuts alike. Logged as "house: in the level, its floor cut out of the level's: ...; N of
  M doors out join it".
- **A door out joins the level.** From the door's middle it goes outward to the first cell that
  is not the house's. The stub's far end moves onto that cell's side. Level floor at the ground
  along that side, at least 60 cm in all, joins it. Facility's floor is small triangles, so no
  one tile covers the side (no door joined at first). The stub's far edge is therefore cut where
  the level's pieces meet it: one stan tile of up to ten points, each part linked both ways to
  its piece. A door with no floor there keeps its stub, its cells become the house's, and the
  others are looked at again.
- **Pads and paths** (`src/game/gevr_house_setup.c` houseJoinLevel):
  - Level pads under the house go, and so do their waypoints.
  - A pad named for a cut tile is put on the piece it stands on.
  - A level way whose straight line crosses the house is cut.
  - A hall that this splits becomes two halls. GoldenEye's own path check
    (`init_path_table_links`) wants every hall's waypoints joined to each other, and on the N64
    it loops forever otherwise: Facility hung loading. The port now logs "paths: the level's
    path tables fail GoldenEye's check" and plays on, and `test_house_walk_in` checks that the
    line never appears.
  - Each joined door's entrance pad stands 15 cm short of the stub's far edge, so a walk from it
    can leave at any angle. From the stub's middle, a walk to a waypoint off to the side ran into
    the stub's side.
  - The entrance pad links to the two nearest level waypoints within 25 m that the game's own
    walk reaches straight.
  - When none does (Archives: its nearest waypoints are round corners), the tiles are searched
    from the pad, never back into the house, for the nearest tile with a level waypoint's pad.
    The way there is pulled straight with the game's walk, and a pad and waypoint go at each bend
    (at most 8): "house: by N tiles from waypoint V to level waypoint W ..., K pads on the way".
  - A cut level way that leaves the level's paths in two gets the same kind of way of pads round
    the house, over the level's tiles, from one end to the far part. In Facility, eight level
    waypoints were left as an island, reached only through a door into a room that led nowhere
    else. Guards on the far side of the level then had no route to Bond in the kitchen of a house
    whose rooms join only outside the scan (`test_house_rooms` split case). Logged as "N level
    ways across it cut (J joined round it, K not)". When no way round exists (the house fills a
    corridor), the parts stay apart, and Horde's off-stage move covers it.
- **What stood there.** The level's objects, doors and weapons inside the cut are freed on the
  first tick ("house: in the level: N of the level's things where it stands are gone").
- **Guards come out of the level.** In Horde, the joined doors' own spawn pads are dropped. The
  level's waypoint pads round the house (in the spot's rooms, within 3 m of its ground, outside
  the cut) become ways in. Horde's own tests then pick among them: out of sight, past 2.5 m, and
  on a walk to Bond. Windows, breaches and doors that join nothing keep their climb-ins. The
  level's pads share one use count, two ways in for each door that joins the level, so most
  guards walk in from the level and each window and breach still gets turns. With every level pad
  a way of its own, 16 of 16 came from the level and the window had none.
- **The floor search.** GoldenEye finds the floor under a spot by testing each tile against the
  triangle of three of its points. A cut piece has up to ten points, so a spot in a piece's corner
  found no floor, and a co-op joiner could not make a guard the host spawned there
  (`test_house_net_guards`). With the house in the level, a tile of more than three points is
  tested against all its edges (`stan.c` stanFindTileBelowPos, PORT). The joiner's "could not be
  made here" line now says why and where.
- **Drawn where they stand.** The level's rooms round the house are marked drawn (`bg.c`), so
  guards and objects there draw, and the house's surfaces hide them except through its ways out.
  Those rooms' walls and floors still draw only through the ways out.
- **The Diorama** (a spectator's table, 2026-12-09; the owner: "should it frame it like it actual
  sits... in the map level geometry?"). The table draws the level's rooms round the house as well
  as the house (`bg.c` gevrDioramaRoomShown). Its stage is the house's floor plan and the level's
  pads round it that guards come out of, the same pads Horde spawns on (`gevr_house_setup.c`
  houseLevelWayIn, gevrHouseStageBoundsXZ). On Facility, the fixture house is about 10 x 5 m and
  the stage 24 x 26 m. A house that stands beside the level (no spot) is still framed alone.
  `test_house_net_start` c and `test_horde_defeat_spectator` (Your House lit about 45%; the house
  alone on black was 2%) cover it.
- **Tests.**
  - `house_cut_native` runs at scales 1, 1.2065 and 0.4757, on 5 m and 2 m quads and on 70 cm
    triangles. It checks:
    - the same bytes on every run;
    - every link answered over the same edge;
    - nothing of the level in the house's cells, and the area kept;
    - unique names;
    - the door joined, walked through both ways, with a wall walk blocked;
    - walks from the entrance pad out to either side.
  - Mutations that fail it: no split points, no door link, and the pad set back.
  - `test_house_walk_in` (PC build, Facility and Archives) covers four things:
    - `GEVR_HOUSE_WALK=in` sends a guard from a level pad 18 to 22 m out to the house's farthest
      ground-floor pad with chrGoToPad. He crosses the level's rooms, comes in by the door and
      gets there.
    - Horde spawns most guards on the level's pads round the house.
    - The path tables pass the game's check.
  - `test_house_rooms` now warps Bond to the kitchen once three guards are in with him, because
    guards walk in from the level. In the split house, every guard reaches the kitchen within
    45 s (one left in the living room took 35 s to walk round outside), some walk round through
    the level, and none comes in by the living room off stage.

## Open questions and risks

- Tracking over a whole house: how far Quest keeps one play space stable when
  walking room to room with the Guardian off. Step 0 measures it.
- Stan is 2D: furniture height cover needs the added 3D test. Breach corridor stan
  must join the house stan.
- Space Setup has no stairs label, so stairs come from the mesh alone, and the
  owner's headset has no mesh yet.
- Animations for window and boss entrances: check the reference ports first.
