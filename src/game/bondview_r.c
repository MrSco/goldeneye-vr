#include <stdio.h>
#include <ultra64.h>
#ifdef GEVR
#include "gevr_control.h"
#include "net_horde.h"
#endif
#include <memp.h>
#include <bondconstants.h>
#include <boss.h>
#include "math_atan2f.h"
#include "bondview_r.h"
#include "bondview.h"
#include "random.h"
#include "game/bondinv.h"
#include "game/chrai.h"
#include "game/chr.h"
#include "game/front.h"
#include "game/gun.h"
#include "game/language.h"
#include "game/player.h"
#include "game/ramromreplay.h"
#include "game/stan.h"
#include "game/gevr_bot.h"
#include "game/gevr_ctf.h"
#include "game/gevr_snd.h"
#ifdef GEVR
#include <stdlib.h>
#include <string.h>
#include "system.h"
#include "net_game.h"
#include "net_coop.h"
extern int netGetLocalSlot(void);
#endif


/**
 * Address 0x8002A780.
*/
struct coord3d default_start_position = { 0 };

#ifdef GEVR
/*
 * Issue #95: the guns a stage can put in a player's hand, as the stage load
 * meets them here (the start items, the pickups after the MP weapon set's
 * substitution, the guards' guns they drop, online loadouts), so their HD
 * pack textures can be decoded before the first switch to each
 * (gevrPreloadStageGuns, gfx_pc.cpp gevrTexpackWarmDl).
 */
extern GunModelFileRecord gitem_structs[];
extern void texInitPool(struct texpool *pool, u8 *start, s32 len);
extern void load_object_fill_header(struct ModelFileHeader *objheader, u8 *name, u8 *dst, s32 size, struct texpool *buffer);
extern void modelIterateDisplayLists(ModelFileHeader *fileheader, ModelNode **nodeptr, Gfx **gdlptr);
extern int gevrTexpackWarmDl(const void *dl, const void *seg5, const void *buf, int len);
extern int gevrTexpackWarmOutside(void);
extern int VrDetailedGuns;                              /* goldeneye-vr.ini DetailedGuns */
extern ModelFileHeader *gevrHeldGunPreload(s32 item, u8 **buf, s32 *len);   /* gevr_heldgun.c */
extern void gevrHeldGunReset(void);
extern s32 g_gevrHandPatchSkip;                         /* gevr_handpatch.c */
static u8 s_gevrStageGuns[(ITEM_IDS_MAX + 7) / 8];

static void gevrStageGunNote(ITEM_IDS item)
{
    if (item > ITEM_UNARMED && item < ITEM_IDS_MAX)
    {
        s_gevrStageGuns[item >> 3] |= 1 << (item & 7);
    }
}

void gevrStageGunsReset(void)
{
    memset(s_gevrStageGuns, 0, sizeof(s_gevrStageGuns));
    gevrTexpackWarmDl(NULL, NULL, NULL, 0);
    gevrHeldGunReset();
    {
        extern void gevrRemoteArmsReset(void);
        gevrRemoteArmsReset();
    }
    {
        extern void gevrBodySlotsReset(void);   /* gevr_bodyslots.c: a new stage's slots start empty */

        gevrBodySlotsReset();
        extern void gevrReloadInventoryReset(void);
        gevrReloadInventoryReset();
        extern void gevrPullReset(void);   /* gevr_forcepull.c: nothing in flight into a new stage */
        gevrPullReset();
        extern void gevrPlayerDropReset(void);   /* gevr_weapondrop.c: clear player-dropped weapons on stage load */
        gevrPlayerDropReset();
    }
}

/*
 * Each noted gun's model, loaded into a scratch buffer as the weapon panel
 * loads its own (bondview2.c gevrWeaponPanelModel), its display lists warmed.
 * With the detailed held guns on they load into the cache guards' and other
 * players' guns are drawn from (gevr_heldgun.c) instead, and stay. The scratch buffer is kept: the hand
 * patch's slots are per buffer address (and skipped here anyway, the hands
 * being hidden). Nothing of the game's own gun slots is touched.
 */
#define GEVR_SG_MODELSIZE 0x40000
#define GEVR_SG_BUFSIZE   0x70000

void gevrPreloadStageGuns(void)
{
    static u8 *s_buf;
    static ModelFileHeader s_header;
    s32 item, guns = 0, textures = 0;
    u64 start = sysGetMicroseconds();

    for (item = ITEM_UNARMED + 1; item < ITEM_IDS_MAX; item++)
    {
        ModelFileHeader *header = NULL;
        u8 *buf = NULL;   /* the gun's model and textures: all the warm-up may read */
        s32 len = 0;
        struct texpool pool;
        ModelNode *node = NULL;
        Gfx *gdl = NULL;

        if (!(s_gevrStageGuns[item >> 3] & (1 << (item & 7)))
            || gitem_structs[item].item_header == NULL || gitem_structs[item].item_file_name == NULL)
        {
            continue;
        }

        if (VrDetailedGuns)
        {
            header = gevrHeldGunPreload(item, &buf, &len);
        }
        else
        {
            if (s_buf == NULL && (s_buf = malloc(GEVR_SG_BUFSIZE)) == NULL)
            {
                return;
            }

            s_header = *gitem_structs[item].item_header;
            texInitPool(&pool, s_buf + GEVR_SG_MODELSIZE, GEVR_SG_BUFSIZE - GEVR_SG_MODELSIZE);
            g_gevrHandPatchSkip = TRUE;
            load_object_fill_header(&s_header, (u8 *)gitem_structs[item].item_file_name, s_buf, GEVR_SG_MODELSIZE, &pool);
            g_gevrHandPatchSkip = FALSE;
            header = s_header.RootNode != NULL ? &s_header : NULL;
            buf = s_buf;
            len = GEVR_SG_BUFSIZE;
        }

        if (header == NULL)
        {
            continue;
        }

        guns++;

        do
        {
            modelIterateDisplayLists(header, &node, &gdl);

            if (gdl != NULL)
            {
                textures += gevrTexpackWarmDl((u8 *)header->Switches + ((uintptr_t)gdl & 0xffffff), header->Switches, buf, len);
            }
        }
        while (node != NULL);
    }

    if (guns > 0)
    {
        sysLogPrintf(LOG_NOTE, "gunpreload: %d stage guns, %d pack textures queued, %d left unread past their gun's buffer (%u us)",
                     guns, textures, gevrTexpackWarmOutside(), (u32)(sysGetMicroseconds() - start));
    }
}
#endif

u32 weaponLoadProjectileModels(ITEM_IDS modelid)
{
    s32 model;

#ifdef GEVR
    gevrStageGunNote(modelid);
#endif
    model = -1;
    switch(modelid)
    {
    case ITEM_THROWKNIFE:
        model = PROJECTILES_TYPE_KNIFE;
        break;
    case ITEM_GRENADELAUNCH:
        model = PROJECTILES_TYPE_GLAUNCH_ROUND;
        break;
    case ITEM_ROCKETLAUNCH:
        model = PROJECTILES_TYPE_ROCKET_ROUND;
        break;
    case ITEM_GRENADE:
        model = PROJECTILES_TYPE_GRENADE;
        break;
    case ITEM_TIMEDMINE:
        model = PROJECTILES_TYPE_TIMED_MINE;
        break;
    case ITEM_PROXIMITYMINE:
        model = PROJECTILES_TYPE_PROX_MINE;
        break;
    case ITEM_REMOTEMINE:
        model = PROJECTILES_TYPE_REMOTE_MINE;
        break;
    case ITEM_TANKSHELLS:
        model = PROJECTILES_TYPE_ROCKET_ROUND2;
        break;
    case ITEM_BOMBCASE:
        model = PROJECTILES_TYPE_BOMBCASE;
        break;
    case ITEM_PLASTIQUE:
        model = PROJECTILES_TYPE_PLASTIQUE;
        break;
    case ITEM_BUG:
        model = PROJECTILES_TYPE_BUG;
        break;
    case ITEM_MICROCAMERA:
        model = PROJECTILES_TYPE_MICROCAMERA;
    }

    if (-1 < model)
    {
        return modelLoad(model);
    }
    return 0;
}

#ifdef GEVR
/*
 * Online a stage can have fewer start pads than players (issue #88: eight
 * slots on maps made for four), and netStartPad then gives a later slot a pad
 * an earlier one stands on. share counts those earlier slots. Stand this one
 * a metre per share off the pad instead: the first of eight directions (from
 * the slot, so two sharers part ways) whose floor is reached in a straight
 * line from the pad, a player's width beyond it too, at about the pad's
 * height. With no such floor the player keeps the pad, as before.
 */
static void gevrSpreadStartPad(coord3d *pos, StandTile **stan, s32 share, s32 slot)
{
    f32 base = bondviewYPositionRelated(*stan, pos->f[0], pos->f[2]);
    f32 dist = 100.0f * share;
    s32 k;

    for (k = 0; k < 8; k++)
    {
        /* 3 is coprime to 8: k = 0..7 visits every direction once */
        f32 angle = (f32)((slot + k * 3) % 8) * (M_TAU_F / 8.0f);
        f32 dx = sinf(angle);
        f32 dz = cosf(angle);
        StandTile *edge = *stan;
        StandTile *tile = *stan;

        if (!walkTilesBetweenPoints_NoCallback(&edge, pos->f[0], pos->f[2], pos->f[0] + dx * (dist + 40.0f), pos->f[2] + dz * (dist + 40.0f))
            || edge == NULL
            || !walkTilesBetweenPoints_NoCallback(&tile, pos->f[0], pos->f[2], pos->f[0] + dx * dist, pos->f[2] + dz * dist)
            || tile == NULL
            || fabsf(bondviewYPositionRelated(tile, pos->f[0] + dx * dist, pos->f[2] + dz * dist) - base) > 30.0f)
        {
            continue;
        }
        pos->f[0] += dx * dist;
        pos->f[2] += dz * dist;
        *stan = tile;
        sysLogPrintf(LOG_NOTE, "spawn: slot %d shares its start pad (%d before it), standing %.0f off it", slot, share, dist);
        return;
    }
    sysLogPrintf(LOG_NOTE, "spawn: slot %d shares its start pad (%d before it) with no floor beside it", slot, share);
}

/*
 * More online players than a stage has start pads (Egypt has six, the
 * host may pick eight): the stage gains start pads at its ammo spots, the
 * farthest from every start pad so far, enough for one each. Rare put the
 * multiplayer ammo on open floor inside the play area, and standing on a box
 * only collects ammo (a weapon or armour spot would hand a player a gun).
 * On the ROM's maps that need them these land 11 to 40 m from every other
 * start (Rare's own nearest pads: 10 to 68 m on those maps, 2.2 m on
 * Archives; world units are centimetres at the level's scale, bg.c
 * levelinfotable). Respawns pick among them too (bondview.c
 * bondviewGetRandomSpawnPadIndex keeps players 10 m apart where it can).
 * Every headset derives the same pads from the setup, so the match seed's
 * permutation (netStartPad) still agrees.
 */
extern s32 sizepropdef(PropDefHeaderRecord *pdef);   /* loadobjectmodel.c */
#define GEVR_START_PADS_MAX 16                       /* bondview2.c g_Startpad */
static PadRecord s_gevrExtraStartPads[MAX_PLAYER_COUNT];

/* a setup object with a body, which a player cannot share a spot with */
static s32 gevrSolidObjectNear(f32 x, f32 z, f32 radius)
{
    PropDefHeaderRecord *def;

    for (def = g_CurrentSetup.propDefs; def->type != PROPDEF_END; def = sizepropdef(def) + def)
    {
        ObjectRecord *obj = (ObjectRecord *) def;
        PadRecord *pad;

        switch (def->type)
        {
            case PROPDEF_DOOR: case PROPDEF_PROP: case PROPDEF_ALARM: case PROPDEF_CCTV:
            case PROPDEF_MONITOR: case PROPDEF_MULTI_MONITOR: case PROPDEF_RACK: case PROPDEF_AUTOGUN:
            case PROPDEF_DEBRIS: case PROPDEF_GAS_RELEASING: case PROPDEF_VEHICHLE: case PROPDEF_AIRCRAFT:
            case PROPDEF_GLASS: case PROPDEF_SAFE: case PROPDEF_TANK: case PROPDEF_TINTED_GLASS:
                break;
            default:
                continue;
        }
        if (obj->pad < 0)
        {
            continue;
        }
        pad = isNotBoundPad(obj->pad) ? &g_CurrentSetup.pads[obj->pad]
                                      : (PadRecord *) &g_CurrentSetup.boundpads[getBoundPadNum(obj->pad)];
        if (sqrtf((pad->pos.x - x) * (pad->pos.x - x) + (pad->pos.z - z) * (pad->pos.z - z)) < radius)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/* room for a player at (x, z): floor at base under a player's width every way, reached in a straight line */
static s32 gevrSpawnRoom(f32 x, f32 z, StandTile *stan, f32 base)
{
    s32 k;

    if (fabsf(bondviewYPositionRelated(stan, x, z) - base) > 30.0f || gevrSolidObjectNear(x, z, 150.0f))
    {
        return FALSE;
    }
    for (k = 0; k < 8; k++)
    {
        f32 angle = (f32) k * (M_TAU_F / 8.0f);
        f32 ex = x + sinf(angle) * 40.0f;
        f32 ez = z + cosf(angle) * 40.0f;
        StandTile *tile = stan;

        if (!walkTilesBetweenPoints_NoCallback(&tile, x, z, ex, ez) || tile == NULL
            || fabsf(bondviewYPositionRelated(tile, ex, ez) - base) > 30.0f)
        {
            return FALSE;
        }
    }
    return TRUE;
}

/*
 * A spot for a player at an ammo pad: the pad itself, or as Perfect Dark's
 * chrAdjustPosForSpawn does, 60 cm off it in one of eight directions. The
 * pad must sit on its floor as the start pads do (not on a table or crate).
 */
static s32 gevrAmmoSpawnSpot(PadRecord *pad, f32 lift, coord3d *pos, StandTile **stan)
{
    f32 base;
    s32 k;

    if (pad->stan == NULL)
    {
        return FALSE;
    }
    base = bondviewYPositionRelated(pad->stan, pad->pos.x, pad->pos.z);
    if (fabsf(pad->pos.y - base - lift) > 40.0f)
    {
        return FALSE;
    }
    if (gevrSpawnRoom(pad->pos.x, pad->pos.z, pad->stan, base))
    {
        *pos = pad->pos;
        *stan = pad->stan;
        return TRUE;
    }
    for (k = 0; k < 8; k++)
    {
        f32 angle = (f32) k * (M_TAU_F / 8.0f);
        f32 x = pad->pos.x + sinf(angle) * 60.0f;
        f32 z = pad->pos.z + cosf(angle) * 60.0f;
        StandTile *tile = pad->stan;

        if (walkTilesBetweenPoints_NoCallback(&tile, pad->pos.x, pad->pos.z, x, z) && tile != NULL
            && gevrSpawnRoom(x, z, tile, base))
        {
            pos->x = x;
            pos->y = pad->pos.y;
            pos->z = z;
            *stan = tile;
            return TRUE;
        }
    }
    return FALSE;
}

/* stanTestVolume tests polygon edges, not a point deep inside an object.
 * After its room lookup, check those interiors too, at the player's height.
 * Reversed height bounds (0, 1) disable Y filtering in the retail routines:
 * that made ceilings and scenery on another floor block every alternative. */
static s32 gevrCoopSpawnClear(coord3d *pos, StandTile *tile)
{
    const s32 cdtypes = CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER;
    const f32 floor = stanGetPositionYValue(tile, pos->x, pos->z);
    StandTile *volume = tile;
    s16 *index;
    if (stanTestVolume(&volume, pos->x, pos->z, 30.0f, cdtypes, 180.0f, 30.0f) >= 0)
        return FALSE;
    for (index = ptr_list_object_lookup_indices; *index >= 0; index++)
    {
        PropRecord *prop = &g_Props[*index];
        rect4f *polygon;
        s32 edges;
        f32 top, bottom;
        if (!propIsOfCdType(prop, cdtypes)) continue;
        chraiGetCollisionBounds(prop, &polygon, &edges, &top, &bottom);
        if (edges > 0 && bottom <= floor + 180.0f && top >= floor + 30.0f
            && chrpropTestPointInPolygon(pos, polygon, edges)) return FALSE;
    }
    return TRUE;
}

/* A pad inside scenery must be able to reach a clear point outside that
 * scenery. Ignore only footprints containing the anchor for this path test;
 * restore them before testing the destination. Other objects/doors and the
 * floor still block the path. The game's collision toggle is synchronous. */
static s32 gevrCoopSpawnPath(const coord3d *origin, const coord3d *candidate, StandTile **tile)
{
    const s32 cdtypes = CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER;
    StandTile *start = *tile;
    PropRecord *ignored[8];
    s32 count = 0, clear;
    for (;;)
    {
        PropRecord *prop;
        rect4f *polygon;
        s32 edges;
        f32 top, bottom;
        coord3d anchor = *origin;
        *tile = start;
        clear = stanTestLineUnobstructed(tile, origin->x, origin->z, candidate->x, candidate->z,
                                       cdtypes, 180.0f, 30.0f, 0.0f, 1.0f);
        if (clear || count == 8) break;
        prop = stanSavedColl_posData;
        if (!prop || (prop->type != PROP_TYPE_OBJ && prop->type != PROP_TYPE_DOOR)) break;
        chraiGetCollisionBounds(prop, &polygon, &edges, &top, &bottom);
        if (edges <= 0 || !chrpropTestPointInPolygon(&anchor, polygon, edges)) break;
        ignored[count++] = prop;
        sub_GAME_7F03D058(prop, FALSE);
    }
    while (count > 0) sub_GAME_7F03D058(ignored[--count], TRUE);
    return clear;
}

/*
 * The floor really under (x, z), at or below y, from every room. A tile a
 * caller carries (another player's copy, a walk across a portal) need not be
 * the one the point stands on, and a player put on the wrong one stands
 * outside the level and walks through walls (user report, 2026-10-18: a
 * co-op joiner on Facility started outside the bounds, walked through a
 * wall into the host's room and stuck in it). NULL when the point is over
 * no floor at all.
 */
static StandTile *gevrSpawnGround(f32 x, f32 y, f32 z, StandTile *prefer, f32 *floor)
{
    coord3d probe;
    s32 incentre = FALSE;
    StandTile *tile;

    probe.x = x;
    probe.y = y;
    probe.z = z;
    tile = stanFindGroundAtCyl(&probe, 0.0f, NULL, prefer, floor, &incentre);
    return tile != NULL && incentre ? tile : NULL;
}

/* Shared by mission starts and late joins/revives. Search near the intended
 * entrance, testing the whole player cylinder and the path to it, rather
 * than accepting a floor point inside scenery (#164). Reservations keep
 * all four placements separate even before their player props exist. */
s32 gevrCoopFindSpawnSpot(coord3d *pos, StandTile **stan, f32 facing,
        const coord3d *reserved, s32 count)
{
    const coord3d origin = *pos;
    f32 base = stanGetPositionYValue(*stan, origin.x, origin.z);
    s32 ring, k, i;

    {
        /* start from the floor the point is really on */
        f32 floor;
        StandTile *ground = gevrSpawnGround(origin.x, origin.y + 10.0f, origin.z, *stan, &floor);

        if (ground != NULL)
        {
            *stan = ground;
            base = floor;
        }
    }
    /* The spot itself first; a reservation within reach rules it out. */
    for (ring = 0; ring <= 6; ring++)
    {
        for (k = 0; k < (ring == 0 ? 1 : 16); k++)
        {
            f32 angle = facing + (f32)((k * 5) % 16) * (M_TAU_F / 16.0f);
            coord3d candidate = origin;
            StandTile *tile = *stan;
            candidate.x += sinf(angle) * (70.0f * ring);
            candidate.z += cosf(angle) * (70.0f * ring);
            for (i = 0; i < count; i++)
            {
                f32 dx = candidate.x - reserved[i].x;
                f32 dz = candidate.z - reserved[i].z;
                if (dx * dx + dz * dz < 65.0f * 65.0f) break;
            }
            if (i != count
                || !gevrCoopSpawnPath(&origin, &candidate, &tile)
                || tile == NULL
                || fabsf(stanGetPositionYValue(tile, candidate.x, candidate.z) - base) > 30.0f) continue;
            {
                /* inside the level: a floor found there, at the walk's height */
                f32 floor;
                StandTile *ground = gevrSpawnGround(candidate.x, base + 60.0f, candidate.z, tile, &floor);

                if (ground == NULL || fabsf(floor - base) > 30.0f) continue;
                tile = ground;
            }
            if (!gevrCoopSpawnClear(&candidate, tile)) continue;
            /* Reject a cylinder straddling a ledge or a steep floor step. */
            for (i = 0; i < 8; i++)
            {
                f32 a = (f32)i * (M_TAU_F / 8.0f);
                f32 x = candidate.x + sinf(a) * 30.0f;
                f32 z = candidate.z + cosf(a) * 30.0f;
                StandTile *edge = tile;
                if (!walkTilesBetweenPoints_NoCallback(&edge, candidate.x, candidate.z, x, z)
                    || edge == NULL || fabsf(stanGetPositionYValue(edge, x, z) - base) > 30.0f) break;
            }
            if (i != 8) continue;
            *pos = candidate;
            *stan = tile;
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * Every player spawn (a mission start, a co-op joiner, a multiplayer
 * respawn) ends here (user, 2026-10-18: no mode may put a player outside the
 * level, in another player or in an object). A clear spot near *pos; failing
 * that, near the setup's pads in the same room, nearest first (a co-op
 * joiner's teammate may stand where no start pad is, Facility's last room).
 * FALSE leaves *pos and *stan as they were.
 */
s32 gevrSpawnSafeSpot(coord3d *pos, StandTile **stan, f32 facing, const coord3d *reserved, s32 count)
{
    coord3d spot = *pos;
    StandTile *tile = *stan;
    s32 room;
    s32 tried[16];
    s32 ntried = 0;
    s32 npads = 0;
    s32 i;

    if (tile == NULL)
    {
        f32 floor;
        tile = gevrSpawnGround(pos->x, pos->y + 10.0f, pos->z, NULL, &floor);
        if (tile == NULL)
        {
            return FALSE;
        }
    }
    if (gevrCoopFindSpawnSpot(&spot, &tile, facing, reserved, count))
    {
        *pos = spot;
        *stan = tile;
        return TRUE;
    }
    room = tile->room;
    if (g_CurrentSetup.pads != NULL)
    {
        while (g_CurrentSetup.pads[npads].plink)
        {
            npads++;
        }
    }
    while (ntried < (s32)ARRAYCOUNT(tried))
    {
        s32 best = -1;
        f32 bestdist = 0.0f;

        for (i = 0; i < npads; i++)
        {
            PadRecord *pad = &g_CurrentSetup.pads[i];
            f32 dx, dz, d;
            s32 j;

            if (pad->stan == NULL || pad->stan->room != room)
            {
                continue;
            }
            for (j = 0; j < ntried && tried[j] != i; j++);
            if (j != ntried)
            {
                continue;
            }
            dx = pad->pos.x - pos->x;
            dz = pad->pos.z - pos->z;
            d = dx * dx + dz * dz;
            if (best < 0 || d < bestdist)
            {
                best = i;
                bestdist = d;
            }
        }
        if (best < 0)
        {
            break;
        }
        tried[ntried++] = best;
        spot = g_CurrentSetup.pads[best].pos;
        tile = g_CurrentSetup.pads[best].stan;
        if (gevrCoopFindSpawnSpot(&spot, &tile, facing, reserved, count))
        {
            sysLogPrintf(LOG_NOTE, "spawn: nothing clear at (%.0f %.0f %.0f); pad %d in room %d instead",
                         pos->x, pos->y, pos->z, best, room);
            *pos = spot;
            *stan = tile;
            return TRUE;
        }
    }
    sysLogPrintf(LOG_ERROR, "spawn: no clear spot near (%.0f %.0f %.0f) or in room %d", pos->x, pos->y, pos->z, room);
    return FALSE;
}

static void gevrCoopStartSpot(coord3d *pos, StandTile **stan, PadRecord *pad, s32 slot)
{
    coord3d reserved[4];
    s32 i;
    /* Recompute earlier slots from the pad, independent of loading order,
     * local slot and match seed, including the first player's clearance. */
    for (i = 0; i <= slot && i < 4; i++)
    {
        coord3d candidate = pad->pos;
        StandTile *tile = pad->stan;
        f32 facing = atan2f(pad->look.x, pad->look.z) + M_PI_F;
        if (!gevrSpawnSafeSpot(&candidate, &tile, facing, reserved, i))
            sysLogPrintf(LOG_ERROR, "coop: no clear start for slot %d near entrance", i);
        reserved[i] = candidate;
        if (i == slot) { *pos = candidate; *stan = tile; }
    }
}

/*
 * A start pad with no floor tile under it: its stan link names a tile the
 * stage's collision lacks, as a ROM hack's leftover multiplayer setup does on
 * a level the hack rebuilt (Goldfinger 64's Facility, Caverns and Cradle,
 * TND64's Archives, Jungle and Caverns, Mirror Mode's Statue and Cradle; none
 * of them on the hack's own multiplayer menu). Rare's debug build asserts a
 * start pad has one (bondviewLoadSetupIntroSection); the release build read
 * the floor's height through the NULL. Such a pad is left out as the setup is
 * read, as Dab's converter builds spawns only from pads on a floor
 * (geconvert.c flooredPads), so every start, respawn, bot and spread uses the
 * pads that have one. With none left, each stands on the floor nearest it,
 * found by GoldenEye's own search for a stage with no start pads (stan.c
 * sub_GAME_7F0AFB78, the else branch below), so the players still start
 * apart. GoldenEye's and Mario Characters' start pads all have a floor.
 */
static PadRecord *s_gevrFloorless[GEVR_START_PADS_MAX];
static s32 s_gevrFloorlessCount;
static PadRecord s_gevrFlooredStartPads[GEVR_START_PADS_MAX];

/* the setup intro's spawn pad: a start pad, or one with no floor tile set aside */
static void gevrTakeStartPad(PadRecord *pad)
{
    if (pad->stan == NULL)
    {
        if (s_gevrFloorlessCount < GEVR_START_PADS_MAX)
        {
            s_gevrFloorless[s_gevrFloorlessCount++] = pad;
        }
    }
    else if (startpadcount < GEVR_START_PADS_MAX)
    {
        g_Startpad[startpadcount++] = pad;
    }
}

/* after the intro is read: the start pads with no floor tile left out, or with none left
 * each on the floor nearest it */
static void gevrFloorStartPads(void)
{
    s32 kept = startpadcount;
    s32 i;

    if (s_gevrFloorlessCount == 0)
    {
        return;
    }
    for (i = 0; kept == 0 && i < s_gevrFloorlessCount; i++)
    {
        PadRecord *pad = &s_gevrFlooredStartPads[i];

        *pad = *s_gevrFloorless[i];
        pad->stan = sub_GAME_7F0AFB78(&pad->pos.x, &pad->pos.y, &pad->pos.z, 30.0f);
        if (pad->stan != NULL)
        {
            g_Startpad[startpadcount++] = pad;
        }
    }
    if (get_cur_playernum() == 0)
    {
        sysLogPrintf(LOG_NOTE, "spawn: %d start pad(s) have no floor tile under them: %s", s_gevrFloorlessCount,
                     kept ? "left out" : "each on the floor nearest it");
    }
}

static void gevrAddOnlineStartPads(void)
{
    extern bool netIsActive(void);
    s32 need = getPlayerCount() - startpadcount;
    s32 original = startpadcount;
    f32 lift;
    f32 cx = 0.0f;
    f32 cz = 0.0f;
    s32 i;

    if (!netIsActive() || gevrCoopActive() || need <= 0 || startpadcount == 0 || g_Startpad[0]->stan == NULL || g_CurrentSetup.propDefs == NULL)
    {
        return;
    }
    /* the floor graph (gevrBotNavMainArea) of this stage: the last one's can
     * sit at the same address, and boss.c forgets it only after the load.
     * Once a load: this runs for each player, the first one first. */
    if (get_cur_playernum() == 0)
    {
        gevrBotNavForget();
    }
    if (startpadcount + need > GEVR_START_PADS_MAX)
    {
        need = GEVR_START_PADS_MAX - startpadcount;
    }
    /* how high a start pad sits over its floor; and the middle of the start pads, to face */
    lift = g_Startpad[0]->pos.y - bondviewYPositionRelated(g_Startpad[0]->stan, g_Startpad[0]->pos.x, g_Startpad[0]->pos.z);
    for (i = 0; i < startpadcount; i++)
    {
        cx += g_Startpad[i]->pos.x / (f32) startpadcount;
        cz += g_Startpad[i]->pos.z / (f32) startpadcount;
    }
    for (i = 0; i < need; i++)
    {
        PropDefHeaderRecord *def;
        PadRecord *extra = &s_gevrExtraStartPads[i];
        coord3d bestpos;
        StandTile *beststan = NULL;
        s32 bestpad = -1;
        f32 bestdist = 0.0f;
        f32 dx;
        f32 dz;
        f32 len;

        for (def = g_CurrentSetup.propDefs; def->type != PROPDEF_END; def = sizepropdef(def) + def)
        {
            ObjectRecord *obj = (ObjectRecord *) def;
            PadRecord *pad;
            coord3d pos;
            StandTile *stan;
            f32 nearest = 1e30f;
            s32 j;

            if (def->type != PROPDEF_AMMO || obj->pad < 0 || !(isNotBoundPad(obj->pad)))
            {
                continue;
            }
            pad = &g_CurrentSetup.pads[obj->pad];
            for (j = 0; j < startpadcount; j++)
            {
                f32 jx = g_Startpad[j]->pos.x - pad->pos.x;
                f32 jz = g_Startpad[j]->pos.z - pad->pos.z;
                f32 d = sqrtf(jx * jx + jz * jz);

                if (d < nearest) nearest = d;
            }
            /* the farthest; a tie keeps the earlier record, the same on every headset.
             * On the main floor: not shut in behind glass, as Stack's and
             * Library's farthest crate is, in a glass case (gevr_botnav.c). */
            if (nearest <= bestdist || !gevrAmmoSpawnSpot(pad, lift, &pos, &stan) || !gevrBotNavMainArea(stan))
            {
                continue;
            }
            bestpad = obj->pad;
            bestdist = nearest;
            bestpos = pos;
            beststan = stan;
        }
        if (bestpad < 0)
        {
            break;
        }
        *extra = g_CurrentSetup.pads[bestpad];
        extra->pos = bestpos;
        extra->stan = beststan;
        dx = cx - bestpos.x;
        dz = cz - bestpos.z;
        len = sqrtf(dx * dx + dz * dz);
        extra->look.x = len > 1.0f ? dx / len : 0.0f;
        extra->look.y = 0.0f;
        extra->look.z = len > 1.0f ? dz / len : 1.0f;
        g_Startpad[startpadcount++] = extra;
    }
    if (get_cur_playernum() == 0)
    {
        sysLogPrintf(LOG_NOTE, "spawn: %d players, %d start pads; %d more at ammo spots",
                     getPlayerCount(), original, startpadcount - original);
        for (i = 0; i < startpadcount; i++)
        {
            sysLogPrintf(LOG_NOTE, "spawn: start pad %d at %.0f %.0f %.0f room %d", i,
                         g_Startpad[i]->pos.x, g_Startpad[i]->pos.y, g_Startpad[i]->pos.z,
                         g_Startpad[i]->stan ? g_Startpad[i]->stan->room : -1);
        }
    }
}
#endif

void bondviewLoadSetupIntroSection(void)
{

#define FLOAT_INIT 0


#if defined(VERSION_EU)
#define FIELD_6C_FACTOR 0.20039999485f
#define FIELD_3B8_FACTOR 0.118799984455f
#else
#define FIELD_6C_FACTOR 0.170000016689f
#define FIELD_3B8_FACTOR 0.100000023842f
#endif

    // declarations

    struct coord3d start_pos;
    f32 start_look_angle;
    StandTile *start_stan;
    struct SetupIntroEmpty *intro_record;
    s32 set_starting_weapon;
    s32 rand_camera_index;
    CreditsEntry *credits;
    s32 rand_pad_index;
    f32 stan_height;
    s32 i;
    struct SetupIntroItem *intro_item;
    struct SetupIntroSwirl *intro_swirl;
    struct SetupIntroWatch *intro_watch;
    struct SetupIntroCredits *intro_credits;
    s32 padding[5];

    // done with declarations

    start_pos = default_start_position;

    intro_record = (struct SetupIntroEmpty *)g_CurrentSetup.intro;
    g_isBondKIA = 0;
    g_bondviewForceDisarm = 0;
    resolution = 0;
    cameraBufferToggle = 0;
    cameraFrameCounter1 = 0;
    set_starting_weapon = 0;
    cameraFrameCounter2 = 0;
    start_look_angle = FLOAT_INIT;

    if (bossGetStageNum() == LEVELID_CUBA)
    {
        resolution = (s32)mempAllocBytesInBank(0x46EA0, MEMPOOL_STAGE);
        resolution = (resolution + 0x3f) & ~0x3F;
        cameraFrameCounter1 = 1;
    }

    camera_80036438 = 0;
    credits_state = 0;
    credits_pointer = NULL;
    g_ForceBondMoveOffset.f[0] = FLOAT_INIT;
    g_ForceBondMoveOffset.f[1] = FLOAT_INIT;
    g_ForceBondMoveOffset.f[2] = FLOAT_INIT;
    g_SurroundBondWithExplosionsFlag = 0;
    startpadcount = 0;
#ifdef GEVR
    s_gevrFloorlessCount = 0;
#endif
    g_PlayerIsInTank = 0;
    g_WorldTankProp = 0;
    g_PlayerTankProp = NULL;
#ifdef GEVR
    {
        extern void gevrCoopTankReset(void);
        gevrCoopTankReset();
    }
#endif
    g_PlayerTankYOffset = FLOAT_INIT;
    g_TankSfxState[0] = NULL;
    g_TankSfxState[1] = NULL;
    g_TankTurnSpeed = FLOAT_INIT;
    g_TankOrientationAngle = FLOAT_INIT;
    tank_turret_unused_angle = FLOAT_INIT;
    g_TankTurretVerticalAngle = FLOAT_INIT;
    g_TankTurretVerticalAngleRelated = FLOAT_INIT;
    g_TankTurretOrientationAngleRad = FLOAT_INIT;
    g_TankTurretOrientationAngleDeg = FLOAT_INIT;
    tank_turret_turn_speed = FLOAT_INIT;
    g_BondCanEnterTank = 0;
    g_TankTurretAngle = FLOAT_INIT;
    g_TankTurretTurn = FLOAT_INIT;
    g_ExplodeTankOnDeathFlag = 0;
    is_timer_active = 1;
    g_PlayerInvincible = FALSE;
#ifdef GEVR
    /*
     * Co-op (#94): every slot loads its intro (lv.c lvlStageLoad), and these
     * are the mission's one intro: its camera list (linked by the first
     * player only, below), its clock and its mode. The first player's load
     * sets them; the others keep them.
     */
    if (!gevrCoopActive() || get_cur_playernum() == 0)
#endif
    {
    g_CameraMode = 0;
    g_CameraAfterCinema = 0;
    camera_fade_active = 0;
    stop_time_flag = 0;
    camera_transition_timer = FLOAT_INIT;
    intro_camera_index = CAMERAMODE_INTRO;
    g_IntroSwirl = NULL;
    ptr_random06cam_entry = NULL;
    g_CurrentSetupIntroCamera = NULL;
    g_SetupIntroCameraCount = 0;
    mission_timer = 0;
    }
    watch_time_0 = 0;
    g_IntroAnimationIndex = 0;
    watch_transition_time = 0.9090909f;
    starting_weapon[GUNLEFT] = ITEM_UNARMED;
    starting_weapon[GUNRIGHT] = ITEM_UNARMED;

    if (intro_record != NULL)
    {
        while (intro_record->type != INTROTYPE_END)
        {
            switch (intro_record->type)
            {
                case INTROTYPE_SPAWN:
                {
                    if (g_CurrentSetup.pads != NULL
                        && (check_ramrom_flags() == ((struct SetupIntroSpawn*)intro_record)->is_demo_playback))
                    {
#ifdef GEVR
                        gevrTakeStartPad(&g_CurrentSetup.pads[((struct SetupIntroSpawn*)intro_record)->index]);
#else
                        g_Startpad[startpadcount] = &g_CurrentSetup.pads[((struct SetupIntroSpawn*)intro_record)->index];
                        startpadcount++;
#endif
                    }

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroSpawn));
                }
                break;

                case INTROTYPE_ITEM:
                {
                    intro_item = (struct SetupIntroItem*)intro_record;

                    if (check_ramrom_flags() == intro_item->is_demo_playback)
                    {
                        weaponLoadProjectileModels(intro_item->item_right);

                        if (intro_item->item_left >= 0)
                        {
                            weaponLoadProjectileModels(intro_item->item_left);
                            bondinvAddDoublesInvItem(intro_item->item_right, intro_item->item_left);
                        }
                        else
                        {
                            bondinvAddInvItem(intro_item->item_right);
                        }

                        if (set_starting_weapon == 0)
                        {
                            starting_weapon[GUNRIGHT] = intro_item->item_right;

                            if(intro_item->item_left);

                            set_starting_weapon = 1;

                            if (intro_item->item_left >= 0)
                            {
                                starting_weapon[GUNLEFT] = intro_item->item_left;
                            }
                        }
                    }

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroItem));
                }
                break;

                case INTROTYPE_AMMO:
                {
                    if (check_ramrom_flags() == ((struct SetupIntroAmmo*)intro_record)->is_demo_playback)
                    {
                        give_cur_player_ammo(((struct SetupIntroAmmo*)intro_record)->ammo_type, ((struct SetupIntroAmmo*)intro_record)->ammo_amount);
                    }

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroAmmo));
                }
                break;

                case INTROTYPE_SWIRL:
                {
                    intro_swirl = (struct SetupIntroSwirl*)intro_record;

                    if (g_IntroSwirl == NULL)
                    {
                        g_IntroSwirl = intro_swirl;
                    }

#ifdef GEVR
                    /*
                     * The records are converted in place, and this runs for
                     * every player at a load (lv.c lvlStageLoad): a second
                     * player read the floats back as integers. Retail loads a
                     * swirl only with one player; an online co-op mission has
                     * one with several (GoldenEye 007 Plus found this; #94).
                     */
                    if (get_cur_playernum() == 0)
#endif
                    {
                    intro_swirl->unk08.fval = intro_swirl->unk08.ival / M_U16_MAX_VALUE_F;
                    intro_swirl->unk0C.fval = intro_swirl->unk0C.ival / M_U16_MAX_VALUE_F;
                    intro_swirl->unk10.fval = intro_swirl->unk10.ival / M_U16_MAX_VALUE_F;
                    intro_swirl->unk14.fval = intro_swirl->unk14.ival / M_U16_MAX_VALUE_F;
                    intro_swirl->unk18.fval = intro_swirl->unk18.ival / M_U16_MAX_VALUE_F;
                    }

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroSwirl));
                }
                break;

                case INTROTYPE_ANIM:
                {
                    g_IntroAnimationIndex = ((struct SetupIntroAnim*)intro_record)->intro_anim;

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroAnim));
                }
                break;

                case INTROTYPE_CUFF:
                {
                    g_CurrentPlayer->bondtype = ((struct SetupIntroCuff*)intro_record)->bondtype;

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroCuff));
                }
                break;

                case INTROTYPE_CAMERA:
                {
                    if (get_cur_playernum() == 0)
                    {
                        ((struct SetupIntroCamera*)intro_record)->prev = g_CurrentSetupIntroCamera;
                        g_CurrentSetupIntroCamera = (struct SetupIntroCamera*)intro_record;
                        g_SetupIntroCameraCount = g_SetupIntroCameraCount + 1;

                        ((struct SetupIntroCamera*)intro_record)->unk04.fval = ((struct SetupIntroCamera*)intro_record)->unk04.ival / 100.0f;
                        ((struct SetupIntroCamera*)intro_record)->unk08.fval = ((struct SetupIntroCamera*)intro_record)->unk08.ival / 100.0f;
                        ((struct SetupIntroCamera*)intro_record)->unk0C.fval = ((struct SetupIntroCamera*)intro_record)->unk0C.ival / 100.0f;
                        ((struct SetupIntroCamera*)intro_record)->unk10.fval = ((struct SetupIntroCamera*)intro_record)->unk10.ival / M_U16_MAX_VALUE_F;
                        ((struct SetupIntroCamera*)intro_record)->unk14.fval = ((struct SetupIntroCamera*)intro_record)->unk14.ival / M_U16_MAX_VALUE_F;

                        ((struct SetupIntroCamera*)intro_record)->lang1c.lang_ptr = langGet(((struct SetupIntroCamera*)intro_record)->lang1c.lang_index[1]);

                        if (((struct SetupIntroCamera*)intro_record)->lang20.lang_index != 0)
                        {
                            ((struct SetupIntroCamera*)intro_record)->lang20.lang_ptr = langGet((u16)((struct SetupIntroCamera*)intro_record)->lang20.lang_index);
                        }
                    }

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroCamera));
                }
                break;

                case INTROTYPE_WATCH:
                {
                    intro_watch = (struct SetupIntroWatch*)intro_record;

                    watch_time_0 = 0;

                    if (intro_watch->minutes > 0)
                    {
                        watch_time_0 += (intro_watch->minutes % 60) * (60*60);
                    }

                    if (intro_watch->hours > 0)
                    {
                        watch_time_0 += ((intro_watch->hours % 12) * (60*60*60));
                    }

                    if (watch_time_0);

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroWatch));
                }
                break;

                case INTROTYPE_CREDITS:
                {
                    intro_credits = (struct SetupIntroCredits*)intro_record;

                    // hack: bad address math
                    credits = (CreditsEntry*)((uintptr_t)g_ptrStageSetupFile + (uintptr_t)(u32)intro_credits->unk04);
                    credits_pointer = credits;

                    // what is the point of this?
                    while (credits->TextId1 != 0 || credits->TextId2 != 0)
                    {
                        credits++;
                    }
#ifdef GEVR
                    /* issue #51: the table port/src/gevr_setup.c emits (Cuba: 5010/5011, 271 entries) */
                    sysLogPrintf(LOG_NOTE, "credits: +0x%X first %04X/%04X, %d entries", (u32)intro_credits->unk04,
                                 credits_pointer->TextId1, credits_pointer->TextId2, (s32)(credits - credits_pointer));
#endif

                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroCredits));
                }
                break;

                default:
                {
                    #ifdef DEBUG
                        ossyncprintf("unknown bondstart type %d!\n",intro_record->type);
                    #endif
                    intro_record = (struct SetupIntroEmpty*)((uintptr_t)intro_record + sizeof(struct SetupIntroEmpty));
                }
                break;

            }
        }
    }

    if (g_CurrentSetupIntroCamera != NULL
#ifdef GEVR
        /* co-op: picked once, with the first player */
        && (!gevrCoopActive() || get_cur_playernum() == 0)
#endif
        )
    {
        ptr_random06cam_entry = g_CurrentSetupIntroCamera;
#ifdef GEVR
        /* co-op (#94): the same camera on every headset, from the party's seed */
        if (gevrCoopActive())
        {
            rand_camera_index = (s32)(gevrCoopIntroSeed() % (u32) g_SetupIntroCameraCount);
        }
        else
#endif
        rand_camera_index = (s32)(randomGetNext() % (u32) g_SetupIntroCameraCount);
#ifdef GEVR
        /*
         * PORT debug hook. The intro camera is chosen at random from the six
         * this stage declares, so each launch takes a different path through
         * the cutscene and a crash need not reproduce. Put an index in
         *   /sdcard/Android/data/com.gevr.port/files/gevr_introcam.txt
         * to pin it and make a failure repeatable. Remove the file for the
         * game's own behaviour.
         */
        {
            FILE *f = gevrControlOpen("/sdcard/Android/data/com.gevr.port/files/gevr_introcam.txt", "r");
            if (f != NULL)
            {
                s32 forced = -1;
                if (fscanf(f, "%d", &forced) == 1 && forced >= 0 &&
                    forced < g_SetupIntroCameraCount)
                {
                    rand_camera_index = forced;
                }
                fclose(f);
            }
        }
        sysLogPrintf(LOG_NOTE, "introcam: using camera %d of %d",
            rand_camera_index, g_SetupIntroCameraCount);
#endif
        while (rand_camera_index > 0)
        {
            rand_camera_index--;
            ptr_random06cam_entry = ptr_random06cam_entry->prev;
        }
    }

#ifdef GEVR
    gevrFloorStartPads();
    gevrAddOnlineStartPads();
    if (get_cur_playernum() == 0)
    {
        gevrCtfStageLoaded();   /* the last stage's flag objects are gone */
        gevrSndStageLoaded();   /* and its bomb */
    }
    sysLogPrintf(LOG_NOTE, "stage: intro cams=%d pads=%d swirl=%p cam0=%p spawnstan=%p",
        g_SetupIntroCameraCount, startpadcount, (void *)g_IntroSwirl,
        (void *)ptr_random06cam_entry,
        startpadcount > 0 ? (void *)g_Startpad[0]->stan : NULL);
#endif

#ifdef GEVR
    gevrPreloadOnlineLoadouts();
#endif
    bondinvAddInvItem(ITEM_FIST);

    if (set_starting_weapon == 0)
    {
        starting_weapon[GUNRIGHT] = ITEM_FIST;
    }

#ifdef GEVR
    gevrGiveOnlineLoadout();
    if (netActiveLoadoutItem(get_cur_playernum(), 0)) {
        starting_weapon[GUNRIGHT] = netActiveLoadoutItem(get_cur_playernum(), 0);
        starting_weapon[GUNLEFT] = ITEM_UNARMED;
    }
#endif
    g_CurrentPlayer->field_78 = FLOAT_INIT;
    g_CurrentPlayer->field_7C = -0.0001f;
    g_CurrentPlayer->field_80 = FLOAT_INIT;

    if (startpadcount > 0)
    {
        if ((getPlayerCount() >= 2) && (startpadcount > 0))
        {
#ifdef GEVR
            /*
             * Online every headset places every slot at stage load, and the
             * random picker only avoids the other players' positions as this
             * headset sees them: each player's own pick differed per headset
             * (the per-player pad counter is a process-wide count), so two
             * players could start on one pad, inside each other (two-headset
             * test). The start pad comes from the match seed instead, a
             * permutation shared by all headsets, one pad per slot.
             */
            extern bool netIsActive(void);
            extern int netStartPad(int slot, int padcount);

            if (netIsActive())
            {
                /* Capture the flag, Search and destroy: the side's own pads (gevr_ctf.c), the same on every headset */
                s32 ctfshare;
                s32 ctfpad = gevrCtfStartPad(get_cur_playernum(), &ctfshare);

                rand_pad_index = gevrCoopActive() ? 0 : ctfpad >= 0 ? ctfpad : netStartPad(get_cur_playernum(), startpadcount);
            }
            else
#endif
            rand_pad_index = bondviewGetRandomSpawnPadIndex();
        }
        else
        {
            rand_pad_index = 0;
        }

#ifdef DEBUG
        assert(g_Startpad[rand_pad_index]->stan); //              (".\\ported\\bondview_r.cpp",0x171,"Assertion failed: g_Startpad[sp]->stan");
#endif

        start_pos.f[0] = g_Startpad[rand_pad_index]->pos.f[0];
        start_pos.f[2] = g_Startpad[rand_pad_index]->pos.f[2];


        start_stan = g_Startpad[rand_pad_index]->stan;
#ifdef GEVR
        if (gevrCoopActive() && start_stan)
        {
            gevrCoopStartSpot(&start_pos, &start_stan, g_Startpad[rand_pad_index], get_cur_playernum());
        }
        else if (getPlayerCount() >= 2)
        {
            extern bool netIsActive(void);
            extern int netStartPadShare(int slot, int padcount);
            s32 share = netIsActive() ? netStartPadShare(get_cur_playernum(), startpadcount) : 0;
            s32 ctfshare;

            if (netIsActive() && gevrCtfStartPad(get_cur_playernum(), &ctfshare) >= 0)
            {
                share = ctfshare;
            }

            if (share > 0)
            {
                gevrSpreadStartPad(&start_pos, &start_stan, share, get_cur_playernum());
            }
            if (start_stan != NULL)
            {
                /* on the floor and clear of objects, as every spawn (gevrSpawnSafeSpot) */
                coord3d spot = start_pos;
                StandTile *tile = start_stan;

                spot.y = g_Startpad[rand_pad_index]->pos.y;
                if (gevrSpawnSafeSpot(&spot, &tile, atan2f(g_Startpad[rand_pad_index]->look.x,
                                      g_Startpad[rand_pad_index]->look.z), NULL, 0))
                {
                    start_pos.f[0] = spot.x;
                    start_pos.f[2] = spot.z;
                    start_stan = tile;
                }
            }
        }
#endif

        stan_height = bondviewYPositionRelated(start_stan, start_pos.f[0], start_pos.f[2]);
        start_pos.f[1] = g_CurrentPlayer->eyeheight + stan_height;
        g_CurrentPlayer->field_70 = stan_height;
        start_look_angle = M_TAU_F - atan2f(g_Startpad[rand_pad_index]->look.f[0], g_Startpad[rand_pad_index]->look.f[2]);
    }
    else
    {
        start_stan = sub_GAME_7F0AFB78(&start_pos.f[0], &start_pos.f[1], &start_pos.f[2], 30.0f);
        stan_height = bondviewYPositionRelated(start_stan, start_pos.f[0], start_pos.f[2]);
        start_pos.f[1] = g_CurrentPlayer->eyeheight + stan_height;
        g_CurrentPlayer->field_70 = stan_height;
    }

    g_CurrentPlayer->vv_theta = (start_look_angle * 360.0f) / M_TAU_F;
    g_CurrentPlayer->stanHeight = stan_height;
    g_CurrentPlayer->field_6C = stan_height / FIELD_6C_FACTOR;
    change_player_pos_to_target(&g_CurrentPlayer->field_488, &start_pos, start_stan);

#ifdef GEVR
    /* Initialise every slot before any collision query, including occupied
     * peers that have not had a movement tick on this headset yet. */
    bondviewUpdatePlayerCollisionBounds();
    /*
     * PORT probe. The first gameplay frame finds current_tile_ptr NULL even
     * though it is set right here from a live spawn stan. Record the player,
     * the field's address and the value, so a clobber can be told apart from
     * a different player struct being read later.
     */
    sysLogPrintf(LOG_NOTE, "spawn: player=%p &tile=%p tile=%p start_stan=%p pads=%d",
        (void *) g_CurrentPlayer,
        (void *) &g_CurrentPlayer->field_488.current_tile_ptr,
        (void *) g_CurrentPlayer->field_488.current_tile_ptr,
        (void *) start_stan, startpadcount);
#endif
    g_CurrentPlayer->field_488.theta_transform.f[0] = -sinf(start_look_angle);
    g_CurrentPlayer->field_488.theta_transform.f[1] = FLOAT_INIT;
    g_CurrentPlayer->field_488.theta_transform.f[2] = cosf(start_look_angle);
    sub_GAME_7F089718(D_800364D0);
    dword_CODE_bss_80079DA0 = 0;


    for (i=0; i<BSS_80079DA8_LENGTH; i++)
    {
        dword_CODE_bss_80079DA4 = 0;
        dword_CODE_bss_80079DA8[i] = 0;
    }

    bondviewResetIntroCameraMessageDialogs();
    bondviewResetUpperTextDisplay();
    g_CurrentPlayer->prop = chrpropAllocate();
    g_CurrentPlayer->prop->obj = NULL;
    g_CurrentPlayer->prop->type = PROP_TYPE_VIEWER;

    g_CurrentPlayer->prop->pos.f[0] =
        g_CurrentPlayer->bondprevpos.f[0] = start_pos.f[0];

    g_CurrentPlayer->prop->pos.f[1] =
        g_CurrentPlayer->bondprevpos.f[1] = start_pos.f[1];

    g_CurrentPlayer->prop->pos.f[2] =
        g_CurrentPlayer->bondprevpos.f[2] = start_pos.f[2];

    g_CurrentPlayer->prop->stan = start_stan;

    chrpropActivate(g_CurrentPlayer->prop);
    chrpropEnable(g_CurrentPlayer->prop);
    g_CurrentPlayer->field_3B8.f[0] = (g_CurrentPlayer->field_488.pos.f[0] / FIELD_3B8_FACTOR);
    g_CurrentPlayer->field_3B8.f[1] = (g_CurrentPlayer->field_488.pos.f[1] / FIELD_3B8_FACTOR);
    g_CurrentPlayer->field_3B8.f[2] = (g_CurrentPlayer->field_488.pos.f[2] / FIELD_3B8_FACTOR);

#ifdef GEVR
    if (netHordeActive()) bondviewSetCameraMode(CAMERAMODE_FP);
    else
    if (gevrCoopActive())
    {
        /*
         * Co-op (#94): the solo intro, the mode being the mission's one: set
         * with this headset's own player, so its fade and fog are this
         * player's; the other copies' loads leave it as it is.
         */
        if (get_cur_playernum() == netGetLocalSlot())
        {
            bondviewSetCameraMode(CAMERAMODE_INTRO);
        }
    }
    else
#endif
    if (getPlayerCount() == 1)
    {
        bondviewSetCameraMode(CAMERAMODE_INTRO);
    }
    else
    {
        bondviewSetCameraMode(CAMERAMODE_MP);
    }

    g_bondviewBondDeathAnimationsCount = 0;
    while (g_bondviewBondDeathAnimations[g_bondviewBondDeathAnimationsCount] != 0)
    {
        g_bondviewBondDeathAnimationsCount++;
    }

    g_CurrentPlayer->startnewbonddie = TRUE;
    g_CurrentPlayer->redbloodfinished = FALSE;
    g_CurrentPlayer->deathanimfinished = FALSE;
    camera_mode = CAMERAMODE_NONE;
}
