"""Whose keys, pad and view an input answers for (final review of 0.6.6, 2026-12-23); input.c's own code.

  a. the watch's Controls page shows its player's own device: online a player is a slot of the match,
     and a guest's (1 on) is no device's here - a PC guest on the keyboard saw the Touch controllers;
     another machine's player has none; in split screen, the keys are the keyboard's wherever its
     player sits;
  b. the flat Diorama's Shift and Ctrl are its own only while bound to nothing else: crouch on Shift
     keeps Shift (it turned the table and crouched at once), crouch on Ctrl gives way;
  c. Switch view (V) answers a headset build's guest, whose slot is not 0; Ctrl still held as the
     Diorama is left is no new press of Crouch.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = (ROOT / 'port/src/input.c').read_text(encoding='utf-8')


def block(start):
    a = SRC.index(start)
    depth, i = 0, SRC.index('{', a)
    while True:
        depth += {'{': 1, '}': -1}.get(SRC[i], 0)
        i += 1
        if depth == 0:
            return SRC[a:i]


CODE = r"""
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
typedef int s32; typedef unsigned u32;
#define INPUT_MAX_CONTROLLERS 4
#define MAXCONTROLLERS 4
#define INPUT_MAX_BINDS 4
#define INPUT_DEVICE_KBM 1
#define VK_KEYBOARD_BEGIN 0
#define VK_JOY_BEGIN 600
enum { CK_FIRE, CK_CROUCH, CK_SPEC_SELECT, CK_SPEC_FLOOR, CK_TOTAL_COUNT };
enum { SDL_SCANCODE_C = 6, SDL_SCANCODE_LCTRL = 224, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LALT, SDL_SCANCODE_LGUI, SDL_SCANCODE_RCTRL, SDL_SCANCODE_RSHIFT };
static u32 binds[MAXCONTROLLERS][CK_TOTAL_COUNT][INPUT_MAX_BINDS];
static int s_net, s_mySlot, s_seat1 = -1, s_promptDevice, s_seats[4] = { 0, 1, 2, 3 };
static u32 s_down;
static bool netIsActive(void) { return s_net; }
int netLocalSeatOfSlot(int slot) { return slot == s_mySlot ? 0 : slot == s_seat1 ? 1 : -1; }
static s32 inputOnlineDevForSeat(s32 seat) { return seat < 0 ? -1 : s_seat1 < 0 ? (seat == 0 ? 0 : -1) : s_seats[seat]; }
static s32 inputPlayerSlot(s32 player) { return player >= 0 && player < 4 ? s_seats[player] : player; }
static s32 inputKeyPressed(u32 vk) { return vk == s_down; }
@CODE@
static int bad;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); bad = 1; } } while (0)
int main(void)
{
    unsigned int vks[8];
    binds[0][CK_FIRE][0] = 26;
    s_promptDevice = INPUT_DEVICE_KBM;
    CHECK(inputWatchKeyboard(0) && inputCkKeys(0, CK_FIRE, vks, 8) == 1 && vks[0] == 26, "a. alone: the keyboard and its keys");
    s_net = 1; s_mySlot = 2;
    CHECK(inputWatchKeyboard(2) && inputCkKeys(2, CK_FIRE, vks, 8) == 1, "a. a guest in slot 2: the keyboard and its keys");
    CHECK(inputWatchSlot(2) == 0 && inputWatchSlot(0) == -1 && !inputWatchKeyboard(0), "a. the host's player has no device here");
    s_mySlot = 5;
    CHECK(inputWatchKeyboard(5), "a. a guest past the fourth");
    s_seat1 = 6; s_seats[0] = 1; s_seats[1] = 0;
    CHECK(!inputWatchKeyboard(5) && inputWatchKeyboard(6) && inputCkKeys(6, CK_FIRE, vks, 8) == 1, "a. online split screen: the keyboard's player, the second seat");
    s_net = 0;
    CHECK(!inputWatchKeyboard(0) && inputWatchKeyboard(1) && inputCkKeys(1, CK_FIRE, vks, 8) == 1, "a. on the couch: a pad first, the keyboard second");
    if (!bad) printf("PASS a. the Controls page shows its player's own device\n");

    s_down = SDL_SCANCODE_LSHIFT;
    CHECK(inputFlatDioKey(SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT), "b. Shift turns the table");
    binds[0][CK_CROUCH][0] = SDL_SCANCODE_LSHIFT;
    CHECK(!inputFlatDioKey(SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT), "b. not while Crouch is on it");
    s_down = SDL_SCANCODE_LCTRL;
    binds[0][CK_CROUCH][0] = SDL_SCANCODE_LCTRL;
    CHECK(inputFlatDioKey(SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL), "b. Ctrl zooms though Crouch is on it");
    binds[0][CK_FIRE][1] = SDL_SCANCODE_LCTRL;
    CHECK(!inputFlatDioKey(SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL), "b. not while Fire is on it");
    if (!bad) printf("PASS b. the table's keys\n");
    return bad;
}
"""


def main():
    parts = [block('static s32 inputFlatDioKey('), block('static s32 inputWatchSlot('), block('int inputWatchKeyboard('), block('int inputCkKeys(')]
    with tempfile.TemporaryDirectory(prefix='gevr-input-slots-') as t:
        src, exe = Path(t) / 'slots.c', Path(t) / ('slots.exe' if sys.platform == 'win32' else 'slots')
        src.write_text('#define GEVR_FLAT 1\n' + CODE.replace('@CODE@', '\n'.join(parts)), encoding='utf-8')
        subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-Wall', str(src), '-o', str(exe)], check=True)
        ok = [subprocess.run([str(exe)]).returncode == 0]
    for what, good in (
            ("c. V answers a headset build's guest", 'const bool firstPlayer = isLocalOnline || idx == 0;' in SRC),
            ('c. Ctrl held as the Diorama is left is no new press', 'crouchKeyHeld[cslot] = crouchKeyRaw;' in SRC),
            ("a. the pad's page and its lists by the same slot", SRC.count('= inputWatchSlot(player)') == 3)):
        print(('PASS ' if good else 'FAIL ') + what)
        ok.append(good)
    return int(not all(ok))


if __name__ == '__main__':
    sys.exit(main())
