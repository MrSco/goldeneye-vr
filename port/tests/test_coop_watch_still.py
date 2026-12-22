"""Co-op's watch menu holds still while the mission goes on round it.

Owner, 2026-12-21: "getting shot while watch pause is up in coop shakes the whole watch pause
menu". In co-op the watch stops nobody's clock, and this player stands (MoveBond) - but a hit's
push was added after that, walking him with his bob, the watch on it; and a blast shook the
view, page and all. Solo's clock stops, so neither showed there.

bondview2.c's own code, compiled with the game round it stubbed:
  a. co-op, the watch up: a hit's push moves him nowhere and is forgotten, not kept for when
     the watch goes down; a blast nearby does not shake the view
  b. co-op, playing (the watch down): the push and the shake as ever
  c. solo with the watch up: as the game has it
  d. a hit taken with the watch up adds no push (record_damage_kills asks the same rule)
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VIEW = (ROOT / 'src/game/bondview2.c').read_text(encoding='utf-8')

HARNESS = r'''
#define GEVR 1
#include <math.h>
#include <stdio.h>
typedef float f32; typedef int s32;
#define FALSE 0
#define TRUE 1
#define CROUCH_SQUAT 2
typedef struct coord3d { union { struct { f32 x, y, z; }; f32 f[3]; }; } coord3d;
struct collision434 { coord3d pos, applied_view; };
struct player { s32 watch_animation_state, bonddead; f32 speedforwards, speedsideways, vv_sintheta, vv_costheta;
                coord3d bondshotspeed; struct collision434 field_488; };
static struct player s_p, *g_CurrentPlayer = &s_p;
static s32 g_PlayerIsInTank, s_coop;
static f32 g_GlobalTimerDelta = 1.0f, s_vi;
static coord3d ZeroCoordShake;
static s32 gevrCoopActive(void) { return s_coop; }
static s32 currentPlayerGetCrouchPos(void) { return 0; }
static void viShake(f32 v) { s_vi = v; }
static void explosionScreenShake(coord3d *p, coord3d *m, coord3d *out) { (void)p; (void)m; out->x = 30; viShake(9); }
@RULE@
static void push(void) { s32 i;
@PUSH@
}
static coord3d view(void) { coord3d shake; struct collision434 *collision = &s_p.field_488;
@SHAKE@
    return shake; }
static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static void hit(s32 coop, s32 watch)
{
    s_p = (struct player){ 0 }; s_p.vv_costheta = 1; s_p.bondshotspeed.z = 2; s_coop = coop; s_p.watch_animation_state = watch; s_vi = 0;
    push();
}
int main(void)
{
    coord3d s;
    hit(1, 5); s = view();
    check("a. co-op, the watch up: a push moves him nowhere, and is gone",
          s_p.speedforwards == 0 && s_p.speedsideways == 0 && s_p.bondshotspeed.z == 0);
    check("a. ...and a blast does not shake the view", s.x == 0 && s_vi == 0);
    hit(1, 0); s = view();
    check("b. co-op, playing: the push and the shake", s_p.speedforwards > 1.9f && s_p.bondshotspeed.z > 1.8f && s.x == 30 && s_vi == 9);
    hit(0, 5); s = view();
    check("c. solo: as the game has it", s_p.speedforwards > 1.9f && s.x == 30);
    return bad != 0;
}
'''


def between(start, end):
    a = VIEW.index(start)
    return VIEW[a:VIEW.index(end, a)]


def main():
    rule = 'static s32 gevrWatchHoldsStill(void)'
    if rule not in VIEW:
        print('FAIL co-op\'s watch has no rule that holds it still (gevrWatchHoldsStill)')
        return 1
    code = (HARNESS.replace('@RULE@', between(rule, '\n}\n') + '\n}\n')
            .replace('@PUSH@', between('    if (g_PlayerIsInTank == 0)\n    {\n        // This `if` block is Perfect Dark bwalkApplyCrouchSpeed',
                                       '    /**\n     * This section updates the tank turret'))
            .replace('@SHAKE@', between('        shake = ZeroCoordShake;\n\n        if (!g_CurrentPlayer->bonddead)',
                                        '        cam_pos.x = collision->pos.x;')))
    with tempfile.TemporaryDirectory(prefix='gevr-watch-still-') as t:
        src, exe = Path(t) / 'still.c', Path(t) / ('still.exe' if sys.platform == 'win32' else 'still')
        src.write_text(code, encoding='utf-8')
        subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', str(src), '-o', str(exe), '-lm'], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
    print(run.stdout, end='')
    hit = re.search(r'if \(g_CurrentPlayer->damageshowtime < ZERO_7F08991C(.*?)bondshotspeed\.x = ', VIEW, re.S)
    asks = hit is not None and '&& !gevrWatchHoldsStill()' in hit.group(1)
    print(('PASS' if asks else 'FAIL') + ' d. a hit with the watch up adds no push')
    return 1 if run.returncode or not asks else 0


if __name__ == '__main__':
    sys.exit(main())
