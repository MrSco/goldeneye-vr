"""A start pad with no floor tile under it (bondview_r.c gevrTakeStartPad, gevrFloorStartPads),
compiled as written. Its stan is NULL when the setup's link names a tile the stage's collision
lacks: a ROM hack's leftover multiplayer setup on a level it rebuilt (Goldfinger 64's Facility,
TND64's Archives, Mirror Mode's Statue and Cradle). v0.6.4 read the floor's height through the
NULL in bondviewLoadSetupIntroSection and crashed (2026-12-19 sweep).

The pads with a floor are the start pads, in the setup's order (every start, respawn, bot and
spread uses only them, and the match seed's permutation agrees on every headset); a floorless
one is left out. With none left, each stands on the floor nearest it by GoldenEye's own search
for a stage without start pads (stan.c sub_GAME_7F0AFB78), so the players still start apart.
A setup whose pads all have a floor (GoldenEye's, Mario Characters') is taken as it was."""
from pathlib import Path
import shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/game/bondview_r.c').read_text(encoding='utf-8', errors='replace')
start = source.index('static PadRecord *s_gevrFloorless[GEVR_START_PADS_MAX];')
end = source.index('static void gevrAddOnlineStartPads(void)', start)

fixture = r'''
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef int32_t s32; typedef float f32;
typedef struct { f32 x, y, z; } coord3d;
typedef struct StandTile { s32 room; } StandTile;
typedef struct { coord3d pos; coord3d look; StandTile *stan; } PadRecord;
#define GEVR_START_PADS_MAX 16
#define LOG_NOTE 0
PadRecord *g_Startpad[GEVR_START_PADS_MAX];
s32 startpadcount;
static int logs;
static void sysLogPrintf(int level, const char *fmt, ...) { (void)level; (void)fmt; logs++; }
static s32 get_cur_playernum(void) { return 0; }
/* stan.c's nearest floor: a tile per call, the point moved onto it (none when told) */
static StandTile floors[GEVR_START_PADS_MAX];
static int searches, no_floor_at = -1;
static StandTile *sub_GAME_7F0AFB78(f32 *x, f32 *y, f32 *z, f32 margin) {
    (void)margin;
    if (searches == no_floor_at) { searches++; return NULL; }
    *x += 1.0f; *y = -100.0f; *z += 1.0f;
    floors[searches].room = 100 + searches;
    return &floors[searches++];
}
''' + source[start:end] + r'''
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static StandTile tile;
static PadRecord pads[8];
/* the intro's spawns, pad i floored where floored[i] is '1' */
static void intro(const char *floored) {
    startpadcount = 0; s_gevrFloorlessCount = 0; logs = 0; searches = 0;
    for (int i = 0; floored[i]; i++) {
        pads[i].pos = (coord3d){ 100.0f * i, 50.0f, -100.0f * i };
        pads[i].stan = floored[i] == '1' ? &tile : NULL;
        gevrTakeStartPad(&pads[i]);
    }
    gevrFloorStartPads();
}

int main(void) {
    /* every pad on a floor (GoldenEye's, Mario Characters'): all of them, in order, nothing searched or logged */
    intro("11111111");
    CHECK(startpadcount == 8 && !searches && !logs, "all floored: %d pads, %d searches, %d logs", startpadcount, searches, logs);
    for (int i = 0; i < 8; i++) CHECK(g_Startpad[i] == &pads[i], "pad %d is the setup's own", i);

    /* some floorless: left out, the rest in the setup's order, nothing moved */
    intro("10110100");
    CHECK(startpadcount == 4 && !searches && logs == 1, "four floored: %d pads, %d searches", startpadcount, searches);
    CHECK(g_Startpad[0] == &pads[0] && g_Startpad[1] == &pads[2] && g_Startpad[2] == &pads[3] && g_Startpad[3] == &pads[5],
          "the floored pads in order");
    for (int i = 0; i < startpadcount; i++) CHECK(g_Startpad[i]->stan != NULL, "start pad %d has a floor", i);

    /* none floored: each on the floor nearest it, apart as the setup placed them; the setup's pads untouched */
    intro("00000");
    CHECK(startpadcount == 5 && searches == 5 && logs == 1, "none floored: %d pads from %d searches", startpadcount, searches);
    for (int i = 0; i < startpadcount; i++) {
        CHECK(g_Startpad[i]->stan == &floors[i] && g_Startpad[i] != &pads[i], "pad %d: its floor, a copy", i);
        CHECK(g_Startpad[i]->pos.x == 100.0f * i + 1.0f && g_Startpad[i]->pos.y == -100.0f, "pad %d: moved onto its floor", i);
        CHECK(pads[i].stan == NULL && pads[i].pos.y == 50.0f, "the setup's pad %d as it was", i);
    }
    /* one with no floor anywhere near: left out */
    no_floor_at = 1;
    intro("000");
    CHECK(startpadcount == 2 && g_Startpad[0]->stan == &floors[0] && g_Startpad[1]->stan == &floors[2],
          "a pad the search finds no floor for: %d pads", startpadcount);
    no_floor_at = -1;

    /* more spawns than g_Startpad holds: never past it */
    startpadcount = 0; s_gevrFloorlessCount = 0;
    static PadRecord many[20];
    for (int i = 0; i < 20; i++) { many[i].stan = &tile; gevrTakeStartPad(&many[i]); }
    CHECK(startpadcount == GEVR_START_PADS_MAX, "the table's size: %d", startpadcount);

    if (failures) return 1;
    puts("PASS: a start pad with no floor tile is left out; with none floored each stands on its nearest floor; floored setups are as they were");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='gevr-start-pad-') as temp:
    c = Path(temp) / 'start_pad.c'
    exe = Path(temp) / 'start_pad.exe'
    c.write_text(fixture, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-Wall', '-Wno-unused-function', str(c), '-o', str(exe)],
                   cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)
