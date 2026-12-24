/*
 * The guns guards and other players hold, as the first-person models (user,
 * 2026-10-04, with #95's rocket launcher): the third-person Pchr* models a chr
 * holds are a few dozen triangles each, and the launcher's is an open tube
 * with no rocket.
 * The first-person G* models the watch and the weapon wheel show are three to
 * six times the detail, authored in the same units. Each is drawn in the hand
 * the Pchr model would be (propobj.c chrRenderHeldWeapon), fitted once to the
 * Pchr model's box, posed as the watch poses it (gunfire.c
 * set_enviro_fog_for_items_in_solo_watch_menu: hands and sleeve hidden), and a
 * launcher carries the rocket the first-person view shows (gun.c
 * gunUpdateAttachedRocket's PROP_CHRROCKET at the muzzle) until its holder
 * fires. Guards (solo, and co-op's host-run ones) and other players online.
 *
 * Drawn after the body (chr.c) as the first-person gun is drawn, PropType 4
 * with the body's shade as its tint: under the body's PropType 7 a gun-lit
 * list blends toward the blood colour and its second list writes no depth.
 */

#include <ultra64.h>
#include <stdlib.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "system.h"
#include "bondview.h"
#include "chr.h"
#include "chrobjdata.h"
#include "dyn.h"
#include "gun.h"
#include "image.h"
#include "matrixmath.h"
#include "model.h"
#include "objecthandler.h"
#include "player.h"
#include "propobj.h"
#include "net_game.h"
#include "net_rules.h"

extern bool netIsActive(void);
extern void gevrBeanSetLoaded(int loaded);          /* port/src/gevr_bean.c: DAB fpRound */
extern int gevrBeanHasRound(const void *header);
extern int netGetLocalSlot(void);
extern GunModelFileRecord gitem_structs[];
extern Lights1 g_WeaponEnvmapLight;
extern void sub_GAME_7F05E978(Model *model, s32 val);
extern void sub_GAME_7F05EA94(Model *model, s32 val);
extern PROP getPropForHeldItem(ITEM_IDS item);
extern s32 modelLoad(s32 modelid);
extern int VrDetailedGuns;             /* goldeneye-vr.ini DetailedGuns */
extern s32 g_gevrHandPatchSkip;        /* gevr_handpatch.c: the hands are hidden here */
extern s32 g_gevrExtraPass;            /* lv.c: an extra view pass (the copies' own views) */
extern u32 randomGetNext(void);
extern struct ModelSkeleton skeleton_gun_kf7;

#define HG_FILES      32               /* the stage's guns, and what the body slots show */
#define HG_BUFSIZE    0x23000          /* the game's per-hand gun buffer (gun.c size_item_buffer) */
#define HG_MODELSIZE  0xF000           /* and its model region (gun.c D_80032464) */
#define HG_RW         256              /* rwdata words per instance */
#define HG_ROCKET_US  1600000          /* the launcher's reload, after its owner fires */

typedef struct
{
    s32 item;
    s32 ok;
    u8 *buf;
    struct texpool pool;
    ModelFileHeader header;
    s32 fitted;                        /* 1 fitted, -1 no fit (the Pchr model is drawn) */
    Mtxf fit;                          /* G model space to the hand's (the Pchr model's) */
    s32 centred;                       /* 1 centre found, -1 none (gevrHeldGunCentre) */
    f32 centre[3];
} HeldGunFile;

typedef struct
{
    HeldGunFile *file;
    Model model;
    u32 rw[HG_RW];
    Model rocket;
    u32 rocketrw[HG_RW];
    ChrRecord *chr;
    s32 pending;                       /* matrices built for the chr's current draw list */
    s32 rocketon;
    s32 envmap;
    u64 rockethideuntil;
} HeldGunInst;

static HeldGunFile s_files[HG_FILES];
static HeldGunInst s_inst[MAX_PLAYER_COUNT][2];

/* the body slots' own instances (gevr_bodyslots.c): a hip each, the chest, the belt */
#define HG_BODY 4
static HeldGunInst s_bodyinst[HG_BODY];

/*
 * Guards' instances, by chr: the least recently posed is reused, so a pool
 * this size outlasts every guard drawn in one frame. Only a pose takes a slot
 * (gevrHeldGunCompute): Facility rebuilds more guards' draw lists in a frame
 * than there are slots, and when each took one they evicted guards already
 * drawn. gevr_cheat.txt "hqguards" (bondview2.c) flips guards back to the
 * game's models to compare.
 */
#define HG_GUARDS 48
s32 g_gevrHeldGunGuards = TRUE;
static HeldGunInst s_guardinst[HG_GUARDS][2];
static ChrRecord *s_guardchr[HG_GUARDS];
static u64 s_guardused[HG_GUARDS];

/* ------------------------------------------------------------- the files */

/* A render-mode command in this list gets the depth compare; the rest stays. */
static void gevrHeldGunCompareDepth(ModelFileHeader *h, Gfx *list)
{
    uintptr_t at = (uintptr_t)list;
    Gfx *g = list;
    s32 n;

    /* a model's lists are segment 5 addresses into its file (bondview_r.c gevrPreloadStageGuns) */
    if ((at >> 24) == 0x05)
    {
        g = (Gfx *)((u8 *)h->Switches + (at & 0xffffff));
    }

    for (n = 0; g != NULL && n < 4096; n++, g++)
    {
        u32 w0 = (u32)g->words.w0;
        s8 op = (s8)(w0 >> 24);

        if (op == (s8)G_ENDDL)
        {
            break;
        }
        if (op == (s8)G_SETOTHERMODE_L && ((w0 >> 8) & 0xff) == G_MDSFT_RENDERMODE)
        {
            g->words.w1 |= Z_CMP;
        }
    }
}

/*
 * A first-person gun's muzzle flash (switch 1) sets its own render mode, with
 * no depth compare (0x00504340 in every gun file): the N64 draws the player's
 * gun over everything. Held by a guard or another player, it showed through
 * tree trunks and walls (user, 2026-10-12, Jungle, in stereo and on the
 * screen). The held guns load their own copy (gevrHeldGunLoad's buffer), so
 * only theirs compare depth, as the third-person models' gunfire does
 * (model.c dogfnegx, G_RM_ZB_CLD_SURF); the player's own gun keeps the game's.
 */
static void gevrHeldGunFlashDepth(ModelFileHeader *h)
{
    ModelNode *start = h->numSwitches > 1 ? h->Switches[1] : NULL;
    ModelNode *node = start != NULL ? start->Child : NULL;

    while (node != NULL)
    {
        s32 op = node->Opcode & 0xff;

        if (node->Data != NULL && op == MODELNODE_OPCODE_DL)
        {
            gevrHeldGunCompareDepth(h, node->Data->DisplayList.Primary);
            gevrHeldGunCompareDepth(h, node->Data->DisplayList.Secondary);
        }
        else if (node->Data != NULL && op == MODELNODE_OPCODE_DLPRIMARY)
        {
            gevrHeldGunCompareDepth(h, node->Data->DisplayListPrimary.Primary);
        }

        if (node->Child != NULL)
        {
            node = node->Child;
            continue;
        }

        while (node != NULL && node != start && node->Next == NULL)
        {
            node = node->Parent;
        }

        node = (node == NULL || node == start) ? NULL : node->Next;
    }
}

static HeldGunFile *gevrHeldGunLoad(s32 item)
{
    HeldGunFile *f = NULL;
    s32 i;

    if (item <= ITEM_UNARMED || item >= ITEM_IDS_MAX || gitem_structs[item].item_header == NULL
        || gitem_structs[item].item_file_name == NULL)
    {
        return NULL;
    }

    for (i = 0; i < HG_FILES; i++)
    {
        if (s_files[i].item == item)
        {
            return s_files[i].ok ? &s_files[i] : NULL;
        }
        if (f == NULL && s_files[i].item == 0)
        {
            f = &s_files[i];
        }
    }

    if (f == NULL)
    {
        return NULL;
    }

    f->item = item;
    f->ok = FALSE;
    f->fitted = 0;
    f->centred = 0;

    if (f->buf == NULL && (f->buf = malloc(HG_BUFSIZE)) == NULL)
    {
        return NULL;
    }

    f->header = *gitem_structs[item].item_header;
    texInitPool(&f->pool, f->buf + HG_MODELSIZE, HG_BUFSIZE - HG_MODELSIZE);
    g_gevrHandPatchSkip = TRUE;
    load_object_fill_header(&f->header, (u8 *)gitem_structs[item].item_file_name, f->buf, HG_MODELSIZE, &f->pool);
    g_gevrHandPatchSkip = FALSE;
    modelCalculateRwDataLen(&f->header);

    if (f->header.RootNode == NULL || f->header.numRecords > HG_RW || f->header.numMatrices <= 0)
    {
        sysLogPrintf(LOG_WARNING, "heldgun: item %d (%s) did not load", item, gitem_structs[item].item_file_name);
        return NULL;
    }

    gevrHeldGunFlashDepth(&f->header);
    f->header.isLoaded = TRUE;
    f->ok = TRUE;
    return f;
}

/* A stage's guns, as the stage load meets them (bondview_r.c gevrPreloadStageGuns), with the
 * buffer their model and textures are in (the texture-pack warm-up reads nothing outside it) */
ModelFileHeader *gevrHeldGunPreload(s32 item, u8 **buf, s32 *len)
{
    HeldGunFile *f = gevrHeldGunLoad(item);

    *buf = f != NULL ? f->buf : NULL;
    *len = f != NULL ? HG_BUFSIZE : 0;
    return f != NULL ? &f->header : NULL;
}

void gevrHeldGunReset(void)
{
    s32 i, j;

    for (i = 0; i < HG_GUARDS; i++)
    {
        s_guardchr[i] = NULL;
        s_guardused[i] = 0;
        s_guardinst[i][0].file = s_guardinst[i][1].file = NULL;
        s_guardinst[i][0].pending = s_guardinst[i][1].pending = FALSE;
    }

    for (i = 0; i < HG_FILES; i++)
    {
        s_files[i].item = 0;
        s_files[i].ok = FALSE;
    }

    for (i = 0; i < HG_BODY; i++)
    {
        s_bodyinst[i].file = NULL;
    }

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        for (j = 0; j < 2; j++)
        {
            s_inst[i][j].file = NULL;
            s_inst[i][j].chr = NULL;
            s_inst[i][j].pending = FALSE;
            s_inst[i][j].rockethideuntil = 0;
        }
    }
}

/* ------------------------------------------------------------- the pose */

/* Gadgets can have shorter switch tables than the first-person gun rigs. */
static void gevrHeldGunSwitch(Model *m, ModelFileHeader *h, s32 index, s32 value)
{
    union ModelRwData *rw;
    if (index < h->numSwitches && h->Switches[index] != NULL
        && (rw = modelGetNodeRwData(m, h->Switches[index])) != NULL)
    {
        rw->Raw.unk00 = value;
    }
}

/* As the watch poses it: no hands, sleeve or cuff; shells shown; no flash */
static void gevrHeldGunStaticPose(Model *m, ModelFileHeader *h)
{
    s32 k;
    for (k = 8; k <= 13; k++) gevrHeldGunSwitch(m, h, k, 0);
    gevrHeldGunSwitch(m, h, 35, 0);
    gevrHeldGunSwitch(m, h, 14, 1);
    gevrHeldGunSwitch(m, h, 15, 1);
    gevrHeldGunSwitch(m, h, 1, 0);
    for (k = 18; k <= 27; k++) gevrHeldGunSwitch(m, h, k, 1);
    if (h->numSwitches > 16 && h->Switches[16] != NULL)
        gevrHeldGunSwitch(m, h, 17, 0);
}

/* every matrix the root, the revolver's and sw6/7's parts at their offsets */
static void gevrHeldGunMatrices(ModelFileHeader *h, Mtxf *root, Mtxf *mtx)
{
    Mtxf off;
    s32 i;

    for (i = 0; i < h->numMatrices; i++)
    {
        matrix_4x4_copy(root, &mtx[i]);
    }

    if (h->Skeleton == &skeleton_gun_revolver)
    {
        if (h->numSwitches > 4 && h->numMatrices > 3 && h->Switches[4] != NULL)
        {
            matrix_4x4_set_identity_and_position((coord3d *)h->Switches[4]->Data, &off);
            matrix_4x4_multiply(root, &off, &mtx[3]);
        }
        if (h->numSwitches > 5 && h->numMatrices > 4 && h->Switches[5] != NULL)
        {
            matrix_4x4_set_identity_and_position((coord3d *)h->Switches[5]->Data, &off);
            matrix_4x4_multiply(root, &off, &mtx[4]);
        }
    }

    for (i = 6; i <= 7 && i < h->numSwitches; i++)
    {
        if (h->Switches[i] != NULL)
        {
            s32 index = modelFindNodeMtxIndex(h->Switches[i], 0);

            if (index >= 0 && index < h->numMatrices)
            {
                matrix_4x4_set_identity_and_position((coord3d *)h->Switches[i]->Data, &off);
                matrix_4x4_multiply(root, &off, &mtx[index]);
            }
        }
    }
}

/* ------------------------------------------------------------- the fit */

typedef struct { f32 min[3], max[3]; s32 n; } HgBox;

static void hgBoxAdd(HgBox *b, f32 x, f32 y, f32 z)
{
    f32 p[3] = { x, y, z };
    s32 i;

    for (i = 0; i < 3; i++)
    {
        if (b->n == 0 || p[i] < b->min[i]) b->min[i] = p[i];
        if (b->n == 0 || p[i] > b->max[i]) b->max[i] = p[i];
    }
    b->n++;
}

/* Match gevrHeldGunMatrices(): switches whose GROUP origin is applied at render time
 * (slide/trigger on PP7/PP7 Silenced/DD44/Golden Gun, cylinder/hammer on Cougar Magnum). */
static s32 hgIsPosedSwitch(ModelFileHeader *h, ModelNode *node)
{
    s32 i;

    if (h->Skeleton == &skeleton_gun_revolver)
    {
        for (i = 4; i <= 5 && i < h->numSwitches; i++)
        {
            if (h->Switches[i] == node)
            {
                return TRUE;
            }
        }
    }
    for (i = 6; i <= 7 && i < h->numSwitches; i++)
    {
        if (h->Switches[i] == node)
        {
            return TRUE;
        }
    }
    return FALSE;
}

static void hgBoxWalk(ModelFileHeader *h, ModelNode *node, ModelNode **skip, s32 nskip,
                      f32 ox, f32 oy, f32 oz, HgBox *b)
{
    while (node != NULL)
    {
        s32 descend = TRUE;
        s32 i;

        for (i = 0; i < nskip; i++)
        {
            if (skip[i] != NULL && node == skip[i])
            {
                descend = FALSE;
                break;
            }
        }

        if (descend)
        {
            f32 nx = ox, ny = oy, nz = oz;
            s32 op = node->Opcode & 0xff;

            if (op == MODELNODE_OPCODE_GROUP && node->Data != NULL && hgIsPosedSwitch(h, node))
            {
                nx = ox + node->Data->Group.Origin.x;
                ny = oy + node->Data->Group.Origin.y;
                nz = oz + node->Data->Group.Origin.z;
            }

            if (op == MODELNODE_OPCODE_DL && node->Data != NULL)
            {
                ModelRoData_DisplayListRecord *dl = &node->Data->DisplayList;

                for (i = 0; dl->Vertices != NULL && i < dl->numVertices; i++)
                {
                    hgBoxAdd(b, dl->Vertices[i].coord.x + nx, dl->Vertices[i].coord.y + ny,
                             dl->Vertices[i].coord.z + nz);
                }
            }

            if (node->Child != NULL)
            {
                hgBoxWalk(h, node->Child, skip, nskip, nx, ny, nz, b);
            }
        }

        node = node->Next;
    }
}

/* The display lists the posed tree draws (relations applied), skipping the subtrees in skip[] */
static void hgBoxModel(ModelFileHeader *h, ModelNode **skip, s32 nskip, f32 ox, f32 oy, f32 oz, HgBox *b)
{
    hgBoxWalk(h, h->RootNode, skip, nskip, ox, oy, oz, b);
}

/* The middle of what the static pose draws (gevrHeldGunStaticPose's hidden
 * hands, sleeve and flash left out), model units: a body slot centres on it.
 */
s32 gevrHeldGunCentre(s32 item, f32 c[3])
{
    static const s32 hidden[] = { 1, 8, 9, 10, 11, 12, 13, 35 };
    HeldGunFile *f = gevrHeldGunLoad(item);
    ModelFileHeader *h;
    ModelNode *skip[9];
    HgBox b = { { 0 }, { 0 }, 0 };
    s32 i, n = 0;

    if (f == NULL)
    {
        return FALSE;
    }
    if (f->centred == 0)
    {
        h = &f->header;
        for (i = 0; i < (s32) (sizeof(hidden) / sizeof(hidden[0])); i++)
        {
            if (hidden[i] < h->numSwitches && h->Switches[hidden[i]] != NULL)
            {
                skip[n++] = h->Switches[hidden[i]];
            }
        }
        if (h->numSwitches > 17 && h->Switches[16] != NULL && h->Switches[17] != NULL)
        {
            skip[n++] = h->Switches[17];
        }
        hgBoxModel(h, skip, n, 0.0f, 0.0f, 0.0f, &b);
        f->centred = b.n >= 3 ? 1 : -1;
        for (i = 0; i < 3; i++)
        {
            f->centre[i] = b.n >= 3 ? (b.min[i] + b.max[i]) * 0.5f : 0.0f;
        }
    }
    for (i = 0; i < 3; i++)
    {
        c[i] = f->centre[i];
    }
    return f->centred > 0;
}

/*
 * The G model's axes in the hand's frame (the Pchr model's): its barrel +z is
 * the Pchr barrel's -x, its up +y is +z, its +x is -y (the launcher's muzzles
 * agree to a unit). Scaled to the Pchr model's length, its front, top and
 * middle on the Pchr model's.
 */
static s32 gevrHeldGunFit(HeldGunFile *f, Model *pchr)
{
    ModelFileHeader *g = &f->header;
    ModelFileHeader *p = pchr->obj;
    HgBox gb = { { 0 }, { 0 }, 0 }, pb = { { 0 }, { 0 }, 0 };
    ModelNode *pskip[3];
    Model tmp;
    u32 rw[HG_RW];
    Mtxf *mtx;
    f32 s, ox = 0, oy = 0, oz = 0;
    s32 i;

    mtx = malloc(g->numMatrices * sizeof(Mtxf));
    if (mtx == NULL)
    {
        return -1;
    }
    for (i = 0; i < g->numMatrices; i++)
    {
        matrix_4x4_set_identity(&mtx[i]);
    }
    modelInit(&tmp, g, rw);
    tmp.render_pos = (RenderPosView *)mtx;
    gevrHeldGunStaticPose(&tmp, g);
    modelUpdateNodeRelations(&tmp);
    hgBoxModel(g, NULL, 0, 0, 0, 0, &gb);
    free(mtx);

    /* the Pchr model's gun, less its flash parts (Switches 0-2), from its root's origin */
    for (i = 0; i < 3; i++)
    {
        pskip[i] = p->numSwitches > i ? p->Switches[i] : NULL;
    }
    if (p->RootNode != NULL && (p->RootNode->Opcode & 0xff) == MODELNODE_OPCODE_GROUPSIMPLE)
    {
        ox = p->RootNode->Data->GroupSimple.Origin.x;
        oy = p->RootNode->Data->GroupSimple.Origin.y;
        oz = p->RootNode->Data->GroupSimple.Origin.z;
    }
    hgBoxModel(p, pskip, 3, ox, oy, oz, &pb);

    if (gb.n < 3 || pb.n < 3 || gb.max[2] - gb.min[2] < 1.0f)
    {
        sysLogPrintf(LOG_WARNING, "heldgun: item %d: no box to fit (%d / %d points)", f->item, gb.n, pb.n);
        return -1;
    }

    s = (pb.max[0] - pb.min[0]) / (gb.max[2] - gb.min[2]);
    if (s < 0.15f || s > 2.0f)
    {
        sysLogPrintf(LOG_WARNING, "heldgun: item %d: length ratio %.2f, kept the Pchr model", f->item, s);
        return -1;
    }

    matrix_4x4_set_identity(&f->fit);
    f->fit.m[0][0] = 0; f->fit.m[0][1] = -s; f->fit.m[0][2] = 0;   /* G +x -> -y */
    f->fit.m[1][0] = 0; f->fit.m[1][1] = 0;  f->fit.m[1][2] = s;   /* G +y -> +z */
    f->fit.m[2][0] = -s; f->fit.m[2][1] = 0; f->fit.m[2][2] = 0;   /* G +z -> -x */
    f->fit.m[3][0] = pb.min[0] + s * gb.max[2];
    f->fit.m[3][1] = (pb.min[1] + pb.max[1]) * 0.5f + s * (gb.min[0] + gb.max[0]) * 0.5f;
    f->fit.m[3][2] = pb.max[2] - s * gb.max[1];

    sysLogPrintf(LOG_NOTE, "heldgun: item %d %s fitted: scale %.2f offset %.0f,%.0f,%.0f (G %.0f long, Pchr %.0f)",
                 f->item, gitem_structs[f->item].item_file_name, s, f->fit.m[3][0], f->fit.m[3][1], f->fit.m[3][2],
                 gb.max[2] - gb.min[2], pb.max[0] - pb.min[0]);
    return 1;
}

/* ------------------------------------------------------------- per frame */

/* create: a guard without a slot takes one (a pose); else only its own is found */
static HeldGunInst *gevrHeldGunInstFor(ChrRecord *chr, GUNHAND hand, s32 create)
{
    s32 slot;

    if (g_gevrHeldGunGuards && chr != NULL && chr->prop != NULL && chr->prop->type == PROP_TYPE_CHR
        && hand >= 0 && hand <= 1)
    {
        s32 oldest = 0;
        s32 h;

        for (slot = 0; slot < HG_GUARDS; slot++)
        {
            if (s_guardchr[slot] == chr)
            {
                s_guardused[slot] = sysGetMicroseconds();
                return &s_guardinst[slot][hand];
            }
            if (s_guardused[slot] < s_guardused[oldest])
            {
                oldest = slot;
            }
        }
        if (!create)
        {
            return NULL;
        }
        slot = oldest;
        /*
         * The slot's guard may have drawn already this frame: its opaque
         * pass's list holds the pose, which its alpha pass, the slot gone,
         * would not convert. Read as fixed point while still floats, the
         * gun's triangles spanned thousands of units through the eye:
         * Facility's one-frame fog and black wedges (2026-10-19).
         */
        for (h = 0; h < 2; h++)
        {
            HeldGunInst *old = &s_guardinst[slot][h];

            if (old->pending && old->file != NULL)
            {
                bondviewTransformManyPosToViewMatrix(old->model.render_pos, old->file->header.numMatrices);

                if (old->rocketon)
                {
                    bondviewTransformManyPosToViewMatrix(old->rocket.render_pos, old->rocket.obj->numMatrices);
                }
            }
        }
        s_guardchr[slot] = chr;
        s_guardused[slot] = sysGetMicroseconds();
        s_guardinst[slot][0].file = s_guardinst[slot][1].file = NULL;
        s_guardinst[slot][0].pending = s_guardinst[slot][1].pending = FALSE;
        s_guardinst[slot][0].rockethideuntil = s_guardinst[slot][1].rockethideuntil = 0;
        return &s_guardinst[slot][hand];
    }

    if (chr == NULL || chr->prop == NULL || chr->prop->type != PROP_TYPE_VIEWER
        || hand < 0 || hand > 1)
    {
        return NULL;
    }

    slot = getPlayerPointerIndex(chr->prop);

    if (slot < 0 || slot >= MAX_PLAYER_COUNT)
    {
        return NULL;
    }

    if (netIsActive())
    {
        if (slot == netGetLocalSlot())
        {
            extern s32 gevrTpOwnsBody(s32 playernum);
            if (!gevrTpOwnsBody(slot))
            {
                return NULL;
            }
        }
    }
    else
    {
        extern s32 gevrTpOwnsBody(s32 playernum);
        if (!gevrTpOwnsBody(slot))
        {
            return NULL;
        }
    }

    return &s_inst[slot][hand];
}

/* chrRenderHeldWeapon, as it rebuilds the chr's draw list: nothing drawn yet for this hand */
void gevrHeldGunBegin(ChrRecord *chr, GUNHAND hand)
{
    HeldGunInst *inst = gevrHeldGunInstFor(chr, hand, FALSE);

    if (inst != NULL)
    {
        inst->pending = FALSE;
    }
}

/*
 * The hand's G model (and rocket) posed at base, the hand's matrix; TRUE when
 * it is drawn in place of the Pchr model.
 */
s32 gevrHeldGunCompute(ChrRecord *chr, PropRecord *weapon, GUNHAND hand, Mtxf *base, Model *pchr)
{
    HeldGunInst *inst = gevrHeldGunInstFor(chr, hand, TRUE);
    HeldGunFile *f;
    ModelFileHeader *h;
    s32 item, slot;
    Mtxf scaled, root, *mtx;
    union ModelRwData *rw;
    f32 size;
    s32 fade = chr != NULL ? chr->fadealpha : 0;

    /*
     * The body's own fade, spawn and death and the distance (chr.c
     * chrRenderProp): while the guard fades the G model, drawn solid
     * (PropType 4), stood out ahead of him - a gun in the distance before its
     * soldier (player report, Jungle). The Pchr gun stays in his draw list and
     * fades with him and his hat, as Dab's Mod fades held guns with the body.
     */
    if (chr != NULL && chr->prop != NULL && chr->model != NULL && !(chr->chrflags & CHRFLAG_04000000))
    {
        extern s32 g_gevrMrRoomRendering;
        if (!g_gevrMrRoomRendering)
        {
            extern f32 chrobjFogVisRangeRelated(PropRecord *prop, f32 size);
            extern f32 getinstsize(Model *model);

            fade = (s32) (chrobjFogVisRangeRelated(chr->prop, getinstsize(chr->model)) * (f32) fade);
        }
    }
    if (inst == NULL || !VrDetailedGuns || weapon == NULL || weapon->weapon == NULL || pchr == NULL
        || fade < 0xff || g_gevrExtraPass)
    {
        return FALSE;
    }

    item = weapon->weapon->weaponnum;
    f = gevrHeldGunLoad(item);

    if (f == NULL)
    {
        return FALSE;
    }

    if (f->fitted == 0)
    {
        f->fitted = gevrHeldGunFit(f, pchr);
    }

    if (f->fitted < 0)
    {
        return FALSE;
    }

    h = &f->header;

    if (inst->file != f)
    {
        modelInit(&inst->model, h, inst->rw);
        gevrHeldGunStaticPose(&inst->model, h);
        inst->file = f;
        inst->envmap = item == ITEM_GOLDENGUN || item == ITEM_RUGER || item == ITEM_KNIFE || item == ITEM_THROWKNIFE
                    || item == ITEM_SILVERWPPK || item == ITEM_GOLDWPPK;
    }

    /* the fun options' tiny and big guns, about the hand */
    size = netGunSizeFactor(netActiveGunSize());
    matrix_4x4_copy(&f->fit, &scaled);
    matrix_scalar_multiply(size, scaled.m[0]);   /* the axes; the offset too, below */
    scaled.m[3][0] *= size;
    scaled.m[3][1] *= size;
    scaled.m[3][2] *= size;
    matrix_4x4_multiply(base, &scaled, &root);

    mtx = dynAllocate(h->numMatrices * sizeof(Mtxf));
    gevrHeldGunMatrices(h, &root, mtx);

    /* the muzzle flash while the copy fires, at the muzzle (gunfire.c's first-person flash).
     * Pose mtx[1] (Switches[3]) right at the barrel tip with random barrel-axis roll, and
     * billboard mtx[2] (Switches[2], the star) facing the viewer AT THE EXACT SAME MUZZLE POINT
     * (mtx[1].m[3]) rather than offset forward along Z — so side-on views in Diorama/hand-held
     * mode show ONE unified 3D flash instead of two separated parallel sprites. */
    if (h->Switches[1] != NULL && (rw = modelGetNodeRwData(&inst->model, h->Switches[1])) != NULL)
    {
        rw->Raw.unk00 = weaponIsGunfireVisible(weapon) && h->Switches[3] != NULL && h->numMatrices > 1;

        if (rw->Raw.unk00)
        {
            /* a pack gun body's authored muzzle, as the player's own (mod.weapon.model, #335) */
            extern s32 gevrModAttachPlayerMuzzle(ChrRecord *chr, s32 hand, s32 item, f32 out[3]);
            Mtxf flash;
            coord3d packMuzzle;
            WeaponStats *stats = get_ptr_item_statistics((ITEM_IDS)item);
            f32 spin = (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F;

            matrix_4x4_set_rotation_around_z(spin, &flash);
            matrix_4x4_set_position(gevrModAttachPlayerMuzzle(chr, hand, item, packMuzzle.f)
                                    ? &packMuzzle : (coord3d *)h->Switches[3]->Data, &flash);
            if (stats != NULL)
            {
                matrix_column_3_scalar_multiply(stats->MuzzleFlashExtension, flash.m[0]);
            }
            matrix_4x4_multiply(&root, &flash, &mtx[1]);

            if (h->numSwitches > 2 && h->Switches[2] != NULL && h->numMatrices > 2)
            {
                Mtxf star;
                f32 rootScale = sqrtf(root.m[0][0] * root.m[0][0]
                                    + root.m[0][1] * root.m[0][1]
                                    + root.m[0][2] * root.m[0][2]);
                f32 starSpin = (randomGetNext() * (1.0f / M_U32_MAX_VALUE_F)) * M_TAU_F;
                coord3d mpos = { mtx[1].m[3][0], mtx[1].m[3][1], mtx[1].m[3][2] };

                matrix_4x4_align(&star, starSpin, -mpos.x, -mpos.y, -mpos.z);
                matrix_scalar_multiply(rootScale * 0.85f, star.m[0]);
                matrix_4x4_set_position(&mpos, &star);
                matrix_4x4_copy(&star, &mtx[2]);
            }
            if (h->Skeleton == &skeleton_gun_kf7 && h->numSwitches > 4 && h->Switches[4] != NULL && h->numMatrices > 3)
            {
                /* Collapse the secondary KF7/ZMG star onto the same muzzle point so no detached
                 * extra sprite floats ahead of the barrel or back at the character's hand. */
                matrix_4x4_copy(&mtx[2], &mtx[3]);
            }
        }
    }

    inst->model.render_pos = (RenderPosView *)mtx;
    modelUpdateNodeRelations(&inst->model);

    /* the launcher's rocket, until its owner fires and again after the reload */
    slot = inst >= &s_inst[0][0] && inst < &s_inst[MAX_PLAYER_COUNT][0] ? (s32)(inst - &s_inst[0][0]) / 2 : -1;
    inst->rocketon = FALSE;

    if (item == ITEM_ROCKETLAUNCH && h->Switches[3] != NULL && sysGetMicroseconds() >= inst->rockethideuntil
        && (slot < 0 || (g_playerPointers[slot] != NULL && !g_playerPointers[slot]->bonddead))
        && PitemZ_entries[PROP_CHRROCKET].header != NULL && PitemZ_entries[PROP_CHRROCKET].header->RootNode != NULL
        && PitemZ_entries[PROP_CHRROCKET].header->numRecords <= HG_RW)
    {
        ModelFileHeader *rh = PitemZ_entries[PROP_CHRROCKET].header;
        Mtxf at, *rmtx;
        s32 i;

        if (inst->rocket.obj != rh)
        {
            modelInit(&inst->rocket, rh, inst->rocketrw);
        }

        /* PchrrocketZ is authored in the launcher's frame: its matrix at the muzzle, unscaled */
        rmtx = dynAllocate(rh->numMatrices * sizeof(Mtxf));
        matrix_4x4_set_identity_and_position((coord3d *)h->Switches[3]->Data, &at);
        matrix_4x4_multiply(&root, &at, &rmtx[0]);
        for (i = 1; i < rh->numMatrices; i++)
        {
            matrix_4x4_copy(&rmtx[0], &rmtx[i]);
        }
        inst->rocket.render_pos = (RenderPosView *)rmtx;
        modelUpdateRelationsQuick(&inst->rocket, rh->RootNode);
        inst->rocketon = TRUE;
    }

    inst->chr = chr;
    inst->pending = TRUE;
    return TRUE;
}

/*
 * Where a held gun's shot leaves, in base's space (propobj.c, the Diorama's aim line):
 * its first-person model's muzzle-flash node, switch 3 - the node the first-person
 * flash and shot leave from (gunfire.c) and this copy's flash is drawn at (above) -
 * with the same fit to the Pchr model's box (owner, 2026-12-21: "anything that shoots
 * is gonna have a point where the projectile exits"). Every gun that fires has one:
 * the third-person Pchr models do not (the sniper rifle, gold and silver PP7s and
 * the Moonraker laser have no gunfire node). FALSE for what has none: fists, knives,
 * grenades and mines, nothing leaves a barrel; the taser, a touch.
 */
s32 gevrHeldGunMuzzle(PropRecord *weapon, Mtxf *base, Model *pchr, coord3d *out)
{
    HeldGunFile *f;
    ModelFileHeader *h;
    Mtxf scaled, root;
    const f32 *at;
    f32 size;

    if (weapon == NULL || weapon->weapon == NULL || base == NULL || pchr == NULL || out == NULL)
    {
        return FALSE;
    }
    f = gevrHeldGunLoad(weapon->weapon->weaponnum);
    if (f == NULL)
    {
        return FALSE;
    }
    if (f->fitted == 0)
    {
        f->fitted = gevrHeldGunFit(f, pchr);
    }
    h = &f->header;
    if (f->fitted < 0 || h->numSwitches <= 3 || h->Switches[3] == NULL)
    {
        return FALSE;
    }
    size = netGunSizeFactor(netActiveGunSize());
    matrix_4x4_copy(&f->fit, &scaled);
    matrix_scalar_multiply(size, scaled.m[0]);
    scaled.m[3][0] *= size;
    scaled.m[3][1] *= size;
    scaled.m[3][2] *= size;
    matrix_4x4_multiply(base, &scaled, &root);
    at = (const f32 *)h->Switches[3]->Data;
    out->x = at[0] * root.m[0][0] + at[1] * root.m[1][0] + at[2] * root.m[2][0] + root.m[3][0];
    out->y = at[0] * root.m[0][1] + at[1] * root.m[1][1] + at[2] * root.m[2][1] + root.m[3][1];
    out->z = at[0] * root.m[0][2] + at[1] * root.m[1][2] + at[2] * root.m[2][2] + root.m[3][2];
    return TRUE;
}

/*
 * Body slots (gevr_bodyslots.c): what a hip, the chest or the belt holds,
 * the item's G model from this cache posed as the watch poses it, at root
 * (view space, the first-person gun's units), in instance inst. The caller
 * brackets it with matrix_4x4_7F058C64/C88 as the first-person guns are.
 */
/* the model gevrHeldGunDrawPosed draws for an item (gevr_bodyslots.c asks Bean about it, #441) */
void *gevrHeldGunHeader(s32 item)
{
    HeldGunFile *f = gevrHeldGunLoad(item);

    return f != NULL ? &f->header : NULL;
}

Gfx *gevrHeldGunDrawPosed(s32 inst, s32 item, Mtxf *root, ModelRenderData *templ, Gfx *gdl)
{
    HeldGunInst *in;
    HeldGunFile *f;
    ModelFileHeader *h;
    ModelRenderData rd;
    Mtxf *mtx;

    if (inst < 0 || inst >= HG_BODY || (f = gevrHeldGunLoad(item)) == NULL)
    {
        return gdl;
    }

    in = &s_bodyinst[inst];
    h = &f->header;

    if (in->file != f || in->model.obj != h)
    {
        modelInit(&in->model, h, in->rw);
        gevrHeldGunStaticPose(&in->model, h);
        in->file = f;
        in->envmap = item == ITEM_GOLDENGUN || item == ITEM_RUGER || item == ITEM_KNIFE || item == ITEM_THROWKNIFE
                  || item == ITEM_SILVERWPPK || item == ITEM_GOLDWPPK;
    }

    mtx = dynAllocate(h->numMatrices * sizeof(Mtxf));
    gevrHeldGunMatrices(h, root, mtx);
    in->model.render_pos = (RenderPosView *)mtx;
    modelUpdateNodeRelations(&in->model);

    rd = *templ;
    rd.gdl = gdl;

    if (in->envmap)
    {
        gSPSetLights1(rd.gdl++, g_WeaponEnvmapLight);
        gSPLookAt(rd.gdl++, sub_GAME_7F078474());
    }

    subdraw(&rd, &in->model);
    bondviewTransformManyPosToViewMatrix(in->model.render_pos, h->numMatrices);
    return rd.gdl;
}

/* gun.c gevrNetSpawnProjectile: the copy fired its rocket */
void gevrHeldGunRocketFired(s32 slot, s32 hand)
{
    if (slot >= 0 && slot < MAX_PLAYER_COUNT && hand >= 0 && hand <= 1)
    {
        s_inst[slot][hand].rockethideuntil = sysGetMicroseconds() + HG_ROCKET_US;
    }
}

/* chraction.c: a guard fired its rocket (either hand's launcher) */
void gevrHeldGunGuardFired(ChrRecord *chr)
{
    s32 slot;

    for (slot = 0; slot < HG_GUARDS; slot++)
    {
        if (s_guardchr[slot] == chr)
        {
            s_guardinst[slot][0].rockethideuntil = s_guardinst[slot][1].rockethideuntil
                = sysGetMicroseconds() + HG_ROCKET_US;
        }
    }
}

/*
 * chr.c, after the body's draw list in each pass: the chr's G models. After
 * the second (alpha) pass their matrices go to the fixed point the display
 * list reads, as the body's do.
 */
Gfx *gevrHeldGunDraw(ChrRecord *chr, ModelRenderData *body, Gfx *gdl, s32 withalpha)
{
    s32 hand;

    for (hand = 0; hand < 2; hand++)
    {
        HeldGunInst *inst = gevrHeldGunInstFor(chr, hand, FALSE);
        ModelRenderData rd;

        if (inst == NULL || !inst->pending || inst->chr != chr || inst->file == NULL)
        {
            continue;
        }

        rd = *body;
        rd.gdl = gdl;
        rd.PropType = PROP_TYPE_CHR + 1;            /* the first-person gun's render modes */
        rd.envcolour.word = body->fogcolour.word;   /* tinted with the body's shade */
        {
            /* the force pull's lit gun: gold, as on the floor (gevr_forcepull.c) */
            extern s32 gevrPullHeldGlow(Model *model, u32 *fog);
            PropRecord *gun = chrGetEquippedWeaponProp(chr, (GUNHAND) hand);
            u32 glow;   /* gold, and the least it is blended in */

            if (gun != NULL && gun->obj != NULL && gevrPullHeldGlow(gun->obj->model, &glow))
            {
                const u32 a = (body->fogcolour.word & 0xFFu) > (glow & 0xFFu) ? (body->fogcolour.word & 0xFFu) : (glow & 0xFFu);

                rd.envcolour.word = (glow & 0xFFFFFF00u) | a;
            }
        }
        rd.zbufferenabled = TRUE;

        if (inst->envmap)
        {
            gSPSetLights1(rd.gdl++, g_WeaponEnvmapLight);
            gSPLookAt(rd.gdl++, sub_GAME_7F078474());
        }

        {
            /* another player's pack gun body in place of the item's model
             * (mod.weapon.model, #335), as that player's own hand draws it */
            extern Gfx *gevrModAttachDrawPlayerBody(Gfx *gdl, ModelRenderData *templ, ChrRecord *chr, s32 hand,
                                                    s32 item, Model *gun, s32 *replaced);
            s32 packBody;

            rd.gdl = gevrModAttachDrawPlayerBody(rd.gdl, &rd, chr, hand, inst->file->item, &inst->model, &packBody);

            if (!packBody)
            {
                /* Bean's launcher carries its own round (DAB fpRound): loaded or
                 * not as the holder's is, and GoldenEye's rocket not drawn in it */
                gevrBeanSetLoaded(inst->rocketon);
                subdraw(&rd, &inst->model);
                gevrBeanSetLoaded(1);
            }
        }

        if (inst->rocketon && !gevrBeanHasRound(inst->model.obj))
        {
            subdraw(&rd, &inst->rocket);
        }

        {
            /* what another player wears on this gun (mod.attach, #335), on its matrices as just drawn */
            extern Gfx *gevrModAttachDrawPlayerGun(Gfx *gdl, ModelRenderData *templ, ChrRecord *chr, s32 hand, Model *gun);

            rd.gdl = gevrModAttachDrawPlayerGun(rd.gdl, &rd, chr, hand, &inst->model);
        }

        gdl = rd.gdl;

        if (withalpha)
        {
            bondviewTransformManyPosToViewMatrix(inst->model.render_pos, inst->file->header.numMatrices);

            if (inst->rocketon)
            {
                bondviewTransformManyPosToViewMatrix(inst->rocket.render_pos, inst->rocket.obj->numMatrices);
            }

            inst->pending = FALSE;
        }
    }

    return gdl;
}
