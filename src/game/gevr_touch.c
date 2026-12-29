/*
 * The watch's Controls page shows the Meta Quest Touch controllers in hand
 * instead of the N64 controller (options.c draw_watch_controller): the pair
 * for this headset (Quest 1, Quest 2, Touch Plus for Quest 3 and 3S, Touch
 * Pro; ini TouchControllers picks one by hand), each standing over a list of
 * its controls and what they do in the current play mode and handedness.
 * Like the N64 controller, the pair spins and tilts with the stick while the
 * page's controller row is selected; a trigger, grip, stick or button moves
 * on the drawing as it does in the hand, and lights with its line.
 *
 * The models are Meta's controller art (docs/touch-controllers.md), made
 * into port/src/gevr_touch_model_data.c by tools/gevr_touch_model_gen.py:
 * vertex colours from the textures, each part with its pivot. They are lit
 * here, per vertex, each frame (the generator's previews light them the
 * same way: keep the two in step), and drawn through display lists built
 * once: GoldenEye's 16-vertex G_VTX loads and G_TRI4s, one list a side.
 *
 * While a gamepad is connected the page shows it instead (the owner's call,
 * 2026-12-21): an Xbox 360 pad from the STL the owner supplied
 * (port/src/gevr_pad360_model_data.c, tools/gevr_pad360_model_gen.py), drawn
 * and lit the same way, its sticks, triggers, bumpers, d-pad and buttons
 * moving and lighting as they are held. Its lists say what each control
 * does: on the flat screen from the player's binds, in the words of the N64
 * page for the control style (GoldenEye's game_control_styles); in the
 * headset, where the pad plays as a Touch pair (vr_input.cpp gevrPadAsTouch),
 * the Touch lists' words under the pad's names.
 *
 * On a flat screen, a player on the keyboard and mouse sees those (owner,
 * 2026-12-21: "we should probably show a keyboard and mouse if that's the
 * control scheme being used"; port/src/gevr_kbm_model_data.c,
 * tools/gevr_kbm_model_gen.py): each key and mouse button goes down and
 * lights as it is held, over lists from the player's binds. The device in
 * hand last (input.c inputLastDevice) decides between them and a pad.
 */

#include <ultra64.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "textrelated.h"
#include "dyn.h"
#include "player.h"
#include "gun.h"
#include "system.h"
#include "gevr_touch_model.h"
#include "gevr_pad360_model.h"
#include "gevr_kbm_model.h"
#include "input.h"
#include "options.h"
#include "language.h"
#include "gevr_touch.h"
#ifdef ANDROID
#include <sys/system_properties.h>
#endif

#ifndef G_TRI4
#define G_TRI4 0xB1   /* Rare's four-triangle command (fast3d gfx_sp_tri4) */
#endif

#define GEVR_TOUCH_MAXVERTS 12288   /* the keyboard and mouse's 12098, the 360 pad's 6457 */

/* the label lists under the controllers, in the page's 320 x 240 */
#define GEVR_TOUCH_ROW_Y      133
#define GEVR_TOUCH_ROW_PITCH  13
#define GEVR_PAD_ROWS         8    /* a side's rows on the pad's and the keyboard's page: closer together past six
                                    * (a pad's right half has eight controls, each on something else once rebound) */
#define GEVR_PAD_ROW_PITCH    11   /* seven of these end where six of the others do, above the page's tabs, */
#define GEVR_PAD_ROW_PITCH_8  9    /* and eight of these */
#define GEVR_TOUCH_LEFT_X     36
#define GEVR_TOUCH_RIGHT_X    164
#define GEVR_TOUCH_NAME_GAP   7
#define GEVR_TOUCH_LEFT_EDGE  156   /* the left list ends short of the middle */
#define GEVR_TOUCH_RIGHT_EDGE 284   /* inside the N64 page's outermost labels (287) */
#define GEVR_TOUCH_MIN_X      24

extern int VrTouchModel, VrLeftHandedMode, VrSwapJoysticks, VrPlayMode, VrMotionThrowing;
extern int VrGestureGripUse;
extern s32 g_gevrStereo;                           /* bondview2.c: this frame is stereo */
extern u16 game_control_styles[];                  /* options.c: each style's ten words */
extern s32 gevrHandReloadGripUse(void);   /* bondview2.c: hand reload forces grip use */
extern s32 gevrIsThrowable(s32 item);              /* port/src/input.c */
extern const char *gevrHmdName(void);              /* vr_openxr.cpp */
extern const char *gevrTouchProfileName(void);     /* vr_input.cpp */
extern int gevrTouchPadState(int phys, float *trigger, float *grip, float *stickx, float *sticky, int *buttons);
extern s32 gevrDualWielding(void);                 /* gunfire.c: the off hand holds something */
extern s32 gevrGexMineDetonates(void);             /* gun.c: GE-X's remote mines are out */
extern Gfx *draw_options_labels(Gfx *gdl, s32 x, s32 y, char *text, u32 colour, s32 outlined, u32 outlinecolour,
                                s32 centre, s32 drawbg, u32 bgcolour, s32 rightalign);

typedef struct {
    f32 trigger, grip, stickx, sticky;
    s32 buttons;   /* gevrTouchPadState's bits */
} GevrTouchPad;

typedef struct {
    f32 r[3][3];
    f32 piv[3];
    f32 t[3];
    s32 lit;
} GevrTouchPose;

typedef struct {
    f32 sticks[4];     /* left x, y, right x, y; up positive */
    f32 triggers[2];   /* left, right */
    u32 buttons;       /* a bit each, SDL_CONTROLLER_BUTTON_* */
} GevrPadState;

static Vtx *s_vtx[GEVR_TOUCH_KINDS][2];
static Gfx *s_dl[GEVR_TOUCH_KINDS][2];
static s16 s_pos[GEVR_TOUCH_MAXVERTS][3];
static u8 s_col[GEVR_TOUCH_MAXVERTS][3];

/* ------------------------------------------------------------ which pair */

static s32 gevrTouchHas(const char *hay, const char *needle)
{
    size_t n = strlen(needle);

    for (; hay && *hay; hay++)
    {
        size_t i;

        for (i = 0; i < n && hay[i] && (hay[i] | 0x20) == (needle[i] | 0x20); i++)
        {
        }
        if (i == n)
        {
            return 1;
        }
    }
    return 0;
}

s32 gevrTouchKind(void)
{
    static char model[96];
    static s32 modelRead = 0;
    static s32 logged = -1;
    const char *hmd = gevrHmdName();
    const char *profile = gevrTouchProfileName();
    s32 kind;

    if (VrTouchModel >= 1 && VrTouchModel <= GEVR_TOUCH_KINDS)
    {
        return VrTouchModel - 1;
    }
    if (!modelRead)
    {
#ifdef ANDROID
        char value[PROP_VALUE_MAX] = "";
        __system_property_get("ro.product.model", value);
        strncpy(model, value, sizeof(model) - 1);
#endif
        modelRead = 1;
    }
    /* The runtime names the headset ("Oculus Quest", "Oculus Quest2", "Meta
     * Quest 3", "Meta Quest Pro"), as does Android's model ("Quest 3S");
     * a profile that names its controllers wins. Not a Quest: Touch Plus. */
    if (gevrTouchHas(profile, "touch_controller_pro"))
    {
        kind = GEVR_TOUCH_PRO;
    }
    else if (gevrTouchHas(profile, "touch_controller_plus"))
    {
        kind = GEVR_TOUCH_PLUS;
    }
    else if (gevrTouchHas(hmd, "pro") || gevrTouchHas(model, "pro"))
    {
        kind = GEVR_TOUCH_PRO;
    }
    else if (gevrTouchHas(hmd, "quest 3") || gevrTouchHas(hmd, "quest3") || gevrTouchHas(model, "quest 3") || gevrTouchHas(model, "quest3"))
    {
        kind = GEVR_TOUCH_PLUS;
    }
    else if (gevrTouchHas(hmd, "quest 2") || gevrTouchHas(hmd, "quest2") || gevrTouchHas(model, "quest 2") || gevrTouchHas(model, "quest2"))
    {
        kind = GEVR_TOUCH_QUEST2;
    }
    else if (gevrTouchHas(hmd, "quest") || gevrTouchHas(model, "quest"))
    {
        kind = GEVR_TOUCH_QUEST1;
    }
    else
    {
        kind = GEVR_TOUCH_PLUS;
    }
    if (kind != logged)
    {
        sysLogPrintf(LOG_NOTE, "touch: drawing %s controllers (headset \"%s\", model \"%s\", profile \"%s\")",
                     gevrTouchModels[kind].name, hmd ? hmd : "", model, profile ? profile : "");
        logged = kind;
    }
    return kind;
}

/* ------------------------------------------------------------ the parts */

static void gevrTouchReadPads(GevrTouchPad pads[2])
{
    s32 p;

    /* a build with no Touch pair to read (the flat games) says nothing: at rest, not what the
     * stack held (owner, 2026-12-21: "they kind of glitch out") */
    memset(pads, 0, 2 * sizeof(pads[0]));
    for (p = 0; p < 2; p++)
    {
        int buttons = 0;

        gevrTouchPadState(p, &pads[p].trigger, &pads[p].grip, &pads[p].stickx, &pads[p].sticky, &buttons);
        pads[p].buttons = buttons;
    }
}

/* m = the turn by a round axis (unit), for column vectors */
static void gevrTouchRot(f32 m[3][3], const f32 axis[3], f32 a)
{
    f32 c = cosf(a), s = sinf(a), C = 1.0f - c;
    f32 x = axis[0], y = axis[1], z = axis[2];

    m[0][0] = c + x * x * C;     m[0][1] = x * y * C - z * s; m[0][2] = x * z * C + y * s;
    m[1][0] = y * x * C + z * s; m[1][1] = c + y * y * C;     m[1][2] = y * z * C - x * s;
    m[2][0] = z * x * C - y * s; m[2][1] = z * y * C + x * s; m[2][2] = c + z * z * C;
}

static void gevrTouchMul(f32 out[3][3], f32 a[3][3], f32 b[3][3])
{
    s32 i, j;

    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            out[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
}

static void gevrTouchPoses(const GevrTouchMesh *m, const GevrTouchPad *pad, GevrTouchPose pose[GEVR_TOUCH_PARTS])
{
    static const f32 none[3] = { 0.0f, 0.0f, 0.0f };
    f32 a[3][3], b[3][3];
    s32 i, j;

    for (i = 0; i < GEVR_TOUCH_PARTS; i++)
    {
        const GevrTouchPart *part = &m->parts[i];
        GevrTouchPose *pp = &pose[i];

        gevrTouchRot(pp->r, none, 0.0f);   /* no axis, no turn: the identity */
        for (j = 0; j < 3; j++)
        {
            pp->piv[j] = part->pivot[j];
            pp->t[j] = 0.0f;
        }
        pp->lit = 0;
        switch (i)
        {
            case GEVR_TOUCH_TRIGGER:   /* swings back toward the grip */
                gevrTouchRot(pp->r, part->axis, -pad->trigger * gevrTouchTriggerAngle);
                pp->lit = pad->trigger >= 0.5f;
                break;
            case GEVR_TOUCH_GRIP:
                for (j = 0; j < 3; j++)
                {
                    pp->t[j] = part->axis[j] * pad->grip * gevrTouchGripTravel;
                }
                pp->lit = pad->grip >= 0.5f;
                break;
            case GEVR_TOUCH_STICK:   /* forward tilts it toward the ring; a click pushes it in */
            {
                const f32 *r = part->axis, *f = part->axis2;
                f32 up[3];
                f32 in = (pad->buttons & 8) ? gevrTouchStickTravel : 0.0f;

                up[0] = r[1] * f[2] - r[2] * f[1];
                up[1] = r[2] * f[0] - r[0] * f[2];
                up[2] = r[0] * f[1] - r[1] * f[0];
                gevrTouchRot(a, f, pad->stickx * gevrTouchStickAngle);
                gevrTouchRot(b, r, -pad->sticky * gevrTouchStickAngle);
                gevrTouchMul(pp->r, a, b);
                for (j = 0; j < 3; j++)
                {
                    pp->t[j] = -up[j] * in;
                }
                pp->lit = (pad->buttons & 8) || pad->stickx * pad->stickx + pad->sticky * pad->sticky > 0.09f;
                break;
            }
            case GEVR_TOUCH_LOWER:
            case GEVR_TOUCH_UPPER:
            case GEVR_TOUCH_MENU:
            {
                s32 bit = i == GEVR_TOUCH_LOWER ? 1 : i == GEVR_TOUCH_UPPER ? 2 : 4;

                if (pad->buttons & bit)
                {
                    for (j = 0; j < 3; j++)
                    {
                        pp->t[j] = part->axis[j] * gevrTouchButtonTravel;
                    }
                    pp->lit = 1;
                }
                break;
            }
            default:
                break;
        }
    }
}

/* ------------------------------------------------------------ drawing */

/* a mesh's display list: its loads in order, then the end (*vtx: the loads'
 * vertices, filled each frame); NULL out of memory */
static Gfx *gevrMeshBuild(const u16 *batches, s32 nbatches, s32 nstream, Vtx **vtx, const char *name)
{
    const u16 *b = batches;
    s32 cmds = 1;
    s32 first = 0;
    s32 i, t, k;
    Gfx *g, *dl;

    for (i = 0; i < nbatches; i++)
    {
        cmds += 1 + (b[1] + 3) / 4;
        b += 2 + b[0] + b[1];
    }
    *vtx = calloc(nstream, sizeof(Vtx));
    dl = g = calloc(cmds, sizeof(Gfx));
    if (!*vtx || !g)
    {
        sysLogPrintf(LOG_ERROR, "touch: out of memory for the %s", name);
        free(*vtx);
        free(g);
        *vtx = NULL;
        return NULL;
    }
    b = batches;
    for (i = 0; i < nbatches; i++)
    {
        s32 nv = b[0], nt = b[1];
        const u16 *tris = b + 2 + nv;

        gSPVertex(g++, osVirtualToPhysical(&(*vtx)[first]), nv, 0);
        for (t = 0; t < nt; t += 4)
        {
            u32 w0 = (u32) (G_TRI4 & 0xff) << 24, w1 = 0;

            for (k = 0; k < 4 && t + k < nt; k++)
            {
                u32 tri = tris[t + k];

                w0 |= ((tri >> 8) & 15) << (4 * k);
                w1 |= (tri & 0xff) << (8 * k);   /* the first two indices, a low and b high */
            }
            g->words.w0 = w0;
            g->words.w1 = w1;
            g++;
        }
        first += nv;
        b += 2 + nv + nt;
    }
    gSPEndDisplayList(g++);
    return dl;
}

static void gevrTouchBuild(const GevrTouchMesh *m, s32 kind, s32 side)
{
    s_dl[kind][side] = gevrMeshBuild(m->batches, m->nbatches, m->nstream, &s_vtx[kind][side], gevrTouchModels[kind].name);
}

/*
 * A mesh's vertices for this frame (a Touch side, the 360 pad): each part
 * where its pose has it, lit
 * in the page's eye space (base: the page's model view). Keep in step with
 * tools/gevr_touch_model_gen.py light().
 */
static void gevrMeshLight(const GevrTouchVert *verts, s32 nverts, const u16 *batches, s32 nbatches,
                          const GevrTouchPose *pose, s32 nposes, Mtxf *base, Vtx *o, s32 alpha)
{
    static const f32 L[3] = { -0.34727f, 0.54571f, 0.76264f };   /* normalised (-0.35, 0.55, 0.76) */
    f32 H[3];
    const u16 *b;
    f32 hl;
    s32 i, j;

    H[0] = L[0];
    H[1] = L[1];
    H[2] = L[2] + 1.0f;
    hl = 1.0f / sqrtf(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]);
    H[0] *= hl;
    H[1] *= hl;
    H[2] *= hl;

    for (i = 0; i < nverts; i++)
    {
        const GevrTouchVert *v = &verts[i];
        const GevrTouchPose *pp = &pose[v->part < nposes ? v->part : 0];
        f32 p[3], n[3], q[3], e[3], len, d, h, rim, c[3];

        p[0] = v->x - pp->piv[0];
        p[1] = v->y - pp->piv[1];
        p[2] = v->z - pp->piv[2];
        n[0] = v->nx / 127.0f;
        n[1] = v->ny / 127.0f;
        n[2] = v->nz / 127.0f;
        for (j = 0; j < 3; j++)
        {
            q[j] = pp->r[j][0] * p[0] + pp->r[j][1] * p[1] + pp->r[j][2] * p[2] + pp->piv[j] + pp->t[j];
        }
        for (j = 0; j < 3; j++)
        {
            p[j] = pp->r[j][0] * n[0] + pp->r[j][1] * n[1] + pp->r[j][2] * n[2];
        }
        for (j = 0; j < 3; j++)
        {
            e[j] = base->m[0][j] * p[0] + base->m[1][j] * p[1] + base->m[2][j] * p[2];
        }
        len = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        if (len > 0.0f)
        {
            e[0] /= len;
            e[1] /= len;
            e[2] /= len;
        }
        d = e[0] * L[0] + e[1] * L[1] + e[2] * L[2];
        d = d > 0.0f ? d : 0.0f;
        h = e[0] * H[0] + e[1] * H[1] + e[2] * H[2];
        h = h > 0.0f ? h : 0.0f;
        h *= h;
        h *= h;
        h *= h;
        h *= h;   /* ^16 */
        rim = 1.0f - (e[2] > 0.0f ? e[2] : 0.0f);
        rim = rim * rim * rim;
        c[0] = (v->r / 255.0f) * (0.40f + 0.78f * d) + 0.30f * h + 0.30f * rim * 0.55f;
        c[1] = (v->g / 255.0f) * (0.40f + 0.78f * d) + 0.30f * h + 0.30f * rim * 0.75f;
        c[2] = (v->b / 255.0f) * (0.40f + 0.78f * d) + 0.30f * h + 0.30f * rim * 0.55f;
        if (pp->lit)
        {
            /* the watch's own highlight green (options.c set_page_rectangle_colors) */
            c[0] = c[0] * 0.45f + (0x50 / 255.0f) * 0.55f;
            c[1] = c[1] * 0.45f + (0xf0 / 255.0f) * 0.55f;
            c[2] = c[2] * 0.45f + (0x50 / 255.0f) * 0.55f;
        }
        for (j = 0; j < 3; j++)
        {
            f32 x = q[j] + (q[j] >= 0.0f ? 0.5f : -0.5f);

            s_pos[i][j] = (s16) (x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x);
            s_col[i][j] = (u8) (c[j] >= 1.0f ? 255 : c[j] <= 0.0f ? 0 : (s32) (c[j] * 255.0f + 0.5f));
        }
    }

    b = batches;
    for (i = 0; i < nbatches; i++)
    {
        s32 nv = b[0], nt = b[1];

        for (j = 0; j < nv; j++, o++)
        {
            u16 idx = b[2 + j];

            o->v.ob[0] = s_pos[idx][0];
            o->v.ob[1] = s_pos[idx][1];
            o->v.ob[2] = s_pos[idx][2];
            o->v.flag = 0;
            o->v.tc[0] = o->v.tc[1] = 0;
            o->v.cn[0] = s_col[idx][0];
            o->v.cn[1] = s_col[idx][1];
            o->v.cn[2] = s_col[idx][2];
            o->v.cn[3] = alpha;
        }
        b += 2 + nv + nt;
    }
}

/* the page's model view and the vertex-coloured, z-buffered state */
static Gfx *gevrMeshBegin(Gfx *gdl, Mtxf *basemtx, s32 alpha)
{
    Mtx *mv = dynAllocateMatrix();

    guMtxF2L(basemtx->m, mv);
    gSPMatrix(gdl++, osVirtualToPhysical(mv), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPPipeSync(gdl++);
    gSPClearGeometryMode(gdl++, G_LIGHTING | G_FOG | G_CULL_BOTH | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK);
    gSPTexture(gdl++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetCombineMode(gdl++, G_CC_SHADE, G_CC_SHADE);   /* the vertex alpha fades them with the page */
    if (alpha >= 0xff)
    {
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    }
    else
    {
        gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    }
    return gdl;
}

static Gfx *gevrPadRender(Gfx *gdl, Mtxf *basemtx, s32 alpha, const GevrPadState *st);
static s32 gevrPadShown(GevrPadState *st);
#ifdef GEVR_FLAT
static s32 gevrKbmShown(void);
static Gfx *gevrKbmRender(Gfx *gdl, Mtxf *basemtx, s32 alpha);
static Gfx *gevrKbmDrawLabels(Gfx *gdl);
#endif

Gfx *gevrTouchRender(Gfx *gdl, Mtxf *basemtx, s32 alpha)
{
    GevrPadState pad;

    alpha = alpha < 0 ? 0 : alpha > 0xff ? 0xff : alpha;
#ifdef GEVR_FLAT
    if (gevrKbmShown())
    {
        return gevrKbmRender(gdl, basemtx, alpha);
    }
#endif
    if (gevrPadShown(&pad))
    {
        return gevrPadRender(gdl, basemtx, alpha, &pad);
    }
    return gevrTouchPairRender(gdl, basemtx, alpha);
}

/* The Touch pair itself, whatever the player holds: the Apple Watch's Controls page asks for it by
 * name (GEVR_COMP_MODEL_TOUCH), and the pad's mesh is past what the watch takes. */
Gfx *gevrTouchPairRender(Gfx *gdl, Mtxf *basemtx, s32 alpha)
{
    s32 kind;
    const GevrTouchModel *model;
    GevrTouchPad pads[2];
    GevrTouchPose pose[GEVR_TOUCH_PARTS];
    s32 side;

    kind = gevrTouchKind();
    model = &gevrTouchModels[kind];
    gevrTouchReadPads(pads);
    gdl = gevrMeshBegin(gdl, basemtx, alpha);

    for (side = 0; side < 2; side++)
    {
        const GevrTouchMesh *m = &model->side[side];

        if (m->nverts > GEVR_TOUCH_MAXVERTS)
        {
            sysLogPrintf(LOG_ERROR, "touch: %s has %d vertices a side, room for %d", model->name, m->nverts, GEVR_TOUCH_MAXVERTS);
            continue;
        }
        if (!s_dl[kind][side])
        {
            gevrTouchBuild(m, kind, side);
            if (!s_dl[kind][side])
            {
                continue;
            }
        }
        gevrTouchPoses(m, &pads[side], pose);
        gevrMeshLight(m->verts, m->nverts, m->batches, m->nbatches, pose, GEVR_TOUCH_PARTS, basemtx, s_vtx[kind][side], alpha);
        gSPDisplayList(gdl++, osVirtualToPhysical(s_dl[kind][side]));
    }
    gDPPipeSync(gdl++);
    return gdl;
}

/* ------------------------------------------------------------ the lists */

typedef struct {
    const char *name;
    const char *action;
    s32 lit;
} GevrTouchRow;

/*
 * Everything a row can say a control does. The lists are laid out for the
 * widest of these, so no state runs a line off the page.
 */
static const char *const s_gevrTouchActions[] = {
    "Fire", "Detonate", "-", "Aim", "Aim / use", "Throw", "Sight", "Grab", "Hold gun",
    "Move", "Crouch", "Turn", "Action", "Weapon", "Hand item", "Pause",
};

/*
 * What each control of a physical controller does now, from port/src/input.c
 * and the VR settings, so a change on the watch's VR page shows here at once:
 *  - triggers fire; in stereo the off hand's fires what that hand holds and
 *    does nothing with it empty, and GoldenEye X's remote mines out take it;
 *  - the gun hand's (the right, or the left when left-handed) grip aims, and
 *    with Grip use on uses doors and switches it is at; in stereo the off
 *    hand's shows its gun's sight while it holds one (issue #37), and empty
 *    takes the gestures that are on (holster, use, pickup, mine re-grab, body
 *    slots) and holds the gun two-handed - only that with them all off. With
 *    Motion throwing a grip throws what its hand holds that throws. On the
 *    screen both grips aim;
 *  - A/X: weapons (in stereo the off hand's lower button picks that hand's
 *    item), B/Y: action. The move stick is the off hand's unless Swap
 *    sticks; Menu is always the left controller's.
 */
static s32 gevrTouchRows(s32 phys, const GevrTouchPad *pad, GevrTouchRow rows[6])
{
    const s32 stereo = VrPlayMode != 0;
    const s32 gun = phys == (VrLeftHandedMode ? 0 : 1);
    const s32 moveStick = phys == (((VrSwapJoysticks != 0) != (VrLeftHandedMode != 0)) ? 1 : 0);
    const s32 click = (pad->buttons & 8) != 0;
    const s32 throws = g_CurrentPlayer != NULL && VrMotionThrowing
        && gevrIsThrowable(getCurrentPlayerWeaponId(gun ? GUNRIGHT : GUNLEFT));
    s32 n = 0;

    rows[n].name = "Trigger";
    rows[n].action = gun ? "Fire" : gevrGexMineDetonates() ? "Detonate" : !stereo || gevrDualWielding() ? "Fire" : "-";
    rows[n++].lit = pad->trigger >= 0.5f;
    rows[n].name = "Grip";
    if (!stereo)
    {
        rows[n].action = "Aim";
    }
    else if (throws)
    {
        rows[n].action = "Throw";
    }
    else if (gun)
    {
        rows[n].action = VrGestureGripUse || gevrHandReloadGripUse() ? "Aim / use" : "Aim";
    }
    else
    {
        rows[n].action = gevrDualWielding() ? "Sight" : "Grab";
    }
    rows[n++].lit = pad->grip >= 0.5f;
    rows[n].name = "Stick";
    rows[n].action = !moveStick ? "Turn" : click && stereo ? "Crouch" : "Move";
    rows[n++].lit = click || pad->stickx * pad->stickx + pad->sticky * pad->sticky > 0.09f;
    rows[n].name = phys ? "B" : "Y";
    rows[n].action = "Action";
    rows[n++].lit = (pad->buttons & 2) != 0;
    rows[n].name = phys ? "A" : "X";
    rows[n].action = gun || !stereo ? "Weapon" : "Hand item";
    rows[n++].lit = (pad->buttons & 1) != 0;
    if (phys == 0)
    {
        rows[n].name = "Menu";
        rows[n].action = "Pause";
        rows[n++].lit = (pad->buttons & 4) != 0;
    }
    return n;
}

static s32 gevrTouchTextWidth(const char *text)
{
    s32 height, width;

    textMeasure(&height, &width, (char *) text, ptrFontBankGothicChars, ptrFontBankGothic, 10);
    return width;
}

/* a list of rows under the left (phys 0) or right half of the page */
static Gfx *gevrTouchDrawList(Gfx *gdl, s32 phys, const GevrTouchRow *rows, s32 n, s32 actionw, s32 pitch)
{
    s32 namew = 0;
    s32 i;

    {
        s32 x, width;

        for (i = 0; i < n; i++)
        {
            s32 w = gevrTouchTextWidth(rows[i].name);

            namew = w > namew ? w : namew;
        }
        /* each list where it stands under its controller, unless its widest
         * line would cross the middle (left) or the page's edge (right) */
        width = namew + GEVR_TOUCH_NAME_GAP + actionw;
        if (phys == 0)
        {
            x = GEVR_TOUCH_LEFT_X + width > GEVR_TOUCH_LEFT_EDGE ? GEVR_TOUCH_LEFT_EDGE - width : GEVR_TOUCH_LEFT_X;
            x = x < GEVR_TOUCH_MIN_X ? GEVR_TOUCH_MIN_X : x;
        }
        else
        {
            x = GEVR_TOUCH_RIGHT_X + width > GEVR_TOUCH_RIGHT_EDGE ? GEVR_TOUCH_RIGHT_EDGE - width : GEVR_TOUCH_RIGHT_X;
        }
        for (i = 0; i < n; i++)
        {
            const s32 y = GEVR_TOUCH_ROW_Y + i * pitch;

            /* held: white and outlined, as the N64 controller's labels light */
            if (rows[i].lit)
            {
                gdl = draw_options_labels(gdl, x, y, (char *) rows[i].name, -1, 1, 0x7000A0, 0, 0, 0x3000B0, 0);
                gdl = draw_options_labels(gdl, x + namew + GEVR_TOUCH_NAME_GAP, y, (char *) rows[i].action, -1, 1, 0x7000A0, 0, 0, 0x3000B0, 0);
            }
            else
            {
                /* the control in the N64 labels' green, what it does brighter */
                gdl = draw_options_labels(gdl, x, y, (char *) rows[i].name, 0x00AA00B0, 0, -1, 0, 0, 0x3000B0, 0);
                gdl = draw_options_labels(gdl, x + namew + GEVR_TOUCH_NAME_GAP, y, (char *) rows[i].action, 0x00FF00B0, 0, -1, 0, 0, 0x3000B0, 0);
            }
        }
    }
    return gdl;
}

static Gfx *gevrPadDrawLabels(Gfx *gdl, const GevrPadState *st);

Gfx *gevrTouchDrawLabels(Gfx *gdl)
{
    GevrTouchPad pads[2];
    GevrTouchRow rows[6];
    GevrPadState pad;
    s32 actionw = 0;
    s32 phys, i;

#ifdef GEVR_FLAT
    if (gevrKbmShown())
    {
        return gevrKbmDrawLabels(gdl);
    }
#endif
    if (gevrPadShown(&pad))
    {
        return gevrPadDrawLabels(gdl, &pad);
    }
    gevrTouchReadPads(pads);
    gdl = microcode_constructor(gdl);
    for (i = 0; i < (s32) ARRAYCOUNT(s_gevrTouchActions); i++)
    {
        s32 w = gevrTouchTextWidth(s_gevrTouchActions[i]);

        actionw = w > actionw ? w : actionw;
    }
    for (phys = 0; phys < 2; phys++)
    {
        gdl = gevrTouchDrawList(gdl, phys, rows, gevrTouchRows(phys, &pads[phys], rows), actionw, GEVR_TOUCH_ROW_PITCH);
    }
    return gdl;
}

/* ------------------------------------------------------------ the 360 pad */

/* SDL_GameControllerButton's numbers (inputWatchPadState's bits) */
enum {
    PAD_A, PAD_B, PAD_X, PAD_Y, PAD_BACK, PAD_GUIDE, PAD_START, PAD_LSTICK, PAD_RSTICK,
    PAD_LSHOULDER, PAD_RSHOULDER, PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT,
    PAD_LTRIGGER = 30, PAD_RTRIGGER = 31   /* the binds' numbers for the triggers (VK_JOY1_LTRIG) */
};
#define PADBIT(b) (1u << (b))

static Vtx *s_padVtx[MAX_PLAYER_COUNT];
static Gfx *s_padDl[MAX_PLAYER_COUNT];

/* The pad in place of the Touch controllers: while the player has one connected. */
static s32 gevrPadShown(GevrPadState *st)
{
    static s32 logged = -1;
    const s32 player = g_CurrentPlayer != NULL ? get_cur_playernum() : 0;
    unsigned int buttons = 0;
    const s32 on = inputWatchPadState(player, st->sticks, st->triggers, &buttons) != 0;

    st->buttons = buttons;
    if (on != logged)
    {
        sysLogPrintf(LOG_NOTE, "watch controls: %s", on ? "the 360 pad (a gamepad is connected)" : "the Touch controllers");
        logged = on;
    }
    return on;
}

/* a stick's or the d-pad's tilt about its foot (the Touch stick's), pushed in by in */
static void gevrPadTilt(GevrTouchPose *pp, const GevrTouchPart *part, f32 x, f32 y, f32 angle, f32 in)
{
    const f32 *r = part->axis, *f = part->axis2;
    f32 a[3][3], b[3][3], up[3];
    s32 j;

    up[0] = r[1] * f[2] - r[2] * f[1];
    up[1] = r[2] * f[0] - r[0] * f[2];
    up[2] = r[0] * f[1] - r[1] * f[0];
    gevrTouchRot(a, f, x * angle);
    gevrTouchRot(b, r, -y * angle);
    gevrTouchMul(pp->r, a, b);
    for (j = 0; j < 3; j++)
    {
        pp->t[j] = -up[j] * in;
    }
}

static void gevrPadPoses(const GevrPadMesh *m, const GevrPadState *st, GevrTouchPose pose[GEVR_PAD_PARTS])
{
    static const f32 none[3] = { 0.0f, 0.0f, 0.0f };
    static const s8 buttonOf[GEVR_PAD_PARTS] = {
        -1, -1, -1, PAD_LSHOULDER, PAD_RSHOULDER, -1, -1, -1,
        PAD_A, PAD_B, PAD_X, PAD_Y, PAD_BACK, PAD_START, PAD_GUIDE,
    };
    const u32 bt = st->buttons;
    s32 i, j;

    for (i = 0; i < GEVR_PAD_PARTS; i++)
    {
        const GevrTouchPart *part = &m->parts[i];
        GevrTouchPose *pp = &pose[i];

        gevrTouchRot(pp->r, none, 0.0f);
        for (j = 0; j < 3; j++)
        {
            pp->piv[j] = part->pivot[j];
            pp->t[j] = 0.0f;
        }
        pp->lit = 0;
        switch (i)
        {
            case GEVR_PAD_BODY:
                break;
            case GEVR_PAD_LT:
            case GEVR_PAD_RT:   /* the tip swings back toward the player */
            {
                const f32 pull = st->triggers[i == GEVR_PAD_RT];

                gevrTouchRot(pp->r, part->axis, -pull * gevrPadTriggerAngle);
                pp->lit = pull >= 0.5f;
                break;
            }
            case GEVR_PAD_LSTICK:
            case GEVR_PAD_RSTICK:
            {
                const s32 k = i == GEVR_PAD_RSTICK;
                const f32 x = st->sticks[k * 2], y = st->sticks[k * 2 + 1];
                const s32 click = (bt & PADBIT(PAD_LSTICK + k)) != 0;

                gevrPadTilt(pp, part, x, y, gevrPadStickAngle, click ? gevrPadStickTravel : 0.0f);
                pp->lit = click || x * x + y * y > 0.09f;
                break;
            }
            case GEVR_PAD_DPAD:
            {
                const f32 x = (f32) (((bt & PADBIT(PAD_DRIGHT)) != 0) - ((bt & PADBIT(PAD_DLEFT)) != 0));
                const f32 y = (f32) (((bt & PADBIT(PAD_DUP)) != 0) - ((bt & PADBIT(PAD_DDOWN)) != 0));

                gevrPadTilt(pp, part, x, y, gevrPadDpadAngle, 0.0f);
                pp->lit = x != 0.0f || y != 0.0f;
                break;
            }
            default:
                if (buttonOf[i] >= 0 && (bt & PADBIT(buttonOf[i])))
                {
                    const f32 travel = (i == GEVR_PAD_LB || i == GEVR_PAD_RB) ? gevrPadBumperTravel : gevrPadButtonTravel;

                    for (j = 0; j < 3; j++)
                    {
                        pp->t[j] = part->axis[j] * travel;
                    }
                    pp->lit = 1;
                }
                break;
        }
    }
}

static Gfx *gevrPadRender(Gfx *gdl, Mtxf *basemtx, s32 alpha, const GevrPadState *st)
{
    const GevrPadMesh *m = &gevrPad360Mesh;
    GevrTouchPose pose[GEVR_PAD_PARTS];
    /* each player's own: the lists run after every view is built, so in split screen two
     * watches on this page would both show the last one's sticks and buttons */
    const s32 who = g_CurrentPlayer != NULL ? get_cur_playernum() : 0;

    if (m->nverts > GEVR_TOUCH_MAXVERTS)
    {
        sysLogPrintf(LOG_ERROR, "touch: the 360 pad has %d vertices, room for %d", m->nverts, GEVR_TOUCH_MAXVERTS);
        return gdl;
    }
    if (!s_padDl[who])
    {
        s_padDl[who] = gevrMeshBuild(m->batches, m->nbatches, m->nstream, &s_padVtx[who], "360 pad");
        if (!s_padDl[who])
        {
            return gdl;
        }
    }
    gdl = gevrMeshBegin(gdl, basemtx, alpha);
    gevrPadPoses(m, st, pose);
    gevrMeshLight(m->verts, m->nverts, m->batches, m->nbatches, pose, GEVR_PAD_PARTS, basemtx, s_padVtx[who], alpha);
    gSPDisplayList(gdl++, osVirtualToPhysical(s_padDl[who]));
    gDPPipeSync(gdl++);
    return gdl;
}

/* ------------------------------------------------------------ the pad's lists */

typedef struct {
    char name[16];
    char action[32];
    s32 lit;
} GevrPadRow;

/* word, Title-cased, from GoldenEye's text (the N64 page's "FIRE\n" or "fire") */
static void gevrPadCopyWord(char *out, s32 size, const char *text)
{
    s32 n = 0;

    for (; text && *text && *text != '\n' && n < size - 1; text++)
    {
        char c = *text;

        if (c >= 'A' && c <= 'Z' && n > 0 && out[n - 1] != ' ' && out[n - 1] != '/')
        {
            c += 'a' - 'A';
        }
        else if (c >= 'a' && c <= 'z' && (n == 0 || out[n - 1] == ' ' || out[n - 1] == '/'))
        {
            c -= 'a' - 'A';
        }
        out[n++] = c;
    }
    while (n > 0 && out[n - 1] == ' ')
    {
        n--;
    }
    out[n] = '\0';
}

/* the N64 page's word for its slot (game_control_styles: 1 A, 2 B, 3 Z, 4 R,
 * 5 L, 6 C up/down, 7 C left/right, 8 START, 9 the stick) in the player's style */
static void gevrPadStyleWord(char *out, s32 size, s32 slot)
{
    s32 style = g_CurrentPlayer != NULL ? cur_player_get_control_type() : 0;

    style = style < 0 || style > 7 ? 0 : style;
    gevrPadCopyWord(out, size, (const char *) langGet(game_control_styles[style * 10 + slot]));
}

/* what a control does in play, in the N64 page's words where it is an N64
 * button; 0 for one play never reads (the menus', a spectator's) */
static s32 gevrPadCkWord(u32 ck, char *out, s32 size)
{
    s32 slot;

    switch (ck)
    {
        case CK_A: slot = 1; break;
        case CK_PREV_WEAPON: gevrPadCopyWord(out, size, "Prev weapon"); return 1;
        case CK_B: slot = 2; break;
        case CK_ZTRIG: slot = 3; break;
        case CK_RTRIG: slot = 4; break;
        case CK_LTRIG: slot = 5; break;
        case CK_C_U: case CK_C_D: slot = 6; break;
        case CK_C_L: case CK_C_R: slot = 7; break;
        case CK_START: slot = 8; break;
        case CK_STICK_XNEG: case CK_STICK_XPOS: case CK_STICK_YNEG: case CK_STICK_YPOS: slot = 9; break;
        case CK_CROUCH: gevrPadCopyWord(out, size, "Crouch"); return 1;
        case CK_TALK: gevrPadCopyWord(out, size, "Talk"); return 1;
        case CK_DROP_WEAPON: gevrPadCopyWord(out, size, "Drop"); return 1;
        case CK_VIEW: gevrPadCopyWord(out, size, "View"); return 1;
        case CK_RESTART: gevrPadCopyWord(out, size, "Restart"); return 1;
        default: return 0;
    }
    gevrPadStyleWord(out, size, slot);
    return 1;
}

/* add word to a " / " list of words, once */
static void gevrPadAddWord(char *list, s32 size, const char *word)
{
    const s32 len = (s32) strlen(list);

    if (!word[0] || strstr(list, word))
    {
        return;
    }
    if (len == 0)
    {
        strncpy(list, word, size - 1);
        list[size - 1] = '\0';
        return;
    }
    if (len + 3 + (s32) strlen(word) < size)
    {
        strcat(list, " / ");
        strcat(list, word);
    }
}

/* the flat screen: what the player's binds put on these pad buttons */
static void gevrPadBindWords(s32 player, const s32 *buttons, s32 nbuttons, char *out, s32 size)
{
    s32 b, i;

    out[0] = '\0';
    for (b = 0; b < nbuttons; b++)
    {
        unsigned int cks[8];
        const s32 n = inputPadButtonCks(player, buttons[b], cks, 8);

        for (i = 0; i < n; i++)
        {
            char word[24];

            if (gevrPadCkWord(cks[i], word, sizeof(word)))
            {
                gevrPadAddWord(out, size, word);
            }
        }
    }
}

static void gevrPadRow(GevrPadRow *rows, s32 *n, const char *name, const char *action, s32 lit)
{
    s32 i;

    if (!action[0])
    {
        return;   /* nothing on it: no row */
    }
    for (i = 0; i < *n; i++)
    {
        /* a button doing what one already listed shares its row (A / X) */
        if (!strcmp(rows[i].action, action) && strlen(rows[i].name) == 1 && strlen(name) == 1)
        {
            gevrPadAddWord(rows[i].name, sizeof(rows[i].name), name);
            rows[i].lit |= lit;
            return;
        }
    }
    if (*n >= GEVR_PAD_ROWS)
    {
        static s32 told;

        if (!told)
        {
            told = 1;
            sysLogPrintf(LOG_WARNING, "watch controls: no room for a row: %s, %s", name, action);
        }
        return;
    }
    strncpy(rows[*n].name, name, sizeof(rows[*n].name) - 1);
    rows[*n].name[sizeof(rows[*n].name) - 1] = '\0';
    strncpy(rows[*n].action, action, sizeof(rows[*n].action) - 1);
    rows[*n].action[sizeof(rows[*n].action) - 1] = '\0';
    rows[*n].lit = lit;
    (*n)++;
}

/*
 * The flat screen's lists, from the player's binds (input.c's defaults or
 * their own): the left half's controls on the left, the right's on the right.
 * The sticks are input.c inputFlatPadSticks's: the move stick walks and
 * strafes on the C buttons, the other is the game's stick.
 */
static void gevrPadFlatRows(const GevrPadState *st, GevrPadRow rows[2][GEVR_PAD_ROWS], s32 n[2])
{
    const s32 player = g_CurrentPlayer != NULL ? get_cur_playernum() : 0;
    const u32 bt = st->buttons;
    const s32 moveLeft = inputControllerGetSticksSwapped(inputPlayerSlot(player)) != 0;
    char word[32], c6[24], c7[24], stick[24];
    s32 k;
    static const s32 lt[] = { PAD_LTRIGGER }, rt[] = { PAD_RTRIGGER }, lb[] = { PAD_LSHOULDER }, rb[] = { PAD_RSHOULDER };
    static const s32 ls[] = { PAD_LSTICK }, rs[] = { PAD_RSTICK }, dpad[] = { PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT };
    static const s32 start[] = { PAD_START }, back[] = { PAD_BACK };
    static const struct { const char *name; s32 button; } face[] = {
        { "A", PAD_A }, { "X", PAD_X }, { "B", PAD_B }, { "Y", PAD_Y },
    };

    n[0] = n[1] = 0;
    gevrPadStyleWord(c6, sizeof(c6), 6);
    gevrPadStyleWord(c7, sizeof(c7), 7);
    gevrPadStyleWord(stick, sizeof(stick), 9);
    word[0] = '\0';
    gevrPadAddWord(word, sizeof(word), c6);
    gevrPadAddWord(word, sizeof(word), c7);

    for (k = 0; k < 2; k++)
    {
        const f32 x = st->sticks[k * 2], y = st->sticks[k * 2 + 1];
        GevrPadRow *r = rows[k];
        char act[32];

        gevrPadBindWords(player, k ? rt : lt, 1, act, sizeof(act));
        gevrPadRow(r, &n[k], k ? "RT" : "LT", act, st->triggers[k] >= 0.5f);
        gevrPadBindWords(player, k ? rb : lb, 1, act, sizeof(act));
        gevrPadRow(r, &n[k], k ? "RB" : "LB", act, (bt & PADBIT(k ? PAD_RSHOULDER : PAD_LSHOULDER)) != 0);
        gevrPadRow(r, &n[k], k ? "R stick" : "L stick", (k == 0) == moveLeft ? word : stick, x * x + y * y > 0.09f);
        gevrPadBindWords(player, k ? rs : ls, 1, act, sizeof(act));
        gevrPadRow(r, &n[k], k ? "R click" : "L click", act, (bt & PADBIT(k ? PAD_RSTICK : PAD_LSTICK)) != 0);
    }
    {
        char act[32];

        gevrPadBindWords(player, dpad, 4, act, sizeof(act));
        gevrPadRow(rows[0], &n[0], "D-pad", act, (bt & (PADBIT(PAD_DUP) | PADBIT(PAD_DDOWN) | PADBIT(PAD_DLEFT) | PADBIT(PAD_DRIGHT))) != 0);
        gevrPadBindWords(player, start, 1, act, sizeof(act));
        gevrPadRow(rows[0], &n[0], "Start", act, (bt & PADBIT(PAD_START)) != 0);
        gevrPadBindWords(player, back, 1, act, sizeof(act));
        gevrPadRow(rows[0], &n[0], "Back", act, (bt & PADBIT(PAD_BACK)) != 0);
    }
    for (k = 0; k < (s32) ARRAYCOUNT(face); k++)
    {
        char act[32];

        gevrPadBindWords(player, &face[k].button, 1, act, sizeof(act));
        gevrPadRow(rows[1], &n[1], face[k].name, act, (bt & PADBIT(face[k].button)) != 0);
    }
}

/*
 * In the headset the pad plays as a Touch pair (vr_input.cpp gevrPadAsTouch):
 * the triggers are the triggers, the bumpers the grips, X and Y the left
 * controller's, A and B the right's, Start and Back its Menu. The Touch
 * lists' words, under the pad's names.
 */
static void gevrPadVrRows(const GevrPadState *st, GevrPadRow rows[2][GEVR_PAD_ROWS], s32 n[2])
{
    s32 phys, i;

    for (phys = 0; phys < 2; phys++)
    {
        GevrTouchPad tp;
        GevrTouchRow tr[6];
        s32 tn;
        const u32 bt = st->buttons;

        tp.trigger = st->triggers[phys];
        tp.grip = (bt & PADBIT(phys ? PAD_RSHOULDER : PAD_LSHOULDER)) ? 1.0f : 0.0f;
        tp.stickx = st->sticks[phys * 2];
        tp.sticky = st->sticks[phys * 2 + 1];
        tp.buttons = phys ? (((bt & PADBIT(PAD_A)) ? 1 : 0) | ((bt & PADBIT(PAD_B)) ? 2 : 0) | ((bt & PADBIT(PAD_RSTICK)) ? 8 : 0))
                          : (((bt & PADBIT(PAD_X)) ? 1 : 0) | ((bt & PADBIT(PAD_Y)) ? 2 : 0)
                             | ((bt & (PADBIT(PAD_START) | PADBIT(PAD_BACK))) ? 4 : 0) | ((bt & PADBIT(PAD_LSTICK)) ? 8 : 0));
        tn = gevrTouchRows(phys, &tp, tr);
        n[phys] = 0;
        for (i = 0; i < tn; i++)
        {
            const char *name = tr[i].name;

            if (!strcmp(name, "Trigger"))
            {
                name = phys ? "RT" : "LT";
            }
            else if (!strcmp(name, "Grip"))
            {
                name = phys ? "RB" : "LB";
            }
            else if (!strcmp(name, "Stick"))
            {
                name = phys ? "R stick" : "L stick";
            }
            else if (!strcmp(name, "Menu"))
            {
                name = "Start";
            }
            gevrPadRow(rows[phys], &n[phys], name, tr[i].action, tr[i].lit);
        }
    }
}

/* two lists under the page's drawing, their columns shared */
static Gfx *gevrPadDrawLists(Gfx *gdl, const GevrPadRow rows[2][GEVR_PAD_ROWS], const s32 n[2])
{
    GevrTouchRow tr[GEVR_PAD_ROWS];
    const s32 most = n[0] > n[1] ? n[0] : n[1];
    const s32 pitch = most > 7 ? GEVR_PAD_ROW_PITCH_8 : most > 6 ? GEVR_PAD_ROW_PITCH : GEVR_TOUCH_ROW_PITCH;
    s32 actionw = 0;
    s32 phys, i;

    gdl = microcode_constructor(gdl);
    for (phys = 0; phys < 2; phys++)
    {
        for (i = 0; i < n[phys]; i++)
        {
            const s32 w = gevrTouchTextWidth(rows[phys][i].action);

            actionw = w > actionw ? w : actionw;
        }
    }
    for (phys = 0; phys < 2; phys++)
    {
        for (i = 0; i < n[phys]; i++)
        {
            tr[i].name = rows[phys][i].name;
            tr[i].action = rows[phys][i].action;
            tr[i].lit = rows[phys][i].lit;
        }
        gdl = gevrTouchDrawList(gdl, phys, tr, n[phys], actionw, pitch);
    }
    return gdl;
}

static Gfx *gevrPadDrawLabels(Gfx *gdl, const GevrPadState *st)
{
    GevrPadRow rows[2][GEVR_PAD_ROWS];
    s32 n[2];
#ifdef GEVR_FLAT
    const s32 vr = g_gevrStereo != 0;
#else
    const s32 vr = 1;
#endif

    memset(rows, 0, sizeof(rows));
    if (vr)
    {
        gevrPadVrRows(st, rows, n);
    }
    else
    {
        gevrPadFlatRows(st, rows, n);
    }
    return gevrPadDrawLists(gdl, rows, n);
}

#ifdef GEVR_FLAT
/* ------------------------------------------------------------ the keyboard and mouse */

static Vtx *s_kbmVtx[MAX_PLAYER_COUNT];
static Gfx *s_kbmDl[MAX_PLAYER_COUNT];

static s32 gevrKbmPlayer(void)
{
    return g_CurrentPlayer != NULL ? get_cur_playernum() : 0;
}

/* The keyboard and mouse: while their player pressed something on them last. */
static s32 gevrKbmShown(void)
{
    static s32 logged = -1;
    const s32 on = !g_gevrStereo && inputWatchKeyboard(gevrKbmPlayer());

    if (on != logged)
    {
        if (on)
        {
            sysLogPrintf(LOG_NOTE, "watch controls: the keyboard and mouse");
        }
        logged = on;
    }
    return on;
}

static Gfx *gevrKbmRender(Gfx *gdl, Mtxf *basemtx, s32 alpha)
{
    static const f32 none[3] = { 0.0f, 0.0f, 0.0f };
    const GevrKbmMesh *m = &gevrKbmMesh;
    GevrTouchPose pose[GEVR_KBM_PARTS];
    const s32 who = gevrKbmPlayer();   /* each player's own buffer, as the pad's */
    Mtxf base = *basemtx;
    s32 i, j;

    if (m->nverts > GEVR_TOUCH_MAXVERTS)
    {
        sysLogPrintf(LOG_ERROR, "touch: the keyboard has %d vertices, room for %d", m->nverts, GEVR_TOUCH_MAXVERTS);
        return gdl;
    }
    if (!s_kbmDl[who])
    {
        s_kbmDl[who] = gevrMeshBuild(m->batches, m->nbatches, m->nstream, &s_kbmVtx[who], "keyboard and mouse");
        if (!s_kbmDl[who])
        {
            return gdl;
        }
    }
    for (i = 0; i < GEVR_KBM_PARTS; i++)
    {
        GevrTouchPose *pp = &pose[i];
        const s32 key = i - GEVR_KBM_KEYS;
        const f32 travel = key >= 0 ? gevrKbmKeyTravel : i == GEVR_KBM_WHEEL ? 0.0f : gevrKbmMouseTravel;

        switch (i)
        {
            case GEVR_KBM_BODY: pp->lit = 0; break;
            case GEVR_KBM_LMB: pp->lit = inputWatchKeyHeld(VK_MOUSE_LEFT); break;
            case GEVR_KBM_RMB: pp->lit = inputWatchKeyHeld(VK_MOUSE_RIGHT); break;
            case GEVR_KBM_WHEEL:
                pp->lit = inputWatchKeyHeld(VK_MOUSE_MIDDLE) || inputWatchKeyHeld(VK_MOUSE_WHEEL_UP)
                    || inputWatchKeyHeld(VK_MOUSE_WHEEL_DN);
                break;
            default:
                pp->lit = inputWatchKeyHeld(gevrKbmKeyCodes[key][0]) || inputWatchKeyHeld(gevrKbmKeyCodes[key][1]);
                break;
        }
        gevrTouchRot(pp->r, none, 0.0f);
        for (j = 0; j < 3; j++)
        {
            pp->piv[j] = 0.0f;
            pp->t[j] = pp->lit ? m->down[j] * travel : 0.0f;
        }
    }
    /* the model's units are finer than the page's (its letters are small) */
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            base.m[i][j] /= gevrKbmFine;
        }
    }
    gdl = gevrMeshBegin(gdl, &base, alpha);
    gevrMeshLight(m->verts, m->nverts, m->batches, m->nbatches, pose, GEVR_KBM_PARTS, &base, s_kbmVtx[who], alpha);
    gSPDisplayList(gdl++, osVirtualToPhysical(s_kbmDl[who]));
    gDPPipeSync(gdl++);
    return gdl;
}

/* a key or mouse button's short name: the settings' (input.c), less the side of a
 * modifier the board has two of */
static const char *gevrKbmKeyName(u32 vk)
{
    const char *name = inputGetKeyDisplayName(vk);

    switch (vk)
    {
        case VK_LSHIFT: case VK_RSHIFT: return "Shift";
        case VK_LCTRL: case VK_RCTRL: return "Ctrl";
        case VK_LALT: return "Alt";
        case VK_MOUSE_WHEEL_UP: case VK_MOUSE_WHEEL_DN: return "Wheel";
        default: return name;
    }
}

/* the keys (mouse 0) or the mouse's buttons (1) the player's binds give these controls,
 * "E / R"; four single letters or the arrows by their usual names. lit: one is held */
static void gevrKbmNames(s32 player, const u32 *cks, s32 ncks, s32 mouse, char *out, s32 size, s32 *lit)
{
    s32 c, i, letters = 0, arrows = 0, count = 0;
    char word[8];

    out[0] = '\0';
    *lit = 0;
    for (c = 0; c < ncks; c++)
    {
        unsigned int vks[8];
        const s32 n = inputCkKeys(player, cks[c], vks, 8);
        s32 first = 1;

        for (i = 0; i < n; i++)
        {
            const char *name = gevrKbmKeyName(vks[i]);

            if ((vks[i] >= VK_MOUSE_BEGIN) != mouse)
            {
                continue;
            }
            *lit |= inputWatchKeyHeld(vks[i]);
            if (first && ncks == 4)
            {
                letters += strlen(name) == 1;
                arrows += !strcmp(name, "Up") || !strcmp(name, "Down") || !strcmp(name, "Left") || !strcmp(name, "Right");
                word[c] = name[0];
            }
            first = 0;
            count++;
            gevrPadAddWord(out, size, name);
        }
    }
    if (ncks == 4 && count >= 4 && letters == 4)
    {
        word[4] = '\0';
        strcpy(out, word);
    }
    else if (ncks == 4 && count >= 4 && arrows == 4)
    {
        strcpy(out, "Arrows");
    }
}

/* the lists, from the player's binds: the keyboard's on the left, the mouse's on the right
 * and under them what more the keyboard does */
static Gfx *gevrKbmDrawLabels(Gfx *gdl)
{
    /* the usual hand's order: WASD reads forward, left, back, right */
    static const struct { u32 cks[4]; s32 n; } keys[] = {
        { { CK_C_U, CK_C_L, CK_C_D, CK_C_R }, 4 },
        { { CK_STICK_YPOS, CK_STICK_XNEG, CK_STICK_YNEG, CK_STICK_XPOS }, 4 },
        { { CK_A, CK_PREV_WEAPON }, 2 },
        { { CK_B }, 1 },
        { { CK_CROUCH }, 1 },
        { { CK_START }, 1 },
        { { CK_TALK }, 1 },
        { { CK_DROP_WEAPON }, 1 },
        { { CK_VIEW }, 1 },
    };
    static const struct { u32 cks[4]; s32 n; } buttons[] = {
        { { CK_ZTRIG }, 1 }, { { CK_RTRIG }, 1 }, { { CK_A, CK_PREV_WEAPON }, 2 }, { { CK_B }, 1 },
        { { CK_LTRIG }, 1 }, { { CK_CROUCH }, 1 },
    };
    const s32 player = gevrKbmPlayer();
    GevrPadRow rows[2][GEVR_PAD_ROWS];
    s32 n[2] = { 0, 0 };
    char name[16], act[32];
    s32 i, lit;

    memset(rows, 0, sizeof(rows));
    gevrPadRow(rows[1], &n[1], "Mouse", "Look", 0);
    for (i = 0; i < (s32) ARRAYCOUNT(buttons); i++)
    {
        gevrKbmNames(player, buttons[i].cks, buttons[i].n, 1, name, sizeof(name), &lit);
        if (name[0] && gevrPadCkWord(buttons[i].cks[0], act, sizeof(act)))
        {
            gevrPadRow(rows[1], &n[1], name, act, lit);
        }
    }
    for (i = 0; i < (s32) ARRAYCOUNT(keys); i++)
    {
        const s32 side = n[0] < 6 ? 0 : 1;   /* past six, under the mouse's (a seventh here would meet the page's round edge) */

        gevrKbmNames(player, keys[i].cks, keys[i].n, 0, name, sizeof(name), &lit);
        if (!name[0])
        {
            continue;
        }
        act[0] = '\0';
        if (i == 0)
        {
            char c7[24];

            gevrPadStyleWord(act, sizeof(act), 6);
            gevrPadStyleWord(c7, sizeof(c7), 7);
            gevrPadAddWord(act, sizeof(act), c7);
        }
        else
        {
            gevrPadCkWord(keys[i].cks[0], act, sizeof(act));
        }
        gevrPadRow(rows[side], &n[side], name, act, lit);
    }
    return gevrPadDrawLists(gdl, rows, n);
}
#endif
