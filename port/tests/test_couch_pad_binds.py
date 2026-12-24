"""The Gamepad tab's layout on every player's pad (#443), input.c's own functions.

The Controls page kept player 1's binds, and a pad's button comes with the pad's own number:
in couch co-op, player 2's pad rebound there was bound to player 1. It fired player 1's gun,
and player 2 kept the old buttons.

  a. a button pressed on any pad binds that button on each player's own pad, never another's;
  b. an ini that bug wrote (player 1's Fire on pad 2's button) is player 1's own pad's again;
  c. an ini from before the tab was every pad's: pads still as they came take player 1's
     buttons and left stick; one laid out by hand stays; the keyboard's keys stay. An ini's line
     holds four buttons, the tab shows two: the third and fourth count, and are taken too;
  d. the tab's reset, stick swap and move rows reach every pad.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = (ROOT / 'port/src/input.c').read_text(encoding='utf-8').replace('\r\n', '\n')


def func(signature):
    i = SRC.index(signature + '\n{')
    return SRC[i:SRC.index('\n}\n', i) + 3]


CODE = r"""
#include <stdio.h>
#include <string.h>
typedef int s32; typedef unsigned u32; typedef float f32;
#define INPUT_MAX_CONTROLLERS 4
#define MAXCONTROLLERS 4
#define INPUT_MAX_BINDS 4
#define INPUT_MAX_CONTROLLER_BUTTONS 32
#define VK_JOY_BEGIN 600
#define VK_VR_BEGIN (VK_JOY_BEGIN + 4 * 32)
#define LOG_NOTE 0
#define DEFAULT_DEADZONE 4096
#define PAD(p, b) (VK_JOY_BEGIN + (p) * 32 + (b))
enum { BTN_A, BTN_B, BTN_X, BTN_RT, BTN_RB };
enum { KEY_Q = 20, KEY_LMB = 512, KEY_NEW = 33 };
enum { CK_A, CK_B, CK_ZTRIG, CK_TOTAL_COUNT };
#define CONTROLLERCFG_DEFAULT { { 1.f, 1.f, 1.f, 1.f }, { 4096, 4096, 4096, 4096 }, 1 }
static struct controllercfg { f32 sens[4]; s32 deadzone[4]; s32 swapSticks; } padsCfg[4] = {
    CONTROLLERCFG_DEFAULT, CONTROLLERCFG_DEFAULT, CONTROLLERCFG_DEFAULT, CONTROLLERCFG_DEFAULT };
static u32 binds[MAXCONTROLLERS][CK_TOTAL_COUNT][INPUT_MAX_BINDS];
static void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }
static void inputControllerSetSticksSwapped(s32 c, s32 v) { padsCfg[c].swapSticks = v; }
static void inputControllerSetAxisDeadzone(s32 c, s32 stick, s32 axis, f32 v) { padsCfg[c].deadzone[stick * 2 + axis] = (s32)(v * 32767); }
static void inputControllerSetAxisScale(s32 c, s32 stick, s32 axis, f32 v) { padsCfg[c].sens[stick * 2 + axis] = v; }
/* the game's defaults in small: each pad's buttons on its own player, the keyboard on the first */
void inputSetDefaultKeyBinds(s32 c, s32 n64)
{
    (void)n64;
    memset(binds[c], 0, sizeof(binds[c]));
    if (c == 0) { binds[0][CK_A][0] = KEY_Q; binds[0][CK_ZTRIG][0] = KEY_LMB; }
    binds[c][CK_A][c == 0] = PAD(c, BTN_A); binds[c][CK_A][1 + (c == 0)] = PAD(c, BTN_X);
    binds[c][CK_B][0] = PAD(c, BTN_B);
    binds[c][CK_ZTRIG][c == 0] = PAD(c, BTN_RT);
}
@CODE@
static int bad;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); bad = 1; } } while (0)
static void fresh(void)
{
    static const struct controllercfg stock = CONTROLLERCFG_DEFAULT;
    for (s32 c = 0; c < 4; ++c) { inputSetDefaultKeyBinds(c, 0); padsCfg[c] = stock; }
}
/* no player's action on another player's pad */
static int own(void)
{
    for (s32 c = 0; c < 4; ++c) for (s32 k = 0; k < CK_TOTAL_COUNT; ++k) for (s32 i = 0; i < 4; ++i) {
        const u32 vk = binds[c][k][i];
        if (vk >= VK_JOY_BEGIN && (vk - VK_JOY_BEGIN) / 32 != (u32)c) return 0;
    }
    return 1;
}
int main(void)
{
    fresh();
    inputPadSetBindAll(CK_ZTRIG, 0, PAD(1, BTN_RB));   /* pressed on the second pad */
    for (s32 c = 0; c < 4; ++c) CHECK(inputGetClassBind(c, CK_ZTRIG, 1, 0) == PAD(c, BTN_RB), "a. each player's Fire on their own pad's button");
    CHECK(own() && binds[0][CK_ZTRIG][1] == KEY_LMB, "a. nobody on another's pad, the mouse still fires");
    { const u32 fire = CK_ZTRIG; CHECK(inputCountKeyBinds(0, PAD(1, BTN_RB), 1, &fire, 1) == 1, "a. a button in use is found whichever pad names it"); }
    inputPadSetBindAll(CK_ZTRIG, 0, KEY_NEW);
    CHECK(inputGetClassBind(1, CK_ZTRIG, 1, 0) == PAD(1, BTN_RB), "a. a key is no pad's button");
    if (!bad) printf("PASS a. a button on any pad is each player's own\n");

    fresh();
    inputKeyBind(0, CK_ZTRIG, 1, PAD(1, BTN_RB));      /* the ini's line, as it loads */
    CHECK(binds[0][CK_ZTRIG][1] == PAD(0, BTN_RB) && own(), "b. player 1's Fire is on player 1's pad");
    if (!bad) printf("PASS b. the ini that bug wrote is put right\n");

    fresh();
    inputSetClassBind(0, CK_ZTRIG, 1, 0, PAD(0, BTN_RB));
    inputSetClassBind(0, CK_A, 1, 1, 0);               /* and one button of two taken off */
    padsCfg[0].swapSticks = 0; padsCfg[0].sens[0] = padsCfg[0].sens[1] = 0.5f;
    inputSetClassBind(2, CK_B, 1, 0, PAD(2, BTN_X));   /* player 3's own layout */
    padsCfg[2].deadzone[0] = 9000;
    inputPadBindsShare();
    for (s32 c = 1; c < 4; c += 2) {
        CHECK(inputGetClassBind(c, CK_ZTRIG, 1, 0) == PAD(c, BTN_RB), "c. an untouched pad takes player 1's Fire");
        CHECK(inputGetClassBind(c, CK_A, 1, 0) == PAD(c, BTN_A) && !inputGetClassBind(c, CK_A, 1, 1), "c. and what player 1 took off");
        CHECK(!padsCfg[c].swapSticks && padsCfg[c].sens[0] == 0.5f, "c. and the left stick's settings");
    }
    CHECK(inputGetClassBind(2, CK_B, 1, 0) == PAD(2, BTN_X) && inputGetClassBind(2, CK_ZTRIG, 1, 0) == PAD(2, BTN_RT)
        && padsCfg[2].swapSticks && padsCfg[2].deadzone[0] == 9000, "c. a layout of their own stays");
    CHECK(own() && binds[0][CK_A][1] == KEY_Q && binds[0][CK_ZTRIG][1] == KEY_LMB, "c. the keyboard's keys stay");
    fresh();
    inputKeyBind(0, CK_B, 0, PAD(0, BTN_A)); inputKeyBind(0, CK_B, 1, PAD(0, BTN_B));   /* player 1's four */
    inputKeyBind(0, CK_B, 2, PAD(0, BTN_X)); inputKeyBind(0, CK_B, 3, PAD(0, BTN_RB));
    inputKeyBind(1, CK_A, 2, PAD(1, BTN_RB));          /* player 2's own third button */
    inputPadBindsShare();
    CHECK(binds[1][CK_A][0] == PAD(1, BTN_A) && binds[1][CK_A][1] == PAD(1, BTN_X) && binds[1][CK_A][2] == PAD(1, BTN_RB)
        && binds[1][CK_B][0] == PAD(1, BTN_B) && !binds[1][CK_B][1], "c. a third button makes a layout their own: it stays");
    for (s32 c = 2; c < 4; ++c)
        CHECK(binds[c][CK_B][0] == PAD(c, BTN_A) && binds[c][CK_B][1] == PAD(c, BTN_B) && binds[c][CK_B][2] == PAD(c, BTN_X)
            && binds[c][CK_B][3] == PAD(c, BTN_RB), "c. all four of player 1's buttons are taken");
    CHECK(own(), "c. each still on their own pad");
    if (!bad) printf("PASS c. an old ini's pads take player 1's layout\n");

    inputPadResetBindsAll();
    for (s32 c = 0; c < 4; ++c) CHECK(inputGetClassBind(c, CK_ZTRIG, 1, 0) == PAD(c, BTN_RT) && inputGetClassBind(c, CK_B, 1, 0) == PAD(c, BTN_B), "d. reset");
    inputPadSetSticksSwappedAll(1); inputPadSetMoveAll(0.25f, 0.75f);
    for (s32 c = 0; c < 4; ++c) CHECK(padsCfg[c].swapSticks && padsCfg[c].sens[1] == 0.75f && padsCfg[c].deadzone[1] == (s32)(0.25f * 32767), "d. swap and move");
    CHECK(own() && inputGetClassBind(0, CK_ZTRIG, 0, 0) == KEY_LMB, "d. the keyboard's stay");
    if (!bad) printf("PASS d. the tab's other rows reach every pad\n");
    return bad;
}
"""

FUNCS = [
    'static inline s32 inputVkIsGamepad(u32 vk)',
    'static u32 inputVkForPad(s32 idx, u32 vk)',
    'void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk)',
    'static inline s32 inputVkIsKbm(u32 vk)',
    'u32 inputGetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot)',
    'void inputSetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot, u32 vk)',
    'void inputResetClassBinds(s32 cidx, s32 isGamepad)',
    'void inputPadSetBindAll(u32 ck, s32 slot, u32 vk)',
    'void inputPadResetBindsAll(void)',
    'void inputPadSetSticksSwappedAll(s32 swapped)',
    'void inputPadSetMoveAll(f32 deadzone, f32 scale)',
    's32 inputCountKeyBinds(s32 cidx, u32 vk, s32 isGamepad, const u32 *actions, s32 actionCount)',
    'static void inputPadBindsGet(s32 c, u32 out[CK_TOTAL_COUNT][INPUT_MAX_BINDS])',
    'static void inputPadBindsShare(void)',
]


def main():
    ok = True
    page = (ROOT / 'port/vr/gevr_keybinds_ui.h').read_text(encoding='utf-8')
    load = func('static inline void inputLoadBinds(void)')
    for what, good in (('the load shares them, after every line is read', load.rstrip().endswith('inputPadBindsShare();\n}')),
                       ('the page binds and resets every pad', 'inputPadSetBindAll(' in page and 'inputPadResetBindsAll(' in page)):
        print(('PASS ' if good else 'FAIL ') + what)
        ok = ok and good
    with tempfile.TemporaryDirectory(prefix='gevr-pad-binds-') as t:
        src, exe = Path(t) / 'pads.c', Path(t) / ('pads.exe' if sys.platform == 'win32' else 'pads')
        src.write_text(CODE.replace('@CODE@', '\n'.join(func(f) for f in FUNCS)), encoding='utf-8')
        subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-Wall', '-Wno-unused-function', str(src), '-o', str(exe)], check=True)
        ok = subprocess.run([str(exe)]).returncode == 0 and ok
    return int(not ok)


if __name__ == '__main__':
    sys.exit(main())
