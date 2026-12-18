# Generic N64 ROM hack converter

GoldenEye VR currently ships hand-measured layout rows (`g_Layouts` in
`port/src/gevr_romlayout.c`, struct in `port/include/gevr_romlayout.h`) and
campaign-specific C checks for four N64 ROM hacks: **Goldfinger 64 1.0**,
**Tomorrow Never Dies 64 Expanded 06-22**, **Wreck's Mirror Mode**, and
**GoldenEye with Mario Characters V3.17**. Since v0.6.0 removed the pre-game
launcher, campaign selection lives in **Options -> Mods -> Campaigns -> Campaign**
(`gevrCampaignCombo` in `port/vr/vr_menus.cpp`).

This document specifies how to make community GoldenEye 007 (USA) ROM hacks
(for example n64vault.com releases distributed as `.xdelta`, `.bps`, or `.ips`
patches) drop-in without adding per-hack C code to the engine, and records the
first audit across all four built-in hacks plus **Enemy Xenias**.

## Install a hack in the game

1. Install your own GoldenEye 007 USA cartridge as usual.
2. Open **Options → Mods → Campaigns → ROM Hacks → Install from file**. Choose an IPS, BPS or
   xdelta patch, a patched Z64, V64 or N64 cartridge, or a ZIP. Quest and PC
   also read RAR and 7z. If a file is greyed out on Quest, try **Browse archives**
   to open a file manager. A converted ROM pack still needs to be a ZIP.
3. A single supported file installs automatically. For multiple patches or ROMs,
   choose one by its folder and filename. Use **Previous** and **Next** to browse
   or **Cancel** to leave everything unchanged. Import the archive again to add
   another variant. Extract encrypted, split or unsupported archives first.
   The picker accepts up to 128 choices, with a 64 MiB limit per patch or ROM.
4. Select the installed name under **Campaign**. Use **Restart Game** if the
   game is already running. Each imported campaign has its own saves and ghosts.

You can also choose **Install ROM hack or patch** directly in the Campaign list.
Use **Installed** to page through community packs, select one, or remove it.
Use **Mods > Visuals** for texture packs and Bean settings.

Exact matches for the supported Goldfinger 64, Tomorrow Never Dies, Mario
Characters and Mirror Mode releases use their existing campaign entries, saves
and co-op identity. The original Add ROM choices remain available. Modified
versions and Multiplayer Mirror Mode use separate community packs.

For online campaign co-op, everyone needs the same game version and pack. Import
the same patch or equivalent cartridge in-game on both copies, or install the
same prebuilt pack ZIP on both. Different filenames are fine. Protocol 35 checks
the full pack checksum and the base ROM. Players using v0.6.3 must update.
As with built-in hack campaigns, deathmatch, Horde and bots use the original
campaign. No cartridge or patch is sent to another player.

The picker uses gevr_romhack.c, gevr_rommeasure.c and gevr_patch.c. It needs
no Python installation. A local import stores a BPS delta, layout and checksums.
The local filename is a display label outside the checksum list. The optional
Python publisher tool adds audit reports and metadata, so a published ZIP and
a local import can have different identities. The engine accepts only ROM
packs in this version. Scripts and other mod types are unavailable.

The game rejects unsupported layouts. Hacks relying on new N64 executable code
can still behave differently even when conversion succeeds. Keep the original
patch and use the audit tool below for a detailed compatibility report.

### Community hacks: no crash reports, back to GoldenEye on unsupported data

The supported hacks are GoldenEye, XBLA, Goldfinger 64, TND64, Mario, Mirror, GE-X
and the Community Edition. They report crashes as before. A ROM hack the player
imported (a patch, a cartridge or a pack ZIP: a `GEVR_MOD_ROM` pack) is a community
hack. Issues with community hacks are welcome on GitHub and looked at in due time,
but they aren't high priority (owner, 2026-12-18).

- **The run's record.** Each boot writes `gevr_run_hack.txt` (`gevr_modpack.c
  hackRunRecord`) while a ROM pack plays: the pid, the time, and the hack's name, id,
  cartridge hash and source. Any other boot removes the file. On the next start the
  crash reporter (`pc_reports.cpp`, `LogReporter.java`) reads it. A crash or an
  unexpected exit in a run with its own record is never offered or sent.
- **Unsupported data.** The first `hack data: ` log line (`sysLogPrintf` →
  `gevrModLogLine`) ends the session through the game's own exits:
  - Leave in a session; the panel's Back to title otherwise.
  - The campaign is saved as GoldenEye.
  - A host first ends the party's session with `NET_DISCONNECT_HACK_DATA` ('GEHD').
    Every guest then leaves the same way.
  - A guest's own line takes only that guest out.
  - The stop happens once per run. Later lines change nothing.
- **The next start** reads `gevr_hack_stopped.txt` (reason `data`, `host` or
  `crash`) before the launcher picks a campaign:
  - If that hack is still chosen, it plays GoldenEye, saved.
  - The **Back to GoldenEye** notice is shown once, with **Open GitHub issues**,
    **Save debug report** and **OK**.
  - Only choosing the hack again under Options → Mods → Campaigns brings it back.
- **Save debug report** writes what the uploader would have sent:
  - PC and Apple: `debug-reports/` beside the game; a desktop also opens that folder.
  - Quest and Android: `Download/GoldenEye VR`.
  - Web: a browser download.
  The notice and the hack variant of **Send debug log** both offer it.
- The lobby Worker (goldeneyevr.com `services/lobbies/src/hackfilter.ts`) does not file
  v0.6.4's reports from such runs. It recognises them by the dead run's own
  `mods: built … from rom/`, `mods: playing rom-…` and `eeprom-mod-rom-…` lines, and
  answers them 202.
- Tests: `port/tests/test_hack_reports.py` (the hidden PC build, including co-op host
  and guest through `gevr_coop_playtest.py --scenario hackhost|hackguest`),
  `pc_services_native.cpp` and `HackRecordTest.java`.

## Why a converter is needed

GoldenEye VR is a native decomp port, not an N64 emulator. It runs GoldenEye's
compiled C code and reads cartridge data from the player's ROM at run time.

- **Data changes are already generic.** Levels, collision, setups, AI lists,
  object/character/weapon models, textures, fonts, SFX/instrument/music banks,
  gun stats, fog, sky, and text banks are bound directly from the cartridge by
  `port/src/gevr_romcampaign.c` once the loader knows where each table or bank
  lives.
- **Code changes do not execute directly**, because the port does not run
  cartridge MIPS. However, community hacks rarely rewrite the game from
  scratch: they reuse a small set of shared community patches (the **GoldenEye
  Setup Editor** patch set, the **Expansion Pak** RAM loader, **Carnivorous'
  Footsteps** patch, and **Goldfinger's** random-head pools). Native engine
  support therefore scales with the number of *shared patches*, not the number
  of *hacks*.
- **Unrecognised bespoke MIPS** (for example Mario Characters' routines placed
  over dead boot debug printers at `0x80004758`, `0x80004A90`, and `0x80004E98`,
  or Goldfinger's drivable Aston Martin hook at `0x7F082AE8 -> 0x7005C550`)
  belongs in a **Lua logic pack** shipped inside the mod pack, not compiled
  into the engine. The mod system already supports Lua; the rule is that **the
  game carries no mod's code**.

## Design principles (adopted from PaperBoat + Star Rod)

Several lessons carry over directly from Paper Mario's decomp port converter
(PaperBoat + Star Rod):

1. **Measure first.** Before writing engine code, split every hack's diff into
   data vs code and produce a complete inventory of patches, table relocations,
   and external hooks (`audit`).
2. **Move per-hack facts into runtime data.** Replace compiled `g_Layouts` rows
   with `layout.json` and `features.json` loaded at boot.
3. **Auto-locate relocated tables, validate strictly, and fail closed.** Every
   derived address, stride, count, and Expansion Pak slice is bounds-checked
   against the target ROM and inflated data segment; any mismatch refuses the
   campaign and falls back cleanly to retail GoldenEye.
4. **Isolate saves per campaign.** Each converted campaign keeps its own EEPROM
   save file so hack unlocks and mission flags never touch retail GoldenEye or
   another hack.
5. **Layer hack assets below HD packs.** Keep high-resolution texture packs and
   Bean/XBLA replacements layered above hack assets wherever the hack left the
   underlying retail asset unchanged.
6. **Never distribute ROM-derived data.** A mod pack distributes only the
   player-facing patch file (`.xdelta`/`.bps`/`.ips`), derived offsets/metadata,
   and optional Lua scripts—never a ROM, extracted models, textures, audio, or
   verbatim MIPS bytes.
7. **Port bespoke hack logic as Lua and verify by playing.** Every hook ported
   into a mod's `scripts/` folder is validated against real gameplay (and where
   useful against an emulator RDRAM dump), never guessed solely from static
   disassembly.

## Converter workflow and mod pack layout

The optional Python tool in tools/gevr_romhack.py has two commands.

### 1. `audit` (implemented)

```sh
python tools/gevr_romhack.py audit <base.z64> <patch_or_rom> [--json]
python tools/gevr_romhack.py audit <base.z64> --batch <dir> [--json]
```

Accepts a retail GoldenEye 007 (USA / `NGEE`, 12 MiB, CRC `dcbc50d109fd1aa3`)
base ROM in `.z64`, `.v64`, or `.n64` byte order, plus either a patch
(`.xdelta`/VCDIFF via `tools/gex/vcdiff_apply.py`, `.bps`, `.ips`, or a `.zip`
containing one) or an already-patched ROM. `--batch <dir>` scans a directory of
patches/zips/ROMs and prints a summary table for surveying n64vault releases.

For each target, `audit` reports:

- Base and target sizes, header title, game code, CRC, byte order, data segment
  rzip integrity, `file_resource_table` count, and bytes changed per ROM region.
- Every changed 32-bit word across boot code (`0x001000..0x021990`,
  `VA 0x80000400..0x80020D90`) and game code (`0x034B30..0x117880`,
  `VA 0x7F000000..0x7F0E2D50`) with its VA, old/new word, simple MIPS decode
  (`lui`, `addiu`, `ori`, `slti`, `sltiu`, `j`, `jal`, shifts, loads/stores),
  and containing retail function where known.
  - Note on symbols: the repository contains no retail linker or symbol map,
    only sparse `/* NTSC address 0x... */` annotations in `src/game/*.c`.
    `audit` uses those annotations (strictly bounded by retail stack prologues
    so VAs are never misattributed) and reports VA only elsewhere unless a map
    is supplied with `--symbols <map>`.
- Classification of each changed word into four buckets:
  - `(a) known_patch`: matched against a signature registry seeded from words
    shared across the four known hacks (small surgical instruction sets plus
    SHA-256 digests of larger shared blocks, storing no ROM bytes).
  - `(b) relocation`: `lui`+`lo16` pairs (including delay slots and `addu`
    array indexing) whose retail value targeted a bank or table from
    `g_Layouts[0]` (`port/src/gevr_romlayout.c`), plus shifted `PTR_ANIM_*`
    immediates from `assets/animationtable_data.h`.
  - `(c) hook`: `j`/`jal` targeting an address outside retail's boot
    (`0x80000400..0x80020D90`, TLB mirror `0x70000400..0x70020D90`) and game
    (`0x7F000000..0x7F0E2D50`) code ranges.
  - `(d) unknown`: all remaining changed code words.
- Compatibility tier:
  - **`Full`**: only `(a)` known patches and `(b)` relocations; zero
    unrecognised hooks or unknown code words.
  - **`Playable`**: valid target ROM with one or more `(c)` unrecognised hooks
    or `(d)` unknown code words.
  - **`Unsupported`**: non-USA / non-GoldenEye base ROM, patch application
    failure, invalid N64 header, or corrupt/uninflatable data segment.

### 2. `convert` (implemented)

```sh
python tools/gevr_romhack.py convert <base.z64> <hack> -o <pack.zip> \
    --title "Enemy Xenias" --by "Johnny Thunder" --site https://n64vault.com/ge-misc:enemy-xenias
```

Makes a mod pack of `kind: "rom"` (`base: "ge"`) from a hack in either form
its players have it:

- **Its patch** (`.xdelta`, `.bps`, `.ips`), loose or in its download's zip.
  A download often holds several releases (n64vault's TND 64 zip has eleven
  patches in two folders, Mario Characters' nine across three versions).
  Convert takes the newest current one:
  1. it skips anything in an `archived_releases` folder;
  2. it ranks by the versions in the file or folder names when every one has
     one (`V3.17` > `V3.1` > `V3.05`);
  3. otherwise it ranks by the zip's dates.

  It says which one it took and lists the others. `--pick <part of a path>`
  chooses another; two releases that are equally new (Mario Characters
  v2.001's Castle and Egyptian builds) need it.
- **Its patched ROM** (`.z64`, `.v64`, `.n64`, loose or zipped). The pack
  still never holds ROM bytes: convert makes a BPS patch against the
  player's own retail ROM (`make_bps`: unchanged runs are SourceRead,
  moved data SourceCopy, byte runs TargetCopy, the rest literal).

Both forms of a hack make the same pack; only the patch file differs.
`port/tests/test_rompack_convert.py` holds every hack to that.

| File | Contents |
| --- | --- |
| `mod.json` | `kind: "rom"`, `base: "ge"`, `id`, `title`, `by`, `version`, `site`, `coop: true` |
| `rom/patch.xdelta` (`.bps`, `.ips`) | The hack's own patch, as released, or the BPS made from its ROM. Never a ROM |
| `rom/layout.json` | The layout the game plays the patched cartridge by (below) |
| `rom/report.json` | The audit's tier, counts, known patches, relocations and hooks: addresses only, no changed words. `unread`: layout fields convert couldn't read, which play as GoldenEye's |
| `rom/features.json` | The known patch families found, and the image row size |
| `files.sha256` | The mod system's checksum list |

A `Playable` hack makes a pack too. The port plays a hack's levels, models
and tables with GoldenEye's code and the hack patches it knows (Footsteps,
head pools, the Expansion Pak loaders, ...). Convert says what of its own code
won't run. Every hack the tests have converts: Goldfinger 64, TND 64 (V4 and
Expanded), Mirror Mode, Multiplayer Mirror Mode, Mario Characters (V1, v2.001,
V3.x) and Enemy Xenias.

It refuses, with the reason:

- a base that isn't the retail USA cartridge, or a patch made against a
  byte-swapped one;
- code that moves a table to more than one place, or moves one convert
  can't follow;
- tables that don't read: an empty character or prop table, banks that run
  into each other, a gunbarrel load that isn't GoldenEye's code.

#### `rom/layout.json`

GoldenEye's own row (`g_Layouts[0]`) with the fields the hack changed.
Addresses and sizes are hex strings, counts are numbers:

```json
{
  "format": 1,
  "name": "Enemy Xenias",
  "patch": "patch.xdelta",
  "sourceSha256": "<SHA-256 of the retail USA cartridge>",
  "targetSha256": "<SHA-256 of the cartridge the patch builds>",
  "title": "GOLDENEYE",
  "code": "NGEE",
  "crc": "e44e29915dc652fb",
  "romsize": "0x1000000",
  "imagesrom": "0x963b94",
  "numimages": 2698,
  "imagestride": 4,
  "imagemask": "0x7fffff",
  "raw": [["0x2e63f0", "0x24b0"], ["0x2e88a0", "0x3540"], ["0x40ce70", "0x43a0"], ["0x411210", "0x60fa0"],
          ["0x4721b0", "0x1eed0"], ["0x2ebde0", "0x5bc0"], ["0x2f19a0", "0x11b4d0"], ["0x2a4d50", "0x1a572"]],
  "_converter": "tools/gevr_romhack.py convert",
  "_tier": "Full"
}
```

- Required: `format` (1), `name`, `patch` (a file in `rom/`),
  `sourceSha256`, `targetSha256`, and the header the cartridge must carry:
  `title`, `code`, `crc`, `romsize`.
- Optional: every other `gevrRomLayout` field (`port/include/gevr_romlayout.h`),
  so a pack describes anything a built-in row does.
  - Tables and segments: `images`, `imagesrom`, `numimages`, `imagestride`,
    `imagemask`, `chrs`, `numchrs`, `animdata`, `globalimages`,
    `globalbytes`, `props`, `numprops`, `explosions`, `hats`, `hatfirst`,
    `hatcount`, `rarelogo`, `animtable1`, `animtable2`, `memstrings`,
    `randomtracks`, `mpchars`, `mpcharcount`, `headpools`, `headmask`,
    `headwomen`, `footsteps`, `aihooks`, `raw` (all 8 banks as `[rom, size]`)
    and `pieces` (up to 3 Expansion Pak pieces as `[vram, rom, len]`).
  - From the hack's code: `bond` (9 rows of `[body, head]`), `heldprops`
    (32, -1 for none), `nummissions`, `creditsafter`, `advancebelow`,
    `watchtint`, `maleheads`, `nolaser`, `titlebody`, `titlehead`, `itemas`
    (4 rows of `[item, as]`), `bgcradle`, `bgdam`, `gadgetuse` (2),
    `autogunmask`, `glasspen` (2), `timedcase`, `caseammo`, `buttmelee`,
    `cars`, `bonusmissions` (2).
  - Lists have their exact length. Each number is checked at the field's
    width.
- Keys starting with `_` are notes, skipped. Any other key fails the pack:
  a layout this build can't read in full doesn't play.
- Checked before a byte of the cartridge is read: 8 to 64 MB, every bank and
  piece inside it, 4- or 8-byte image rows, 1 to 4096 images, characters
  and props not empty. Bond's outfits and the title's Bond must be
  characters inside the table, held props `-1` or inside theirs, the case's
  ammo a real ammo type, and the hats must fit. The binder's own checks (tables inside the data
  segment, model headers GoldenEye's) follow when it binds.

#### How convert measures a hack

- **Relocations**: the audit's `lui`+`lo16` pairs, each consistent at every
  site.
- **Image rows**: 4 bytes and mask `0x7fffff` when the Editor's 4-byte row
  patch is there, else GoldenEye's 8 and `0xffffff`. **Count**: rows up to
  the `0xFFFF` size that ends the table (`initimages.c`); that gives each
  measured row's count (2698, 3045, 3194, 3915). The bank's bytes (the
  rows' sizes summed) must fit in the cartridge.
- **Banks**: where the code says. Sample banks are sized from their bank
  file (each wave table's base plus length), music from its table (each
  track's address plus packed length). Each is rounded up to 16 bytes but
  never into the next bank. That reproduces every hand-measured row (GE, TND,
  Mario, Mirror, Goldfinger), and gives Enemy Xenias its larger sound
  effects bank (`0x11b4d0`, up from `0xc2ab0`).
- **Gunbarrel** (bank 7): the code's load length (`end - start` at
  7F008E18), capped at GoldenEye's file where the hack kept its bytes.
- **Tables and segments** (`tools/gevr_romhack_measure.py`, `measure_tables`):
  - Expansion Pak pieces: the word-copy loops the hack's loader runs from
    the data segment.
  - Character and prop counts: rows up to the end row the game's loop stops
    at.
  - Hat range: chrRender's two `slti` immediates.
  - Multiplayer characters: the hack's count and its table, when either
    differs from GoldenEye's.
  - Head pools: the code table changed code reads bytes from.
  - Head offset: `bodyChooseHead`'s mask, and whether women skip it.
  - Footsteps: the patch family.
  - Random tracks: kept when they aren't right after the music table.
  - Animation and global image segments: from the relocations, with the
    global image table's code copy length.
- **Values from the hack's code** (`measure_code`), each read at retail's code
  site by instruction shape, with a few words of slack:
  - Bond's outfits and the held props: a small MIPS interpreter runs
    `solo_char_load` and `getPropForHeldItem` through the hack's jump tables.
  - Mission counts, item rules and the title's Bond: the immediates.
  - Items the hack retired (taser, watch laser) map to the US item with the
    same held prop.
  - Only fields that differ from what the same probe reads on retail are
    written, so GoldenEye's row stands where the hack kept GoldenEye's code.
  - A field that can't be read is listed in the report's `unread` and plays
    as GoldenEye's.
- **Against the hand-measured rows** (`test_rompack_convert.py`): Mirror
  Mode's layout is its row field for field. Goldfinger 64, TND 64 and Mario
  Characters match theirs but for these:
  - **Expansion Pak piece lengths** (Goldfinger, Mario): convert writes what
    the loader copies. The rows run each piece to the next, over `0xFF`
    padding.
  - **Gunbarrel length**: Goldfinger's DMA reads 10 bytes of padding more.
    TND's code loads 107712 bytes of GoldenEye's file where its row reads
    all of it.
  - **Goldfinger's folder cuff** (`bond[8]`): its code (7F079E54) wears body
    37 when the folder's Bond is Brosnan, which `fileGetBondForFolder`
    always returns. The row has 5, the other Bonds' body.
  - **Goldfinger's `glasspen`**: the same pair in the other order (an
    unordered test).
  - **TND's Footsteps**: TND carries the patch Mario Characters has (the same
    boot and game words). The built-in campaign predates the port's
    Footsteps interpreter and plays only its AI hooks (`aihooks`); a TND pack
    plays the whole patch.

  Every pack binds its cartridge as the built-in campaign does: the binder
  reports the same files, models, images, levels, setups, fog, music, head
  pools and hats.

## Engine: how a "rom" pack plays (implemented)

- **The pack replaces the layout; the campaign stays its base.** A `rom`
  pack is a mod campaign on GoldenEye. `gevrModBoot` reads
  `rom/layout.json` (`gevrModParseRomLayout`, `port/src/gevr_modpack.c`),
  and `romdataInit` puts it in place of GoldenEye's row
  (`gevrRomUsePackLayout`). Because the layout is a variant, the hack
  binder (`gevrRomApplyVariant`) binds it as it binds the built-in hacks.
  - **Why not a sixth campaign id:** the campaign id is used in about 25
    places that list or name the built-in cartridges (the CAMPAIGN combo, the
    ini's `Campaign=`, the lobby's campaign byte, ghost tags, the network's
    names).
  - **What the base gives already:** a mod campaign already has its own
    saves (`eeprom-mod-<id>.bin`), ghost tag (`mod-<id>`), row in the CAMPAIGN
    combo, next-start choice and lobby check (`NET_MSG_MOD_REQUIRED`).
- **The cartridge is built at each start** (`gevrBuildPackRom`,
  `port/src/gevr_romload.c`):
  1. `ge.z64` is loaded and checked as the retail path checks it.
  2. Its SHA-256 must be the pack's `sourceSha256`.
  3. The patch is applied (`port/src/gevr_patch.c`: IPS, BPS, and VCDIFF
     as xdelta3 writes it without secondary compression).
  4. The result must be `romsize` bytes with the pack's `targetSha256`, and
     carry the layout's header.

  Any failure turns the pack off for that run. GoldenEye starts instead, and
  the launcher's note says why: a different dump, a changed patch, missing
  files, tables that didn't bind.
- **Multiplayer:** the content hash is GoldenEye's, so a joiner's launcher
  matches before it starts. The mod's content ID holds the party to the same
  pack, and through it to the same patch and layout.
- **Art:** a pack's cartridge is the hack's art, so `gevrRomRetailArt()` is
  0. Bean, HD and the reload models are off in it, and GoldenEye X is off as
  for every hack. The Options menus still go by the campaign id before the
  game starts, so they show Bean as available for a pack. The game itself
  turns it off.
- **Read from the cartridge, for packs and built-in hacks alike**
  (`port/src/gevr_romcampaign.c`), rather than keyed on the campaign:
  - **Detail tiles:** the Setup Editor's 4-byte image rows move an image's
    detail tile flags (`image.h` flag3-flag6) into a split table. Its tex.c
    reads that table through `lui`/`ori` at 7F0CCC70. The binder fills the
    flags from it: images 21 and 22 in Enemy Xenias, TND 64 and Mario
    Characters, as in GoldenEye's own rows. They were zero for every hack.
  - **Images past 3001:** `texSelect` tells an image number from a loaded
    texture's address at retail's count (`0xBB9`). The port uses `0x1000`
    (hack tables run to 4096; Goldfinger has 3915), and the stage photos
    are bounded by the loaded table.
  - **Mirror Mode's watch clock**, which runs backwards: the `subu` at ROM
    0xBBF14.
  - **The intro cast table:** a pack reads its own; one that doesn't read
    keeps the compiled table.
- **Still GoldenEye's:**
  - **The co-op ally** is a GoldenEye feature, off in every hack.
  - **The language bank switch's default case:** the Editor hacks replace
    retail's endless loop with `li v0,0x1E`, but the delay slot of the
    `jr ra` after it overwrites `v0` with `v1`, so the hack returns whatever
    `v1` held. No stage the switch covers reaches it, so the port keeps its
    own default: no bank, and an error in the log.

## Engine changes still to come (generic)

1. **Lua hooks for hack logic.** Expose the hook points bespoke MIPS routines
   need (AI command handlers, character/prop/weapon tick callbacks, stage load
   hooks, and bounds-checked reads/writes into the cartridge data window).
2. **Per-file Bean / HD pack eligibility.** Generalise Mirror Mode's
   campaign-wide `gevrCampaignRetailArt()` check to per-file content hashes so
   hacks that only alter a subset of models or textures keep Bean and HD packs
   active on untouched retail assets.

## Implementation order

1. Run `tools/gevr_romhack.py audit --batch` across a broad sample of n64vault
   GoldenEye patches to verify which shared patches dominate in practice and
   expand the signature registry.
2. ~~Implement `convert`, test it against the `mirror` row.~~ Done: Mirror
   Mode's row field for field.
3. ~~`layout.json` loading and a pack's campaign in the engine.~~ Done, as
   a `rom` mod pack on GoldenEye (above), not dynamic campaign ids.
4. ~~Enemy Xenias as the first zero-code ROM hack.~~ Done:
   `port/tests/test_romcampaign.py` binds its cartridge through the
   converted layout, and `port/tests/test_rompack_runtime.py` plays Dam
   from the pack in the PC game, with Xenia Onatopp as its guards.
5. ~~Any hack: every layout field measured, Playable hacks as packs, a
   patched ROM or a multi-release download as input.~~ Done: every hack the
   tests have converts from its download and its ROM to the same pack, and
   binds as its built-in campaign does.
6. Port the converter into C so players can install a hack's patch directly
   inside **Options -> Mods** (the patch applier is already C).
7. Wire up Lua logic packs for hacks with bespoke MIPS routines, using **Mario
   Characters** as the end-to-end validation target.
8. Later: add a mod browser with an n64vault adapter (Wikidot category RSS
   feeds such as `/feed/pages/category/ge-misc` and
   `/feed/pages/category/ge-levels`) and support for multiplayer-map hacks.

## Tests

- `port/tests/test_patch.py`: the C applier against the Python ones (every
  step and address mode, damaged and random patches under the sanitizers on
  Linux), and Enemy Xenias byte for byte.
- `port/tests/test_modpack.py`: the `rom` kind, `rom/layout.json`'s checks,
  and the cartridge build's failures (another dump, a changed patch, no
  layout).
- `port/tests/test_romcampaign.py`: Enemy Xenias converted, parsed by the
  game's parser and bound; every table is the cartridge's. Every hack's
  detail tile flags and Mirror's watch clock, read from its cartridge.
- `port/tests/test_rompack_convert.py`: every hack converted from its
  download and from its ROM. For each one it checks:
  - both forms make the same pack;
  - the game's applier builds the ROM from each pack's patch;
  - the layout is the hand-measured row but for the differences above;
  - the pack binds the cartridge as the built-in campaign does.

  It also checks how convert chooses a release in a multi-release download.
- `port/tests/test_rompack_runtime.py`: the PC game installs the converted
  pack, builds the cartridge, binds it and plays Dam; with the patch changed
  after install it starts GoldenEye with the launcher's note. Then the
  Goldfinger 64, TND 64 and Mario Characters packs, each from its download,
  play Dam's slot.
- `port/tests/test_romhack_audit.py`: the audit.
- Assets (`tools/gevr_run_tests.py` finds them in the test assets folder):
  - `GEVR_GE_ROM`;
  - the hacks' ROMs (`GEVR_GF64_ROM`, `GEVR_TND64_ROM`, `GEVR_MARIO_ROM`,
    `GEVR_MIRROR_ROM`);
  - their downloads:
    - `GEVR_XENIAS_PATCH`: `GE_Enemy_Xenias[johnnythunder].zip`;
    - `GEVR_GF64_PATCH`: `goldfinger64.zip`;
    - `GEVR_TND64_PATCH`: `tnd64.zip`, whose Expanded 06-22 builds
      `tnd64.z64`;
    - `GEVR_MARIO_PATCH`: `GE with Mario Characters V3.17.zip`, whose V3.17
      builds `mario.z64`;
    - `GEVR_MIRRORMULTI_PATCH`: `gemirrormulti.zip`, Multiplayer Mirror Mode
      (2013), a different hack from `mirror.z64` (Wreck's August 2017 Mirror
      Mode).

## Cartridge map note

In retail GoldenEye 007 (USA / `NGEE`, 12 MiB):

| Region | ROM range | Virtual address | Notes |
| --- | --- | --- | --- |
| Header & IPL3 | `0x000000..0x001000` | — | Title at `0x20`, code `NGEE` at `0x3B`, CRC at `0x10..0x18` |
| Boot code | `0x001000..0x021990` | `0x80000400..0x80020D90` | Also called via KUSEG TLB mirror `0x70000400..0x70020D90` |
| Data segment | `0x021990..0x034B30` | `0x80020D90` (inflated) | rzip-compressed (`GEVR_DATA_ROM`); holds `file_resource_table` at `+0x252C4` |
| Game code | `0x034B30..0x117880` | `0x7F000000..0x7F0E2D50` | Unpacked; runs right up to `GEVR_SEG_FONTDL` (`0x117880`) |
| File banks & tail | `0x117880..EOF` | — | Fonts, audio, animations, `file_resource_table` payloads, images |

The game code segment extends to `0x117880` (`0x7F0E2D50`), not `0x100000`.
Scanning the full range is required because:

- `texLoad` (`0x7F0CBC90..0x7F0CBE98`, ROM `0x1007C0..0x1009C8`) holds the
  `imagesrom` `lui`+`lo16` relocation (`0x7F0CBCBC`/`0x7F0CBCC0`) and the
  `globalimages` relocation (`0x7F0CC008`).
- Newer GoldenEye Setup Editor builds rewrite `tex.c` at
  `0x7F0CCC70..0x7F0CCE48` (13 words) to read each texture's 2-byte secondary
  metadata from a split 8 KiB table (`4096 * 2` bytes) placed at
  `0x7F0E0D50..0x7F0E2D50` (ROM `0x115880..0x117880`), overwriting the unused
  tail of Rare's embedded ZX Spectrum emulator (`src/game/spectrum.c`). That
  8 KiB table is byte-identical across Tomorrow Never Dies 64, Mario
  Characters, and Enemy Xenias (only 2 words non-zero, preserving retail
  `image_entries[21..22]` metadata `0x38D2`).

## Enemy Xenias measurements

Patch: `GoldenEye Enemy Xenias.xdelta` (inside
`GE_Enemy_Xenias[johnnythunder].zip` on n64vault, by Johnny Thunder The
Revenger). Applied to retail `007 - GoldenEye.z64` with
`tools/gex/vcdiff_apply.py`:

- **Target ROM**: 16 MiB (`0x1000000`), title `GOLDENEYE`, code `NGEE`, CRC
  `e44e29915dc652fb`, data segment inflates to 247,120 bytes with 681 files in
  `file_resource_table`.
- **Boot code (`14` words changed, `0x80006AA4..0x80006C04`, `audioInit`)**:
  - `12` relocation words (6 `lui`+`addiu` pairs) moving the audio banks:
    - Instrument control (`raw[2].rom`): `0x003B4450 -> 0x0040CE70`
    - Instrument samples (`raw[3].rom`): `0x003B87F0 -> 0x00411210`
    - Music (`raw[4].rom`): `0x00419790 -> 0x004721B0`
  - `2` known GoldenEye Editor words (`0x80006AA4`: `ori $v0, $zero, 0x5BC0`
    and `0x80006B08`: `ori $v0, $zero, 0x43A0`, hardcoding the SFX and
    instrument control bank sizes when banks move; identical in Goldfinger 64,
    Tomorrow Never Dies 64, and Mario Characters).
- **Game code below `0x100000` (`25` words changed)**:
  - `8` words in `image_entries_load` (`0x7F000BDC..0x7F000C44`): 4-byte image
    rows and `0x7FFFFF` size mask.
  - `4` words at `0x7F011CC0/CE0/D00/D20`: texture limit `sltiu 0xBB8 -> 0xFFF`.
  - `5` words at `0x7F03B7B8`, `0x7F03B8E4`, `0x7F04ECA4`, `0x7F064690`,
    `0x7F0648A4`: `image_entries` stride shifts (`sll 3 -> sll 2`).
  - `6` words in `check_if_imageID_is_light` (`0x7F0BB630..0x7F0BB644`): test
    lamp bit 23 in the 4-byte row.
  - `1` word in `langGetLangBankIndexFromStagenum` (`0x7F0C16DC`): replace the
    retail default-case hang (`b 0x7F0C16DC`) with `li $v0, 0x1E`.
  - `1` word in `texSelect` (`0x7F076E48`, verified against
    `src/game/othermodemicrocode.c:362` where `if ((u32) tconfig->index < NUM_TEXTURES)`
    compares against `NUM_TEXTURES = 0xBB9U` from
    `src/game/othermodemicrocode.h:9`): `sltiu $at, $v0, 0xBB9 -> 0x1000`,
    raising the texture ID cap to 4096.
- **Game code `0x100000..0x117880` (`2,060` words changed)**:
  - `3` words in `texLoad` (`0x7F0CBC90/9C/A0`): 4-byte row stride and
    `0x7FFFFF` mask.
  - `2` relocation words (`0x7F0CBCBC`/`0x7F0CBCC0`): `imagesrom`
    `0x008F7DF0 -> 0x00963B94`.
  - `1` word at `0x7F0CBE98`: `slti $at, $t6, 0xBB9 -> 0x1000` (older Editor
    builds in the four built-in hacks wrote `0xFFF` here).
  - `13` code words (`0x7F0CCC70..0x7F0CCE48`) + `2,041` table words
    (`0x7F0E0D50..0x7F0E2D48`): GoldenEye Editor split texture metadata table
    (identical to Tomorrow Never Dies 64 and Mario Characters).
- **Result**: `0` unrecognised hooks and `0` unknown code words — tier
  **`Full`**. Enemy Xenias is a pure GoldenEye Editor data hack plus standard
  relocations, making it the first candidate for zero-code support.

## Audit results across all five hacks

Measured with `python tools/gevr_romhack.py audit <retail_ge.z64> <target> --json`:

| Hack | Size | CRC | Tier | Boot words | Game words | Known patch | Relocation | Unrec. hooks (total ext.) | Unknown |
| --- | --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Goldfinger 64 1.0** | 24 MiB | `b2242748ffbd61da` | `Playable` | 512 | 2,125 | 1,640 | 137 | 1 (4) | 859 |
| **Tomorrow Never Dies 64** | 16 MiB | `d2242604f7a50784` | `Playable` | 564 | 3,791 | 3,698 | 156 | 1 (10) | 500 |
| **Mirror Mode (Wreck)** | 12 MiB | `94bd9a934f821ac8` | `Playable` | 10 | 111 | 27 | 92 | 0 (0) | 2 |
| **Mario Characters V3.17** | 16 MiB | `59be5a72bc7e5c17` | `Playable` | 802 | 3,775 | 3,778 | 232 | 21 (30) | 546 |
| **Enemy Xenias** | 16 MiB | `e44e29915dc652fb` | `Full` | 14 | 2,085 | 2,085 | 14 | 0 (0) | 0 |

Notes on each hack's classification:

- **Mirror Mode**: all 11 relocated bank addresses (`raw[0..7].rom`,
  `imagesrom`, `globalimages`, `rarelogo`) match the `mirror` row in
  `port/src/gevr_romlayout.c` byte for byte, and 75 animation offset
  immediates resolve against `assets/animationtable_data.h`. The only two
  unknown words are Mirror Mode's own bespoke edits: `0x7F008534` (Rare logo
  horizontal flip: `lui $a3, 0x3FAA -> 0xBFAA`) and `0x7F0873E4` (Zoinkity's
  backwards watch clock: `addu -> subu`).
- **Goldfinger 64**: detects `expansion_pak_boot` (481), `expansion_pak_game`
  (1,050), `goldfinger_head_pools` (77), `hat_range_all_chrs` (3), and the
  GoldenEye Editor patches (29). All 12 derived layout relocations (`chrs`,
  `props`, `explosions`, `hats`, `imagesrom`, `raw[0..6].rom`) match
  `g_Layouts[1]`. The single unrecognised external hook is `0x7F082AE8: j 0x7005C550`
  (the drivable Aston Martin routine).
- **Tomorrow Never Dies 64**: detects Expansion Pak (1,531), Footsteps (83),
  and GoldenEye Editor patches including the split metadata table (2,084). All
  14 derived relocations (`animdata`, `chrs`, `globalimages`, `imagesrom`,
  `mpchars`, `rarelogo`, `raw[0..7].rom`) match `g_Layouts[2]`.
- **Mario Characters V3.17**: detects Expansion Pak (1,531), Footsteps (83),
  Goldfinger head pools (77), `hat_range_all_chrs` (3), and GoldenEye Editor
  patches (2,084). All 20 derived relocations (`animdata`, `animtable1`,
  `animtable2`, `chrs`, `explosions`, `globalimages`, `hats`, `imagesrom`,
  `memstrings`, `mpchars`, `props`, `rarelogo`, `raw[0..7].rom`) match
  `g_Layouts[4]`. The 21 unrecognised hooks and 546 unknown words isolate
  Mario's own boot-segment routines and custom gameplay/cheat logic—the exact
  surface area targeted for a future Lua logic pack.
- **Enemy Xenias**: detects only the GoldenEye Editor patch set (44 code words
  + 2,041 split metadata table words) and 14 relocation words covering
  `raw[2..4].rom` and `imagesrom`, leaving 0 hooks and 0 unknown words.
