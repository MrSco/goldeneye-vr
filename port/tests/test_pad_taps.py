"""A pad's quick tap is never lost: input.c's own functions, and everyone who asks for a button.

What a pad holds is asked once a poll. A tap that began and ended between two polls (a stutter, a
slow browser) did nothing: only the keyboard's and the mouse's presses were kept (2026-12-27).

  a. a button tapped between two polls is pressed for the next one, and until the game's tick has
     taken a sample of it (three polls at most: a level's load takes none); held, it is pressed as
     long as it is, not longer;
  b. a trigger pulled past where it fires and let go between two polls is a full pull once; pulled
     by degrees it is one pull; one that never gets that far is none;
  c. the panel has its own: the game's poll takes nothing from it, and one tapped while the panel is
     closed does not press the first thing in it when it opens; keys the same;
     and as the panel opens, what was tapped just before it did is the game's alone;
  d. a pad unplugged and another plugged in: the first one's taps are not the second's;
  e. the class: nothing reads a pad's button or trigger from SDL but these functions (the headset's
     and the panel's too);
  f. Windows' watcher of an Xbox pad's triggers (port/pc/pc_xinput_taps.c), whose pulls SDL does not
     tell: one pull is told once, however long it is held, and a light touch not at all.

  g. pressed again before the poll after it (two quick taps, or let go and pressed between two
     polls) it is let go for one sample between: two presses, each sample seen by a tick, for a
     button, a trigger, a key and the mouse; a pull Windows' watcher tells of beside SDL is still one.

Played on the real game by test_script_player.py h (padtap), on Apple's pads by test_mfi_taps.py.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_sources import ROOT, function_source, repo_files

SRC = (ROOT / 'port/src/input.c').read_text(encoding='utf-8').replace('\r\n', '\n')

CODE = r"""
#include <stdio.h>
#include <string.h>
typedef int s32; typedef unsigned u32; typedef unsigned char u8;
typedef int SDL_JoystickID; typedef int SDL_GameControllerButton; typedef int SDL_GameControllerAxis;
typedef struct { int id; int button[21]; int axis[6]; } SDL_GameController, SDL_Joystick;
#define SDL_NUM_SCANCODES 512
#define SDL_CONTROLLER_BUTTON_MAX 21
#define SDL_CONTROLLER_AXIS_TRIGGERLEFT 4
static SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *p) { return p; }
static SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *p) { return p->id; }
static int SDL_GameControllerGetButton(SDL_GameController *p, int b) { return p ? p->button[b] : 0; }
static int SDL_GameControllerGetAxis(SDL_GameController *p, int a) { return p ? p->axis[a] : 0; }
@CODE@
#define GEVR_XINPUT_TAPS_TEST
@XINPUT@
static int bad;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); bad = 1; } } while (0)
static SDL_GameController A = { 7 }, B = { 8 };
/* as SDL tells it: the event, and what the pad holds after it */
static void down(SDL_GameController *p, int b) { p->button[b] = 1; inputPadTap(p->id, 1u << b, 1); }
static void up(SDL_GameController *p, int b) { p->button[b] = 0; inputPadLetGo(p->id, 1u << b); }
static void pull(SDL_GameController *p, int t, int v) { p->axis[4 + t] = v; inputTriggerMoved(p->id, t, v > 7680); }
static void key(int sc) { inputKeyMoved(sc, 1); inputKeyMoved(sc, 0); }
static void poll(void) { inputTapsUpdate(); }
static void tick(void) { inputSamplesTaken(); }
static void frame(void) { poll(); tick(); }
static int s_was[4];   /* what the last tick saw held, of the four in g */
static int edge(int i, int now) { const int e = now && !s_was[i]; s_was[i] = now; return e; }

int main(void)
{
    /* a */
    frame();
    CHECK(!inputPadButton(&A, 0), "a. nothing pressed");
    down(&A, 0); up(&A, 0);
    frame();
    CHECK(inputPadButton(&A, 0) && !inputPadButton(&A, 1) && !inputPadButton(&B, 0), "a. a tap between two polls is pressed for the next, on its own pad alone");
    frame();
    CHECK(!inputPadButton(&A, 0), "a. and for that one only");
    down(&A, 0); up(&A, 0);
    poll(); CHECK(inputPadButton(&A, 0), "a. a frame that polls twice for one tick: the first poll");
    poll(); CHECK(inputPadButton(&A, 0), "a. and the second, which the tick takes");
    tick(); poll(); CHECK(!inputPadButton(&A, 0), "a. then it is over");
    down(&A, 0); up(&A, 0);
    for (int i = 0; i < 3; i++) poll();
    CHECK(!inputPadButton(&A, 0), "a. no tick at all (a level loads): over by the third poll");
    tick(); frame(); frame();
    down(&A, 3);
    for (int i = 0; i < 5; i++) { frame(); CHECK(inputPadButton(&A, 3), "a. held is pressed"); }
    up(&A, 3);
    frame();
    CHECK(!inputPadButton(&A, 3), "a. let go is let go at once");
    CHECK(!inputPadButton(&A, -1) && !inputPadButton(&A, 21) && !inputPadButton(NULL, 0), "a. no such button, no pad");

    /* b */
    pull(&A, 1, 3000); pull(&A, 1, 30000); pull(&A, 1, 0);
    frame(); CHECK(inputPadTrigger(&A, 1) == 32767 && inputPadTrigger(&A, 0) == 0, "b. a pull between two polls is a full one");
    frame(); CHECK(inputPadTrigger(&A, 1) == 0, "b. once");
    pull(&A, 1, 7000); pull(&A, 1, 0);
    frame(); CHECK(inputPadTrigger(&A, 1) == 0, "b. one that stops short of firing is none");
    pull(&A, 0, 9000); frame(); pull(&A, 0, 20000); frame();
    CHECK(inputPadTrigger(&A, 0) == 20000, "b. pulled by degrees, it reads what it is after the first poll");
    pull(&A, 0, 0); frame(); CHECK(inputPadTrigger(&A, 0) == 0, "b. let go");

    /* c */
    inputPanelFrame();
    down(&A, 0); up(&A, 0); key(40);
    frame();
    CHECK(inputKeyHeld(TAP_GAME, 40, 0), "c. the game has the key's tap");
    inputPanelFrame();
    CHECK(inputPanelPadButton(&A, 0) && inputPanelKey(40, 0), "c. and the panel, though the game polled first");
    inputPanelFrame();
    CHECK(!inputPanelPadButton(&A, 0) && !inputPanelKey(40, 0) && inputPanelKey(40, 1), "c. once");
    down(&A, 0); up(&A, 0); key(40);
    for (int i = 0; i < 6; i++) frame();        /* the panel is closed */
    inputPanelFrame();
    CHECK(!inputPanelPadButton(&A, 0) && !inputPanelKey(40, 0), "c. tapped long before the panel opened: nothing in it");
    CHECK(!inputPanelKey(-1, 0) && !inputPanelKey(9999, 0), "c. no such key");
    down(&A, 0); up(&A, 0); key(40);
    frame();
    down(&A, 0); up(&A, 0); key(40);
    inputPanelForget();                         /* it opens now */
    inputPanelFrame();
    CHECK(!inputPanelPadButton(&A, 0) && !inputPanelKey(40, 0), "c. nor one tapped just before it did");
    frame(); frame(); frame();

    /* d */
    down(&A, 0);
    inputPadTaps(A.id, 0)->used = 0;             /* unplugged, as the event filter has it */
    A.id = 9; memset(A.button, 0, sizeof(A.button));
    frame(); CHECK(!inputPadButton(&A, 0), "d. plugged in again, it has no press of before");
    for (int i = 0; i < 40; i++) { A.id = 100 + i; down(&A, 2); up(&A, 2); frame(); CHECK(inputPadButton(&A, 2), "d. nor does it run out of places"); inputPadTaps(A.id, 0)->used = 0; }

    /* f */
    {
        static const int v[] = { 0, 20, 60, 200, 255, 90, 30, 0, 61, 0, 58, 0 };
        u8 was = 0; int told = 0;
        for (int i = 0; i < 12; i++) told += xinputTapStep(&was, v[i], 59);
        CHECK(told == 2, "f. a long pull and a short one are two");
    }
    /* g */
    for (int polls = 1; polls <= 2; polls++) {  /* a tick takes one poll, or two */
        int n[4] = { 0 };
        A.id = 200 + polls;
        #define TICK() do { for (int i = 0; i < polls; i++) poll(); \
            n[0] += edge(0, inputPadButton(&A, 4)); \
            n[1] += edge(1, inputPadTrigger(&A, 1) > 7680); \
            n[2] += edge(2, inputKeyHeld(TAP_GAME, 50, s_keysHeld[50 / 32] >> (50 % 32) & 1)); \
            n[3] += edge(3, ((s_mouseHeld & ~s_mouseTaps.gap) | s_mouseTaps.seen) & 1); \
            tick(); } while (0)
        #define TAP() do { down(&A, 4); up(&A, 4); pull(&A, 1, 30000); pull(&A, 1, 0); key(50); inputMouseMoved(1, 1); inputMouseMoved(1, 0); } while (0)
        #define HOLD() do { down(&A, 4); pull(&A, 1, 30000); inputKeyMoved(50, 1); inputMouseMoved(1, 1); } while (0)
        #define LET() do { up(&A, 4); pull(&A, 1, 0); inputKeyMoved(50, 0); inputMouseMoved(1, 0); } while (0)
        #define ARE(c, what) do { CHECK(n[0] == c && n[1] == c && n[2] == c && n[3] == c, what); memset(n, 0, sizeof(n)); } while (0)
        for (int i = 0; i < 4; i++) TICK();
        ARE(0, "g. nothing pressed");
        TAP(); TICK(); TAP(); TICK(); TICK(); TICK(); TICK();
        ARE(2, "g. two taps in two polls are two presses");
        HOLD(); TICK(); TICK(); LET(); HOLD(); TICK(); TICK(); TICK(); LET(); TICK(); TICK();
        ARE(2, "g. let go and pressed again between two polls is a second press, held on");
        HOLD(); for (int i = 0; i < 9; i++) TICK(); LET(); TICK();
        ARE(1, "g. held is one press");
        TAP(); TICK(); inputPadTap(A.id, TAP_TRIGGER(1), 0); TICK(); TICK();
        CHECK(n[1] == 1, "g. the watcher's word of a pull SDL told of is no second one");
        for (int i = 0; i < 4; i++) TICK();
    }

    if (!bad) printf("PASS a to d, f, g. taps are kept, once\n");
    return bad;
}
"""


def tap_code():
    """input.c's own: from the readers' enum to the panel's key"""
    first = SRC.index('enum { TAP_GAME, TAP_PANEL, TAP_READERS };')
    last = function_source(SRC, 's32 inputPanelKey(s32 scancode, s32 held)')
    return SRC[first:SRC.index(last, first) + len(last)]


def direct_reads():
    """who asks SDL itself what a pad holds: (file, line), but for the functions that keep its taps"""
    keep = [function_source(SRC, s) for s in ('static s32 inputPadButton(SDL_GameController *pad, s32 button)',
            'static s32 inputPadTrigger(SDL_GameController *pad, s32 trig)', 's32 inputPanelPadButton(SDL_GameController *pad, s32 button)')]
    asks = re.compile(r'\bSDL_(?:GameControllerGetButton|JoystickGetButton)\s*\(|SDL_GameControllerGetAxis\s*\([^;]*TRIGGER')
    found = []
    for path in repo_files('port/**/*.c', 'port/**/*.cpp', 'port/**/*.mm', 'port/**/*.m', 'port/**/*.h', 'src/**/*.c'):
        rel = path.relative_to(ROOT).as_posix()
        if rel.startswith(('port/tests/', 'port/vr/imgui/', 'port/include/external/', 'port/include/SDL')):
            continue
        text = path.read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')
        for own in keep if rel == 'port/src/input.c' else ():
            text = text.replace(own, '\n' * own.count('\n'))
        text = re.sub(r'/\*.*?\*/', lambda m: '\n' * m.group().count('\n'), text, flags=re.S)
        found += [f'{rel}:{n}' for n, line in enumerate(text.splitlines(), 1) if asks.search(line.split('//')[0])]
    return found


def main():
    direct = direct_reads()
    print(('FAIL' if direct else 'PASS') + ' e. nothing asks SDL itself for a pad\'s button or trigger ' + ' '.join(direct))
    compiler = shutil.which('clang') or shutil.which('gcc') or shutil.which('cc')
    if not compiler:
        print('FAIL: needs a C compiler')
        return 1
    xinput = (ROOT / 'port/pc/pc_xinput_taps.c').read_text(encoding='utf-8')
    xinput = re.sub(r'(?m)^#include .*$', '', xinput)
    with tempfile.TemporaryDirectory(prefix='gevr-pad-taps-') as temp:
        c, exe = Path(temp) / 'taps.c', Path(temp) / ('taps.exe' if sys.platform == 'win32' else 'taps')
        c.write_text(CODE.replace('@CODE@', tap_code()).replace('@XINPUT@', xinput), encoding='utf-8')
        subprocess.run([compiler, '-std=gnu11', '-Wall', '-Wno-unused-function', '-Wno-unused-variable', str(c), '-o', str(exe)], check=True)
        code = subprocess.run([str(exe)], timeout=60).returncode
    return 1 if direct or code else 0


if __name__ == '__main__':
    sys.exit(main())
