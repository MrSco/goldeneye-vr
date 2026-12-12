# iCloud sync (Apple builds)

User idea, 2026-11-22: load the ROM (and packs) on one Apple device and have
the controls, settings and everything else follow on the others. Decided scope
(user): settings, saves and the ROM by default; HD, AI, Bean and other heavy
packs only when the player opts in.

iPhone/iPad, Apple TV and Vision Pro are one App Store Connect app
(`com.mrsco.goldeneyevr`), so one iCloud store reaches all three. Android, PC
and the server are untouched (the header's calls are empty there).

Code: [port/ios/ios_icloud.mm](../port/ios/ios_icloud.mm), interface
[port/include/gevr_icloud.h](../port/include/gevr_icloud.h).

## What moves, and how

| What | Where in iCloud | When |
| --- | --- | --- |
| `goldeneye-vr.ini` | key-value store `ini` (shared) + `ini@ios/tv/vision` (device kind's own) | merged at launch; each save pushes its changed keys |
| `goldeneye.ini` (binds, crosshair...) | `cfg` + `cfg@<family>` | the same |
| `eeprom*.bin` (game saves) | `save:<file>` (bytes + time) | merged at launch; each save pushes |
| ROMs (`*.z64/v64/n64` in the save folder and `data/`) | CloudKit private database, zone `GevrFiles` | at launch, on return to the foreground, after a ROM is chosen, every 15 min |
| Texture packs (`texture-packs/<pack>/`: HD, AI, Bean, mods) | the same, only with **Big packs too** on | the same, Wi-Fi only |

tvOS has no iCloud Drive (Apple QA1935), so files go through CloudKit on every
platform. The key-value store holds 1 MB and 1024 keys: the settings are a few
dictionaries, not one key per setting.

Which keys travel is one table for iCloud and the cross-platform sync:
[port/include/gevr_sync_keys.h](../port/include/gevr_sync_keys.h)
([cloud-sync.md](cloud-sync.md)).

**Per device kind** (not shared): frame rate, display Hz, SpaceWarp, MSAA,
CPU level, stats, the flat screen's size/distance/shape/curve/passthrough,
touch controls and layout, play mode, seated mode, height, world scale, HUD
distance, stereo crosshair, pad-default and look-upright markers, mic mute,
LiveSplit, master volume; in `goldeneye.ini` the `Video.`, mouse and
input-backend keys.

**This device only** (never synced, not even to the same kind): the
split-screen guest seats (`Guest2..4` name, character, loadouts), which pad
is which player (`Input.PlayerN.ControllerIndex`), the audio output
(`Audio.`), the window (`Video.Default*`) and the two iCloud rows. Two Apple
TVs in two rooms keep their own couch setups. Copies an older build put in
the store are ignored.

Everything else (controls, look speed, vibration, gameplay, cheats, gun fits,
multiplayer choices, the player name, the active pack, Bean mode) is shared.

**Joining.** A device pushes nothing to the key-value store until it joins:
when the store already has the other devices' settings (they win; only keys
the cloud lacks go up), or when CloudKit has no `GevrJoined` record (it is the
first device; its settings go up and it leaves the record). Otherwise it waits;
settings that arrive late are used from the next launch. (First device test,
2026-11-22: a new iPad whose store had not come down in 5 s pushed its own
settings over the iPhone's. Store names are `ini2`/`cfg2`/`save2:` since.)
The launch itself never waits (v0.6.1): it joins only when the store already
has the others' settings or an earlier launch found no device had joined
(`.gevr-icloud/first2`). Otherwise the 5 s wait for the store and CloudKit's
answer run beside the game and decide the next launch; this one keeps the
device's own settings. Before, a device that could not reach iCloud waited up
to 17 s at every launch, before the game had a window.

**Settings** merge key by key against `.gevr-icloud/last-*` (the copy last
synced): a key changed here goes up, otherwise the cloud's comes down. Settings
changed on another device while this one runs apply at its next launch.

**Saves are never merged** (user: choose the right one). The save the game
wrote last wins, by the file's own time carried in the store and put back on
the file when it comes down. A save with no progress (no level time, cheat or
007 mode in a used slot of GoldenEye's EEPROM layout) never replaces one with
progress. A replaced save is kept as `eeprom.bin.before-icloud-<date>`, the
last five.

**Files.** An item is a `GevrItem` record (path, stamp, size, chunk count,
generation, content hash for ROMs) and `GevrChunk` records of 32 MB, each one
asset, holding a small archive (one entry for a ROM, every file for a pack).
Chunks are written before the item, so a reader never sees half an upload; a
re-upload is a new generation and the old chunks are deleted after. The item
record is read before and after an upload: if another device put the same
content there meanwhile, ours is dropped. Chunks no item names and a day old
are deleted on each pass. A
download whose target is already there (the game may be using it) waits in
`.gevr-icloud/ready/` and is put in place at the next launch. Same content on
both sides (ROM hash, pack file count and size) is recorded as synced without
moving. Nothing is deleted from iCloud when a file is removed on a device.

**Already here stays.** `.gevr-icloud/files.txt` (each item's stamps as last
synced) starts with `#cloud <id>`, the id of the CloudKit database it was
synced with: a `GevrJoined` record `files-db` holding a random id, made by the
first device to look (an existing record type, so Production needs no schema
deploy). Development builds and TestFlight's use two databases, so after a
switch, or with a `files.txt` from before the line, every item counts as never
synced. An item a device has the first time it syncs with a database is kept
as it is and recorded as synced, whatever iCloud's copy holds: nothing already
installed is downloaded again. Only a missing item comes down, and after that
first sync an item changed on another device does. (Owner, 2026-11-23: TestFlight
over test builds on an iPhone and an Apple TV downloaded Bean and other packs
they had. The test builds' stamps made every TestFlight record look changed in
the cloud, and a pack that differed at all from the first uploader's, by file
count or size, such as Bean with or without its Community Edition overlay, came
down whole.)

Launcher: **Play > Sync**, in a build signed for iCloud: which sync this
device uses, **Off**, **iCloud** or **Google Drive**, one at a time (owner,
2026-11-26; [cloud-sync.md](cloud-sync.md), "Apple devices"). iCloud is off
until chosen (it was on by default through v0.5.28; a device whose ini says
`ICloudSync=1` keeps it). Chosen, **Big packs too** (off) shows under it,
with iCloud's status line. The line under START shows the progress
("iCloud: downloading ge.z64 40%") and a one-time message when a ROM arrives;
the launcher's ROM scan picks it up. Reset all settings leaves the choice
alone (the switches are not rows of the settings table).

## Turning it on (Apple developer account, once)

Builds are unchanged until a build script runs with `GEVR_ICLOUD=1` on a
signed build (device dev install or archive); the simulator never gets it.

1. App ID `com.mrsco.goldeneyevr` (the project's team only): enable **iCloud**
   with **CloudKit**, and create/assign container `iCloud.com.mrsco.goldeneyevr`.
   (Xcode's automatic signing with `-allowProvisioningUpdates` can do both for a
   development build.)
2. Make the App Store profile "GoldenEye VR App Store" again so it carries the
   iCloud entitlements; development profiles likewise.
3. CloudKit Console: after the first development build has synced once (that
   creates the `GevrItem` and `GevrChunk` record types), **Deploy Schema
   Changes** to Production. TestFlight builds use Production; development
   builds use Development, so the two never see each other's files (the
   key-value store has no such split).
4. Build with `GEVR_ICLOUD=1` (`tools/build_ios.sh`, `build_tvos.sh`,
   `build_visionos_native.sh`).

## State

- 2026-11-22, branch `t3/icloud-settings-sync`: App ID iCloud capability (API)
  and container (user, developer site) done; development profiles "GEVR iCloud
  Dev iOS/tvOS" made through the API (Xcode cannot log in with the team key;
  an App Store Connect API script on the Mac). Signed dev builds on an iPhone,
  an iPad and an Apple TV.
- Device test: iPhone joined first (settings + save up, 6 ROMs, Bean, HD-AI,
  Oddjob hat up); iPad joined and took the iPhone's settings, matched the ROMs
  and packs without downloading; identical saves left alone. Apple TV pending.
- `bash port/tests/test_icloud.sh` (Mac, iOS simulator) passes.
- v0.5.26 (2026-11-23): the App Store profiles "GoldenEye VR App Store" and
  "GoldenEye VR tvOS App Store" had gone INVALID when the App ID gained iCloud;
  remade through the API with iCloud, and the
  TestFlight archives built with `GEVR_ICLOUD=1`. The CloudKit schema (GevrItem,
  GevrChunk, GevrJoined) was deployed to Production the same day, for TestFlight's
  ROM and pack sync (the key-value store needs none).
  TestFlight iOS 148 and visionOS 23 have iCloud. tvOS 9 went up without it: App
  Store validation wants `aps-environment` beside iCloud on tvOS (error 90575).
  So the App ID got Push Notifications, both App Store profiles were remade again
  and `tools/build_tvos.sh` adds
  `aps-environment` (production for an archive, development for a dev build):
  tvOS 10 carries iCloud. That capability change left the development profiles
  "GEVR iCloud Dev iOS/tvOS" INVALID: remake them before the next signed dev build.
- 2026-11-23: TestFlight installed over development builds downloaded Bean and
  other packs again on an iPhone and an Apple TV. `files.txt` now belongs to one
  CloudKit database, and what a device already has stays (above).
  `bash port/tests/test_icloud.sh` covers the move rules and the per-database
  `files.txt`.
- Open: deleting from iCloud; speedrun ghosts (`ghosts/`) are not carried.
