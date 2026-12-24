#!/usr/bin/env python3
"""A solo figure set down gently on furniture stands there (owner, 2026-12-21: "if placed on other
hand or surface gently, they stand up and play animations like normal").

gevr_house_figures.c figureLand, compiled here with its inputs stubbed:
a. put down on the room's floor, he lands: his chr warped onto the floor's tile there, on the AI.
b. put down on furniture (a desk 75 cm up: no tiles, the floor's under it), he waits where he
   was put, as on a palm: never dropped to the floor under it, never sent back to the table.
c. off the scanned floor: back to the table, as before.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef float f32;
typedef int s32;
typedef struct { f32 x, y, z; } coord3d;
typedef struct StandTile { int room; } StandTile;
typedef struct ChrRecord { int unused; } ChrRecord;
typedef struct GevrMrRoomActor { s32 entityId; f32 pos[3]; f32 yaw; } GevrMrRoomActor;
typedef struct GevrHouseStanPlace { int firstRoom; } GevrHouseStanPlace;
typedef struct Figure { s32 entity; coord3d home; StandTile *homeStan; f32 homeYaw; f32 deadFor; s32 landed; } Figure;
#define LOG_NOTE 0
static Figure s_fig[4];
static GevrHouseStanPlace s_place;
static StandTile s_tile = { 7 };
static int s_haveTile = 1, s_houseRoom = 1, s_warped, s_released, s_homed;
static f32 s_tileY;
static void figureToWorld(const f32 p[3], f32 yaw, f32 w[3], f32 *wy) { w[0] = p[0] * 600; w[1] = p[1] * 600; w[2] = p[2] * 600; *wy = yaw; }
static StandTile *stanFindTileBelowPos(coord3d *p, void *x, f32 *y) { (void) p; (void) x; *y = s_tileY; return s_haveTile ? &s_tile : NULL; }
static int gevrHouseLevelIsRoom(int room) { return s_houseRoom && room == 7; }
static f32 gevrHousePlaceCm(const GevrHouseStanPlace *pl) { (void) pl; return 600.0f; }
static const GevrHouseStanPlace *gevrHouseLevelPlace(void) { return &s_place; }
static void sysLogPrintf(int l, const char *f, ...) { (void) l; (void) f; }
static const char *figureName(s32 e) { (void) e; return "guard"; }
static void vr_mr_room_release(s32 s) { (void) s; s_released++; }
static void figureHome(s32 s) { (void) s; s_homed++; }
static void figureWhere(s32 e, const ChrRecord *c, coord3d *h, StandTile **st, f32 *y) { (void) e; (void) c; (void) h; (void) st; (void) y; }
static s32 figureWarp(s32 e, ChrRecord *c, const coord3d *to, StandTile *st, f32 y) { (void) e; (void) c; (void) to; (void) st; (void) y; s_warped++; return 1; }
static void gevrHouseFiguresUse(void) {}
static void vr_mr_room_set_real_pose(s32 s, const f32 p[3], f32 y, s32 d) { (void) s; (void) p; (void) y; (void) d; }
static void gevrHouseFromWorld(const GevrHouseStanPlace *pl, const f32 w[3], f32 h[3]) { (void) pl; memcpy(h, w, 12); }

%s

static int fails;
static void check(int ok, const char *what) { printf("%%s %%s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
static void reset(void) { memset(s_fig, 0, sizeof(s_fig)); s_warped = s_released = s_homed = 0; s_haveTile = s_houseRoom = 1; }
int main(void) {
    ChrRecord chr;
    GevrMrRoomActor a = { 7, { 0.5f, 0.0f, -0.8f }, 0.0f };
    reset(); s_tileY = 0.0f;
    figureLand(0, &a, &chr);
    check(s_warped == 1 && s_fig[0].landed && !s_released, "a. on the room's floor: he lands there, on the AI");
    reset(); a.pos[1] = 0.75f;
    figureLand(0, &a, &chr);
    check(!s_warped && !s_fig[0].landed && !s_released && !s_homed, "b. on a desk 75 cm up: he stands where he was put");
    reset(); a.pos[1] = 0.02f;
    figureLand(0, &a, &chr);
    check(s_warped == 1 && s_fig[0].landed, "a. 2 cm over the floor (a rug, the scan's noise): the floor");
    reset(); a.pos[1] = 0.0f; s_haveTile = 0;
    figureLand(0, &a, &chr);
    check(!s_warped && s_released == 1, "c. off the scanned floor: back to the table");
    return fails ? 1 : 0;
}
"""


def block():
    src = (ROOT / "src/game/gevr_house_figures.c").read_text(encoding="utf-8")
    start = src.index("#define FIGURE_ON_FURNITURE_M")
    opening = src.index("{", src.index("static void figureLand("))
    depth, end = 1, opening + 1
    while depth:
        depth += (src[end] == "{") - (src[end] == "}")
        end += 1
    return src[start:end]


def main():
    tmp = Path(tempfile.mkdtemp(prefix="gevr-figure-furniture-"))
    try:
        src = tmp / "figure_furniture.c"
        exe = tmp / ("figure_furniture.exe" if sys.platform == "win32" else "figure_furniture")
        src.write_text(HARNESS % block(), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", "-Wno-unused-function",
                        str(src), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        ok = run.returncode == 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
