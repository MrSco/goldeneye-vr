"""The Diorama's aim: from the gun's muzzle, a snap only to what it sees, never a free headshot.

Owner, 2026-12-21, of the headset's Diorama: the aim line left Bond's hand, not "the actual
tip of the gun barrel"; "we shouldn't snap to enemies if we don't have line of sight... right
now it's kind of cheap"; and "make sure that we don't snap to their head and give free
headshots. We should just make it a spread" (many one-shot PP7 kills).

bondview2.c gevrMrDioramaShot and its line test gevrDioLineClear, compiled natively from the
source with the game around them stubbed (a wall is a plane the stubbed level trace meets):
  a. a guard in the open in front of Bond: the shot snaps to him;
     an opponent too, but never a teammate in co-op or Horde;
  b. a wall between them: no snap, the shot goes where Bond faces;
  c. a wall past him: the snap again;
  d. many shots at him: each lands on his torso, spread over it, none at head height;
  e. the shot leaves the gun's muzzle when it was drawn this frame (propobj.c), else where he
     last held it aiming, turned with him, never his eye (owner, 2026-12-21: "the aiming laser in
     diorama mode is coming from player head");
  i. point blank: a guard nearer than the gun's tip, or the tip through a wall: the shot starts at
     Bond himself, so it meets him, and the wall's near side (playing the flat Diorama, 2026-12-22);
  h. a teammate's shot seen at the Diorama keeps its owner's aim, never this player's.
The muzzle point itself: f. propobj.c takes it from gevr_heldgun.c gevrHeldGunMuzzle, the
gun's first-person muzzle-flash node (switch 3: gunfire.c's first-person flash and shot
leave from it, the held copy draws its flash there); g. in the cartridge's models every gun
that fires has that node (the third-person Pchr models do not: the sniper rifle, the gold and
silver PP7s and the Moonraker laser carry no gunfire node, so they aimed from the hand), and
only what is no gun (fists, knives, grenades, mines; the taser, a touch) has none.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import re
import tempfile

ROOT = Path(__file__).resolve().parents[2]
VIEW = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
PROPOBJ = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8")
HELDGUN = (ROOT / "src/game/gevr_heldgun.c").read_text(encoding="utf-8")
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_split_playtest import find_rom  # noqa: E402

FIRING = ("ak47 autoshot fnp90 goldengun goldwppk silverwppk grenadelaunch laser m16 mp5k mp5ksil "
          "rocketlaunch ruger shotgun skorpion sniperrifle spectre tt33 uzi wppk wppksil watchlaser").split()
NOGUN = "taser grenade knife throwknife proximitymine remotemine timedmine fist".split()


def g_model_switches(rom, folder):
    """The switch slots the G model's node tree fills, walked in the cartridge (tools/gevr_model_probe.py)."""
    head = (ROOT / "assets/obseg/gun" / folder / "ModelFileHeader.inc.c").read_text(encoding="utf-8")
    m = re.search(r"MODELFILEHEADER\((\w+),\s*\w+,\s*&SKELETON\(\w+\),\s*\w+,\s*(\w+),\s*\w+,\s*[\d.]+,\s*\w+,\s*(\w+)\)", head)
    name, nsw, ntex = m.groups()
    out = subprocess.run([sys.executable, str(ROOT / "tools/gevr_model_probe.py"), str(rom), "G%sZ" % name,
                          str(int(nsw, 0)), str(int(ntex, 0))], capture_output=True, text=True, check=True).stdout
    return {int(i) for i in re.findall(r"NODE\s+\d+ bytes switch (\d+)", out)}

HARNESS = r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
typedef float f32;
typedef int s32;
typedef unsigned int u32;
typedef unsigned char u8;
#define TRUE 1
#define FALSE 0
#define M_PI_F 3.14159265f
#define MAXPORTALSPERROOM 20
#define ACT_DIE 4
#define ACT_DEAD 5
#define CHRFLAG_NO_AUTOAIM 0x100
#define PROPFLAG_ONSCREEN 2
#define PROPFLAG_INVINCIBLE 4
#define PROP_TYPE_OBJ 1
#define PROP_TYPE_CHR 3
#define PROP_TYPE_VIEWER 6
#define PROPDEF_CCTV 6
#define PROPDEF_AUTOGUN 13
#define PROPDEF_ALARM 7
typedef struct coord3d { union { struct { f32 x, y, z; }; f32 f[3]; }; } coord3d;
typedef struct coord2d { f32 x, y; } coord2d;
typedef struct Mtxf { f32 m[4][4]; } Mtxf;
typedef struct HitThing { coord3d hitpos; } HitThing;
typedef struct s_room_info { int vtx_batch_bounds; } s_room_info;
typedef struct ChrRecord { s32 actiontype; u32 chrflags; void *model; f32 ground; } ChrRecord;
typedef struct ObjRec { s32 type; u32 flags; f32 damage, maxdamage; } ObjRec;
typedef struct PropRecord { u8 type; u32 flags; ChrRecord *chr; ObjRec *obj; coord3d pos; u8 rooms[4]; } PropRecord;
struct player { struct { coord3d pos; } field_488; f32 vv_theta; PropRecord *prop; coord3d crosshair_angle; };
static struct player s_bond;
static struct player *g_CurrentPlayer = &s_bond;
static s32 g_gevrStereo = 1;
static f32 D_800364CC = 1.0f;
static int s_portal;
static void *g_BgPortals = &s_portal;
static s32 g_MaxNumRooms = 8;
static s_room_info g_BgRoomInfo[8] = { {1}, {1}, {1}, {1}, {1}, {1}, {1}, {1} };
PropRecord *g_OnScreenPropList[8];
PropRecord **g_LastOnScreenProp;
int gevrMrDioramaPitchHold;
static coord3d s_gevrDioMuzzle;
static s32 s_gevrDioMuzzleFrames = 99;
static f32 s_gevrMrDioramaPitch;
static f32 s_gevrMrSightTimer = 0.4f;
static Mtxf s_ident = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } };
static Mtxf *camGetWorldToScreenMtxf(void) { return &s_ident; }
static void mtx4TransformVecInPlace(Mtxf *m, coord3d *v) { (void)m; (void)v; }
static void mtx4RotateVecInPlace(Mtxf *m, coord3d *v) { (void)m; (void)v; }
static s32 getPlayerPointerIndex(PropRecord *p) { (void)p; return 1; }
static s32 get_cur_playernum(void) { return 0; }
static s32 s_coop;
static s32 gevrCoopActive(void) { return s_coop; }
static f32 get_room_data_float1(void) { return 1.0f; }
int rdHouseFigureRoom(int room) { return room == 90; }   /* the figures' house, beside the level */
static s32 bgGetConnectedRooms(s32 room, s32 *list, s32 max) { (void)room; (void)list; (void)max; return 0; }
static f32 s_wallZ;   /* a wall across the level at this z, 0 none */
static int bgTestBulletHitBackground(coord3d *from, coord3d *to, s32 room, HitThing *hit)
{
    (void)room;
    if (s_wallZ <= 0.0f || !((from->z - s_wallZ) * (to->z - s_wallZ) < 0.0f)) return 0;
    {
        const f32 t = (s_wallZ - from->z) / (to->z - from->z);
        hit->hitpos.x = from->x + (to->x - from->x) * t;
        hit->hitpos.y = from->y + (to->y - from->y) * t;
        hit->hitpos.z = s_wallZ;
    }
    return 1;
}
static u32 s_seed = 12345u;
static u32 randomGetNext(void) { s_seed = s_seed * 1664525u + 1013904223u; return s_seed; }
%s
static ChrRecord s_guardChr = { 0, 0, (void *)1, 0.0f };
static PropRecord s_guard;
static int failed;
static void check(const char *label, int ok, const char *detail)
{
    printf("%%s %%s (%%s)\n", ok ? "PASS" : "FAIL", label, detail);
    failed += !ok;
}
/* where the shot meets the guard's plane (z = 500): its height */
static int shoot(int firing, coord3d *origin, coord3d *dir)
{
    coord2d spread = { 0.0f, 0.0f };
    return gevrMrDioramaShot(0, firing ? &spread : NULL, origin, dir);
}
int main(void)
{
    char d[96];
    coord3d o, v;
    PropRecord bondProp = { 0 };
    bondProp.rooms[0] = 1;
    s_bond.prop = &bondProp;
    s_bond.field_488.pos.x = 0.0f; s_bond.field_488.pos.y = 160.0f; s_bond.field_488.pos.z = 0.0f;
    s_bond.vv_theta = 0.0f;   /* facing +z */
    s_guard.type = PROP_TYPE_CHR; s_guard.flags = PROPFLAG_ONSCREEN; s_guard.chr = &s_guardChr;
    s_guard.pos.x = 60.0f; s_guard.pos.y = 165.0f; s_guard.pos.z = 500.0f; s_guard.rooms[0] = 1;
    g_OnScreenPropList[0] = &s_guard;
    g_LastOnScreenProp = &g_OnScreenPropList[1];

    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("e. his gun never drawn yet: ahead of his chest, not his eye", o.z > 30.0f && o.y < 150.0f, d);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("a. a guard in the open: the shot snaps to him", v.x > 0.05f && v.y < -0.05f, d);

    /* another player there instead: an opponent is a target, a teammate never */
    s_guard.type = PROP_TYPE_VIEWER;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("a. an opponent in the open: the snap too", v.x > 0.05f, d);
    s_coop = 1;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("a. a teammate in co-op or Horde: no snap", fabsf(v.x) < 1e-4f && fabsf(v.y) < 1e-4f, d);
    s_coop = 0;
    s_guard.type = PROP_TYPE_CHR;
    s_guard.rooms[0] = 90;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("a. a figure plucked into the player's room: no snap from the table", fabsf(v.x) < 1e-4f && fabsf(v.y) < 1e-4f, d);
    bondProp.rooms[0] = 90;
    shoot(0, &o, &v);
    check("a. ...Bond plucked there too: he aims at him", v.x > 0.05f, "");
    s_guard.rooms[0] = bondProp.rooms[0] = 1;

    s_wallZ = 250.0f;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("b. a wall between: no snap, the shot goes where Bond faces", fabsf(v.x) < 1e-4f && fabsf(v.y) < 1e-4f && v.z > 0.99f, d);

    s_wallZ = 800.0f;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("c. a wall past him: the snap again", v.x > 0.05f, d);
    s_wallZ = 0.0f;

    {
        f32 lo = 1e9f, hi = -1e9f;
        int i;
        for (i = 0; i < 2000; i++)
        {
            f32 y;
            shoot(1, &o, &v);
            y = o.y + v.y / v.z * (500.0f - o.z);
            if (y < lo) lo = y;
            if (y > hi) hi = y;
        }
        snprintf(d, sizeof d, "heights %%.1f..%%.1f over the feet; the head from about 150", lo, hi);
        check("d. each shot on his torso, never at head height", lo > 85.0f && hi < 136.0f, d);
        check("d. ...spread over it, not one point", hi - lo > 30.0f, d);
    }

    s_gevrDioMuzzle.x = 30.0f; s_gevrDioMuzzle.y = 140.0f; s_gevrDioMuzzle.z = 25.0f;
    s_gevrDioMuzzleFrames = 0;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("e. the shot leaves the gun's muzzle", o.x == 30.0f && o.y == 140.0f && o.z == 25.0f, d);
    s_gevrDioMuzzleFrames = 3;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("e. ...not drawn lately: where he last held it", fabsf(o.x - 30.0f) < 0.01f && fabsf(o.y - 140.0f) < 0.01f && fabsf(o.z - 25.0f) < 0.01f, d);
    s_bond.vv_theta = 90.0f;   /* facing -x now, the gun 25 ahead and 30 to his left still */
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("e. ...turned with him", fabsf(o.x + 25.0f) < 0.01f && fabsf(o.y - 140.0f) < 0.01f && fabsf(o.z - 30.0f) < 0.01f, d);
    /* point blank: a guard nearer than the gun's tip, and the tip through a wall */
    s_bond.vv_theta = 0.0f;
    s_gevrDioMuzzle.x = 0.0f; s_gevrDioMuzzle.y = 120.0f; s_gevrDioMuzzle.z = 100.0f;
    s_gevrDioMuzzleFrames = 0;
    s_guard.pos.x = 5.0f; s_guard.pos.z = 60.0f;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f dir %%.2f %%.2f %%.2f", o.x, o.y, o.z, v.x, v.y, v.z);
    check("i. a guard nearer than the gun's tip: from Bond, at him", o.z == 0.0f && o.y == 120.0f && v.z > 0.9f, d);
    s_guard.pos.x = 60.0f; s_guard.pos.z = 500.0f;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("i. ...farther off, from the tip again", o.z == 100.0f, d);
    s_wallZ = 60.0f;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("i. the gun through a wall: the shot meets this side of it", o.z == 0.0f, d);
    s_wallZ = 0.0f;
    s_gevrDioMuzzle.x = 30.0f; s_gevrDioMuzzle.y = 140.0f; s_gevrDioMuzzle.z = 25.0f;
    shoot(0, &o, &v);
    s_gevrMrSightTimer = 0.0f;   /* his arm down: no aim to remember */
    s_gevrDioMuzzle.x = -5.0f; s_gevrDioMuzzle.y = 60.0f; s_gevrDioMuzzle.z = 5.0f;
    s_gevrDioMuzzleFrames = 0;
    shoot(0, &o, &v);
    s_gevrDioMuzzleFrames = 3;
    shoot(0, &o, &v);
    snprintf(d, sizeof d, "origin %%.0f %%.0f %%.0f", o.x, o.y, o.z);
    check("e. ...as he aims, not from an arm hanging down", fabsf(o.y - 140.0f) < 0.01f, d);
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


OWNER = r"""
#include <stdio.h>
typedef int s32; typedef float f32;
#define TRUE 1
#define FALSE 0
struct coord3d { f32 x, y, z; };
typedef struct coord2d { f32 x, y; } coord2d;
static s32 g_gevrStereo = 1, s_net, s_cur, s_dio = 1, s_gevrCopyTrace, s_gevrPassAimValid[2], s_eye;
static s32 netIsActive(void) { return s_net; }
static s32 get_cur_playernum(void) { return s_cur; }
static s32 netGetLocalSlot(void) { return 0; }
int vr_mr_diorama_active(void) { return s_dio; }
int vr_mr_diorama_playing(void) { return s_dio; }
static s32 gevrMrDioramaShot(s32 h, coord2d *s, struct coord3d *o, struct coord3d *d) { (void)h; (void)s; (void)d; o->x = 1; return TRUE; }
static s32 gevrStereoShot(s32 h, coord2d *s, struct coord3d *o, struct coord3d *d) { (void)h; (void)s; (void)d; o->x = 2; return TRUE; }
static void gevrShotFromEye(struct coord3d *o, struct coord3d *d) { (void)o; (void)d; s_eye++; }
%s
int main(void)
{
    struct coord3d o = { 0 }, d = { 0 };
    int bad = 0;
    s_net = 1; s_cur = 1;
    gevrStereoShotFromEye(0, 0, &o, &d);
    bad |= (o.x != 2 || s_eye) << 0;
    s_cur = 0;
    gevrStereoShotFromEye(0, 0, &o, &d);
    bad |= (o.x != 1 || s_eye) << 1;
    s_dio = 0;
    gevrStereoShotFromEye(0, 0, &o, &d);
    bad |= (o.x != 2 || s_eye != 1) << 2;
    printf("%%s h. a teammate's shot at your Diorama is by its owner's aim, yours the Diorama's (%%d)\n", bad ? "FAIL" : "PASS", bad);
    return bad;
}
"""


def owners_shot():
    names = [s for s in ("static s32 gevrShotIsCopy(", "s32 gevrStereoShotFromEye(") if s in VIEW]
    with tempfile.TemporaryDirectory(prefix="gevr-dio-owner-") as t:
        src, exe = Path(t) / "owner.c", Path(t) / ("owner.exe" if sys.platform == "win32" else "owner")
        src.write_text(OWNER % "\n".join(function(VIEW, s) for s in names), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", str(src), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        return run.returncode == 0


def main():
    sigs = ["static s32 gevrDioMuzzleAt(", "static s32 gevrDioLineClear(", "static void gevrDioPointBlank(", "static s32 gevrMrDioramaShot("]
    missing = [s for s in sigs if s not in VIEW]
    if missing:
        print("FAIL the Diorama's line test and shot are there: missing " + ", ".join(missing))
        return 1
    ok = True
    # f. the muzzle point: the first-person model's muzzle-flash node, fitted to the hand
    good = ("gevrHeldGunMuzzle(prop, renderData.basemtx, heldModel, &hw)" in PROPOBJ
            and "gevrMrDioramaSetMuzzle(&hw);" in PROPOBJ
            and "s32 gevrHeldGunMuzzle(" in HELDGUN and "h->Switches[3]->Data" in function(HELDGUN, "s32 gevrHeldGunMuzzle("))
    chr_c = (ROOT / "src/game/chr.c").read_text(encoding="utf-8")
    posed = re.search(r"prop == g_CurrentPlayer->prop && vr_mr_diorama_active\(\)\)\s*\{\s*headSwitchVisible = 1;", chr_c)
    print(("PASS" if posed else "FAIL") + " f. Bond is posed at the Diorama wherever the viewer looks, so it is always read (chr.c)")
    ok &= posed is not None
    print(("PASS" if good else "FAIL") + " f. the aim line starts at the gun's first-person muzzle node (propobj.c, gevr_heldgun.c)")
    ok &= good
    # g. every gun that fires has that node in the cartridge; only what is no gun has none
    rom = find_rom()
    if rom is None:
        print("FAIL g. the cartridge (GEVR_GE_ROM) is there to read the gun models from")
        ok = False
    else:
        lacking = [n for n in FIRING if 3 not in g_model_switches(rom, n)]
        print(("PASS" if not lacking else "FAIL") + " g. every gun that fires has its muzzle node (%d guns%s)"
              % (len(FIRING), ", lacking: " + " ".join(lacking) if lacking else ""))
        having = [n for n in NOGUN if 3 in g_model_switches(rom, n)]
        print(("PASS" if not having else "FAIL") + " g. ...only what is no gun has none (%s%s)"
              % (" ".join(NOGUN), "; has one: " + " ".join(having) if having else ""))
        ok &= not lacking and not having
    # h. whose shot: compiled from the source with the three shots stubbed
    ok &= owners_shot()
    body = "\n".join(function(VIEW, s) for s in sigs)
    tmp = Path(tempfile.mkdtemp(prefix="gevr-dio-aim-"))
    try:
        src = tmp / "dio_aim.c"
        exe = tmp / ("dio_aim.exe" if sys.platform == "win32" else "dio_aim")
        src.write_text(HARNESS % body, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-O0", "-Wall", "-Wno-unused-function",
                        "-Wno-unused-variable", str(src), "-o", str(exe), "-lm"], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        ok &= run.returncode == 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
