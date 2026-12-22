"""Playing in the Diorama on a flat screen, and what a mission in any Diorama counts for.

Owner, 2026-12-22: the flat Diorama "played as a twin-stick shooter... you'd use the mouse to aim
around and point the crosshair, and then you just have to hold down a key like shift... to move...
the map around or resize with control"; and "we have to disqualify achievements and unlocks when
using diorama modes" (the mission still counts: his pick). Natively:
  a. gevr_flat_diorama.h: the mouse moves the crosshair a pixel a count and keeps it on the picture;
     a point under it on the floor plane comes back to it; over the horizon there is none; a guard
     is taken by his own size on the picture, never less than a small reach;
  b. gevr_diorama.c: more than 3 s of play in the Diorama marks the mission, said once; passing
     through it, a stopped clock and a spectator do not; the title (the debrief's) keeps the mark,
     the next level clears it;
and in the sources: the save of a marked mission has no time and no cheat (file.c), its ghost is
unranked (gevr_ghost.h), and every Diorama is drawn with no fog (bgfog.c, bondview2.c).
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]

AIM = r"""
#include <stdio.h>
#include "gevr_flat_diorama.h"
static int bad;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL a. %s\n", what); bad = 1; } } while (0)
int main(void)
{
    /* over the table, 58 degrees down, 60 degrees high at 16:9, a level's floor at 100 */
    const float tilt = 58.0f * 3.14159265f / 180.0f, d = 1200.0f;
    const float at[3] = { 500.0f, 100.0f + d * sinf(tilt), -300.0f - d * cosf(tilt) };
    const float look[3] = { 0.0f, -sinf(tilt), cosf(tilt) }, up[3] = { 0.0f, 1.0f, 0.0f };
    const float p11 = 1.0f / tanf(30.0f * 3.14159265f / 180.0f), p00 = p11 * 9.0f / 16.0f;
    const float px = 1.0f / 1080.0f * 2.0f;
    float cur[2] = { 0.0f, 0.0f }, step[2] = { 0.1f, 0.0f }, hit[3], back[2];
    GevrDioCam c;
    int i;

    CHECK(gevrDioCamSet(&c, at, look, up, p00, p11), "a camera");
    gevrDioCursorMove(cur, step, 16.0f / 9.0f);
    CHECK(fabsf(cur[0] * 16.0f / 9.0f - px) < px * 0.05f && cur[1] == 0.0f, "a count of the mouse is a pixel");
    step[0] = 900.0f; step[1] = 900.0f;
    gevrDioCursorMove(cur, step, 16.0f / 9.0f);
    CHECK(cur[0] <= 0.99f && cur[1] >= -0.99f && cur[1] < 0.0f, "the crosshair stays on the picture, the mouse down is down");
    for (i = 0; i < 9; i++) {
        cur[0] = -0.8f + 0.8f * (i % 3);
        cur[1] = -0.8f + 0.7f * (i / 3);
        CHECK(gevrDioToPlane(&c, cur, 100.0f, hit) && fabsf(hit[1] - 100.0f) < 0.1f, "the floor under the crosshair");
        CHECK(gevrDioToScreen(&c, hit, back) > 0.0f && fabsf(back[0] - cur[0]) < 1e-3f && fabsf(back[1] - cur[1]) < 1e-3f,
              "that spot is under the crosshair");
    }
    cur[0] = 0.5f; cur[1] = 0.0f;
    gevrDioToPlane(&c, cur, 100.0f, hit);
    /* GoldenEye's right, facing +z, is -x */
    CHECK(hit[0] < 500.0f, "the picture's right is GoldenEye's right");
    {
        const float flatlook[3] = { 0.0f, 0.0f, 1.0f };
        GevrDioCam f;
        gevrDioCamSet(&f, at, flatlook, up, p00, p11);
        cur[0] = 0.0f; cur[1] = 0.2f;
        CHECK(!gevrDioToPlane(&f, cur, 100.0f, hit), "nothing over the horizon");
        hit[0] = at[0]; hit[1] = at[1]; hit[2] = at[2] - 100.0f;
        CHECK(gevrDioToScreen(&f, hit, back) == 0.0f && gevrDioPick(&f, cur, hit) < 0.0f, "nothing behind the camera");
    }
    {
        const float guard[3] = { 700.0f, 195.0f, -200.0f };
        CHECK(gevrDioToScreen(&c, guard, cur) > 0.0f && gevrDioPick(&c, cur, guard) < 0.001f, "a guard under the crosshair");
        cur[0] += 0.03f;
        CHECK(gevrDioPick(&c, cur, guard) > 0.0f, "...and beside it, within his body");
        cur[0] += 0.3f;
        CHECK(gevrDioPick(&c, cur, guard) < 0.0f, "...not far off him");
    }
    if (!bad) printf("PASS a. the crosshair, the floor and the guard under it\n");
    return bad;
}
"""

GATE = r"""
#include <stdio.h>
#include <string.h>
typedef int s32; typedef float f32;
#define TRUE 1
#define FALSE 0
#define LEVELID_TITLE 90
#define LOG_NOTE 0
static int s_playing, s_spec, s_told, s_solo = 1;
static int vr_mr_diorama_playing(void) { return s_playing; }
static int gevrSpectating(void) { return s_spec; }
static f32 g_GlobalTimerDelta = 1.0f;
static s32 g_ClockTimer = 1;
static s32 gevrSoloRules(void) { return s_solo; }
static void gevrNotifyModeChange(const char *l) { (void)l; s_told++; }
#define sysLogPrintf(...) ((void)0)
%s
static int bad;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL b. %%s\n", what); bad = 1; } } while (0)
static void play(float s) { int i; for (i = 0; i < (int)(s * 60.0f + 0.5f); i++) gevrDioramaWatch(); }
int main(void)
{
    gevrDioramaStageReset(33);
    play(10.0f);
    CHECK(!gevrDioramaUsed(), "a mission outside it");
    s_playing = 1;
    play(1.5f);
    CHECK(!gevrDioramaUsed() && !s_told, "passed through (the headset's stick hold)");
    g_ClockTimer = 0; play(10.0f); g_ClockTimer = 1;
    CHECK(!gevrDioramaUsed(), "a stopped clock");
    s_spec = 1; play(10.0f); s_spec = 0;
    CHECK(!gevrDioramaUsed(), "watching");
    play(2.0f);
    CHECK(gevrDioramaUsed() && s_told == 1, "played in: marked and said");
    s_playing = 0; play(60.0f);
    CHECK(gevrDioramaUsed() && s_told == 1, "marked for the mission, said once");
    gevrDioramaStageReset(LEVELID_TITLE);
    CHECK(gevrDioramaUsed(), "the debrief's title keeps it");
    gevrDioramaStageReset(34);
    CHECK(!gevrDioramaUsed(), "the next mission starts clean");
    if (!bad) printf("PASS b. a mission played in the Diorama is marked\n");
    return bad;
}
"""


def run(name, code, folder):
    src, exe = folder / f'{name}.c', folder / (f'{name}.exe' if sys.platform == 'win32' else name)
    src.write_text(code, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-Wall', '-I', str(ROOT / 'port/include'),
                    str(src), '-o', str(exe), '-lm'], check=True)
    return subprocess.run([str(exe)]).returncode == 0


def source(name):
    return (ROOT / name).read_text(encoding='utf-8', errors='replace')


def main():
    gate = source('src/game/gevr_diorama.c')
    gate = gate[gate.index('#define DIORAMA_COUNTS_S'):]
    gate = '\n'.join(line for line in gate.splitlines() if not line.startswith('extern'))
    with tempfile.TemporaryDirectory(prefix='gevr-flat-diorama-') as t:
        ok = [run('aim', AIM, Path(t)), run('gate', GATE % gate, Path(t))]
    save, ghost, fog, view = (source(n) for n in ('src/game/file.c', 'port/include/gevr_ghost.h', 'src/game/bgfog.c', 'src/game/bondview2.c'))
    for what, good in (
            ('the save: completed, no time', 'diorama ? 99999999 : getMissiontimer() / 0x3c' in save),
            ('...and no cheat for its time', 'if (!diorama && (getMissiontimer() / GAME_TICKRATE) <= var1)' in save),
            ('the ghost boards do not rank it', '| GEVR_GHF_DIORAMA)' in ghost and 'if (gevrDioramaUsed()) f |= GEVR_GHF_DIORAMA;' in source('src/game/gevr_ghost.c')),
            ('achievements: it spoils the mission', '|| gevrDioramaUsed())' in source('src/game/gevr_achievements_game.c')),
            ('no fog on what stands in any Diorama', 'if (vr_mr_diorama_active()) return 2;' in fog),
            ('...nor on its rooms', 'gfx_set_fog_suppressed(vr_mr_diorama_active()' in view)):
        print(('PASS ' if good else 'FAIL ') + what)
        ok.append(good)
    return int(not all(ok))


if __name__ == '__main__':
    sys.exit(main())
