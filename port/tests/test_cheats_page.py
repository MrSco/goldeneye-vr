"""GoldenEye's own Cheat Options page is the one cheat page (owner, 2026-12-15): front.c's
rows, compiled as they are with the game around them stubbed.

  a. solo, GoldenEye, a fresh file: Unlock All and Gun Size, nothing else;
  b. Unlock All on: every cheat the page can list, the hidden ones (#95) with them, and the
     list fits the folder (31 rows, two columns, the last above y 314);
  c. a cheat's row writes the saved Cheats mask; 2x and 10x Health untick each other;
  d. Unlock All off: a cheat still on stays listed (the file select's count is the page's);
  e. Gun Size steps Normal, Tiny, Big; every toggle saves;
  f. a hack campaign: the game's own per-session ticks, the saved mask left alone;
  g. Host Options' and Practice's Cheats: the Multiplayer lists (gevr_online.c), toggled there;
  h. one page: no launcher Cheats tab, no Multiplayer cheat sheets, both Cheats rows open it.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
front = (ROOT / 'src/game/front.c').read_bytes().decode('utf-8', 'replace').replace('\r\n', '\n')
start = front.index('/*\n * The one cheat page (owner, 2026-12-15)')
section = front[start:front.index('\n#endif\n\nvoid init_menu15_cheat(void)', start)]
consts = (ROOT / 'src/bondconstants.h').read_text(errors='replace')
cheat_enum = re.search(r'typedef enum CHEAT_IDS\s*\{.*?\}\s*CHEAT_ID;', consts, re.S).group(0)

PROGRAM = r"""
#include <stdio.h>
#include <string.h>
typedef int s32; typedef unsigned int u32; typedef unsigned char u8; typedef struct { int x; } Gfx;
#define TRUE 1
#define FALSE 0
#define NULL_SFX 0
""" + cheat_enum + r"""
enum { LTITLE = 1, TITLE_STR_115_ON = 115, TITLE_STR_116_OFF = 116, MENU_CHEAT = 21, DOOR_METAL_CLOSE_SFX = 1 };
enum { GEVR_CHEATS_SOLO, GEVR_CHEATS_HOST, GEVR_CHEATS_PRACTICE };
struct ALBankAlt_s; void *g_musicSfxBufferPtr;
static s32 gevrCheatsFor; u32 totalunlockedcheats; s32 cheathighlighted;
u8 g_CheatActivated[CHEAT_MAX];
unsigned long long VrCheatMask; int VrUnlockAll, VrGunSizeCheat;
static int saves, variant, unlocked[CHEAT_INVALID], menuOpened, footRows = 12, footTop = 0x35;
static int maxY, maxX, printed;
static int ruleOn[2][8], ruleToggles;
void vrSettingsSave(void) { saves++; }
s32 gevrRomIsVariant(void) { return variant; }
s32 gevrFootstepsCheatRows(void) { return footRows; }
s32 gevrFootstepsCheatTop(void) { return footTop; }
s32 frontCheckIfCheatIsUnlocked(s32 c)
{
    /* front.c's: Unlock all lists the menu's cheats, never the hidden or debug ones */
    if (VrUnlockAll && c >= CHEAT_INVINCIBILITY && c <= CHEAT_2X_LASER)
        switch (c) { case CHEAT_MAXAMMO: case CHEAT_DEBUG_UNK5: case CHEAT_DEACTIVATE_INVINCIBILITY: case CHEAT_LINEMODE:
                     case CHEAT_2X_HEALTH: case CHEAT_2X_ARMOR: case CHEAT_EXTRA_WEAPONS: case CHEAT_10X_HEALTH:
                     case CHEAT_BONDPHASE: case CHEAT_DEBUG_POS: break; default: return 1; }
    return unlocked[c];
}
char *cheatGetMenuTextPointer(s32 c) { static char b[8][24]; static int k; k = (k + 1) & 7; snprintf(b[k], 24, "cheat %d\n", c); return b[k]; }
s32 getStringID(s32 bank, s32 id) { return id; }
char *langGet(s32 id) { return id == TITLE_STR_115_ON ? "ON\n" : "OFF\n"; }
void sndPlaySfx(struct ALBankAlt_s *b, s32 s, void *p) {}
void frontChangeMenu(s32 m, s32 f) { menuOpened = m; }
s32 gevrOnlineCheatCount(s32 practice) { return practice ? 4 : 5; }
const char *gevrOnlineCheatLabel(s32 practice, s32 i) { return practice ? "Practice rule" : "Host rule"; }
s32 gevrOnlineCheatOn(s32 practice, s32 i) { return ruleOn[practice][i]; }
void gevrOnlineCheatToggle(s32 practice, s32 i) { ruleOn[practice][i] ^= 1; ruleToggles++; }
void *ptrFontZurichBoldChars, *ptrFontZurichBold;
void textMeasure(s32 *h, s32 *w, unsigned char *t, void *a, void *b, s32 z) { *h = 14; *w = 6 * (s32)strlen((char *)t); }
Gfx *microcode_constructor_related_to_menus(Gfx *DL, s32 a, s32 b, s32 c, s32 d, s32 e) { return DL; }
Gfx *frontPrintText(Gfx *DL, s32 *x, s32 *y, unsigned char *t, void *a, void *b, u32 c, s32 vx, s32 vy, s32 p, s32 q)
{ if (*y + 14 > maxY) maxY = *y + 14; if (*x > maxX) maxX = *x; printed++; return DL; }
s32 viGetX(void) { return 440; } s32 viGetY(void) { return 330; }
s32 frontCheckCursorOnPreviousTab(void) { return 0; }
Gfx *frontAddPreviousTabText(Gfx *DL) { return DL; }
Gfx *frontDrawCursor(Gfx *DL) { return DL; }
""" + section + r"""
static int fails;
#define CHECK(c, m) do { if (c) printf("PASS %s\n", m); else { printf("FAIL %s\n", m); fails++; } } while (0)
static int rowOf(int kind, int id)
{
    for (int i = 0; i < (int)totalunlockedcheats; i++)
        if (gevrCheatRows[i].kind == kind && (kind != GEVR_CROW_CHEAT || gevrCheatRows[i].id == id)) return i;
    return -1;
}
int main(void)
{
    Gfx g;
    gevrCheatsFor = GEVR_CHEATS_SOLO;
    gevrCheatRowsBuild();
    CHECK(totalunlockedcheats == 2 && gevrCheatRows[0].kind == GEVR_CROW_UNLOCK && gevrCheatRows[1].kind == GEVR_CROW_GUNSIZE,
          "a. a fresh file: Unlock All and Gun Size");

    gevrCheatRowToggle(0);
    CHECK(VrUnlockAll == 1 && saves == 1, "b. Unlock All on, saved");
    CHECK(totalunlockedcheats == 31, "b. every cheat listed (2 + 23 of the menu's + 6 hidden)");
    CHECK(rowOf(GEVR_CROW_CHEAT, CHEAT_2X_HEALTH) > 0 && rowOf(GEVR_CROW_CHEAT, CHEAT_LINEMODE) > 0
          && rowOf(GEVR_CROW_CHEAT, CHEAT_EXTRA_WEAPONS) > 0, "b. the hidden ones with them");
    CHECK(!strcmp(gevrCheatRowName(&gevrCheatRows[rowOf(GEVR_CROW_CHEAT, CHEAT_2X_HEALTH)]), "2x Health\n"),
          "b. a hidden one has its own name");
    maxY = maxX = printed = 0;
    gevrCheatPageDraw(&g);
    CHECK(printed == 62 && maxY <= 314 + 1 && maxX < 0x170, "b. the 31 rows fit the folder: two columns, the last above y 314");
    footRows = 14; footTop = 0x28; maxY = 0;
    gevrCheatPageDraw(&g);
    CHECK(maxY <= 314 + 1, "b. Mario's list (14 to a column from y 0x28) fits too");
    footRows = 12; footTop = 0x35;

    int r2 = rowOf(GEVR_CROW_CHEAT, CHEAT_2X_HEALTH), r10 = rowOf(GEVR_CROW_CHEAT, CHEAT_10X_HEALTH);
    gevrCheatRowToggle(r2);
    CHECK(VrCheatMask == 1ULL << CHEAT_2X_HEALTH, "c. 2x Health's row writes the saved mask");
    gevrCheatRowToggle(r10);
    CHECK(VrCheatMask == 1ULL << CHEAT_10X_HEALTH, "c. 10x Health unticks 2x Health");
    gevrCheatRowToggle(rowOf(GEVR_CROW_CHEAT, CHEAT_INVINCIBILITY));
    CHECK(VrCheatMask == ((1ULL << CHEAT_10X_HEALTH) | (1ULL << CHEAT_INVINCIBILITY)), "c. Invincibility added");

    gevrCheatRowToggle(0);
    CHECK(VrUnlockAll == 0 && totalunlockedcheats == 4 && rowOf(GEVR_CROW_CHEAT, CHEAT_INVINCIBILITY) == 2
          && rowOf(GEVR_CROW_CHEAT, CHEAT_10X_HEALTH) == 3, "d. Unlock All off: the two still on stay listed");
    unlocked[CHEAT_DK_MODE] = 1;
    gevrCheatRowsBuild();
    CHECK(totalunlockedcheats == 5 && rowOf(GEVR_CROW_CHEAT, CHEAT_DK_MODE) > 0, "d. a cheat the file earned is listed");

    gevrCheatRowToggle(1);
    CHECK(VrGunSizeCheat == 1 && !strcmp(gevrCheatRowValue(&gevrCheatRows[1]), "Tiny\n"), "e. Gun Size: Tiny");
    gevrCheatRowToggle(1);
    CHECK(VrGunSizeCheat == 2 && !strcmp(gevrCheatRowValue(&gevrCheatRows[1]), "Big\n"), "e. Gun Size: Big");
    gevrCheatRowToggle(1);
    CHECK(VrGunSizeCheat == 0 && !strcmp(gevrCheatRowValue(&gevrCheatRows[1]), "OFF\n"), "e. Gun Size: back to normal");
    CHECK(saves == 8, "e. every toggle saves (eight so far)");

    variant = 1;
    {
        const unsigned long long mask = VrCheatMask;
        gevrCheatRowsBuild();
        int dk = -1;
        for (int i = 0; i < (int)totalunlockedcheats; i++) if (gevrCheatRows[i].kind == GEVR_CROW_SESSION) dk = i;
        CHECK(totalunlockedcheats == 3 && dk == 2 && gevrCheatRows[dk].id == CHEAT_DK_MODE,
              "f. a hack campaign: Unlock All, Gun Size and its earned cheats");
        gevrCheatRowToggle(dk);
        CHECK(g_CheatActivated[CHEAT_DK_MODE] == 1 && VrCheatMask == mask, "f. its tick is the session's, the mask left alone");
    }
    variant = 0;

    gevrCheatsOpenFor(GEVR_CHEATS_HOST);
    gevrCheatRowsBuild();
    CHECK(menuOpened == MENU_CHEAT && totalunlockedcheats == 5 && gevrCheatRows[0].kind == GEVR_CROW_RULE,
          "g. Host Options' Cheats: the page, the match's five rules");
    gevrCheatRowToggle(3);
    CHECK(ruleOn[0][3] == 1 && ruleToggles == 1 && !strcmp(gevrCheatRowValue(&gevrCheatRows[3]), "ON\n"),
          "g. a rule toggled through gevr_online.c");
    gevrCheatsOpenFor(GEVR_CHEATS_PRACTICE);
    gevrCheatRowsBuild();
    gevrCheatRowToggle(2);
    CHECK(totalunlockedcheats == 4 && ruleOn[1][2] == 1 && ruleOn[0][2] == 0, "g. Practice's Cheats: its own four");
    return fails != 0;
}
"""


def main():
    failed = False
    with tempfile.TemporaryDirectory(prefix='gevr-cheats-page-') as folder:
        src, exe = Path(folder) / 'page.c', Path(folder) / 'page.exe'
        src.write_text(PROGRAM, encoding='utf-8')
        subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-DGEVR', '-Wall', '-Wno-unused-function',
                        str(src), '-o', str(exe)], check=True)
        failed = subprocess.run([str(exe)]).returncode != 0

    # h. one page, everywhere
    online = (ROOT / 'src/game/gevr_online.c').read_text(encoding='utf-8')
    menus = (ROOT / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
    tabs = (ROOT / 'port/vr/gevr_launcher_ui.h').read_text(encoding='utf-8')
    checks = [
        ('h. no launcher Cheats tab', 'GEVR_LSUB_CHEATS' not in tabs and '"Cheats"' not in tabs
         and 'gevrCheatsPage' not in menus),
        ('h. no Multiplayer cheat sheets', 'ONLINE_CHEATS' not in online and 'ONLINE_HOSTCHEATS' not in online),
        ('h. Practice\'s and Host Options\' Cheats rows open the page',
         'case ROW_PRACTICE_CHEATS: gevrCheatsOpenFor(GEVR_CHEATS_PRACTICE);' in online
         and 'case ROW_HOST_CHEATS: gevrCheatsOpenFor(GEVR_CHEATS_HOST);' in online),
        ('h. the mode select opens it as the solo page', 'gevrCheatsFor = GEVR_CHEATS_SOLO;' in front),
    ]
    for name, ok in checks:
        print(('PASS ' if ok else 'FAIL ') + name)
        failed |= not ok
    return int(failed)


if __name__ == '__main__':
    raise SystemExit(main())
