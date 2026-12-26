"""Previous weapon on a gamepad (owner, 2026-12-26: "the flat screen mode doesn't have the reverse
cycling"), played from input.c's own default table, loader and saver.

A flat game's X was a second Next weapon. It is Previous weapon now, also for the players whose ini
names every bind (each is written as the game closes), once: a layout changed by hand stays, and so
does X put back. A headset build (its pad is the Touch pair: grip and A goes back) keeps its table
and leaves the ini's lines as they came: PC VR shares the flat game's ini, a Quest its cloud copy.

Mutation: drop the padLayout line from inputLoadBinds, or let a headset build save its binds, and it fails.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_sources import function_source as func

ROOT = Path(__file__).resolve().parents[2]
inputc = (ROOT / 'port/src/input.c').read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')
inputh = (ROOT / 'port/include/input.h').read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')

defaults = func(inputc, 'void inputSetDefaultKeyBinds(s32 cidx, s32 n64mode)')
code = '\n'.join([defaults] + [func(inputc, s) for s in (
    'static void inputBindString(const s32 ctrl, const u32 ck)',
    'void inputSaveBinds(void)',
    'static inline void inputParseBindString(const s32 ctrl, const u32 ck, char *bindstr)',
    'static void inputDefaultBindsYield(const s32 ctrl, const u32 newck)')]
    + ['#ifdef GEVR_FLAT', func(inputc, 'static void inputPadPrevWeaponMigrate(const s32 ctrl)'), '#endif']
    + [func(inputc, 'static inline void inputLoadBinds(void)')])

# SDL's pad buttons in SDL's order; every other name the table uses just needs a number of its own
buttons = ['A', 'B', 'X', 'Y', 'BACK', 'GUIDE', 'START', 'LEFTSTICK', 'RIGHTSTICK', 'LEFTSHOULDER', 'RIGHTSHOULDER',
           'DPAD_UP', 'DPAD_DOWN', 'DPAD_LEFT', 'DPAD_RIGHT']
names = ['SDL_CONTROLLER_BUTTON_' + b for b in buttons]
keys = sorted(set(re.findall(r'\b(?:SDL_SCANCODE_\w+|VK_MOUSE_\w+)\b', defaults)))
cks = sorted(set(re.findall(r'\bCK_(?!TOTAL)\w+\b', code)))
HARNESS = f'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
typedef int s32; typedef unsigned int u32;
#define LOG_NOTE 0
#define sysLogPrintf(...) ((void)0)
#define MAXCONTROLLERS 4
#define INPUT_MAX_CONTROLLERS 4
#define INPUT_MAX_BINDS 4
#define MAX_BIND_STR 256
#define INPUT_MAX_CONTROLLER_BUTTONS 32
enum {{ {', '.join(names)} }};
enum {{ KEY_NONE, {', '.join(keys)}, KEY_COUNT }};
enum {{ {', '.join(cks)}, CK_TOTAL_COUNT }};
enum {{ VK_JOY_BEGIN = 600, VK_JOY1_BEGIN = VK_JOY_BEGIN, VK_JOY1_LTRIG = VK_JOY_BEGIN + 30, VK_JOY1_RTRIG, VK_VR_BEGIN = VK_JOY_BEGIN + 128 }};
static const char *const keyNames[] = {{ "", {', '.join('"' + k + '"' for k in keys)} }};
''' + r'''
static u32 binds[MAXCONTROLLERS][CK_TOTAL_COUNT][INPUT_MAX_BINDS];
static char bindStrs[MAXCONTROLLERS][CK_TOTAL_COUNT][MAX_BIND_STR];
static s32 padLayout;
static const char *inputGetKeyName(s32 vk)
{
    static char b[8][24]; static int n; char *s = b[n++ & 7];
    if (vk < VK_JOY_BEGIN) return keyNames[vk];
    snprintf(s, 24, "JOY%d_%d", (vk - VK_JOY_BEGIN) / 32 + 1, (vk - VK_JOY_BEGIN) % 32);
    return s;
}
static s32 inputGetKeyByName(const char *n)
{
    int pad, button;
    if (sscanf(n, "JOY%d_%d", &pad, &button) == 2) return VK_JOY_BEGIN + (pad - 1) * 32 + button;
    for (int i = 1; i < KEY_COUNT; i++) if (!strcmp(n, keyNames[i])) return i;
    return 0;
}
static inline s32 inputVkIsGamepad(u32 vk) { return vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN; }
static u32 inputVkForPad(s32 idx, u32 vk) { return VK_JOY_BEGIN + idx * 32 + (vk - VK_JOY_BEGIN) % 32; }
void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk)
{
    if (bind < 0) for (bind = 0; bind < INPUT_MAX_BINDS && binds[idx][ck][bind]; bind++);
    if (bind < INPUT_MAX_BINDS) binds[idx][ck][bind] = vk;
}
static void inputPadBindsShare(void) {}
@CODE@
static int failures;
static void check(int ok, const char *what) { printf("%s %s: %s\n", ok ? "PASS" : "FAIL", CONFIG, what); failures += !ok; }
static int has(int c, u32 ck, u32 vk) { for (int b = 0; b < INPUT_MAX_BINDS; b++) if (binds[c][ck][b] == vk) return 1; return 0; }
static u32 pad(int c, int button) { return VK_JOY_BEGIN + c * 32 + button; }
#define A(c) pad(c, SDL_CONTROLLER_BUTTON_A)
#define X(c) pad(c, SDL_CONTROLLER_BUTTON_X)
#define Y(c) pad(c, SDL_CONTROLLER_BUTTON_Y)
static void start(void)   /* the game starts: the defaults, then the ini's lines (bindStrs, padLayout) */
{
    for (int c = 0; c < MAXCONTROLLERS; c++) inputSetDefaultKeyBinds(c, 0);
    inputLoadBinds();
}
static void line(int c, u32 ck, const char *format)
{
    snprintf(bindStrs[c][ck], MAX_BIND_STR, format, c + 1, c + 1);
}
static void oldIni(void)   /* as v0.6.7 wrote it: every bind, X on Next weapon */
{
    memset(bindStrs, 0, sizeof(bindStrs)); padLayout = 0;
    for (int c = 0; c < MAXCONTROLLERS; c++) {
        line(c, CK_A, c ? "JOY%d_0, JOY%d_2" : "SDL_SCANCODE_Q, VK_MOUSE_WHEEL_DN, JOY%d_0, JOY%d_2");
        line(c, CK_PREV_WEAPON, c ? "NONE" : "VK_MOUSE_WHEEL_UP");
    }
}
int main(void)
{
    char was[MAX_BIND_STR];
    int ok = 1;
    start();
#ifndef GEVR_FLAT
    check(has(0, CK_A, A(0)) && has(0, CK_A, X(0)) && !has(0, CK_PREV_WEAPON, X(0)), "a headset's pad: A and X as they were");
    memset(bindStrs, 0, sizeof(bindStrs));
    line(0, CK_A, "SDL_SCANCODE_Q, JOY1_0"); line(0, CK_PREV_WEAPON, "VK_MOUSE_WHEEL_UP, JOY1_2");
    inputSaveBinds();
    check(!strcmp(bindStrs[0][CK_A], "SDL_SCANCODE_Q, JOY1_0") && !strcmp(bindStrs[0][CK_PREV_WEAPON], "VK_MOUSE_WHEEL_UP, JOY1_2")
          && !bindStrs[0][CK_B][0], "a headset build leaves the ini's binds as they came");
#else
    for (int c = 0; c < MAXCONTROLLERS; c++) ok = ok && has(c, CK_A, A(c)) && !has(c, CK_A, X(c)) && has(c, CK_PREV_WEAPON, X(c));
    check(ok, "no ini: A is Next, X is Previous, on every pad");
    check(has(0, CK_PREV_WEAPON, VK_MOUSE_WHEEL_UP) && has(0, CK_A, SDL_SCANCODE_Q), "the wheel and Q as they were");

    oldIni(); start();
    for (int c = 0; c < MAXCONTROLLERS; c++) ok = ok && has(c, CK_A, A(c)) && !has(c, CK_A, X(c)) && has(c, CK_PREV_WEAPON, X(c));
    check(ok, "an old ini: X becomes Previous on every pad");
    check(has(0, CK_A, SDL_SCANCODE_Q) && has(0, CK_A, VK_MOUSE_WHEEL_DN) && has(0, CK_PREV_WEAPON, VK_MOUSE_WHEEL_UP),
          "an old ini: the keyboard and wheel stay");
    check(padLayout == 1 && !strcmp(bindStrs[0][CK_A], "SDL_SCANCODE_Q, VK_MOUSE_WHEEL_DN, JOY1_0")
          && !strcmp(bindStrs[0][CK_PREV_WEAPON], "VK_MOUSE_WHEEL_UP, JOY1_2"),
          "the ini's own lines follow, so a save that only knows the marker keeps the change");
    start();
    check(has(0, CK_PREV_WEAPON, X(0)) && !has(0, CK_A, X(0)), "the next start: the same");

    memset(binds[0][CK_PREV_WEAPON], 0, sizeof(binds[0][CK_PREV_WEAPON]));
    inputKeyBind(0, CK_A, -1, X(0)); inputSaveBinds(); start();
    check(has(0, CK_A, X(0)) && !has(0, CK_PREV_WEAPON, X(0)), "X put back on Next weapon stays there");

    oldIni(); line(0, CK_A, "SDL_SCANCODE_Q, JOY%d_3, JOY%d_2"); strcpy(was, bindStrs[0][CK_A]); start();
    check(!strcmp(was, bindStrs[0][CK_A]) && has(0, CK_A, X(0)) && has(0, CK_A, Y(0)), "another layout for Next weapon stays");
    oldIni(); line(0, CK_PREV_WEAPON, "JOY%d_13"); start();
    check(has(0, CK_A, X(0)) && !has(0, CK_PREV_WEAPON, X(0)), "a Previous weapon button of the player's own stays");
#endif
    return failures != 0;
}
'''

failed = 0
cc = shutil.which('gcc') or shutil.which('cc') or 'cc'
with tempfile.TemporaryDirectory(prefix='gevr-prev-weapon-') as tmp:
    src = Path(tmp) / 'prev_weapon.c'
    src.write_text(HARNESS.replace('@CODE@', code), encoding='utf-8')
    for name, defs in (('PC flat', ['-DGEVR_PC', '-DGEVR_FLAT']), ('mobile', ['-DANDROID', '-DGEVR_MOBILE', '-DGEVR_FLAT']),
                       ('PC VR', ['-DGEVR_PC', '-DGEVR_PCVR'])):
        exe = Path(tmp) / ('prev_' + re.sub(r'\W', '', name) + ('.exe' if sys.platform == 'win32' else ''))
        built = subprocess.run([cc, '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-variable', *defs,
                                f'-DCONFIG="{name}"', str(src), '-o', str(exe)], capture_output=True, text=True)
        if built.returncode:
            print(f'FAIL {name}: builds\n{built.stderr[:3000]}')
            failed += 1
            continue
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end='', flush=True)
        failed += run.returncode != 0
sys.exit(1 if failed else 0)
