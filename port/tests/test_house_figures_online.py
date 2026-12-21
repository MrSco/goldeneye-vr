#!/usr/bin/env python3
"""The Diorama's figures' house online (owner, 2026-12-21: "turn the house on online since its
just for the player in diorama's view anyway").

a. gevr_house_level.c houseFiguresWanted, compiled here with its inputs stubbed, wants the
   figures' house: online in a headset in every mode (co-op, Horde, a spectator, and a PvP
   player, who can come to watch mid-round: out of the round in S&D or YOLT); not online on a
   flat screen, never split screen; solo as before (the
   Diorama chosen or reachable, the PC rig's GEVR_HOUSE_FIGURES).
b. gevr_house_setup.c gevrHouseSetupLevel gives the house no pads or furniture online, before it
   adds any (the setup's pads and the props stay every other machine's).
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
    gate = body.find("if (netIsActive() && gevrHouseLevelFigures())")
    good = gate >= 0 and gate < body.find("houseAlloc(") and gate < body.find("houseSetupFurniture(") \
        and "return;" in body[gate:gate + 200]
    print(("PASS" if good else "FAIL") + " b. online the figures' house has no pads or furniture (gevr_house_setup.c)")
    return good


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
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    ok &= setup_check()
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
