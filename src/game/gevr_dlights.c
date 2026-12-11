/*
 * Dynamic lights (issue #386), the game's side: what gives off light, and
 * each player view's set of lights with the rooms they reach.
 *
 * port/src/gevr_dlight.c keeps the emitters and their envelopes; this file
 * feeds them (explosions every frame, gunfire as it flashes) and, once per
 * view before the rooms are drawn (lv.c lvlRender), stages the view's
 * brightest lights in the game camera's view space and works out which
 * rooms each may light: its own, and the rooms behind open portals its
 * sphere touches, two portals deep. bg.c tags every room it draws with that
 * mask (gevrDlightRoomTag), so a flash does not light the far side of a
 * wall or a closed door.
 *
 * Purely cosmetic and derived from what each machine already simulates:
 * explosions and remote/guard firing are synced (chrSetFiring), so co-op
 * screens show the same lights without network messages.
 */
#include <ultra64.h>
#include <PR/gbi.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <math.h>
#include <string.h>
#include "bg.h"
#include "bondview.h"
#include "explosion.h"
#include "gevr_dlight.h"
#include "gevr_dlights.h"
#include "matrixmath.h"
#include "player.h"
#include "stan.h"

extern f32 g_viProjectionMatrixF[4][4];
extern f32 D_800364CC;
extern f32 room_data_float1;
extern s32 g_gevrExtraPass;   /* player.c: a remote or bot copy's view pass, nothing drawn */
extern bool netIsActive(void);
extern int netGetLocalSlot(void);
extern int gevrNetSlotIsLocalHuman(int slot);

#define GEVR_DL_ROOM_SLOTS 256
#define GEVR_DL_PORTAL_DEPTH 2

static u8 s_roomMask[GEVR_DL_ROOM_SLOTS];
static u8 s_allMask;        /* every light of the view: rooms we cannot place, ragdolls */
static s32 s_viewStaged;    /* this view has a set: bg.c tags its rooms */
static u8 s_curMask;        /* the mask tagged last (gevrDlightResume puts it back) */

/* a portal's centre, reach and plane (unit normal), in world units */
static s32 portalSphere(s32 portalnum, f32 centre[3], f32 *radius, f32 normal[3])
{
    bg_portal_entry *portal = g_BgPortals[portalnum].offset_portal;
    coord3d *pts;
    s32 n, i;
    f32 r2 = 0.0f, scale;
    if (portal == NULL) return 0;
    n = portal->numPoints;
    if (n <= 0) return 0;
    pts = &portal->point;
    centre[0] = centre[1] = centre[2] = 0.0f;
    for (i = 0; i < n; i++) {
        centre[0] += pts[i].x;
        centre[1] += pts[i].y;
        centre[2] += pts[i].z;
    }
    centre[0] /= n;
    centre[1] /= n;
    centre[2] /= n;
    for (i = 0; i < n; i++) {
        f32 dx = pts[i].x - centre[0], dy = pts[i].y - centre[1], dz = pts[i].z - centre[2];
        f32 d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > r2) r2 = d2;
    }
    /* portal points are room units; world = room / room_data_float1 (bg.c's portal metric) */
    scale = room_data_float1 > 1e-6f ? 1.0f / room_data_float1 : 1.0f;
    centre[0] *= scale;
    centre[1] *= scale;
    centre[2] *= scale;
    *radius = sqrtf(r2) * scale;
    /* the plane through its first points (Newell's normal over the polygon, robust to collinear starts) */
    normal[0] = normal[1] = normal[2] = 0.0f;
    for (i = 0; i < n; i++) {
        const coord3d *a = &pts[i], *b = &pts[(i + 1) % n];
        normal[0] += (a->y - b->y) * (a->z + b->z);
        normal[1] += (a->z - b->z) * (a->x + b->x);
        normal[2] += (a->x - b->x) * (a->y + b->y);
    }
    {
        f32 len = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (len > 1e-6f) {
            normal[0] /= len;
            normal[1] /= len;
            normal[2] /= len;
        } else {
            normal[0] = normal[1] = normal[2] = 0.0f;
        }
    }
    return 1;
}

static s32 levelHasPortals(void)
{
    return g_BgPortals != NULL && g_BgPortals[0].offset_portal != NULL;
}

/* the rooms one light reaches: its own and through open portals it touches */
static void markRooms(const GevrDlightSource *s, u8 bit)
{
    u8 reached[GEVR_DL_ROOM_SLOTS];
    s32 depth, p;
    if (s->room < 0 || s->room >= GEVR_DL_ROOM_SLOTS || !levelHasPortals()) {
        s32 r;
        for (r = 0; r < GEVR_DL_ROOM_SLOTS; r++) s_roomMask[r] |= bit;
        return;
    }
    memset(reached, 0, sizeof(reached));
    reached[s->room] = 1;
    for (depth = 0; depth < GEVR_DL_PORTAL_DEPTH; depth++) {
        s32 grew = 0;
        for (p = 0; g_BgPortals[p].offset_portal != NULL; p++) {
            u8 a = g_BgPortals[p].connectedRoom1, b = g_BgPortals[p].connectedRoom2;
            f32 c[3], nrm[3], r, dx, dy, dz, reach;
            if (g_BgPortals[p].controlbytes1 & PORTALFLAG_DISABLED) continue;   /* a shut door's */
            if (reached[a] == reached[b]) continue;   /* both or neither side reached */
            if (!portalSphere(p, c, &r, nrm)) continue;
            dx = c[0] - s->pos[0];
            dy = c[1] - s->pos[1];
            dz = c[2] - s->pos[2];
            reach = s->radius + r;
            if (dx * dx + dy * dy + dz * dz > reach * reach) continue;
            /* and the light's sphere reaches the portal's plane (big portals' spheres are loose) */
            if (fabsf(dx * nrm[0] + dy * nrm[1] + dz * nrm[2]) > s->radius) continue;
            reached[a] = reached[b] = 1;
            grew = 1;
        }
        if (!grew) break;
    }
    for (p = 0; p < GEVR_DL_ROOM_SLOTS; p++) {
        if (reached[p]) s_roomMask[p] |= bit;
    }
}

static void worldToGameView(const Mtxf *w2s, const f32 w[3], f32 viewScale, f32 out[3])
{
    /* as explosion.c gevrWorldToGameView: cam64 is world units, the view is scaled by D_800364CC */
    out[0] = (w[0] * w2s->m[0][0] + w[1] * w2s->m[1][0] + w[2] * w2s->m[2][0] + w2s->m[3][0]) * viewScale;
    out[1] = (w[0] * w2s->m[0][1] + w[1] * w2s->m[1][1] + w[2] * w2s->m[2][1] + w2s->m[3][1]) * viewScale;
    out[2] = (w[0] * w2s->m[0][2] + w[1] * w2s->m[1][2] + w[2] * w2s->m[2][2] + w2s->m[3][2]) * viewScale;
}

/* lv.c, once a game frame before the views: the envelopes move on, explosions report in */
void gevrDlightFrame(s32 clockTicks)
{
    if (gevrDlightMode() == GEVR_DL_MODE_OFF) return;
    if (clockTicks > 0) {
        gevrDlightTick((f32)(clockTicks < 15 ? clockTicks : 15) * (1.0f / 60.0f));
    }
    explosionFeedDynamicLights();
}

/* lv.c, each view just before bgLevelRender: stage the view's lights */
Gfx *gevrDlightBeginView(Gfx *gdl)
{
    GevrDlightSource src[GEVR_DL_MAX_VIEW_LIGHTS];
    GevrDlightSet set;
    coord3d *cam;
    Mtxf *w2s;
    f32 camPos[3], viewScale;
    s32 n, i, id;

    s_viewStaged = 0;
    s_allMask = 0;
    s_curMask = 0;
    memset(s_roomMask, 0, sizeof(s_roomMask));
    if (gevrDlightMode() == GEVR_DL_MODE_OFF) return gdl;
    cam = bondviewGetCurrentPlayersPosition();
    w2s = camGetWorldToScreenMtxf();
    if (cam == NULL || w2s == NULL) return gdl;
    camPos[0] = cam->x;
    camPos[1] = cam->y;
    camPos[2] = cam->z;
    n = gevrDlightCollect(src, GEVR_DL_MAX_VIEW_LIGHTS, camPos);
    if (n <= 0) return gdl;

    viewScale = D_800364CC > 0.001f ? D_800364CC : 1.0f;
    memset(&set, 0, sizeof(set));
    for (i = 0; i < n; i++) {
        f32 r = src[i].radius * viewScale;
        worldToGameView(w2s, src[i].pos, viewScale, set.posInvR[i]);
        set.posInvR[i][3] = r > 1e-3f ? 1.0f / r : 0.0f;
        set.color[i][0] = src[i].color[0];
        set.color[i][1] = src[i].color[1];
        set.color[i][2] = src[i].color[2];
        set.color[i][3] = 0.0f;
        markRooms(&src[i], (u8)(1u << i));
        s_allMask |= (u8)(1u << i);
    }
    set.count = (u32)n;
    set.headP[0] = g_viProjectionMatrixF[0][0];
    set.headP[1] = g_viProjectionMatrixF[1][1];
    if (!(fabsf(set.headP[0]) > 1e-6f) || !(fabsf(set.headP[1]) > 1e-6f)) return gdl;
    id = gevrDlightPushSet(&set);
    gDPNoOpTag(gdl++, GEVR_DL_TAG_SET_PREFIX | (u32)id);
    s_viewStaged = 1;
    return gdl;
}

/* bg.c: the mask tag for the room drawn next; -1 every light of the view, -2 none */
Gfx *gevrDlightRoomTag(Gfx *gdl, s32 room)
{
    u8 mask;
    if (!s_viewStaged) return gdl;
    if (room == -1) mask = s_allMask;
    else if (room < 0 || room >= GEVR_DL_ROOM_SLOTS) mask = 0;
    else mask = s_roomMask[room];
    s_curMask = mask;
    gDPNoOpTag(gdl++, GEVR_DL_TAG_MASK_PREFIX | (u32)mask);
    return gdl;
}

/* around what gives off light itself (a fireball's sprites): not lit, then the room's lights again */
Gfx *gevrDlightSuspend(Gfx *gdl)
{
    if (s_viewStaged) gDPNoOpTag(gdl++, GEVR_DL_TAG_MASK_PREFIX | 0u);
    return gdl;
}

Gfx *gevrDlightResume(Gfx *gdl)
{
    if (s_viewStaged) gDPNoOpTag(gdl++, GEVR_DL_TAG_MASK_PREFIX | (u32)s_curMask);
    return gdl;
}

/* lv.c after the world: nothing after it (HUD, menus) is lit */
Gfx *gevrDlightEndView(Gfx *gdl)
{
    if (s_viewStaged) {
        gDPNoOpTag(gdl++, GEVR_DL_TAG_MASK_PREFIX | 0u);
    }
    s_viewStaged = 0;
    return gdl;
}

/*
 * The light a held item gives off when it "fires", -1 none. Only guns: the
 * game fires the detonator (ITEM_TRIGGER) through the guns' path too, and it
 * glowed like a muzzle on the watch (#404), so an item not named here gives
 * no light. A ROM hack's item lights as the item it behaves as.
 */
s32 gevrDlightGunKind(s32 item)
{
    switch (GEVR_ITEM_AS(item)) {
        case ITEM_WPPK: case ITEM_TT33: case ITEM_SKORPION: case ITEM_AK47: case ITEM_UZI:
        case ITEM_MP5K: case ITEM_SPECTRE: case ITEM_M16: case ITEM_FNP90: case ITEM_SNIPERRIFLE:
        case ITEM_SILVERWPPK: case ITEM_GOLDWPPK: case ITEM_FLAREPISTOL:
            return GEVR_DL_KIND_MUZZLE;
        case ITEM_WPPKSIL: case ITEM_MP5KSIL:
            return GEVR_DL_KIND_MUZZLE_SOFT;
        case ITEM_SHOTGUN: case ITEM_AUTOSHOT: case ITEM_RUGER: case ITEM_GOLDENGUN:
        case ITEM_ROCKETLAUNCH: case ITEM_GRENADELAUNCH: case ITEM_TANKSHELLS:
            return GEVR_DL_KIND_MUZZLE_HEAVY;
        case ITEM_WATCHLASER: case ITEM_LASER:
            return GEVR_DL_KIND_LASER;
        default:
            return -1;   /* the detonator, knives, mines, grenades, the taser, gadgets */
    }
}

/*
 * A gun's flash (gunfire.c for the local players' guns, chraction.c
 * chrSetFiring for guards and remote players). item picks the look.
 */
static u32 s_gunShots, s_gunLit;   /* the "dlstat" cheat hook's counts (bondview2.c) */

void gevrDlightGunStats(u32 *shots, u32 *lit)
{
    *shots = s_gunShots;
    *lit = s_gunLit;
    s_gunShots = s_gunLit = 0;
}

void gevrDlightGunFlash(u32 key, f32 x, f32 y, f32 z, s32 room, s32 item)
{
    f32 pos[3];
    s32 kind;
    if (gevrDlightMode() != GEVR_DL_MODE_ALL) return;
    s_gunShots++;
    kind = gevrDlightGunKind(item);
    if (kind < 0) return;
    s_gunLit++;
    pos[0] = x;
    pos[1] = y;
    pos[2] = z;
    gevrDlightFlash(kind, key, pos, room);
}

/* a bullet's spark off a wall or an object */
void gevrDlightSpark(f32 x, f32 y, f32 z, s32 room)
{
    static u32 s_next;
    f32 pos[3];
    if (gevrDlightMode() != GEVR_DL_MODE_ALL) return;
    pos[0] = x;
    pos[1] = y;
    pos[2] = z;
    /* four rotating keys: a burst's sparks share a few envelopes rather than filling the pool */
    gevrDlightFlash(GEVR_DL_KIND_SPARK, 0x5000u + (s_next++ & 3u), pos, room);
}

/* whether this player's own first-person gun is drawn here (gunfire.c lights its flash) */
static s32 playerDrawnHere(s32 playernum)
{
    if (!netIsActive()) return 1;
    return playernum == netGetLocalSlot() || gevrNetSlotIsLocalHuman(playernum);
}

/* the room a prop stands in: its room list, else its floor tile's (the player's list is often empty) */
static s32 propRoom(PropRecord *prop)
{
    if (prop == NULL) return -1;
    if (prop->rooms[0] != 0xFF) return prop->rooms[0];
    if (prop->stan != NULL) return getTileRoom(prop->stan);
    return -1;
}

static s32 playerRoom(struct player *pl)
{
    return pl != NULL ? propRoom(pl->prop) : -1;
}

/* gunfire.c: a local player's gun flashes at its muzzle (world units) */
void gevrDlightPlayerGunFlash(s32 handnum, const coord3d *muzzle, s32 item)
{
    s32 playernum;
    if (g_gevrExtraPass || muzzle == NULL || gevrDlightMode() != GEVR_DL_MODE_ALL) return;
    playernum = get_cur_playernum();
    if (!playerDrawnHere(playernum)) return;
    gevrDlightGunFlash(GEVR_DL_KEY_PLAYER(playernum, handnum), muzzle->x, muzzle->y, muzzle->z,
                       playerRoom(g_CurrentPlayer), item);
}

/*
 * propobj.c: a character's held gun shows its flash; handmtx is the hand's
 * matrix in the current view's camera space. A player's body whose own gun
 * this machine draws (split screen: the other player's view of you) is left
 * to gunfire.c, so one flash is one light.
 */
void gevrDlightChrGunFlash(ChrRecord *chr, s32 hand, const Mtxf *handmtx, s32 item)
{
    Mtxf *v2w;
    coord3d c;
    s32 i, room;
    if (g_gevrExtraPass || chr == NULL || chr->prop == NULL || handmtx == NULL
        || gevrDlightMode() != GEVR_DL_MODE_ALL) {
        return;
    }
    for (i = 0; i < MAX_PLAYER_COUNT; i++) {
        if (g_playerPointers[i] != NULL && g_playerPointers[i]->prop == chr->prop && playerDrawnHere(i)) return;
    }
    if ((v2w = currentPlayerGetViewToWorldMtxf()) == NULL) return;
    c.x = handmtx->m[3][0];
    c.y = handmtx->m[3][1];
    c.z = handmtx->m[3][2];
    if (!isfinite(c.x) || !isfinite(c.y) || !isfinite(c.z)
        || fabsf(c.x) > 1.0e6f || fabsf(c.y) > 1.0e6f || fabsf(c.z) > 1.0e6f) {
        return;   /* not computed this frame */
    }
    mtx4TransformVecInPlace(v2w, &c);
    room = propRoom(chr->prop);
    gevrDlightGunFlash(GEVR_DL_KEY_CHR(chr->chrnum, hand), c.x, c.y, c.z, room, item);
}
