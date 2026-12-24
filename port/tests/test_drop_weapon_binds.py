"""Drop weapon's bindings (#409), played from input.c's own code (regression audit, 2026-12-19).

1. A headset build (the Quest, PC VR) reads its pad as the Touch pair (inputPadVrState):
   R3 is the right stick's click, held 1 s it switches stereo/flat. Drop weapon (like
   Talk) skips a pad button there; the flat games (PC, mobile) keep R3 -> drop.
   GEVR_PCVR builds define GEVR_PC too, so the flat table's R3 bind reaches them.
2. Drop weapon's defaults (G, R3) came after players saved their binds. The defaults
   load first and the ini's binds by name on top, so a player whose ini binds G (or R3)
   to another action got both; the default gives such a key up, and a player whose ini
   says nothing about the key, or names Drop weapon's own line, keeps theirs.

The helpers are cut out of port/src/input.c and built with a small harness for each
build's defines. Mutation: read the drop with inputBindPressed again, or drop the
yield from inputLoadBinds, and it fails.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(name)


def func(text, signature):
    """the function starting at signature, to its closing brace in column 0"""
    i = text.index(signature)
    return text[i:text.index('\n}\n', i) + 3]


inputc = (ROOT / 'port/src/input.c').read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')

# the play reads: Drop weapon and Talk skip a headset's pad buttons
read_ctrl = inputc[inputc.index('if (inputBindPressed(k, CK_PREV_WEAPON))'):]
read_ctrl = read_ctrl[:read_ctrl.index('if (inputBindPressed(k, CK_RESTART))')]
check('1. the drop read skips a headset pad', 'inputBindPressedOffHeadsetPad(k, CK_DROP_WEAPON)' in read_ctrl)
check('1. no other read of Drop weapon by inputBindPressed', 'inputBindPressed(k, CK_DROP_WEAPON)' not in inputc)
talk = func(inputc, 'static void inputTalkTick(void)')
check('1. Talk skips a headset pad the same way', 'inputBindIsHeadsetPad(vk)' in talk)
check('2. inputLoadBinds yields Drop weapon\'s defaults',
      'inputDefaultBindsYield(i, CK_DROP_WEAPON);' in func(inputc, 'static inline void inputLoadBinds(void)'))

code = '\n'.join(func(inputc, s) for s in (
    'static inline s32 inputBindIsHeadsetPad(const u32 vk)',
    'static inline s32 inputBindPressedOffHeadsetPad(const s32 idx, const u32 ck)',
    'static inline s32 inputVkIsGamepad(u32 vk)',
    'static u32 inputVkForPad(s32 idx, u32 vk)',
    'void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk)',
    'static inline void inputParseBindString(const s32 ctrl, const u32 ck, char *bindstr)',
    'static void inputDefaultBindsYield(const s32 ctrl, const u32 newck)',
    'static inline void inputLoadBinds(void)'))

HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
typedef int s32; typedef unsigned int u32;
#define MAXCONTROLLERS 4
#define INPUT_MAX_CONTROLLERS 4
#define INPUT_MAX_BINDS 4
#define MAX_BIND_STR 256
#define INPUT_MAX_CONTROLLER_BUTTONS 32
enum { CK_A, CK_B, CK_ZTRIG, CK_SPEC_SELECT, CK_SPEC_HUD, CK_SPEC_FLOOR, CK_TALK, CK_DROP_WEAPON, CK_VIEW, CK_TOTAL_COUNT };
enum { KEY_E = 8, KEY_G = 10, KEY_H = 11, KEY_T = 23, KEY_V = 25, VK_JOY_BEGIN = 300, VK_VR_BEGIN = VK_JOY_BEGIN + 4 * 32 };
#define PAD_R3 (VK_JOY_BEGIN + 8)
#define PAD_L3 (VK_JOY_BEGIN + 7)
static u32 binds[MAXCONTROLLERS][CK_TOTAL_COUNT][INPUT_MAX_BINDS];
static char bindStrs[MAXCONTROLLERS][CK_TOTAL_COUNT][MAX_BIND_STR];
static u32 s_down;
static s32 inputKeyPressed(u32 vk) { return vk == s_down; }
static s32 inputGetKeyByName(const char *n)
{
    if (!strcmp(n, "E")) return KEY_E;
    if (!strcmp(n, "G")) return KEY_G;
    if (!strcmp(n, "V")) return KEY_V;
    if (!strcmp(n, "H")) return KEY_H;
    if (!strcmp(n, "T")) return KEY_T;
    if (!strcmp(n, "R-Stick")) return PAD_R3;
    if (!strcmp(n, "L-Stick")) return PAD_L3;
    return 0;
}
void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk);
static void inputPadBindsShare(void) {}   /* the other players' pads: test_couch_pad_binds.py */
@CODE@
static int failures;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }
/* inputSetDefaultKeyBinds' flat table, for the actions here */
static void defaults(void)
{
    memset(binds, 0, sizeof(binds));
    memset(bindStrs, 0, sizeof(bindStrs));
    binds[0][CK_B][0] = KEY_E;
    binds[0][CK_TALK][0] = KEY_T; binds[0][CK_TALK][1] = PAD_L3;
    binds[0][CK_DROP_WEAPON][0] = KEY_G; binds[0][CK_DROP_WEAPON][1] = PAD_R3;
    binds[0][CK_SPEC_HUD][0] = KEY_H;
    binds[0][CK_VIEW][0] = KEY_V;
}
static int dropHas(u32 a, u32 b) { const u32 *d = binds[0][CK_DROP_WEAPON]; return d[0] == a && d[1] == b && !d[2] && !d[3]; }
int main(void)
{
    defaults();
    s_down = PAD_R3;
#ifdef HEADSET
    check(!inputBindPressedOffHeadsetPad(0, CK_DROP_WEAPON), CONFIG ": R3 (the Touch stick click) does not drop");
#else
    check(inputBindPressedOffHeadsetPad(0, CK_DROP_WEAPON), CONFIG ": R3 drops");
#endif
    s_down = KEY_G;
    check(inputBindPressedOffHeadsetPad(0, CK_DROP_WEAPON), CONFIG ": G drops");
    s_down = KEY_H;
    check(!inputBindPressedOffHeadsetPad(0, CK_DROP_WEAPON), CONFIG ": H does not drop");

    defaults(); inputLoadBinds();
    check(dropHas(KEY_G, PAD_R3), CONFIG ": no ini: G and R3 drop");
    defaults(); strcpy(bindStrs[0][CK_B], "G"); inputLoadBinds();
    check(dropHas(PAD_R3, 0) && binds[0][CK_B][0] == KEY_G, CONFIG ": ini binds G to B: G is B's alone, R3 still drops");
    defaults(); strcpy(bindStrs[0][CK_B], "E, G"); strcpy(bindStrs[0][CK_SPEC_HUD], "R-Stick"); inputLoadBinds();
    check(dropHas(0, 0), CONFIG ": ini binds G and R3 elsewhere: no drop default left");
    defaults(); strcpy(bindStrs[0][CK_SPEC_HUD], "R-Stick"); inputLoadBinds();
    check(dropHas(KEY_G, 0), CONFIG ": ini binds R3 elsewhere: G still drops");
    defaults(); strcpy(bindStrs[0][CK_B], "E"); strcpy(bindStrs[0][CK_ZTRIG], "NONE"); inputLoadBinds();
    check(dropHas(KEY_G, PAD_R3), CONFIG ": ini binds other keys: G and R3 drop");
    defaults(); strcpy(bindStrs[0][CK_B], "G"); strcpy(bindStrs[0][CK_DROP_WEAPON], "G, R-Stick"); inputLoadBinds();
    check(dropHas(KEY_G, PAD_R3), CONFIG ": the ini's own Drop weapon line stands");
    defaults(); strcpy(bindStrs[0][CK_DROP_WEAPON], "NONE"); inputLoadBinds();
    check(dropHas(0, 0), CONFIG ": the ini's Drop weapon NONE stands");
    defaults(); strcpy(bindStrs[0][CK_SPEC_HUD], "V"); inputLoadBinds();
    check(binds[0][CK_VIEW][0] == KEY_V, CONFIG ": the spectator's V and play's Switch view are never read together: both keep it");
    defaults(); strcpy(bindStrs[0][CK_B], "V"); inputLoadBinds();
    check(!binds[0][CK_VIEW][0] && binds[0][CK_B][0] == KEY_V, CONFIG ": ini binds V to B: V is B's alone");
    return failures != 0;
}
'''

CONFIGS = [
    ('PC flat', ['-DGEVR_PC'], False),
    ('mobile', ['-DANDROID', '-DGEVR_MOBILE'], False),
    ('PC VR', ['-DGEVR_PC', '-DGEVR_PCVR'], True),
    ('Quest', ['-DANDROID'], True),
]

cc = shutil.which('gcc') or shutil.which('cc') or 'cc'
with tempfile.TemporaryDirectory(prefix='gevr-drop-binds-') as tmp:
    src = Path(tmp) / 'drop_binds.c'
    src.write_text(HARNESS.replace('@CODE@', code), encoding='utf-8')
    for name, defs, headset in CONFIGS:
        exe = Path(tmp) / ('drop_binds_' + re.sub(r'\W', '', name) + ('.exe' if sys.platform == 'win32' else ''))
        cmd = [cc, '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', *defs, f'-DCONFIG="{name}"',
               *(['-DHEADSET'] if headset else []), str(src), '-o', str(exe)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode:
            check(f'{name}: builds', False, res.stderr.strip()[:2000])
            continue
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end='', flush=True)
        check(f'{name}: harness', run.returncode == 0, run.stderr.strip())

# 3. A long-used ini (the owner's Quest goldeneye.ini, 2026-12-20, written before Drop weapon had
# a line): its binds take neither G nor the right stick click from Drop weapon (the yield above
# gives up only a key another action's line names), and every name in it is one the loader knows.
OLD_INI = '''
ACCEPT_BUTTON=JOY1_A
A_BUTTON=Q, MOUSE_WHEEL_DN, JOY1_A, JOY1_X
B_BUTTON=E, R, JOY1_B, JOY1_Y
CANCEL_BUTTON=JOY1_B
CROUCH=C, LEFT_CTRL
D_CBUTTONS=S, JOY1_DPAD_DOWN
L_CBUTTONS=A, JOY1_DPAD_LEFT
L_TRIG=F, X, JOY1_LSHOULDER
PREV_WEAPON=MOUSE_WHEEL_UP
RESTART_MISSION=BACKSPACE
R_CBUTTONS=D, JOY1_DPAD_RIGHT
R_TRIG=MOUSE_RIGHT, Z, JOY1_LTRIGGER, JOY1_RSHOULDER
START_BUTTON=RETURN, TAB, JOY1_START
STICK_XNEG=LEFT
STICK_XPOS=RIGHT
STICK_YNEG=DOWN
STICK_YPOS=UP
U_CBUTTONS=W, JOY1_DPAD_UP
Z_TRIG=MOUSE_LEFT, SPACE, JOY1_RTRIGGER
'''
ck_names = re.findall(r'"([A-Z_0-9]+)"', inputc[inputc.index('static const char *ckNames[CK_TOTAL_COUNT] = {'):])
ck_names = ck_names[:ck_names.index('DROP_WEAPON') + 1] if 'DROP_WEAPON' in ck_names else ck_names
ck_names += ['CK_%04X' % (1 << b) for b in range(7, 16)]   # the unnamed buttons' lines (CK_0080..CK_8000)
old = {k: [t.strip() for t in v.split(',')] for k, v in (l.split('=', 1) for l in OLD_INI.strip().split('\n'))}
unknown = [k for k in old if k not in ck_names]
check('3. the old ini\'s actions are all the loader\'s', not unknown and 'DROP_WEAPON' in ck_names, ', '.join(unknown))
taken = [f'{k}={t}' for k, keys in old.items() for t in keys if t in ('G', 'JOY1_RSTICK')]
check('3. the old ini binds neither G nor R3 elsewhere: both stay Drop weapon\'s on a flat game', not taken, ', '.join(taken))
check('3. it has no DROP_WEAPON line: the defaults load', 'DROP_WEAPON' not in old)

# 4. The headset's two gestures (Grip+B/Y held, the wheel's B) read the Touch buttons themselves,
# never a bind, so no ini line can take them (test_drop_weapon_vr.py plays them)
vr = inputc[inputc.index("/* Co-op & Horde Drop Weapon (#409), the headset's two ways:"):inputc.index('        const bool lclick')]
check('4. the headset gestures read no bind', 'inputBind' not in vr and 'get_button_state(1, "b")' in vr
      and 'get_button_state(0, "y")' in vr)

if failed:
    print(f'{len(failed)} failed: ' + ', '.join(failed))
    sys.exit(1)
print('all passed')
