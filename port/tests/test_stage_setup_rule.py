"""The rule that keeps a map out of every list when the campaign's cartridge has no setup
file for it (net_match.c netStagePlayable), compiled as written: prop.c gevrStageSetupInRom
names the file proplvreset2 would load (the game's own setup_text_pointers, chraidata.c,
"Ump_" for a multiplayer setup) and gevr_romload.c gevrRomHasFile finds it in the file
table, bound to bytes. A ROM hack keeps only its own files: Goldfinger 64 has no
Ump_setupstatueZ, TND64 no Ump_setuparkZ and no UsetupcontrolZ, and v0.6.4 offered those
maps in Practice and crashed loading the file that was not there (2026-12-19 sweep).

GoldenEye's table (every mission setup, the thirteen multiplayer ones) offers every map, as
before. A hack's table without some: each map that loads a missing file is left out in
Deathmatch, a "(Full)" stage and Horde on a mission level going by the mission's setup; a
row of the right name with no address or no size counts as missing."""
from pathlib import Path
import re, shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]


def block(path, start, end):
    text = (root / path).read_text(encoding='utf-8', errors='replace')
    a = text.index(start)
    return text[a:text.index(end, a)]


names = block('src/game/chraidata.c', 'char *setup_text_pointers[] = {', '};') + '};\n'
in_rom = block('src/game/prop.c', 's32 gevrStageSetupInRom(s32 stageId, s32 mp)', '#endif')
has_file = block('port/src/gevr_romload.c', 's32 gevrRomHasFile(const char *name)', '\ns32 romdataCheckGbcRom')

fixture = r'''
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef int32_t s32; typedef uint32_t u32; typedef uint8_t u8; typedef uint16_t u16; typedef float f32;
#include "bondconstants.h"
#include "net/net_match.h"
struct gevrFileEntry { s32 index; char *filename; u8 *hw_address; };
struct gevrLookupEntry { u32 rom_size; u32 poolRemaining; u32 pc_size; u32 rom_remaining; u8 loaded_bank; u8 unk_11; u16 reserved; };
static struct gevrFileEntry file_resource_table[256];
static struct gevrLookupEntry resource_lookup_data_array[256];
static s32 file_entry_max;
static u8 bytes[1];
''' + names + has_file + '\n' + in_rom + r'''
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static char store[256][40];
/* a cartridge's file table: every setup name of setup_text_pointers, mission and multiplayer,
 * less the ones named in drop; "unbound" and "empty" rows keep their name with no address or size */
static void table(const char *const *drop, const char *unbound, const char *empty) {
    s32 n = 1;
    memset(file_resource_table, 0, sizeof(file_resource_table));
    memset(resource_lookup_data_array, 0, sizeof(resource_lookup_data_array));
    for (int stage = 0; stage <= LEVELID_MAX + 1; stage++) {
        if (!setup_text_pointers[stage]) continue;
        for (int mp = 0; mp < 2; mp++) {
            char name[40];
            int dropped = 0;
            snprintf(name, sizeof(name), "%c%s%s", setup_text_pointers[stage][0], mp ? "mp_" : "", setup_text_pointers[stage] + 1);
            for (int k = 0; drop && drop[k]; k++) if (!strcmp(drop[k], name)) dropped = 1;
            if (dropped) continue;
            snprintf(store[n], sizeof(store[n]), "%s", name);
            file_resource_table[n].index = n;
            file_resource_table[n].filename = store[n];
            file_resource_table[n].hw_address = unbound && !strcmp(unbound, name) ? NULL : bytes;
            resource_lookup_data_array[n].rom_size = empty && !strcmp(empty, name) ? 0 : 4096;
            n++;
        }
    }
    file_entry_max = n;
}
/* the Deathmatch list's codes the rule leaves out, as one string */
static const char *lacks(int mode) {
    static char out[200];
    int n = 0;
    out[0] = '\0';
    for (int i = 0; i < (mode == NET_MODE_HORDE ? netHordeStageCount() : netStageCount()); i++)
        if (!netStagePlayable(netStage(i)->level_id, mode))
            n += snprintf(out + n, sizeof(out) - n, "%s%d", n ? " " : "", netStage(i)->level_id);
    return out;
}

int main(void) {
    netStageSetSetupCheck(gevrStageSetupInRom);
    /* GoldenEye: every map */
    table(NULL, NULL, NULL);
    CHECK(!strcmp(lacks(NET_MODE_DEATHMATCH), ""), "GoldenEye lacks %s", lacks(NET_MODE_DEATHMATCH));
    CHECK(!strcmp(lacks(NET_MODE_HORDE), ""), "GoldenEye's Horde lacks %s", lacks(NET_MODE_HORDE));
    CHECK(gevrRomHasFile("Ump_setupstatueZ") && gevrRomHasFile("UsetupcontrolZ"), "the names as the game builds them");
    CHECK(!gevrRomHasFile("Ump_setupnothingZ") && !gevrRomHasFile("") && !gevrRomHasFile(NULL), "a name not in the table");

    /* a hack: no Statue or Facility multiplayer setup, no Control mission; Archives' row has no
     * address, Bunker II's no size (bindFiles leaves a row the hack left empty so) */
    {
        static const char *const drop[] = { "Ump_setupstatueZ", "Ump_setuparkZ", "UsetupcontrolZ", NULL };
        table(drop, "Ump_setuparchZ", "Ump_setupsevbZ");
        CHECK(!strcmp(lacks(NET_MODE_DEATHMATCH), "34 27 24 22 23"), "the hack lacks %s", lacks(NET_MODE_DEATHMATCH));
        /* a "(Full)" stage plays the mission's setup, which the hack has */
        CHECK(netStagePlayable(22 | NET_STAGE_FULL, NET_MODE_DEATHMATCH) && netStagePlayable(34 | NET_STAGE_FULL, NET_MODE_DEATHMATCH),
              "Statue (Full) and Facility (Full)");
        /* Horde on a mission level: the mission's setup too; Control has none */
        CHECK(!strcmp(lacks(NET_MODE_HORDE), "23"), "the hack's Horde lacks %s", lacks(NET_MODE_HORDE));
        CHECK(netStagePlayable(22 | NET_STAGE_HOUSE, NET_MODE_HORDE) && !netStagePlayable(23 | NET_STAGE_HOUSE, NET_MODE_HORDE),
              "Your House goes by its theme level");
    }
    /* a multiplayer-only map's file dropped: Deathmatch and Horde both lose it */
    {
        static const char *const drop[] = { "Ump_setupashZ", NULL };
        table(drop, NULL, NULL);
        CHECK(!strcmp(lacks(NET_MODE_DEATHMATCH), "46") && !strcmp(lacks(NET_MODE_HORDE), "46"),
              "no Stack: %s, Horde %s", lacks(NET_MODE_DEATHMATCH), lacks(NET_MODE_HORDE));
    }
    /* unset (a test, a server before its ROM): every map */
    netStageSetSetupCheck(NULL);
    table((const char *const[]){ "Ump_setupstatueZ", NULL }, NULL, NULL);
    CHECK(!strcmp(lacks(NET_MODE_DEATHMATCH), ""), "no check set: lacks %s", lacks(NET_MODE_DEATHMATCH));

    if (failures) return 1;
    puts("PASS: a map is offered only where the campaign's cartridge has the setup file its mode loads; GoldenEye's table offers every map");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='gevr-stage-setup-') as temp:
    c = Path(temp) / 'stage_setup.c'
    exe = Path(temp) / 'stage_setup.exe'
    c.write_text(fixture, encoding='utf-8')
    args = [shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-DGEVR=1', '-DPLATFORM_64BIT=1', '-D_LANGUAGE_C=1',
            '-I.', '-Iport/include', '-Iinclude', '-Isrc', '-Iport/src', str(c), 'port/src/net/net_match.c', '-o', str(exe)]
    subprocess.run(args, cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)
