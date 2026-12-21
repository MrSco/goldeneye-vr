"""The Diorama's aim: from the gun's muzzle, a snap only to what it sees, never a free headshot.

Owner, 2026-12-21, of the headset's Diorama: the aim line left Bond's hand, not "the actual
tip of the gun barrel"; "we shouldn't snap to enemies if we don't have line of sight... right
now it's kind of cheap"; and "make sure that we don't snap to their head and give free
headshots. We should just make it a spread" (many one-shot PP7 kills).

bondview2.c gevrMrDioramaShot and its line test gevrDioLineClear, compiled natively from the
source with the game around them stubbed (a wall is a plane the stubbed level trace meets):
  a. a guard in the open in front of Bond: the shot snaps to him;
  b. a wall between them: no snap, the shot goes where Bond faces;
  c. a wall past him: the snap again;
  d. many shots at him: each lands on his torso, spread over it, none at head height;
  e. the shot leaves the gun's muzzle when it was drawn this frame (propobj.c), else the eye.
The muzzle point itself (propobj.c: the gun model's flash node and its offset, as model.c
draws the flash) is checked in the source: f.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
VIEW = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
PROPOBJ = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8")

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
static Mtxf s_ident = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } };
static Mtxf *camGetWorldToScreenMtxf(void) { return &s_ident; }
static void mtx4TransformVecInPlace(Mtxf *m, coord3d *v) { (void)m; (void)v; }
static void mtx4RotateVecInPlace(Mtxf *m, coord3d *v) { (void)m; (void)v; }
static s32 getPlayerPointerIndex(PropRecord *p) { (void)p; return 1; }
static s32 get_cur_playernum(void) { return 0; }
static f32 get_room_data_float1(void) { return 1.0f; }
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
    snprintf(d, sizeof d, "dir %%.3f %%.3f %%.3f", v.x, v.y, v.z);
    check("a. a guard in the open: the shot snaps to him", v.x > 0.05f && v.y < -0.05f, d);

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
    check("e. ...a muzzle not drawn lately: the eye", o.x == 0.0f && o.y == 160.0f, d);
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


def main():
    sigs = ["static s32 gevrDioLineClear(", "static s32 gevrMrDioramaShot("]
    missing = [s for s in sigs if s not in VIEW]
    if missing:
        print("FAIL the Diorama's line test and shot are there: missing " + ", ".join(missing))
        return 1
    ok = True
    # f. the muzzle point: the gun model's flash node and its offset
    good = ("heldModel->obj->Switches[0]" in PROPOBJ and "fire->Data->Gunfire.Offset" in PROPOBJ
            and "gevrMrDioramaSetMuzzle(&hw);" in PROPOBJ)
    print(("PASS" if good else "FAIL") + " f. the aim line starts at the gun's muzzle flash point (propobj.c)")
    ok &= good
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
