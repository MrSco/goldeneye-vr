"""Two watches on the 360 pad page at once, split screen: each shows its own pad.

The display lists run after every view is built, so a vertex buffer shared by the players held
the last one's sticks and buttons for both (code review, 2026-12-21). gevr_touch.c gevrPadRender,
compiled natively from the source, draws two players' pads in one frame.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = (ROOT / "src/game/gevr_touch.c").read_text(encoding="utf-8")
HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
typedef int s32;
typedef struct { int v; } Vtx;
typedef struct { Vtx *vtx; } Gfx;
typedef struct { int m; } Mtxf;
typedef struct { int stick; } GevrPadState;
typedef struct { int stick; } GevrTouchPose;
typedef struct { s32 nverts, nbatches, nstream; const void *verts, *batches; } GevrPadMesh;
static const GevrPadMesh gevrPad360Mesh = { 1, 1, 1, 0, 0 };
#define GEVR_PAD_PARTS 1
#define GEVR_TOUCH_MAXVERTS 10
#define MAX_PLAYER_COUNT 8
#define LOG_ERROR 0
#define sysLogPrintf(...) ((void)0)
static int s_player, s_cur, *g_CurrentPlayer = &s_player;
static s32 get_cur_playernum(void) { return s_cur; }
static Gfx *gevrMeshBuild(const void *b, s32 nb, s32 ns, Vtx **vtx, const char *name)
{ (void)b; (void)nb; (void)name; *vtx = calloc(ns, sizeof(Vtx)); Gfx *g = calloc(1, sizeof(Gfx)); g->vtx = *vtx; return g; }
static Gfx *gevrMeshBegin(Gfx *g, Mtxf *m, s32 a) { (void)m; (void)a; return g; }
static void gevrPadPoses(const GevrPadMesh *m, const GevrPadState *st, GevrTouchPose *pose) { (void)m; pose->stick = st->stick; }
static void gevrMeshLight(const void *v, s32 nv, const void *b, s32 nb, const GevrTouchPose *pose, s32 n, Mtxf *m, Vtx *o, s32 a)
{ (void)v; (void)nv; (void)b; (void)nb; (void)n; (void)m; (void)a; o->v = pose->stick; }
#define osVirtualToPhysical(p) (p)
#define gSPDisplayList(g, dl) (*(g) = *(dl))
#define gDPPipeSync(g) ((void)(g))
%s
int main(void)
{
    Gfx list[8] = { { 0 } }, *g = list, *first, *second;
    Mtxf m = { 0 };
    GevrPadState a = { 11 }, b = { 22 };
    s_cur = 0; first = g; g = gevrPadRender(g, &m, 255, &a);
    s_cur = 1; second = g; gevrPadRender(g, &m, 255, &b);
    /* the frame's lists run now */
    const int ok = first->vtx->v == 11 && second->vtx->v == 22;
    printf("%%s two players' 360 pads in one frame, each its own (%%d, %%d)\n", ok ? "PASS" : "FAIL", first->vtx->v, second->vtx->v);
    return !ok;
}
"""


def main():
    start = SRC.index("static Gfx *gevrPadRender(Gfx *gdl, Mtxf *basemtx, s32 alpha, const GevrPadState *st)\n{")
    depth, end = 1, SRC.index("{", start) + 1
    while depth:
        depth += (SRC[end] == "{") - (SRC[end] == "}")
        end += 1
    held = "\n".join(l for l in SRC.splitlines() if l.startswith(("static Vtx *s_padVtx", "static Gfx *s_padDl")))
    with tempfile.TemporaryDirectory(prefix="gevr-pad-split-") as t:
        src, exe = Path(t) / "pad.c", Path(t) / ("pad.exe" if sys.platform == "win32" else "pad")
        src.write_text(HARNESS % (held + "\n" + SRC[start:end]), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", str(src), "-o", str(exe)], check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == "__main__":
    sys.exit(main())
