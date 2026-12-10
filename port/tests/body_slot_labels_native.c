#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef int s32;
typedef float f32;
typedef unsigned u32;
typedef unsigned char u8;
#include "gevr_textflow.h"
typedef int Gfx;
typedef struct { float m[4][4]; } Mtxf, Mtx;
typedef struct { struct { short ob[3], tc[2]; unsigned char cn[4]; int flag; } v; } Vtx;
struct fontchar { int kerningindex, baseline, height, width; void *pixeldata; } chars[96];
struct font { int kerning[169]; } font;
static struct fontchar *ptrFontZurichBoldChars = chars;
static struct font *ptrFontZurichBold = &font;
static Mtx matrices[4];
static Vtx vertices[800];
static int geometry, render, triangles, overlayExpected;
#define TRUE 1
#define FALSE 0
#define G_ZBUFFER 1
#define G_SHADE 2
#define G_SHADING_SMOOTH 4
#define G_LIGHTING 8
#define G_FOG 16
#define G_CULL_BOTH 32
#define G_TEXTURE_GEN 64
#define G_TEXTURE_GEN_LINEAR 128
#define G_RM_XLU_SURF 1
#define G_RM_XLU_SURF2 2
#define G_RM_ZB_XLU_SURF 3
#define G_RM_ZB_XLU_SURF2 4
#define osVirtualToPhysical(p) (p)
#define gSPMatrix(p, ...) ((void)(p))
#define gDPPipeSync(p) ((void)(p))
#define gSPClearGeometryMode(p, bits) ((void)(p), geometry &= ~(bits))
#define gSPSetGeometryMode(p, bits) ((void)(p), geometry |= (bits))
#define gDPSetRenderMode(p, a, b) ((void)(p), (void)(b), render = (a))
#define gDPSetCycleType(p, ...) ((void)(p))
#define gDPSetAlphaCompare(p, ...) ((void)(p))
#define gDPSetTexturePersp(p, ...) ((void)(p))
#define gDPSetTextureLOD(p, ...) ((void)(p))
#define gDPSetTextureLUT(p, ...) ((void)(p))
#define gDPSetTextureFilter(p, ...) ((void)(p))
#define gSPTexture(p, ...) ((void)(p))
#define gDPSetCombineMode(p, ...) ((void)(p))
#define gDPSetCombineLERP(p, ...) ((void)(p))
#define gDPSetPrimColor(p, ...) ((void)(p))
#define gSPVertex(p, ...) ((void)(p))
#define gDPLoadTextureBlock(p, ...) ((void)(p))
static void draw(void) {
    assert(!!(geometry & G_ZBUFFER) == !overlayExpected);
    assert(render == (overlayExpected ? G_RM_XLU_SURF : G_RM_ZB_XLU_SURF));
    triangles += 2;
}
#define gSP2Triangles(p, ...) ((void)(p), draw())
static void matrix_4x4_set_identity(Mtxf *m) { memset(m, 0, sizeof(*m)); }
static Mtx *dynAllocateMatrix(void) { return matrices; }
static Vtx *dynAllocateVertices(int n) { assert(n < 800); return vertices; }
static void guMtxF2L(float a[4][4], Mtx *b) { memcpy(b, a, sizeof(*b)); }
/* PRODUCTION */
int main(void) {
    Gfx commands[256]; float at[] = {0, -20, -30};
    for (int i = 0; i < 96; i++) { chars[i].height = 10; chars[i].width = 6; }
    geometry = G_ZBUFFER; overlayExpected = 1;
    assert(gevrDrawViewTagOverlay(commands, "SHOTGUN", at, 0.12f, 0) > commands);
    assert(triangles == 16 && (geometry & G_ZBUFFER) && render == G_RM_ZB_XLU_SURF);
    triangles = 0; overlayExpected = 0;
    assert(gevrDrawViewTag(commands, "PLAYER", at, 0.12f, 0, 0) > commands);
    assert(triangles == 14);
    puts("PASS: slot labels disable depth for panel and glyphs, restore it, keep player labels depth-tested");

    /* A Horde station's prompt (gevr_horde.c, owner 2026-12-10: "it just says NEED at the end of
     * the line"): every letter of every line is laid out, each line centred, the first on top,
     * the panel round them all; a name keeps its 16. */
    {
        const char *prompt = "WALL BUY: KLOBB\n[500 PTS] (120 PTS)\nNEED 380 MORE PTS";
        s32 laid[2], letters = 0;
        for (const char *c = prompt; *c; c++) letters += *c > 0x20 && *c < 0x7f;
        triangles = 0; overlayExpected = 1;
        assert(gevrDrawViewTagMode(commands, prompt, at, 0.12f, 0, 0, 1, 160, laid) > commands);
        assert(laid[0] == letters && laid[1] == 3 && triangles == 2 * (letters + 1));
        /* the last letter ('S' of PTS, line 3) sits under the first ('W', line 1), the panel
         * spans both; the lines are centred, so line 3's first letter starts right of line 1's */
        Vtx *panel = &vertices[0], *first = &vertices[4], *last = &vertices[4 * letters];
        Vtx *need = &vertices[4 * (1 + 13 + 14)];   /* 'N': after WALLBUY:KLOBB (13) and [500PTS](120PTS) (14) */
        assert(first->v.ob[1] > last->v.ob[1] + 2 * 10 && first->v.ob[0] < need->v.ob[0]);
        assert(panel[2].v.ob[1] >= first[2].v.ob[1] && panel[0].v.ob[1] <= last[0].v.ob[1]);
        assert(panel[0].v.ob[0] <= first[0].v.ob[0]);
        triangles = 0; overlayExpected = 0;
        assert(gevrDrawViewTagMode(commands, "ABCDEFGHIJKLMNOPQRSTUV", at, 0.12f, 0, 0, 0, 16, laid) > commands);
        assert(laid[0] == 16 && laid[1] == 1);
    }
    /* the world label's wrap: a line too wide for GEVR_WORLD_LABEL_WIDTH (7 font pixels a
     * letter here: 25 letters) breaks at a space, keeps every word, and a short one stands */
    {
        char out[320];
        const char *in = "TAKE GRENADE LAUNCHER (9s) FOR AR33 ASSAULT RIFLE\nNEED 380 MORE PTS";
        s32 a = 0, b = 0, lines = 1;
        gevrWorldLabelLayout(in, out, sizeof out);
        for (const char *c = in; *c; c++) a += *c > 0x20 && *c < 0x7f;
        for (const char *c = out; *c; c++) { b += *c > 0x20 && *c < 0x7f; lines += *c == '\n'; }
        assert(a == b && lines == 3 && !strcmp(out, "TAKE GRENADE LAUNCHER (9s)\nFOR AR33 ASSAULT RIFLE\nNEED 380 MORE PTS"));
        for (const char *l = out; l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL)
            assert(gevrWorldLabelWidth(l, NULL) <= GEVR_WORLD_LABEL_WIDTH);
    }
    /* a prompt whose four parts wrap past six lines (a long name, the gun given up, the price,
     * the reason and the house setup's grip): every line is still drawn, the reason's too */
    {
        char out[320];
        const char *in = "WALL BUY: GRENADE LAUNCHER (HOUSE)\nFOR AR33 ASSAULT RIFLE AND ITS AMMO\n"
                         "[1500 PTS] (120 PTS)\nNEED 1380 MORE PTS; GRIP MOVES IT";
        s32 laid[2], letters = 0, lines = 1;
        gevrWorldLabelLayout(in, out, sizeof out);
        for (const char *c = out; *c; c++) { letters += *c > 0x20 && *c < 0x7f; lines += *c == '\n'; }
        assert(lines > 6);
        triangles = 0; overlayExpected = 1;
        assert(gevrDrawViewTagMode(commands, out, at, 0.12f, 0, 0, 1, 160, laid) > commands);
        assert(laid[0] == letters && laid[1] == lines);
    }
    puts("PASS: a world label lays out every letter of every line, centred, and wraps a wide line whole");
    return 0;
}
