#!/usr/bin/env python3
"""The Diorama's figures' house online (owner, 2026-12-21: "turn the house on online since its
just for the player in diorama's view anyway").

a. gevr_house_level.c houseFiguresWanted, compiled here with its inputs stubbed, wants the
   figures' house: online in a headset in every mode (co-op, Horde, a spectator, and a PvP
   player, who can come to watch mid-round: out of the round in S&D or YOLT); not online on a
   flat screen, never split screen; solo as before (the
   Diorama chosen or reachable, the PC rig's GEVR_HOUSE_FIGURES).
b. gevr_house_setup.c gevrHouseSetupLevel makes the house's pads and furniture online too (owner,
   2026-12-22), but in a setup of its own: the level's pads and props stay every other machine's
   (test_figure_copies_online_play.py plays it).
c. bg.c gevrDioramaRoomShown and bgGetStageBoundsXZ, compiled here: the figures' house in use (a
   figure plucked) leaves the table the level's, its rooms and its bounds; only a Your House
   round's house drawn alone takes them.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int s_net, s_pve, s_watch, s_vr, s_views = 1, s_players = 1, s_chosen, s_reach;
static const char *s_env;
int netIsActive(void) { return s_net; }
int netHordeActive(void) { return 0; }   /* the old rule read it */
int gevrNetConfigPve(void) { return s_pve; }
int gevrLocalWatches(void) { return s_watch; }
int gevrVrReady(void) { return s_vr; }
int gevrLocalViewCount(void) { return s_views; }
int getPlayerCount(void) { return s_players; }
int vr_mr_diorama_chosen(void) { return s_chosen; }
int vr_mr_diorama_reachable(void) { return s_reach; }
#define getenv(name) (strcmp(name, "GEVR_HOUSE_FIGURES") == 0 ? s_env : NULL)
%s
static int fails;
static void check(int ok, const char *what) { printf("%%s a. %%s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
static void reset(void) { s_net = s_pve = s_watch = s_vr = s_chosen = s_reach = 0; s_views = s_players = 1; s_env = NULL; }
int main(void) {
    reset(); s_net = 1; s_pve = 1; s_vr = 1; s_players = 2;
    check(houseFiguresWanted(), "online co-op or Horde in a headset: the figures' house");
    s_vr = 0;
    check(!houseFiguresWanted(), "...not on a flat screen (no Diorama to pluck from)");
    reset(); s_net = 1; s_watch = 1; s_vr = 1; s_players = 4;
    check(houseFiguresWanted(), "a spectator in a headset, any mode: the figures' house");
    reset(); s_net = 1; s_vr = 1; s_players = 4;
    check(houseFiguresWanted(), "a player in online PvP in a headset: the figures' house too (out of the round mid-round, they watch)");
    s_vr = 0;
    check(!houseFiguresWanted(), "...not on a flat screen");
    reset(); s_net = 1; s_pve = 1; s_vr = 1; s_views = 2; s_players = 2;
    check(!houseFiguresWanted(), "online with split screen: none");
    reset(); s_views = 2; s_players = 2; s_chosen = 1;
    check(!houseFiguresWanted(), "local split screen: none");
    reset(); s_chosen = 1;
    check(houseFiguresWanted(), "solo, the Diorama chosen: the figures' house, as before");
    reset(); s_reach = 1;
    check(houseFiguresWanted(), "solo, the Diorama reachable mid-mission: as before");
    reset(); s_env = "1";
    check(houseFiguresWanted(), "the PC rig's GEVR_HOUSE_FIGURES: as before");
    reset();
    check(!houseFiguresWanted(), "solo with no Diorama to reach: none");
    return fails ? 1 : 0;
}
"""


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def setup_check():
    """b. no pads or furniture online, before any are added"""
    src = (ROOT / "src/game/gevr_house_setup.c").read_text(encoding="utf-8")
    body = function(src, "void gevrHouseSetupLevel(void)")
    own = body.find("s_own = netIsActive() && gevrHouseLevelFigures();")
    made = body.find("houseSetupFurniture(pl);")
    back = body.find("g_CurrentSetup = s_levelSetup;")
    good = 0 <= own < body.find("s_levelSetup = g_CurrentSetup;") < body.find("houseAlloc(") < made < back
    print(("PASS" if good else "FAIL") + " b. online the figures' house keeps its pads and furniture out of the level's setup"
          " (gevr_house_setup.c)")
    return good


TABLE = r"""
#include <math.h>
#include <stdio.h>
typedef int s32;
typedef float f32;
typedef struct { struct { f32 x, y, z; } minbounds, maxbounds; } s_room_info;
static int s_used, s_figures, s_inLevel, s_houseBounds;
int gevrHouseLevelUsed(void) { return s_used; }
int gevrHouseLevelFigures(void) { return s_figures; }
int gevrHouseLevelInLevel(void) { return s_inLevel; }
int gevrHouseLevelIsRoom(int room) { return room >= 10; }
s32 gevrHouseStageBoundsXZ(f32 *a, f32 *b, f32 *c, f32 *d) { s_houseBounds++; *a = *c = 5000; *b = *d = 5100; return 1; }
static s32 g_MaxNumRooms = 3;
static f32 room_data_float2 = 1.0f;
static s_room_info g_BgRoomInfo[3] = { { { 0, 0, 0 }, { 0, 0, 0 } }, { { -1000, 0, -1000 }, { 0, 0, 0 } }, { { 0, 0, 0 }, { 1000, 0, 1000 } } };
%s
static int fails;
static void check(int ok, const char *what) { printf("%%s c. %%s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
int main(void) {
    f32 x0, x1, z0, z1;
    s_used = 1; s_figures = 1;
    check(gevrDioramaRoomShown(1) && gevrDioramaRoomShown(2), "a figure in the figures' house: the level's rooms still load on the table");
    check(bgGetStageBoundsXZ(&x0, &x1, &z0, &z1) && !s_houseBounds && x0 == -1000 && x1 == 1000,
          "...and the stage's bounds are the level's (a spectator's arena framing)");
    s_figures = 0;
    check(!gevrDioramaRoomShown(1) && gevrDioramaRoomShown(10), "a Your House round's house beside the level: its rooms alone");
    check(bgGetStageBoundsXZ(&x0, &x1, &z0, &z1) && s_houseBounds == 1 && x0 == 5000, "...its bounds the stage's");
    s_inLevel = 1;
    check(gevrDioramaRoomShown(1), "...standing in the level: the level round it too");
    return fails ? 1 : 0;
}
"""


def table_check(tmp):
    """c. the figures' house never takes the table from the level"""
    bg = (ROOT / "src/game/bg.c").read_text(encoding="utf-8")
    start = bg.index("extern int gevrHouseLevelUsed(void);")
    bounds = function(bg, "int bgGetStageBoundsXZ(")
    region = bg[start:bg.index(bounds) + len(bounds)]
    src = tmp / "table.c"
    exe = tmp / ("table.exe" if sys.platform == "win32" else "table")
    src.write_text(TABLE % region, encoding="utf-8")
    subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", str(src), "-o", str(exe), "-lm"], check=True)
    run = subprocess.run([str(exe)], capture_output=True, text=True)
    print(run.stdout, end="")
    return run.returncode == 0


def main():
    level = (ROOT / "port/src/gevr_house_level.c").read_text(encoding="utf-8")
    wanted = function(level, "static int houseFiguresWanted(void)")
    tmp = Path(tempfile.mkdtemp(prefix="gevr-house-online-"))
    try:
        src = tmp / "house_online.c"
        exe = tmp / ("house_online.exe" if sys.platform == "win32" else "house_online")
        src.write_text(HARNESS % wanted, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", str(src), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        ok = run.returncode == 0
        ok &= table_check(tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    ok &= setup_check()
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
