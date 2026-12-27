"""A level's names for its keys, cards and papers are every player's (#446).

A setup's rename records (PROPDEF_RENAME) give a key its name, its pickup line and the item
it is in the hand. The original keeps them on the player current while the level loads: the
last one of several. In co-op a key on anyone else's watch was "-" and could not be chosen,
so Aztec's launch protocol data could not be used; a new life lost the names as well.

bondinv.c's own functions, compiled with four players. The game itself, two copies on
Bunker II and Aztec: test_coop_keys_play.py.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]

FIXTURE = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "game/bondview.h"
struct player *g_CurrentPlayer;
void gevrCopyPairsReset(void) {}
/* INSERT */
int main(void) {
    static struct player players[4];
    static ObjectRecord key, card, door;
    static InvItem slots[4][3];
    static textoverride names[3], next_level;
    int i, life;

    for (i = 0; i < 4; i++) { players[i].p_itemcur = slots[i]; players[i].equipmaxitems = 3; }
    gevrLevelNamesReset();
    g_CurrentPlayer = &players[3];   /* prop.c proplvreset2 leaves the last player current */
    names[0].obj = &key;  names[0].objoffset = 5; names[0].weapon = ITEM_KEYYALE;
    names[1].obj = &card; names[1].objoffset = 7; names[1].weapon = ITEM_KEYCARD;
    names[2].weapon = ITEM_KEYANALYSERCASE;       /* a name for an item, no object (Dam) */
    for (i = 0; i < 3; i++) bondinvAddTextOverride(&names[i]);

    for (life = 0; life < 2; life++) {
        for (i = 0; i < 4; i++) {
            g_CurrentPlayer = &players[i];
            if (bondinvGetTextbyObj(&key) != &names[0] || bondinvGetTextbyObj(&card) != &names[1] ||
                bondinvGetTextbyWeaponID(ITEM_KEYANALYSERCASE) != &names[2]) {
                printf("FAIL: player %d of 4, life %d: a key of the level has no name\n", i + 1, life + 1);
                return 1;
            }
            assert(bondinvGetTextbyObj(&door) == NULL);
            assert(bondinvGetTextbyWeaponID(ITEM_KEYCARD) == NULL);   /* an object's name is not the item's */
        }
        for (i = 0; i < 4; i++) { g_CurrentPlayer = &players[i]; bondinvReinitInv(); }   /* a new life */
    }
    gevrLevelNamesReset();   /* the next level: none of the last one's (their memory is gone) */
    next_level.obj = &door;
    bondinvAddTextOverride(&next_level);
    for (i = 0; i < 4; i++) {
        g_CurrentPlayer = &players[i];
        assert(bondinvGetTextbyObj(&door) == &next_level && bondinvGetTextbyObj(&key) == NULL);
    }
    puts("PASS: every player has the level's names, in every life, and each level only its own");
    return 0;
}
'''


def main():
    inv = (ROOT / 'src/game/bondinv.c').read_text(encoding='utf-8')
    names = inv[inv.index("#ifdef GEVR\n/*\n * The level's names"):inv.index('void bondinvReinitInv(void)')]
    code = names + '\n'.join(block(inv, s) for s in (
        'void bondinvReinitInv(void)', 'textoverride *bondinvGetTextbyObj(', 'textoverride *bondinvGetTextbyWeaponID(',
        'void bondinvAddTextOverride('))
    # nothing reads or adds to one player's own list any more, and a level starts without names
    own = [line for line in inv.splitlines() if 'g_CurrentPlayer->textoverrides' in line]
    assert len(own) == 2 and own[0].startswith('#define') and own[1].rstrip().endswith('= NULL;'), own
    load = block((ROOT / 'src/game/prop.c').read_text(encoding='utf-8'), 'void proplvreset2(')
    assert 0 < load.index('gevrLevelNamesReset();') < load.index('bondinvAddTextOverride(')
    with tempfile.TemporaryDirectory(prefix='gevr-level-names-') as temp:
        source, exe = Path(temp) / 'test.c', Path(temp) / 'test.exe'
        source.write_text(FIXTURE.replace('/* INSERT */', code), encoding='utf-8')
        cmd = [shutil.which('gcc') or 'gcc', '-std=c11', '-O1', '-fms-extensions', '-w']
        cmd += ['-D' + d for d in ('GEVR=1', 'PLATFORM_64BIT=1', '_LANGUAGE_C=1', 'VERSION=2', 'VERSION_US=1', 'LANG_US=1')]
        cmd += ['-I' + str(ROOT / p) for p in ('.', 'port/include', 'include', 'src', 'src/game')]
        subprocess.run(cmd + [str(source), '-o', str(exe)], check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == '__main__':
    sys.exit(main())
