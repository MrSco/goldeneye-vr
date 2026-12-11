# Generic N64 ROM hack converter

GoldenEye VR currently ships hand-measured layout rows (`g_Layouts` in
`port/src/gevr_romlayout.c`, struct in `port/include/gevr_romlayout.h`) and
campaign-specific C checks for four N64 ROM hacks: **Goldfinger 64 1.0**,
**Tomorrow Never Dies 64 Expanded 06-22**, **Wreck's Mirror Mode**, and
**GoldenEye with Mario Characters V3.17**. Since v0.6.0 removed the pre-game
launcher, campaign selection lives in **Options -> Mods -> Campaign**
(`gevrCampaignCombo` in `port/vr/vr_menus.cpp`).

This document specifies how to make community GoldenEye 007 (USA) ROM hacks
(for example n64vault.com releases distributed as `.xdelta`, `.bps`, or `.ips`
patches) drop-in without adding per-hack C code to the engine, and records the
first audit across all four built-in hacks plus **Enemy Xenias**.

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

The converter lives in `tools/gevr_romhack.py` (later ported to C for in-game
install; the patch applier already is, `port/src/gevr_patch.c`). It has two
commands:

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
python tools/gevr_romhack.py convert <base.z64> <patch_or_zip> -o <pack.zip> \
    --title "Enemy Xenias" --by "Johnny Thunder" --site https://n64vault.com/ge-misc:enemy-xenias
```

Makes a mod pack of `kind: "rom"` (`base: "ge"`) from a hack's patch, or from
an n64vault zip holding one patch:

| File | Contents |
| --- | --- |
| `mod.json` | `kind: "rom"`, `base: "ge"`, `id`, `title`, `by`, `version`, `site`, `coop: true` |
| `rom/patch.xdelta` (`.bps`, `.ips`) | The hack's own patch, as released. Never a ROM |
| `rom/layout.json` | The layout the game plays the patched cartridge by (below) |
| `rom/report.json` | The audit's tier, counts, known patches, relocations and hooks: addresses only, no changed words |
| `rom/features.json` | The known patch families found, and the image row size |
| `files.sha256` | The mod system's checksum list |

It refuses, with the reason:

- a base that isn't the retail USA cartridge, or a patch made against a
  byte-swapped one;
- a cartridge instead of a patch (a pack never carries ROM bytes);
- tier `Playable` (its own code would not run), unless `--force`;
- known patches a layout can't describe yet: the Expansion Pak loaders,
  Footsteps, Goldfinger's head pools, the all-characters hat range. Those
  hacks keep their hand-measured rows (Goldfinger 64, TND 64, Mario
  Characters);
- moved tables whose counts it can't read yet: characters, props, hats,
  multiplayer characters.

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
- Optional, each a `gevrRomLayout` field: `images`, `imagesrom`,
  `numimages`, `imagestride`, `imagemask`, `chrs`, `numchrs`, `animdata`,
  `globalimages`, `globalbytes`, `props`, `numprops`, `explosions`, `hats`,
  `hatfirst`, `hatcount`, `rarelogo`, `animtable1`, `animtable2`,
  `memstrings`, `randomtracks`, `mpchars`, `mpcharcount`, `raw` (all 8
  banks as `[rom, size]`) and `pieces` (up to 3 Expansion Pak pieces as
  `[vram, rom, len]`).
- Keys starting with `_` are notes, skipped. Any other key fails the pack:
  a layout this build can't read in full doesn't play.
- Checked before a byte of the cartridge is read: 8 to 64 MB, every bank and
  piece inside it, 4- or 8-byte image rows, 1 to 4096 images, characters
  and props not empty. The binder's own checks (tables inside the data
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
- **Animation pair**: when the code moves `animdata` or `globalimages`, both
  are written (`gevrVariantSeg` needs both), with GoldenEye's 2760-byte
  global image table.
- Converting Mirror Mode (with `--force`) gives its hand-measured row field
  for field.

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
- **Known gaps:**
  - The Editor's split texture metadata table (`0x7F0E0D50`) isn't read;
    hacks' image rows have no detail offsets (as for TND and Mario today).
  - `texSelect`'s compiled `NUM_TEXTURES` (`0xBB9`) applies to every hack.
  - The Editor's language-bank default case is GoldenEye's.

## Engine changes still to come (generic)

1. **Hacks on shared code patches.** Layout fields for what the Expansion
   Pak loaders, Footsteps and head pools need (pieces, pools, hooks),
   measured by `convert`, so Goldfinger 64, TND 64 and Mario Characters
   could be packs too.
2. **Lua hooks for hack logic.** Expose the hook points bespoke MIPS routines
   need (AI command handlers, character/prop/weapon tick callbacks, stage load
   hooks, and bounds-checked reads/writes into the cartridge data window).
3. **Per-file Bean / HD pack eligibility.** Generalise Mirror Mode's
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
   from the pack in the PC game, with Xenia Onatopp as its guards. Playing
   it on the headset is the remaining check.
5. Port the converter into C so players can install a hack's patch directly
   inside **Options -> Mods** (the patch applier is already C).
6. Wire up Lua logic packs for hacks with bespoke MIPS routines, using **Mario
   Characters** as the end-to-end validation target.
7. Later: add a mod browser with an n64vault adapter (Wikidot category RSS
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
  game's parser and bound; every table is the cartridge's.
- `port/tests/test_rompack_runtime.py`: the PC game installs the converted
  pack, builds the cartridge, binds it and plays Dam; with the patch changed
  after install it starts GoldenEye with the launcher's note.
- `port/tests/test_romhack_audit.py`: the audit.
- The Xenias checks take `GEVR_GE_ROM` and `GEVR_XENIAS_PATCH` (the
  `.xdelta` or n64vault's zip). `tools/gevr_run_tests.py` finds the zip as
  `GE_Enemy_Xenias[johnnythunder].zip` in the test assets folder.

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
