"""The headset's Diorama in a game with other players shows Bond and hides the first-person gun.

Owner, 0.6.6 headset test of online co-op in the Diorama: "my model is invisible in diorama
mode, and my VR hands are still like holding the gun and off somewhere, like only in one eye".
The Diorama's Bond and the hiding of the first-person gun and arms both came from third
person (gevr_thirdperson.c), which is solo only: online, playerTick skipped the player's own
body and the first-person gun drew over the table. Now an online Diorama draws the multiplayer
body the player already has (gevrTpDioramaMpBody) and hides the gun, as the solo one does.

Checked natively, the module's own functions with the game around them stubbed:
  a. online co-op (or Horde) in the Diorama: the own body draws, the gun hides;
  b. paused, dead or in the tank: the eye's view, as in solo (gun shown, body not);
  c. a spectator, or no multiplayer body: nothing of this;
  d. online without the Diorama, or a flat screen: as before (no own body, the gun);
  e. solo's built third-person body still draws and hides the gun.
And the online pluck (owner, 2026-12-21: a copy in the hand, the figure left in the game), whose
three gates sat in three files: the off hand's grip reaches it online (input.c), the room tick
sends an online game to the copy pluck before the solo one's gate (chr.c), and the copy is drawn
in the room pass (lv.c). Its behaviour is test_mixed_reality's.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "src/game/gevr_thirdperson.c").read_text(encoding="utf-8")

NAMES = ["static s32 gevrTpSolo(void)", "static s32 gevrTpWanted(void)", "static s32 gevrTpOnEye(void)",
         "s32 gevrTpOwnsBody(s32 playernum)", "static s32 gevrTpDioramaMpBody(void)",
         "s32 gevrTpDrawsOwnBody(s32 playernum)", "s32 gevrTpHidesGun(void)"]

HARNESS = r"""
#include <stdio.h>
typedef int s32;
typedef float f32;
typedef int bool;
#define TRUE 1
#define FALSE 0
#define CAMERAMODE_FP 4
#define CAMERAMODE_FP_NOINPUT 5
#define TP_BODY_HIDE 38.0f
typedef struct Model { int x; } Model;
typedef struct ChrRecord { int x; } ChrRecord;
typedef struct PropRecord { ChrRecord *chr; } PropRecord;
struct player { PropRecord *prop; Model *bodyModel; s32 cameramode, insightaimmode, pause_state, bonddead; };
static struct player s_p, *g_playerPointers[4] = { &s_p };
static struct player *g_CurrentPlayer = &s_p;
static s32 g_CameraMode = CAMERAMODE_FP, g_PlayerIsInTank, g_gevrStereo = 1;
static int VrThirdPerson, s_net, s_players = 1, s_dio, s_spec;
static bool netIsActive(void) { return s_net; }
static s32 getPlayerCount(void) { return s_players; }
static s32 s_cur, s_local;
static s32 get_cur_playernum(void) { return s_cur; }
static int netGetLocalSlot(void) { return s_local; }
static int vr_mr_active(void) { return s_dio; }
static int vr_mr_diorama_active(void) { return s_dio; }
static int s_flatDio;   /* a flat screen's player's */
static int vr_mr_diorama_playing(void) { return s_dio && (g_gevrStereo || s_flatDio); }
static int vr_mr_wants_third_person(void) { return s_dio; }
static int gevrSpectating(void) { return s_spec; }
static Model *s_body;
static s32 s_camValid;
static f32 s_camDist;
%s
static Model mpBody, tpBody;
static ChrRecord chr;
static PropRecord prop;
static int failed;
static void check(const char *label, int body, int gun)
{
    const int gotBody = gevrTpDrawsOwnBody(s_cur) != 0, gotGun = gevrTpHidesGun() != 0;
    const int ok = gotBody == body && gotGun == gun;
    printf("%%s %%s (own body %%d, gun hidden %%d)\n", ok ? "PASS" : "FAIL", label, gotBody, gotGun);
    failed += !ok;
}
static void online(void)
{
    s_p.prop = &prop; prop.chr = &chr; s_p.bodyModel = &mpBody;
    s_p.pause_state = s_p.bonddead = s_p.cameramode = 0; g_PlayerIsInTank = 0;
    g_CameraMode = CAMERAMODE_FP; g_gevrStereo = 1;
    s_net = 1; s_players = 2; s_dio = 1; s_spec = 0; s_body = NULL; s_camValid = 0; s_camDist = 0;
}
int main(void)
{
    online(); check("a. online co-op in the Diorama: Bond on the table, no first-person gun", 1, 1);
    /* co-op as the guest (slot 1): the host's pass runs on this headset too */
    online(); s_local = 1; s_cur = 1; check("a. a guest's own pass: the same", 1, 1);
    s_cur = 0; check("a. the host's pass on a guest's headset: no second body, its gun not ours", 0, 0);
    s_local = s_cur = 0;
    online(); s_players = 1; check("a. online Horde alone in the Diorama: the same", 1, 1);
    online(); s_p.pause_state = 1; check("b. paused: the eye's view", 0, 0);
    online(); s_p.bonddead = 1; check("b. dead: the eye's view", 0, 0);
    online(); g_PlayerIsInTank = 1; check("b. in the tank: the eye's view", 0, 0);
    online(); s_spec = 1; check("c. a spectator: no body of its own", 0, 0);
    online(); s_p.bodyModel = NULL; check("c. no multiplayer body: nothing to draw", 0, 0);
    online(); s_dio = 0; check("d. online in Stereo VR: no own body, the gun", 0, 0);
    online(); g_gevrStereo = 0; check("d. online on a flat screen: no own body, the gun", 0, 0);
    online(); s_net = 0; s_players = 1; s_p.bodyModel = &tpBody; s_body = &tpBody; s_camValid = 1; s_camDist = 1000;
    check("e. solo's built body in the Diorama still draws", 1, 1);
    return failed != 0;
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


def pluck_gates():
    """f. the online pluck's gates, in the source"""
    ok = True
    inp = (ROOT / "port/src/input.c").read_text(encoding="utf-8")
    grip = [l for l in inp.splitlines() if "g_gevrMrRawGrips[0] =" in l]
    good = len(grip) == 1 and "netIsActive" not in grip[0]
    print(("PASS" if good else "FAIL") + " f. the off hand's grip reaches the pluck online (input.c)")
    ok &= good
    chr_c = (ROOT / "src/game/chr.c").read_text(encoding="utf-8")
    tick = function(chr_c, "void gevrMrRoomTick(void)")
    # one flow solo, online and spectating (owner, 2026-12-21: "no duplication of code for the
    # same shit everywhere"): online is a mode of it, not a second tick; the house (online too,
    # gevr_house_level.c) gates both, but not a spectator's pointing
    # (a "Your House" round has none: code review 2026-12-21, the trigger followed no one there)
    good = ("gevrMrCopyTick" not in chr_c and "vr_mr_pluck_input(" in tick and tick.count("vr_mr_pluck_input(") == 1
            and "gevrHouseFigureBodies();" in tick and "gevrMrFigurePanels();" in tick
            and "(!spectating && ((g_CurrentPlayer->bonddead && !online) || !gevrHouseLevelFigures()))" in tick)
    print(("PASS" if good else "FAIL") + " f. one Diorama tick for solo, online and spectating (chr.c)")
    ok &= good
    lv = (ROOT / "src/game/lv.c").read_text(encoding="utf-8")
    good = "DL = gevrMrCopyHeldRender(DL);" in lv
    print(("PASS" if good else "FAIL") + " f. the copy is drawn in the room pass (lv.c)")
    ok &= good
    # g. only a player the table draws can be plucked (owner, 2026-12-21, co-op: "an invisible
    # Bond character that if I pluck up, it shows the bond character model"): every reason
    # bondview2.c leaves another player's body undrawn also keeps him off the pluck's list
    view = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
    copyprop = function(chr_c, "PropRecord *gevrMrCopyProp(s32 id, s32 *player)\n")
    hides = ["netPlayerIsSpectator(", "gevrSlotOut(", "netSpectatorHides(", "gevrCoopCinemaHides("]
    drawn = [h for h in hides if h + "index)" in view]
    missing = [h for h in hides if h + "p)" not in copyprop]
    good = len(drawn) == len(hides) and not missing and "!netSlotOccupied(p)" in copyprop
    print(("PASS" if good else "FAIL") + " g. no undrawn player is pluckable: an empty seat, a spectator, one out of"
          " the round or the shot (chr.c%s)" % (", missing " + " ".join(missing) if missing else ""))
    ok &= good
    # h. no player's body is a guard (owner, 2026-12-21: "the invisible bond in the beginning
    # has guard on his health bar"): the players' bodies are chrs from the guards' own slots, so
    # the guard list, compiled here, passes a guard and turns down every seat's body
    good = guard_list_check(function(chr_c, "static ChrRecord *gevrMrPluckableGuard(s32 i)"))
    print(("PASS" if good else "FAIL") + " h. the guard list takes guards only, never a player's body (an empty"
          " seat's, the partner's or our own)")
    return ok & good


GUARD_HARNESS = r'''
#include <stdio.h>
#include <stddef.h>
typedef int s32;
#define MAX_PLAYER_COUNT 4
#define ACT_DIE 4
#define ACT_DEAD 5
#define CHRFLAG_HIDDEN 0x400
#define CHRHIDDEN_REMOVE 0x20
typedef struct PropRecord { int x; } PropRecord;
typedef struct ChrRecord { void *model; PropRecord *prop; int actiontype; int chrflags; int hidden; } ChrRecord;
struct player { PropRecord *prop; };
static ChrRecord slots[6];
static PropRecord props[6];
static struct player players[4];
static ChrRecord *g_ChrSlots = slots;
static s32 g_NumChrSlots = 6;
static struct player *g_playerPointers[MAX_PLAYER_COUNT];
static struct player *g_CurrentPlayer;
static s32 getPlayerCount(void) { return 2; }
%s
int main(void)
{
    static int model;
    int i, bad = 0;
    for (i = 0; i < 6; i++) { slots[i].model = &model; slots[i].prop = &props[i]; }
    /* slots 0, 1 and 3 are seats' bodies: our own, the partner's, an empty seat's past the count */
    for (i = 0; i < 4; i++) g_playerPointers[i] = &players[i];
    players[0].prop = &props[0]; players[1].prop = &props[1]; players[3].prop = &props[3];
    players[2].prop = NULL;
    g_CurrentPlayer = &players[1];
    for (i = 0; i < 6; i++)
    {
        const int guard = i == 2 || i == 4 || i == 5;
        if ((gevrMrPluckableGuard(i) != NULL) != guard) { printf("slot %%d wrong\n", i); bad = 1; }
    }
    return bad;
}
'''


def guard_list_check(func):
    tmp = Path(tempfile.mkdtemp(prefix="gevr-dio-guards-"))
    try:
        src = tmp / "guards.c"
        exe = tmp / ("guards.exe" if sys.platform == "win32" else "guards")
        src.write_text(GUARD_HARNESS % func, encoding="utf-8")
        built = subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", "-Wno-unused-function",
                                str(src), "-o", str(exe)], capture_output=True, text=True)
        if built.returncode != 0:
            print(built.stderr)
            return False
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        return run.returncode == 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    if not pluck_gates():
        print("FAILED")
        return 1
    missing = [n for n in NAMES if n not in SOURCE]
    if missing:
        print("FAIL a. the online Diorama's body rule is there: missing " + ", ".join(missing))
        return 1
    body = "\n".join(function(SOURCE, n).replace("s32 gevrTp", "static s32 gevrTp", 1)
                     if not n.startswith("static") else function(SOURCE, n) for n in NAMES)
    tmp = Path(tempfile.mkdtemp(prefix="gevr-dio-body-"))
    try:
        src = tmp / "dio_body.c"
        exe = tmp / ("dio_body.exe" if sys.platform == "win32" else "dio_body")
        src.write_text(HARNESS % body, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", "-Wno-unused-function",
                        str(src), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        if run.returncode != 0:
            print("FAILED")
            return 1
        print("all checks passed")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
