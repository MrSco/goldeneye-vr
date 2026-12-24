#ifdef GEVR
#include "net_objects.h"
#endif
#ifdef GEVR
#include "net_game.h"
#include "net_coop.h"
#include "gevr_grip_gesture.h"
#include "gevr_romlayout.h"
#include "gevr_bean.h"
#endif
#include <ultra64.h>
#ifdef GEVR
#include "gevr_ragdoll.h"
#include "gevr_blood.h"
#include "gevr_interp.h"
#endif
#include <assert.h>
#include <bondgame.h>
#include <bondtypes.h>
#include <bondaicommands.h>
#include <boss.h>
#include <limits.h>
#include <music.h>
#include <random.h>
#include <snd.h>
#include "bg.h"
#include "bgfog.h"
#include "bondview.h"
#include "cheat.h"
#include "chr.h"
#include "chrai.h"
#include "chraidata.h"
#include "chraction.h"
#include "explosion.h"
#include "file.h"
#include "glass.h"
#include "gun.h"
#include "initanitable.h"
#include "language.h"
#include "loadobjectmodel.h"
#include "lv.h"
#include "math.h"
#include "math_atan2f.h"
#include "math_ceil.h"
#include "math_floor.h"
#include "model.h"
#include "mp_music.h"
#include "player.h"
#include "propobj.h"
#include "objecthandler.h"
#include "objective_status.h"
#include "stan.h"
#include "tex.h"
#ifdef GEVR
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#include "gevr_house_decal.h"
extern s_impacttype g_ImpactTypes[];   /* explosion.c: each impact picture's size */
#endif


// bss


//CODE.bss:80069C30
s16 * ptr_list_object_lookup_indices;

//CODE.bss:80069C34 canonically roompropsnum
u32 num_obj_position_data_entries;

/**
 * Address 0x80069C38.
 * 
 * This 600 length prop pool provides storage for every PropRecord in the game.
 * Props are never allocated anywhere else. init_load_objpos_table threads
 * all 600 slots onto the free list, and chrpropAllocate/chrpropFree pop and push to that list.
 * 
 * This is g_Vars.props in PD.
*/
PropRecord g_Props[MAX_PROPS];

//CODE.bss:80071618
s16 *RoomPropListBlockIndices;

//CODE.bss:8007161C
struct roomproplistblock *RoomPropListBlocks;

/**
 * Array of pointers, containing onscreen props.
 *
 * Address 0x80071620.
*/
PropRecord *g_OnScreenPropList[ONSCREEN_PROP_LIST_LEN];

/**
 * Pointer to last onscreen prop.
 * Address 0x80071DF0.
*/
PropRecord **g_LastOnScreenProp;

/**
 * Count of onscreen props.
 * Address 0x80071DF4.
 * canonically propznum
*/
s32 g_OnScreenPropCount;

//CODE.bss:80071DF8
PropRecord *g_InteractProp;
//CODE.bss:80071DFC
u32 dword_CODE_bss_80071DFC;
//CODE.bss:80071E00
WeaponObjRecord* proxy_mine_table[30];

//CODE.bss:80071E78
f32 gasTimeToFullOpacity;
//CODE.bss:80071E7C
u32 gasDoesDamageFlag;

/**
 * Address 0x80071E80.
*/
WeaponObjRecord g_WeaponSlots[MAX_WEAPON_SLOTS];

/**
 * Address 0x80072E70.
*/
HatRecord g_HatSlots[MAX_HAT_SLOTS];

/**
 * Address 0x80073370.
*/
AmmoCrateRecord g_AmmoCrates[MAX_AMMO_CRATES];

/**
 * Address 0x80073DC0.
*/
Projectile g_Projectiles[PROJECTILES_ARR_MAX];

/**
 * Address 0x80075030.
*/
Embedment g_Embedments[EMBEDMENT_ARR_MAX];

//CODE.bss:80075B70
struct Model *g_CurrentProjectileModel;
//CODE.bss:80075B74
struct ModelNode * dword_CODE_bss_80075B74;
//CODE.bss:80075B78
coord3d flt_CODE_bss_80075B78;
//CODE.bss:80075B84
f32 flt_CODE_bss_80075B84;
//CODE.bss:80075B88
coord3d flt_CODE_bss_80075B88;
//CODE.bss:80075B94
f32 flt_CODE_bss_80075B94;

/**
 * Address 0x80075B98.
*/
MonitorRecord g_MonitorAnimController;

/**
 * Unused / unreferenced (from padding / align?)
 * Address 0x80075C0C.
*/
s32 bss_80075C0C;

/**
 * Address 0x80075C10.
*/
struct object_animation_controller g_UnknownAnimController;

/**
 * Unused / unreferenced (from padding / align?)
 * Address 0x80075C84.
*/
s32 bss_80075C84;

/**
 * Unused / unreferenced (from padding / align?)
 * Address 0x80075C88.
*/
struct object_animation_controller g_TaserAnimController;

/**
 * Address 0x80075CFC.
*/
s32 bss_80075CFC;



//CODE.bss:80075D00 - 80075D24
stagesetup g_CurrentSetup; //Public Working Setup

//CODE.bss:80075D28
stagesetup                        *g_ptrStageSetupFile;

PropRecord *g_ActivePropsTail = 0;
PropRecord *g_ActivePropsHead = 0;
PropRecord *g_FreeProps = 0;

f32 difficulty = 1.0;
struct coord2d g_DefaultAutoAimCoord = { 0 };

// forward declarations

Gfx *chrpropRender(Gfx *arg0, PropRecord *arg1, s32 withalpha);
void chraiCheckUseHeldItem(s32 hand);
void chraiDefaultWeaponFireHandler(s32);
void chraiFistAttackHandler(s32 hand, s32 item_id);
void modelGetAxisExtents(Model* model, f32* max, f32* min, s32 axis);

// end forward declarations


/**
 * Counts onscreen props.
 *
 * Address 0x7F03A240.
*/
void chraiUpdateOnscreenPropCount(void)
{
    s32 i;
    s32 j;
    s32 count;
    PropRecord *prop;
    s32 phi_a0;
    f32 phi_f12;

    i = 0;
    count = 0;
    prop = chrpropGetActiveTail();

    for (; prop != NULL; prop = prop->prev)
    {
        if ((prop->flags & (PROPFLAG_ENABLED | PROPFLAG_ONSCREEN)) == (PROPFLAG_ENABLED | PROPFLAG_ONSCREEN))
        {
            g_OnScreenPropList[count] = prop;
            count++;
        }
    }

    g_OnScreenPropCount = count;
    g_OnScreenPropList[count] = NULL;

    if(1)
    {
        // removed
        #ifdef DEBUG
        assert(propznum<MAXPROPSVISIBLE); //800 props
        #endif
    }

    g_LastOnScreenProp = (PropRecord *)&g_OnScreenPropList[count];

    for (i=0; i<count; i++)
    {
        phi_a0 = -1;
        phi_f12 = -4.2949673e9f;

        for (j = i; j < count; j++)
        {
            f32 f = g_OnScreenPropList[j]->zDepth;

            if (phi_f12 < f)
            {
                phi_f12 = f;
                phi_a0 = j;
            }
        }

        if (phi_a0 >= 0)
        {
            prop = g_OnScreenPropList[i];
            g_OnScreenPropList[i] = g_OnScreenPropList[phi_a0];
            g_OnScreenPropList[phi_a0] = prop;
        }
    }
}


void chrpropEnable(PropRecord *prop)
{
    prop->flags |= PROPFLAG_ENABLED;
}



void chrpropDisable(PropRecord *prop)
{
    prop->flags &= ~PROPFLAG_ENABLED;
}


PropRecord *chrpropGetActiveTail(void)
{
    return g_ActivePropsTail;
}


#ifdef GEVR
/* the views and passes each prop slot's prop has been drawn in since it was taken
 * (gevrInterpFirstShow): a prop slot freed and taken again within a tick (a dropped
 * gun where a spent grenade was) is another thing */
static u16 s_gevrPropShown[MAX_PROPS];
#endif

PropRecord* chrpropAllocate(void)
{
    PropRecord* prop;

    if (g_FreeProps)
    {
        prop = g_FreeProps;
        g_FreeProps = prop->prev;
#ifdef GEVR
        if (prop >= g_Props && prop < g_Props + MAX_PROPS)
        {
            s_gevrPropShown[prop - g_Props] = 0;
        }
#endif

        prop->prev = NULL;
        prop->next = NULL;
        prop->parent = NULL;
        prop->child = NULL;

        prop->flags = 0;
        prop->stan = NULL;
        prop->timetoregen = 0;
        prop->rooms[0] = 0xFF;
        return prop;
    }

    return NULL;
}


void chrpropFree(PropRecord *prop)
{
    prop->prev = g_FreeProps;
    prop->next = 0x0;
    prop->stan = 0x0;
    g_FreeProps = prop;
}


void chrpropActivate(PropRecord* prop)
{
    PropRecord* cur;

    cur = g_ActivePropsTail;
    if (cur != NULL)
    {
        cur->next = prop;

        prop->prev = g_ActivePropsTail;
        prop->next = NULL;

        g_ActivePropsTail = prop;
        return;
    }

    prop->prev = NULL;
    prop->next = NULL;
    g_ActivePropsTail = g_ActivePropsHead = prop;
}


void chrpropActivateThisFrame(PropRecord* prop) {
    PropRecord* first;

    first = g_ActivePropsHead;
    if (first != NULL) {
        first->prev = prop;
        prop->next = g_ActivePropsHead;
        prop->prev = NULL;
        g_ActivePropsHead = prop;
        return;
    }
    prop->prev = NULL;
    prop->next = NULL;
    g_ActivePropsHead = prop;
    g_ActivePropsTail = prop;
}


void chrpropDelist(PropRecord *prop)
{
    PropRecord *temp_v0;
    PropRecord *temp_v0_2;

    if (prop == g_ActivePropsTail)
    {
        g_ActivePropsTail = prop->prev;
    }
    if (prop == g_ActivePropsHead)
    {
        g_ActivePropsHead = prop->next;
    }
    temp_v0 = prop->prev;
    if (temp_v0 != 0)
    {
        temp_v0->next = prop->next;
    }
    temp_v0_2 = prop->next;
    if (temp_v0_2 != 0)
    {
        temp_v0_2->prev = prop->prev;
    }
    prop->prev = NULL;
    prop->next = NULL;
}


void chrpropReparent(PropRecord *newChild, PropRecord *host)
{
    newChild->parent = host;

    // Link the newChild into its siblings
    if (host->child)
    {
        host->child->next = newChild;
    }
    newChild->prev = host->child;
    newChild->next = NULL;
    newChild->stan = NULL;
    host->child    = newChild;

}


void chrpropDetach(PropRecord* prop) {
    PropRecord* parent;
    PropRecord* prev;
    PropRecord* next;

    parent = prop->parent;
    if (parent) {
        if (prop == parent->child) {
            parent->child = prop->prev;
        }
        prev = prop->prev;
        if (prev) {
            prev->next = prop->next;
        }
        next = prop->next;
        if (next) {
            next->prev = prop->prev;
        }
        prop->parent = NULL;
        prop->prev = NULL;
        prop->next = NULL;
    }
}


/**
 * Address: 7F03A62C
*/
Gfx *chrpropRender(Gfx * gdl, PropRecord *prop, s32 withalpha)
{
    u8 type;
#ifdef GEVR
    s32 gevrTagged = 0;
#endif

    type = prop->type;

#ifdef GEVR
    {
        extern s32 gevrHouseHidesProp(PropRecord *prop);   /* gevr_house_setup.c: the stand-in furniture */
        extern s32 gevrScopeOn;                             /* bondview2.c: a bit a hand */
        if (gevrHouseHidesProp(prop))
        {
            /* the eyes see the real furniture through passthrough; a scope's image is its own,
             * and shows the house as a screen without passthrough does, its boxes too (owner,
             * 2026-12-09: "exactly what the PC player would see"; VR_SCOPE_ONLY, vr_openxr.h) */
            s32 hand;
            for (hand = 0; hand < 2; hand++)
            {
                if (!(gevrScopeOn & (1 << hand))) continue;
                gDPNoOpTag(gdl++, hand == 0 ? 0x565E0000 : 0x565E0002); /* VR_SCOPE_ONLY_BEGIN, _L */
                gdl = chrobjRenderProp(prop, gdl, withalpha);
                gDPNoOpTag(gdl++, 0x565E0001); /* VR_SCOPE_ONLY_END */
            }
            return gdl;
        }
    }
    /* Frames between ticks (docs/high-refresh.md): what this prop draws is
     * this prop, so a faster screen pairs it with itself one tick earlier.
     * Explosions and smoke are short-lived and stay untagged (world-still). */
    if (type == PROP_TYPE_CHR || type == PROP_TYPE_OBJ || type == PROP_TYPE_WEAPON
        || type == PROP_TYPE_DOOR || type == PROP_TYPE_VIEWER)
    {
        gDPNoOpTag(gdl++, GEVR_INTERP_TAG_PROP(prop - g_Props, withalpha != 0));
        if (gevrInterpFirstShow(&s_gevrPropShown[prop - g_Props], g_gevrInterpDrawView, withalpha != 0))
        {
            gDPNoOpTag(gdl++, GEVR_INTERP_TAG_FRESH);   /* the slot taken by a new prop */
        }
        gevrTagged = 1;
    }
#endif

    if (type == PROP_TYPE_CHR)
    {
        gdl = chrRenderProp(prop, gdl, withalpha);
    }
    else if ((type == PROP_TYPE_OBJ) || (type == PROP_TYPE_WEAPON) || (type == PROP_TYPE_DOOR))
    {
        gdl = chrobjRenderProp(prop, gdl, withalpha);
    }
    else if (type == PROP_TYPE_EXPLOSION)
    {
        gdl = explosionRenderPropExplosion(prop, gdl, withalpha);
    }
    else if (type == PROP_TYPE_SMOKE)
    {
        gdl = explosionRenderPropSmoke(prop, gdl, withalpha);
    }
    else if (type == PROP_TYPE_VIEWER)
    {
        gdl = bondviewRenderProp(prop, gdl, withalpha);
    }

#ifdef GEVR
    if (gevrTagged)
    {
        gDPNoOpTag(gdl++, GEVR_INTERP_TAG_NONE);
    }
#endif

    return gdl;
}


/**
 * Address: 7F03A6F4
*/
Gfx *chrpropsRenderPass(Gfx *gdl, s32 roomid, s32 renderpass)
{
    s32 flag;
    PropRecord **pp;
    PropRecord *prop;
    s32 i;
    s32* rp;
    s32 unused2;
    s32 sp48[PROPRECORD_STAN_ROOM_LEN];
    s32 unused3;
    s32 unused4;

    if (bossGetStageNum() == LEVELID_CUBA)
    {
        if (renderpass == 0)
        {
            return gdl;
        }
        else if (renderpass == 2)
        {
            renderpass = 0;
        }
    }

    if ((renderpass == 0) || (renderpass == 2))
    {
        for (pp = g_LastOnScreenProp; --pp >= g_OnScreenPropList; )
        {
            prop = *pp;

            if (prop != NULL)
            {
                flag = 0;

                if ((renderpass == 0) && ((prop->flags & (PROPFLAG_00000020 | PROPFLAG_RENDERPOSTBG)) == 0))
                {
                    flag = 1;
                }
                else if ((renderpass == 2) && ((prop->flags & (PROPFLAG_00000020 | PROPFLAG_RENDERPOSTBG)) == PROPFLAG_RENDERPOSTBG))
                {
                    flag = 1;
                }

                if (flag != 0)
                {
                    flag = 0;
                    chraiGetPropRoomIds(prop, sp48);

                    for (rp = sp48; *rp >= 0; rp++)
                    {
                        if (getROOMID_isRendered(*rp))
                        {
                            if (roomid == *rp)
                            {
                                flag = 1;
                            }

                            break;
                        }
                    }

                    if (flag)
                    {
                        gdl = chrpropRender(gdl, prop, 0);
                    }
                }
            }
        }
    }
    else
    {
        for (pp = g_OnScreenPropList; pp < g_LastOnScreenProp; pp++)
        {
            prop = *pp;

            if (prop != NULL)
            {
                flag = 0;
                chraiGetPropRoomIds(prop, sp48);

                for (rp = sp48; *rp >= 0; rp++)
                {
                    if (getROOMID_isRendered(*rp))
                    {
                        if (roomid == *rp)
                        {
                            flag = 1;
                        }

                        break;
                    }
                }

                if (flag)
                {
                    if (prop->flags & PROPFLAG_00000020)
                    {
                        gdl = chrpropRender(gdl, prop, 0);
                    }

                    gdl = chrpropRender(gdl, prop, 1);
                }
            }
        }
    }

    return bgScissorCurrentPlayerViewDefault(gdl);
}


/**
 * Address: 7F03A97C
 *
 * Tests if a ray intersects the bounding box of the given room.
 * @return TRUE if the ray intersects, otherwise FALSE.
*/
s32 chrpropRayIntersectsRoomBbox(s32 room, coord3d* start, coord3d* dir)
{
    s32 max[3];
    s32 min[3];
    s_room_info* roominfo;

    roominfo = &g_BgRoomInfo[room];

    // Skip check if room has no collision data
    if (roominfo->vtx_batch_bounds != NULL)
    {
        min[0] = roominfo->minbounds.f[0];
        min[1] = roominfo->minbounds.f[1];
        min[2] = roominfo->minbounds.f[2];
        max[0] = roominfo->maxbounds.f[0];
        max[1] = roominfo->maxbounds.f[1];
        max[2] = roominfo->maxbounds.f[2];
        if (bgTestRayIntersectsBbox(start, dir, min, max)) {
            return TRUE;
        }
    }
    return FALSE;
}


/**
 * Address: 7F03AA44
 *
 * Unreferenced
 *
 * This takes a list of rooms and flags the ones that do *not* intersect a ray.
 */
void chrpropFlagRoomsFromRayTest(s32 arg0, coord3d *from, coord3d *to, u8 *rooms)
{
    coord3d start;
    coord3d dir;
    f32 scale;
    s32 i;

    scale = get_room_data_float1();   /* issue #32: room units, as the room boxes are (see chraiCheckUseHeldItem) */

    dir.x = to->x - from->x;
    dir.y = to->y - from->y;
    dir.z = to->z - from->z;

    start.x = from->x * scale;
    start.y = from->y * scale;
    start.z = from->z * scale;

    for (i = 1; i < getMaxNumRooms(); i++) {
        if (!rooms[i] && chrpropRayIntersectsRoomBbox(i, &start, &dir) == 0) {
            rooms[i] = 1;
        }
    }
}


/**
 * Address: 7F03AB58
 *
 * Refines an existing background bullet hit by checking currently visible rooms
 * that have not already been tested.
 *
 * The function scans the visible room list, marks each tested room in visited,
 * performs a room bbox test first, then tests the room geometry. If no previous hit exists,
 * the first visible room hit is accepted.
 * Otherwise, a hit is accepted only if it lies between from and the current
 * best hit on all three axes, making it closer along the shot ray.
 *
 * @return Returns the room number of the accepted hit, or the bestroom if no
 * closer visible room hit is found.
 */
s32 chrpropFindCloserBgHitInVisibleRooms(coord3d *from, coord3d *to, coord3d *dir, coord3d *scaledDir, u8 *visited, struct HitThing *besthit, s32 bestroom)
{
    s32 rooms[100];
    s32 *roomptr;
    s32 *end;
    s32 numrooms;
    struct HitThing hit;
    f32 scale;
    s32 room;

    scale = get_room_data_float2();

    // Get up to 100 currently visible rooms.
    numrooms = bgCopyVisibleRoomsToList(&rooms[0], 100);

    if (numrooms > 0)
    {
        roomptr = rooms;
        // The bitwise AND is just a matching trick and effectively does nothing.
        end = roomptr + (numrooms & 0xFFFFFFFF);

        do
        {
            // Only check rooms that have not been visited.
            if (visited[*roomptr] == 0)
            {
                visited[*roomptr] = 1;

                if (chrpropRayIntersectsRoomBbox(*roomptr, scaledDir, dir))
                {
                    if (bgTestBulletHitBackground(from, to, *roomptr, &hit))
                    {
                        room = *roomptr;
                        hit.hitpos.x *= scale;
                        hit.hitpos.y *= scale;
                        hit.hitpos.z *= scale;

                        /**
                         * The (numrooms * 0) is weird but harmless and needed for matching.
                         */
                        if ((bestroom <= (numrooms * 0))
                                || (((((from->x <= besthit->hitpos.x)
                                            && (from->x <= hit.hitpos.x))
                                            && (hit.hitpos.x < besthit->hitpos.x))
                                        || (((besthit->hitpos.x <= from->x)
                                            && (hit.hitpos.x <= from->x))
                                            && (besthit->hitpos.x < hit.hitpos.x)))
                                    && ((((from->y <= besthit->hitpos.y)
                                            && (from->y <= hit.hitpos.y))
                                            && (hit.hitpos.y < besthit->hitpos.y))
                                        || (((besthit->hitpos.y <= from->y)
                                            && (hit.hitpos.y <= from->y))
                                            && (besthit->hitpos.y < hit.hitpos.y)))
                                    && ((((from->z <= besthit->hitpos.z)
                                            && (from->z <= hit.hitpos.z))
                                            && (hit.hitpos.z < besthit->hitpos.z))
                                        || (((besthit->hitpos.z <= from->z)
                                            && (hit.hitpos.z <= from->z))
                                            && (besthit->hitpos.z < hit.hitpos.z)))))
                        {
                            bestroom = room;
                            *besthit = hit;
                        }
                    }
                }
            }

            roomptr++;
        }
        while (roomptr < end);

        if (rooms);
    }

    return bestroom;
}


/**
 * Address: 7F03ADF4
 *
 * Beginning at startroom, walk connected rooms looking for a background
 * bullet hit.
 *
 * Rooms are skipped if already marked in visited, and newly processed rooms are
 * marked visited.
 * @return Return 0 if no hit is found, otherwise the room number of the first room whose bbox and
 * background geometry intersect the bullet ray.
 */
s32 chrpropFindFirstBgHitInConnectedRooms(s32 startroom, coord3d *from, coord3d *to, coord3d *dir, coord3d *scaledDir, u8 *visited, struct HitThing *hit)
{
    u8 rooms[256];
    s32 pad;
    s32 neighbours[100];
    s32 numneighbours;
    s32 i;
    s32 j;
    s32 count;
    s32 curindex;
    s32 room;

    rooms[0] = startroom;
    count = 1;

    for (curindex = 0; curindex < count; curindex++)
    {
        room = rooms[curindex];

        if (visited[room] == 0)
        {
            visited[room] = 1;

            if (chrpropRayIntersectsRoomBbox(room, scaledDir, dir))
            {
                if (bgTestBulletHitBackground(from, to, room, hit))
                {
                    return room;
                }
            }
        }

        numneighbours = bgGetConnectedRooms(room, neighbours, 100);

        for (i = 0; i < numneighbours; i++)
        {
            for (j = 0; j < count; j++)
            {
                if (rooms[j] == neighbours[i])
                {
                    break;
                }
            }

            if (j == count)
            {
                rooms[count] = neighbours[i];
                count++;
            }
        }
    }

    return 0;
}


/**
 * Address: 7F03AF5C
 *
 * Finds the closest bg bullet collision among rooms not already visited by the shot traversal.
 * It first does a cheap bounding box test, then a precise test for rooms whose bounding boxes are intersected.
 * This seems to be a brute force/fallback version of the function above, chrpropFindFirstBgHitInConnectedRooms.
 * @return 0 if no bg hit in any unvisited room, otherwise the room number containing the closest bg hit.
 */
s32 chrpropFindClosestBgHitRoom(s32 unused, coord3d *from, coord3d *to, coord3d *dir, coord3d *scaledDir, u8 *visited, struct HitThing *besthit)
{
    f32 dx;
    f32 dy;
    struct HitThing hit;
    f32 scale;
    f32 dist;
    f32 adjusteddist;
    f32 bestdist;
    s32 bestroom;
    f32 tmp;
    s32 room;

    bestdist = M_U32_MAX_VALUE_F;
    bestroom = 0;

    scale = get_room_data_float2();

    room = 1;

    if (getMaxNumRooms() >= 2)
    {
        do
        {
            if (visited[room] == 0)
            {
                visited[room] = 1;

                if (chrpropRayIntersectsRoomBbox(room, scaledDir, dir))
                {
                    if (bgTestBulletHitBackground(from, to, room, &hit))
                    {
                        dx = (hit.hitpos.x * scale) - from->x;
                        dy = ((hit.hitpos.y * scale) - from->y) * 1.0f;
                        dist = (hit.hitpos.z * scale) - from->z;
                        dist = (tmp = ((dx * dx) + (dy * dy)) + (dist * dist));
                        adjusteddist = tmp;

                        if (check_if_imageID_is_light(hit.texturenum))
                        {
                            adjusteddist = tmp - 4.0f;
                        }

                        if (adjusteddist < bestdist)
                        {
                            besthit->hitpos.x = hit.hitpos.x;
                            besthit->hitpos.y = hit.hitpos.y;
                            besthit->hitpos.z = hit.hitpos.z;

                            bestdist = adjusteddist;
                            bestroom = room;

                            besthit->normal.x = hit.normal.x;
                            besthit->normal.y = hit.normal.y;
                            besthit->normal.z = hit.normal.z;

                            besthit->vtx0 = hit.vtx0;
                            besthit->vtx1 = hit.vtx1;
                            besthit->vtx2 = hit.vtx2;

                            besthit->texturenum = hit.texturenum;
                            besthit->tricmd = hit.tricmd;
                            besthit->unk28 = hit.unk28;
                        }
                    }
                }
            }

            room++;
        }
        while (room < getMaxNumRooms());
    }

    return bestroom;
}

/*
* Address: 0x7F03B15C
*
* This function has a bunch of issues. It allows the player to shoot through walls
* and even creates sparks in the distance when they shoot at the sky. Some of these
* issues arise because it traces over the stan tiles to find the first room to test.
* This leads to the player being able to shoot through floors if they have a portal
* in front of them (because it's a room boundary which leads to another room) as
* the code tracing over stan tiles only cares about the furthest stan's room. Luckily,
* none of those bugs affect props, so prop hits are always the best candidate.
*/
#ifdef GEVR
/*
 * Stereo shots leave the muzzle, and Perfect Dark VR's shotCalculateHits
 * traces the background from there (gunpos3d), after a portal walk from the
 * player to the gun that cannot fail. GoldenEye traced the background from
 * the eye (bondviewGetCurrentPlayersPosition) to where the shot line meets
 * the floor plan, which is the gun's line only when the gun is at the eye:
 * with the gun in the hand, wall and floor impacts landed off the barrel's
 * line (low and to the right). And it walks the floor tiles from the player
 * to the gun first, skipping the whole background trace when that fails -
 * which in stereo happens whenever the gun reaches past a floor edge (the
 * Dam tunnel mouth), so bullets there hit no wall at all.
 *
 * In stereo the trace starts at the muzzle, and when the tile walk to the
 * muzzle fails the walk to the target starts from the player's own tile and
 * position (a few centimetres off the gun's line in x/z) instead of giving up.
 */
extern s32 g_gevrStereo;
extern int vr_mr_diorama_playing(void);   /* vr_mr.cpp: a flat screen's too, its shots from the gun as a headset's */
static f32 s_gevrWalkX, s_gevrWalkZ;

static s32 gevrShotWalkToGun(StandTile **fromtile, PropRecord *playerprop, coord3d *gunpos)
{
    s_gevrWalkX = gunpos->x;
    s_gevrWalkZ = gunpos->z;
    if (walkTilesBetweenPoints_NoCallback(fromtile, playerprop->pos.x, playerprop->pos.z, gunpos->x, gunpos->z))
    {
        return TRUE;
    }
    if (!g_gevrStereo && !vr_mr_diorama_playing())
    {
        return FALSE;
    }
    *fromtile = playerprop->stan;
    s_gevrWalkX = playerprop->pos.x;
    s_gevrWalkZ = playerprop->pos.z;
    return TRUE;
}
#endif

#ifdef GEVR
/*
 * Stereo crosshair (Perfect Dark VR sight.c draws its sight in 3D at the
 * aim ray's hit point, hand->dotpos): where a barrel's ray first meets
 * the world, in camera (view) space. A dry run of the shot below from the same
 * eye-depth barrel origin and direction (gevrStereoShotFromEye, no spread): the background
 * trace, then guards, objects and doors on screen. Nothing is applied - no
 * damage, sparks or sounds - and a guard's near-miss flag and counter are
 * put back after the hit test. Returns FALSE outside stereo aim.
 */
/*
 * A view-space point to the world. In stereo the gun and shot origins sit in
 * view units (world units times D_800364CC, 0.2 on the Dam and Surface), but
 * the view-to-world matrix carries no scale (HANDOFF 71, 94): without the
 * division the background trace started a fifth of the way from the eye to
 * the muzzle there, and wall hits landed off the sight - about one sight
 * height with the sniper zoomed (issue #40).
 */
static void gevrViewToWorldPos(coord3d *p)
{
    extern s32 g_gevrStereo;
    extern f32 D_800364CC;

    if (g_gevrStereo && D_800364CC > 1e-6f)
    {
        p->x /= D_800364CC;
        p->y /= D_800364CC;
        p->z /= D_800364CC;
    }
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), p);
}

static s32 s_gevrAimValid[GUNHANDS];
static coord3d s_gevrAimPoint[GUNHANDS];
static coord3d s_gevrAimWorld[GUNHANDS];   /* the same point in world units (the Diorama's aim line) */
static s32 s_gevrGazeValid;
static coord3d s_gevrGazePoint;
#define GEVR_GAZE_RANGE 6000.0f   /* world units (cm): 60 m, past any throw */
static s32 gevrStereoAimTrace(s32 hand, PropRecord *tankprop, const coord3d *vorigin, const coord3d *vdir, coord3d *out);

s32 gevrStereoAimPoint(s32 hand, coord3d *out);

/*
 * Run once a frame from lvlRender right after the game traces its own shots
 * (chraiCheckUseHeldItems): the guards' model hit lists are valid there. Drawn
 * later from the cache (gunfire.c): tracing at draw time crashed, the lists
 * being rebuilt by then (chrTestHit -> sub_GAME_7F06C010 on a NULL entry).
 */
void gevrStereoAimUpdate(void)
{
    extern int vr_button_L_grip;   /* port/src/input.c: dual-wielding, the left grip */
    extern int vr_mr_wants_third_person(void);
    extern int vr_mr_diorama_active(void);

    s_gevrAimValid[GUNRIGHT] = gevrStereoAimPoint(GUNRIGHT, &s_gevrAimPoint[GUNRIGHT]);
    if (s_gevrAimValid[GUNRIGHT])
    {
        /* the cache is view space (view units in stereo); the world point goes with
         * this frame's view, which the next frame's camera no longer is */
        s_gevrAimWorld[GUNRIGHT] = s_gevrAimPoint[GUNRIGHT];
        gevrViewToWorldPos(&s_gevrAimWorld[GUNRIGHT]);
    }
    /* issue #37: the left gun's sight (and its scope's), traced only while its grip asks for it */
    s_gevrAimValid[GUNLEFT] = !vr_mr_wants_third_person() && !vr_mr_diorama_active()
        && vr_button_L_grip && gevrStereoAimPoint(GUNLEFT, &s_gevrAimPoint[GUNLEFT]);

    /*
     * #384: the point the head looks at, for the throw aim help (bondview2.c
     * gevrMotionThrowAssist; the XR Interaction Toolkit's gaze ray end), traced
     * here where traces are safe, only while a motion throw winds up. The
     * view's centre: no headset here tracks the eyes for it. Nothing within
     * GEVR_GAZE_RANGE (the sky, a far end) is no point.
     */
    {
        extern s32 gevrIsMotionThrowGripping(s32 hand);   /* bondview2.c */
        extern float VrMotionThrowGazeAssist;
        extern f32 D_800364CC;
        coord3d o = { 0.0f, 0.0f, 0.0f }, d = { 0.0f, 0.0f, -1.0f }, p;

        s_gevrGazeValid = FALSE;
        if (VrMotionThrowGazeAssist > 0.0f && (gevrIsMotionThrowGripping(GUNRIGHT) || gevrIsMotionThrowGripping(GUNLEFT))
            && gevrStereoAimTrace(GUNRIGHT, NULL, &o, &d, &p)
            && -p.z < 1999.0f   /* the trace's "nothing hit" point is 2000 out */
            && -p.z < GEVR_GAZE_RANGE * (D_800364CC > 1e-6f ? D_800364CC : 1.0f))
        {
            gevrViewToWorldPos(&p);
            s_gevrGazePoint = p;
            s_gevrGazeValid = TRUE;
        }
    }
}

/* the point the head looked at, world, while a motion throw wound up (above) */
s32 gevrStereoGazeCached(coord3d *out)
{
    if (s_gevrGazeValid)
    {
        *out = s_gevrGazePoint;
    }
    return s_gevrGazeValid;
}

/* the right gun's aim point (the sight's) in world units: the Diorama's aim line ends there */
s32 gevrStereoAimCachedWorld(s32 hand, coord3d *out)
{
    if (hand != GUNRIGHT || !s_gevrAimValid[hand])
    {
        return FALSE;
    }
    *out = s_gevrAimWorld[hand];
    return TRUE;
}

s32 gevrStereoAimCached(s32 hand, coord3d *out)
{
    if (s_gevrAimValid[hand])
    {
        *out = s_gevrAimPoint[hand];
    }
    return s_gevrAimValid[hand];
}

/* chrTestHit records a joint's depth for damage, not the body's front face. */
static f32 gevrStereoAimChrDepth(ShotData *shot, BulletHit *hit)
{
    extern int vr_mr_diorama_active(void);
    const int diorama = vr_mr_diorama_active();
    HitThing surface;
    ModelNode *node;
    Mtxf *mtx;
    Mtxf inverse;
    coord3d pos, dir;
    f32 enter = 0.0f, leave = M_U32_MAX_VALUE_F;
    s32 mtxindex;
    s32 axis;

    if (hit->model == NULL || hit->node == NULL || hit->model->render_pos == NULL)
    {
        return hit->dist;
    }
    if (propobjFindHit(hit->model, hit->node, &shot->viewOrigin, &shot->viewDir, &surface, &mtxindex, &node))
    {
        pos = surface.hitpos;
        mtx4TransformVecInPlace(&hit->model->render_pos[mtxindex].pos, &pos);
        if (diorama)
        {
            f32 dx = pos.x - shot->viewOrigin.x;
            f32 dy = pos.y - shot->viewOrigin.y;
            f32 dz = pos.z - shot->viewOrigin.z;
            return sqrtf(dx * dx + dy * dy + dz * dz);
        }
        return -pos.z;
    }
    /* Models without hittable triangles still have the game's body hitbox. */
    if ((hit->node->Opcode & 0xff) != MODELNODE_OPCODE_BBOX)
    {
        return hit->dist;
    }
    mtx = modelFindNodeMtx(hit->model, hit->node, 0);
    matrix_4x4_invert_affine(mtx, &inverse);
    pos = shot->viewOrigin;
    dir = shot->viewDir;
    mtx4TransformVecInPlace(&inverse, &pos);
    mtx4RotateVecInPlace(&inverse, &dir);
    for (axis = 0; axis < 3; axis++)
    {
        f32 min = hit->node->Data->BoundingBox.Bounds.f[axis][0];
        f32 max = hit->node->Data->BoundingBox.Bounds.f[axis][1];
        f32 near, far;

        if (fabsf(dir.f[axis]) < 1e-6f)
        {
            if (pos.f[axis] < min || pos.f[axis] > max)
            {
                return hit->dist;
            }
            continue;
        }
        near = (min - pos.f[axis]) / dir.f[axis];
        far = (max - pos.f[axis]) / dir.f[axis];
        if (near > far)
        {
            f32 swap = near;
            near = far;
            far = swap;
        }
        if (near > enter) enter = near;
        if (far < leave) leave = far;
        if (enter > leave)
        {
            return hit->dist;
        }
    }
    if (diorama)
    {
        return enter > 0.0f ? enter : hit->dist;
    }
    return -(shot->viewOrigin.z + shot->viewDir.z * enter);
}

/*
 * The trace itself: from a view-space origin along a view-space direction,
 * the first thing hit (background, guards, objects, doors), skipping the
 * prop given (the tank the shot leaves). *out is the view-space point.
 */
static s32 gevrStereoAimTrace(s32 hand, PropRecord *tankprop, const coord3d *vorigin, const coord3d *vdir, coord3d *out)
{
    ShotData shotdata;
    coord3d *playerpos;
    coord3d dest;
    coord3d besthitpos;
    coord3d scaleddir;
    coord3d hitdir;
    HitThing bghit;
    StandTile *fromtile;
    PropRecord *playerprop;
    PropRecord *prop;
    PropRecord **pp;
    u8 visited[256];
    f32 viewscale = g_gevrStereo && D_800364CC > 1e-6f ? D_800364CC : 1.0f;
    f32 distscale;
    f32 depth;
    f32 t;
    s32 bestroom = 0;
    s32 startroom;
    s32 k;
    s32 i;

    shotdata.viewOrigin = *vorigin;
    shotdata.viewDir = *vdir;

    playerprop = getCurrentPlayerProp();
    fromtile = playerprop->stan;
    if (fromtile == NULL)
    {
        return FALSE;   /* off the floor tiles (a warp onto a tile-less pad): no room to trace from */
    }
    shotdata.weapon = getCurrentPlayerWeaponId(hand);
    shotdata.maxdist = M_U32_MAX_VALUE_F;
    for (k = 0; k < 10; k++)
    {
        shotdata.hits[k].prop = 0;
        shotdata.hits[k].hitpart = 0;
        shotdata.hits[k].node = 0;
    }

    shotdata.gunpos = shotdata.viewOrigin;
    gevrViewToWorldPos(&shotdata.gunpos);
    /* Collision matrices and hit depths are unscaled camera coordinates.
     * Only the gun and the rendered sight use the level's visibility scale.
     * Mixing the two put the sight five times beyond a hit on Dam/Surface,
     * and tested props with a ray starting a fifth of the way to the gun.
     * chraiDefaultWeaponFireHandler divides the damage shot the same way
     * (issue #173): without it the ray misses a wall alarm and the mark
     * lands on the wall behind it.
     */
    shotdata.viewOrigin.x /= viewscale;
    shotdata.viewOrigin.y /= viewscale;
    shotdata.viewOrigin.z /= viewscale;
    shotdata.dir = shotdata.viewDir;
    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &shotdata.dir);

    dest.x = (shotdata.dir.x * M_U16_MAX_VALUE_F) + shotdata.gunpos.x;
    dest.y = (shotdata.dir.y * M_U16_MAX_VALUE_F) + shotdata.gunpos.y;
    dest.z = (shotdata.dir.z * M_U16_MAX_VALUE_F) + shotdata.gunpos.z;

#ifdef GEVR
    if (gevrShotWalkToGun(&fromtile, playerprop, &shotdata.gunpos))
#else
    if (walkTilesBetweenPoints_NoCallback(&fromtile, playerprop->pos.x, playerprop->pos.z, shotdata.gunpos.x, shotdata.gunpos.z))
#endif
    {
        /*
         * Issue #32 (Surface: ground patches without impacts). The room-box
         * pretest of the searches below (chrpropRayIntersectsRoomBbox) takes
         * this scaled position as the ray's start, and the boxes are in room
         * units: world x the level scale. The visibility scale (0.2 on Dam and
         * Surface, 1.0 elsewhere) put the start a fifth of the way to the
         * origin, thousands of units off, and no room passed: only the room
         * where the tile walk ended, tested without the pretest, could ever be
         * hit. Measured on Surface 2: the game's start passed 0 rooms on every
         * shot, the room-scale start passed the room that held the ground.
         */
        distscale = get_room_data_float1();
        playerpos = bondviewGetCurrentPlayersPosition();
#ifdef GEVR
        if (g_gevrStereo || vr_mr_diorama_playing())
        {
            playerpos = &shotdata.gunpos;   /* trace from the muzzle, see gevrShotWalkToGun */
        }
#endif
        stanResetHits();

        /* The tile walk selects rooms, not a 3D obstruction. Its x/z edge
         * can be a railing or stairwell with open air above it. Trace the
         * full barrel ray against geometry instead of stopping at that edge
         * (or clamping an edge behind the muzzle to the gun tip).
         */
        walkTilesBetweenPoints_NoCallback(&fromtile, s_gevrWalkX, s_gevrWalkZ, dest.x, dest.z);

        hitdir.x = dest.x - playerpos->x;
        hitdir.y = dest.y - playerpos->y;
        hitdir.z = dest.z - playerpos->z;
        scaleddir.x = playerpos->x * distscale;
        scaleddir.y = playerpos->y * distscale;
        scaleddir.z = playerpos->z * distscale;
        startroom = getTileRoom(fromtile);

        for (i = 0; i < 256; i++)
        {
            visited[i] = 0;
        }

        if (bgTestBulletHitBackground(playerpos, &dest, startroom, &bghit))
        {
            bestroom = startroom;
        }
        visited[startroom] = 1;

        if (bestroom <= 0)
        {
            if (g_BgPortals[0].offset_portal != 0)
            {
                bestroom = chrpropFindFirstBgHitInConnectedRooms(getTileRoom(playerprop->stan), playerpos, &dest, &hitdir, &scaleddir, visited, &bghit);
            }
            else
            {
                bestroom = chrpropFindClosestBgHitRoom(getTileRoom(playerprop->stan), playerpos, &dest, &hitdir, &scaleddir, visited, &bghit);
            }
        }
        if (bestroom > 0)
        {
            distscale = get_room_data_float2();
            bghit.hitpos.x *= distscale;
            bghit.hitpos.y *= distscale;
            bghit.hitpos.z *= distscale;
        }
        bestroom = chrpropFindCloserBgHitInVisibleRooms(playerpos, &dest, &hitdir, &scaleddir, visited, &bghit, bestroom);

        if (bestroom > 0)
        {
            extern int vr_mr_diorama_active(void);
            besthitpos = bghit.hitpos;
            if (vr_mr_diorama_active())
            {
                f32 dx = besthitpos.x - shotdata.gunpos.x;
                f32 dy = besthitpos.y - shotdata.gunpos.y;
                f32 dz = besthitpos.z - shotdata.gunpos.z;
                shotdata.maxdist = sqrtf(dx * dx + dy * dy + dz * dz);
            }
            else
            {
                mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &besthitpos);
                shotdata.maxdist = -besthitpos.f[2];
            }
        }
    }

    depth = shotdata.maxdist;   /* keep the wall limit before damage hit registration changes it */
    for (pp = g_LastOnScreenProp; (--pp) >= g_OnScreenPropList;)
    {
        prop = *pp;

        if (prop == NULL || prop == tankprop)   /* not the tank the shot leaves */
        {
            continue;
        }
        if ((prop->type == PROP_TYPE_CHR) || (((prop->type == PROP_TYPE_VIEWER) && (prop->chr != 0)) && (getPlayerPointerIndex(prop) != get_cur_playernum())))
        {
            u32 flags = prop->chr->chrflags;
            s8 closearghs = prop->chr->numclosearghs;

            /* the model hit list is only valid where the game traces its own shots */
            if (prop->chr->field_20 == NULL || prop->chr->model == NULL)
            {
                continue;
            }
            chrTestHit(prop, &shotdata);
            prop->chr->chrflags = flags;
            prop->chr->numclosearghs = closearghs;
        }
        else if (((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_WEAPON)) || (prop->type == PROP_TYPE_DOOR))
        {
            /* still on last frame's on-screen list but its matrices are gone
               (picked up, dropped, freed): crash sig-e97854f4 */
            if (prop->obj == NULL || prop->obj->model == NULL || prop->obj->model->render_pos == NULL)
            {
                continue;
            }
            sub_GAME_7F04E9BC(prop, &shotdata);
        }
    }

    /* The nearest surface, rather than the joint used to register damage. */
    {
        extern int vr_mr_diorama_active(void);
        const int diorama = vr_mr_diorama_active();
        for (k = 0; k < 10; k++)
        {
            BulletHit *hit = &shotdata.hits[k];
            if (hit->prop != NULL)
            {
                f32 hitdepth = hit->dist;
                if (hit->prop->type == PROP_TYPE_CHR || hit->prop->type == PROP_TYPE_VIEWER)
                {
                    hitdepth = gevrStereoAimChrDepth(&shotdata, hit);
                }
                if (hitdepth > 0.0f && hitdepth < depth)
                {
                    depth = hitdepth;
                }
            }
        }

        depth *= viewscale;
        /* nothing hit: a point well out along the aim line (kept inside diorama bounds) */
        if (diorama)
        {
            t = (depth > 20000.0f) ? (550.0f * viewscale) : depth;
        }
        else if (depth > 20000.0f || shotdata.viewDir.z > -0.001f)
        {
            t = 2000.0f;
        }
        else
        {
            t = (-depth - vorigin->z) / vdir->z;
            if (t < 0.0f)
            {
                t = 0.0f;
            }
        }
    }

    out->x = vorigin->x + vdir->x * t;
    out->y = vorigin->y + vdir->y * t;
    out->z = vorigin->z + vdir->z * t;
    return TRUE;
}

/*
 * Where something launched at vel (world units a tick) from o (view space;
 * mw the same point in the world) first meets the world, falling as
 * propobj.c's projectiles fall (0.278 a tick squared, trapezoid-integrated, so
 * exact for this). The trace is straight, so it's aimed at the arc: trace,
 * find where the arc is at that distance, aim there and trace again (issue
 * #38's tank sight; #384's trigger throws).
 */
static s32 gevrStereoArcTrace(s32 hand, PropRecord *tankprop, const coord3d *o, const coord3d *mw, const coord3d *vel, coord3d *out)
{
    coord3d d, aimw;
    f32 vh = sqrtf(vel->x * vel->x + vel->z * vel->z), len;
    s32 iter;

    aimw.x = mw->x + vel->x * 30.0f;
    aimw.y = mw->y + vel->y * 30.0f;
    aimw.z = mw->z + vel->z * 30.0f;

    for (iter = 0; iter < 3; iter++)
    {
        coord3d hw;
        f32 dh, tt;

        d.x = aimw.x - mw->x;
        d.y = aimw.y - mw->y;
        d.z = aimw.z - mw->z;
        mtx4RotateVecInPlace(camGetWorldToScreenMtxf(), &d);
        len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
        if (len < 0.0001f)
        {
            return FALSE;
        }
        d.x /= len;
        d.y /= len;
        d.z /= len;
        if (!gevrStereoAimTrace(hand, tankprop, o, &d, out))
        {
            return FALSE;
        }
        if (vh < 0.001f)
        {
            break;
        }
        /* the arc at the hit's distance */
        hw = *out;
        gevrViewToWorldPos(&hw);
        dh = sqrtf((hw.x - mw->x) * (hw.x - mw->x) + (hw.z - mw->z) * (hw.z - mw->z));
        tt = dh / vh;
        aimw.x = mw->x + vel->x * tt;
        aimw.y = mw->y + vel->y * tt - 0.5f * 0.27777779f * tt * tt;
        aimw.z = mw->z + vel->z * tt;
    }
    return TRUE;
}

/*
 * #384: a trigger throw's speed along the barrel, units a tick (gun.c
 * generate_player_thrown_*: each adds 5 up and Bond's own movement), or 0 for
 * an item the trigger does not throw.
 */
f32 gevrTriggerThrowSpeed(s32 item)
{
    switch (item)
    {
        case ITEM_THROWKNIFE:
            return 25.0f;
        case ITEM_GOLDENEYEKEY:
            return 6.6666665f;
        case ITEM_GRENADE:
        case ITEM_REMOTEMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_TIMEDMINE:
        case ITEM_BOMBCASE:
        case ITEM_BUG:
        case ITEM_MICROCAMERA:
        case ITEM_PLASTIQUE:
            return 16.666666f;
    }
    return 0.0f;
}

s32 gevrStereoAimPoint(s32 hand, coord3d *out)
{
    extern s32 gevrStereoShotFromEye(s32 handnum, coord2d *spreadpos, coord3d *origin, coord3d *dir);
    extern f32 g_TankShellSpeed;
    PropRecord *tankprop = NULL;
    ObjectRecord *tankobj;
    coord3d o, d, mw, vel;
    f32 yaw, pitch;

    if (hand == GUNRIGHT && getCurrentPlayerWeaponId(GUNRIGHT) == ITEM_TANKSHELLS)
    {
        tankprop = get_ptr_for_players_tank();
        if (tankprop != NULL && !(tankprop->flags & TANK_RUN_STATE_RUNNING))
        {
            tankprop = NULL;
        }
    }
    if (tankprop == NULL)
    {
        extern int VrAimSight;
        extern s32 gevrThrowSightWanted(s32 hand);   /* bondview2.c */
        extern f32 D_800364CC;
        extern s32 g_gevrStereo;
        f32 speed = gevrTriggerThrowSpeed(getCurrentPlayerWeaponId(hand));

        if (!gevrStereoShotFromEye(hand, NULL, &o, &d))
        {
            return FALSE;
        }
        /* the arc's three traces only while its sight shows */
        if (speed > 0.0f && VrAimSight && gevrThrowSightWanted(hand))
        {
            /*
             * #384: a trigger throw's sight shows where the throw lands: it
             * leaves the hand along the barrel at its speed, 5 up (gun.c
             * generate_player_thrown_*, GoldenEye's own throw, unchanged), with
             * Bond's movement, and falls. A sight on the barrel's straight line
             * had knives landing ~45 cm above it at 5 m.
             */
            PropRecord *pp = getCurrentPlayerProp();
            coord3d *prev = getCurrentPlayerPrevPos();
            coord3d wd = d;

            /* from the hand, where the throw leaves (gunfire.c keeps it each
             * frame), not the barrel's start at the eye's plane, ~40 cm back */
            mw.x = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][0];
            mw.y = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][1];
            mw.z = g_CurrentPlayer->hands[hand].throw_item_pos_related.m[3][2];
            o = mw;
            mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &o);
            if (g_gevrStereo && D_800364CC > 1e-6f)
            {
                o.x *= D_800364CC;
                o.y *= D_800364CC;
                o.z *= D_800364CC;
            }
            mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &wd);
            vel.x = wd.x * speed;
            vel.y = wd.y * speed + 5.0f;
            vel.z = wd.z * speed;
            if (g_ClockTimer > 0 && pp != NULL && prev != NULL && g_GlobalTimerDelta > 0.0f)
            {
                vel.x += (pp->pos.x - prev->x) / g_GlobalTimerDelta;
                vel.y += (pp->pos.y - prev->y) / g_GlobalTimerDelta;
                vel.z += (pp->pos.z - prev->z) / g_GlobalTimerDelta;
            }
            return gevrStereoArcTrace(hand, NULL, &o, &mw, &vel, out);
        }
        return gevrStereoAimTrace(hand, NULL, &o, &d, out);
    }

    /*
     * Issue #38: in the tank the sight shows where the shell lands. It leaves
     * the turret's muzzle (gunfire.c gunFireTankShell: render_pos[4], view
     * space) along the turret (bondview2.c bondviewSet3dCoord7F07CEB0) at
     * g_TankShellSpeed a tick, and falls (gevrStereoArcTrace). A sight on the
     * N64's line 10 degrees under the barrel had the shells landing above it
     * (user).
     */
    tankobj = tankprop->obj;
    yaw = g_TankOrientationAngle + g_TankTurretOrientationAngleRad;
    pitch = g_TankTurretVerticalAngle;
    o.x = tankobj->model->render_pos[4].pos.m[3][0];
    o.y = tankobj->model->render_pos[4].pos.m[3][1];
    o.z = tankobj->model->render_pos[4].pos.m[3][2];
    mw = o;
    gevrViewToWorldPos(&mw);
    vel.x = -sinf(yaw) * cosf(pitch) * g_TankShellSpeed;
    vel.y = sinf(pitch) * g_TankShellSpeed;
    vel.z = cosf(yaw) * cosf(pitch) * g_TankShellSpeed;
    return gevrStereoArcTrace(hand, tankprop, &o, &mw, &vel, out);
}
#endif

void chraiDefaultWeaponFireHandler(s32 hand)
{
    f32 new_var;
    coord3d *playerpos;
    s32 hitbgstan;
    coord3d stanhit;
    StandTile *hittile;
    s32 createSpark;
    s32 gotbghit;
    coord3d visiblehitpos;
    s32 bestroom;
    s32 besttexture;
    HitThing bghit;
    f32 negz;
    coord3d besthitpos;
    s32 pad;
    StandTile *fromtile;
    coord3d dest;
    ShotData shotdata;
    coord3d *finalpos;
    s32 numhits;
    u8 visited[256];
    struct image_sound *impact_sounds;
    coord3d scaleddir;
    coord3d hitdir;
    f32 distscale;
    PropRecord *playerprop;
    PropRecord *prop;
    PropRecord **pp;
    s32 startroom;
    s32 k;
    s32 i;
    u8 rooms[2];
#ifdef GEVR
    s32 gevrHouseHit = 0;   /* the shot met the real house first (gevr_house_setup.c) */
#endif

    hitbgstan = 0;
    hittile = 0;
    gotbghit = 0;
    bestroom = 0;
    playerprop = getCurrentPlayerProp();
    fromtile = playerprop->stan;
    numhits = 0;
    bullet_path_from_screen_center(&shotdata.viewOrigin, &shotdata.viewDir, hand);
    shotdata.weapon = getCurrentPlayerWeaponId(hand);
    shotdata.maxdist = M_U32_MAX_VALUE_F;

    for (k = 0; k < 10; k++)
    {
        shotdata.hits[k].prop = 0;
        shotdata.hits[k].hitpart = 0;
        shotdata.hits[k].node = 0;
    }

    shotdata.gunpos.x = shotdata.viewOrigin.x;
    shotdata.gunpos.y = shotdata.viewOrigin.y;
    shotdata.gunpos.z = shotdata.viewOrigin.z;

#ifdef GEVR
    gevrViewToWorldPos(&shotdata.gunpos);   /* issue #40: view units on the scaled levels */
    /*
     * Same unscale as gevrStereoAimTrace, after gunpos is copied. Prop and
     * guard hit matrices carry no visibility scale; the barrel origin does
     * (0.2 on Dam and Surface). The scaled ray ran parallel to the barrel and
     * missed a wall alarm, so the mark landed on the wall and the alarm never
     * exploded (issue #173). viewDir is a direction and is already unscaled.
     */
    {
        f32 viewscale = g_gevrStereo && D_800364CC > 1e-6f ? D_800364CC : 1.0f;

        shotdata.viewOrigin.x /= viewscale;
        shotdata.viewOrigin.y /= viewscale;
        shotdata.viewOrigin.z /= viewscale;
    }
#else
    mtx4TransformVecInPlace(currentPlayerGetViewToWorldMtxf(), &shotdata.gunpos);
#endif

    shotdata.dir.x = shotdata.viewDir.x;
    shotdata.dir.y = shotdata.viewDir.y;
    shotdata.dir.z = shotdata.viewDir.z;

    mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &shotdata.dir);

    dest.x = (shotdata.dir.x * M_U16_MAX_VALUE_F) + shotdata.gunpos.x;
    dest.y = (shotdata.dir.y * M_U16_MAX_VALUE_F) + shotdata.gunpos.y;
    dest.z = (shotdata.dir.z * M_U16_MAX_VALUE_F) + shotdata.gunpos.z;

#ifdef GEVR
    if (gevrShotWalkToGun(&fromtile, playerprop, &shotdata.gunpos))
#else
    if (walkTilesBetweenPoints_NoCallback(&fromtile, playerprop->pos.x, playerprop->pos.z, shotdata.gunpos.x, shotdata.gunpos.z))
#endif
    {
        /*
         * Issue #32 (Surface: ground patches without impacts). The room-box
         * pretest of the searches below (chrpropRayIntersectsRoomBbox) takes
         * this scaled position as the ray's start, and the boxes are in room
         * units: world x the level scale. The visibility scale (0.2 on Dam and
         * Surface, 1.0 elsewhere) put the start a fifth of the way to the
         * origin, thousands of units off, and no room passed: only the room
         * where the tile walk ended, tested without the pretest, could ever be
         * hit. Measured on Surface 2: the game's start passed 0 rooms on every
         * shot, the room-scale start passed the room that held the ground.
         */
        distscale = get_room_data_float1();
        playerpos = bondviewGetCurrentPlayersPosition();
#ifdef GEVR
        if (g_gevrStereo || vr_mr_diorama_playing())
        {
            playerpos = &shotdata.gunpos;   /* trace from the muzzle, see gevrShotWalkToGun */
        }
#endif

        new_var++;
        new_var--;

        if (new_var == new_var);

        stanResetHits();

#ifdef GEVR
        if (!walkTilesBetweenPoints_NoCallback(&fromtile, s_gevrWalkX, s_gevrWalkZ, dest.x, dest.z))
#else
        if (!walkTilesBetweenPoints_NoCallback(&fromtile, shotdata.gunpos.x, shotdata.gunpos.z, dest.x, dest.z))
#endif
        {
            chrlvStanLineDirIntersection(&shotdata.gunpos, &shotdata.dir, &stanhit);
            hitbgstan = 1;
        }
        else
        {
            stanhit.x = dest.x;
            stanhit.y = dest.y;
            stanhit.z = dest.z;
        }

        hitdir.x = stanhit.x - playerpos->x;
        hitdir.y = stanhit.y - playerpos->y;
        hitdir.z = stanhit.z - playerpos->z;
        scaleddir.x = playerpos->x * distscale;
        scaleddir.y = playerpos->y * distscale;
        scaleddir.z = playerpos->z * distscale;
        hittile = fromtile;
        startroom = getTileRoom(fromtile);

        for (i = 0; i < 256; i++)
        {
            visited[i] = 0;
        }

        if (bgTestBulletHitBackground(playerpos, &stanhit, startroom, &bghit))
        {
            bestroom = startroom;
        }

        visited[startroom] = 1;

        if (bestroom <= 0)
        {
            if (g_BgPortals[0].offset_portal != 0)
            {
                bestroom = chrpropFindFirstBgHitInConnectedRooms(getTileRoom(getCurrentPlayerProp()->stan), playerpos, &stanhit, &hitdir, &scaleddir, visited, &bghit);
            }
            else
            {
                bestroom = chrpropFindClosestBgHitRoom(getTileRoom(getCurrentPlayerProp()->stan), playerpos, &stanhit, &hitdir, &scaleddir, visited, &bghit);
            }
        }

        if (bestroom > 0)
        {
            distscale = get_room_data_float2();
            bghit.hitpos.x *= distscale;
            bghit.hitpos.y *= distscale;
            bghit.hitpos.z *= distscale;
        }

        bestroom = chrpropFindCloserBgHitInVisibleRooms(playerpos, &stanhit, &hitdir, &scaleddir, visited, &bghit, bestroom);

        if (bestroom > 0)
        {
            gotbghit = 1;
            besttexture = bghit.texturenum;
            besthitpos.f[0] = (visiblehitpos.f[0] = bghit.hitpos.f[0]);
            besthitpos.f[1] = (visiblehitpos.f[1] = bghit.hitpos.f[1]);
            besthitpos.f[2] = (visiblehitpos.f[2] = bghit.hitpos.f[2]);
        }
        else
        {
            bestroom = startroom;
            besttexture = -1;
            besthitpos.x = dest.x;
            besthitpos.y = dest.y;
            besthitpos.z = dest.z;
        }

#ifdef GEVR
        /*
         * The scanned home (docs/house-mixed-reality.md) has no level geometry: its walls stop a
         * shot only on the tiles' 2D walk, its floors, ceilings and furniture tops not at all,
         * and nothing marks them. The house's surfaces (the walls less their doors and windows,
         * floors, ceilings, furniture, mesh) take the shot where one is nearer than what the
         * level found: the shot ends there (guards behind are safe), and the hole goes on the
         * real wall (gevrHouseMarkAt below). A tile walk's wall lies on a scanned wall, so it
         * reaches a little past it.
         */
        if (gevrHouseLevelLoaded())
        {
            const coord3d *to = gotbghit ? &besthitpos : &stanhit;
            f32 reach = M_U16_MAX_VALUE_F, hp[3], hn[3];
            s32 hroom = -1;

            if (gotbghit || hitbgstan)
            {
                const f32 dx = to->x - shotdata.gunpos.x, dy = to->y - shotdata.gunpos.y, dz = to->z - shotdata.gunpos.z;
                reach = sqrtf(dx * dx + dy * dy + dz * dz) + (gotbghit ? 0.0f : 30.0f);
            }
            if (gevrHouseShotHit(shotdata.gunpos.f, shotdata.dir.f, reach, hp, hn, &hroom))
            {
                gevrHouseHit = 1;
                gotbghit = 1;
                besttexture = -1;
                bghit.texturenum = -1;
                bghit.normal.x = hn[0];
                bghit.normal.y = hn[1];
                bghit.normal.z = hn[2];
                bestroom = hroom > 0 ? hroom : startroom;
                besthitpos.x = visiblehitpos.x = hp[0];
                besthitpos.y = visiblehitpos.y = hp[1];
                besthitpos.z = visiblehitpos.z = hp[2];
            }
        }
#endif

        if (hitbgstan || gotbghit)
        {
#ifdef GEVR
            extern int vr_mr_diorama_active(void);
            if (vr_mr_diorama_active())
            {
                f32 dx = besthitpos.x - shotdata.gunpos.x;
                f32 dy = besthitpos.y - shotdata.gunpos.y;
                f32 dz = besthitpos.z - shotdata.gunpos.z;
                shotdata.maxdist = sqrtf(dx * dx + dy * dy + dz * dz);
            }
            else
#endif
            {
                mtx4TransformVecInPlace(camGetWorldToScreenMtxf(), &besthitpos);
                negz = -besthitpos.f[2];
                shotdata.maxdist = negz;
            }
        }
    }

    new_var = 300.0f;

    if ((shotdata.weapon == 23) && (shotdata.maxdist > new_var))
    {
        shotdata.maxdist = new_var;
    }

    for (pp = g_LastOnScreenProp; (--pp) >= g_OnScreenPropList;)
    {
        prop = *pp;

        if (prop != 0)
        {
            if ((prop->type == PROP_TYPE_CHR) || (((prop->type == PROP_TYPE_VIEWER) && (prop->chr != 0)) && (getPlayerPointerIndex(prop) != get_cur_playernum())))
            {
                chrTestHit(prop, &shotdata);
            }
            else if (((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_WEAPON)) || (prop->type == PROP_TYPE_DOOR))
            {
                sub_GAME_7F04E9BC(prop, &shotdata);
            }
        }
    }

#ifdef GEVR
    gevrRagdollShot(&shotdata);
#endif

    for (k = 0; k < 10; k++)
    {
        if (shotdata.hits[k].prop != 0)
        {
#ifdef DEBUG
        assert(!IsBadVec3d((vec3d *)&shotdata.hits[k].hit.hitpos));
#endif
            if ((shotdata.hits[k].prop->type == PROP_TYPE_CHR) || (shotdata.hits[k].prop->type == PROP_TYPE_VIEWER))
            {
                chrHandleBulletHit(&shotdata, &shotdata.hits[k]);
            }
            else if (((shotdata.hits[k].prop->type == PROP_TYPE_OBJ) || (shotdata.hits[k].prop->type == PROP_TYPE_WEAPON)) || (shotdata.hits[k].prop->type == PROP_TYPE_DOOR))
            {
                objHit(&shotdata, &shotdata.hits[k]);
            }

            if (shotdata.hits[k].countsAsPenetration)
            {
                numhits++;

                if (numhits >= bondwalkItemGetObjectsShootThrough(shotdata.weapon))
                {
                    gotbghit = 0;
                    hitbgstan = 0;
#ifdef GEVR
                    gevrHouseHit = 0;
#endif
                }
            }
        }
    }

#ifdef GEVR
    /*
     * The hole goes where the release's wall is drawn. With Project Bean on,
     * a rebuilt wall can stand off the cartridge's one the shot hit: the
     * front of Streets' first building past the car park stands 13 units in
     * front of it, so the hole lay behind the wall drawn, past the decal
     * band's reach, and none showed (user, 2026-11-07). The shot's hit is
     * the game's; only the hole (and its spark) move, on to the first of the
     * release's surfaces along the same shot within GEVR_BEAN_HOLE_REACH of
     * it, as Dab's Mod's shots hit the release's rooms (wallhit.c).
     */
    if (gotbghit && !gevrHouseHit && gevrBeanIsEnabled())
    {
        float o[3] = { shotdata.gunpos.x, shotdata.gunpos.y, shotdata.gunpos.z };
        float d[3] = { shotdata.dir.x, shotdata.dir.y, shotdata.dir.z };
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float at, hit[3], n[3];

        if (dl > 0.0f)
        {
            d[0] /= dl;
            d[1] /= dl;
            d[2] /= dl;
            at = (visiblehitpos.x - o[0]) * d[0] + (visiblehitpos.y - o[1]) * d[1] + (visiblehitpos.z - o[2]) * d[2];

            if (gevrBeanWorldShotSurface(o, d, at - GEVR_BEAN_HOLE_REACH, at + GEVR_BEAN_HOLE_REACH, hit, n))
            {
                visiblehitpos.x = hit[0];
                visiblehitpos.y = hit[1];
                visiblehitpos.z = hit[2];
                bghit.normal.x = n[0];
                bghit.normal.y = n[1];
                bghit.normal.z = n[2];
            }
        }
    }
#endif

    if (gotbghit || hitbgstan)
    {
        finalpos = 0;
        createSpark = 1;

        if ((shotdata.weapon == 23) && (negz > new_var))
        {
            createSpark = 0;
        }

        if (gotbghit)
        {
            if (bghit.texturenum < 0)
            {
                impact_sounds = g_HitTypeSounds[0];
            }
            else
            {
                impact_sounds = g_HitTypeSounds[g_Textures[bghit.texturenum].hitTexture]; /* was the low nibble of the big-endian first byte */
            }

            if (createSpark)
            {
                if ((impact_sounds->thing2_len > 0) && (shotdata.weapon != 23))
                {
                    pad = randomGetNext() % impact_sounds->thing2_len;
#ifdef GEVR
                    if (gevrHouseHit)
                    {
                        /* on the real house, in the house's own ring (gevr_house_decal.h) */
                        const s16 type = cheatIsActive(CHEAT_PAINTBALL) ? GEVR_BLOOD_IMPACT_TYPE : impact_sounds->thing2[pad];
                        static const u8 hole[4] = { 0x00, 0x00, 0x00, 0xdc };   /* g_BulletImpactDefaultVertex */
                        if (type >= 0 && type < IMPACT_TYPE_LEN)
                        {
                            gevrHouseMarkAt(visiblehitpos.f, bghit.normal.f, g_ImpactTypes[type].width, g_ImpactTypes[type].height,
                                            GEVR_HOUSE_MARK_IMPACT, type, hole);
                        }
                    }
                    else
#endif
                    explosionCreateBulletImpact(&visiblehitpos, &bghit.normal, impact_sounds->thing2[pad], bestroom, 0, -1, 0);
                }

                if (check_if_imageID_is_light(bghit.texturenum))
                {
                    lightFixtureBreak(bghit.tricmd, bghit.unk28, bestroom);
                }
            }

            finalpos = &visiblehitpos;
        }
        else if (hitbgstan)
        {
            stanhit.x = (shotdata.dir.x * M_U16_MAX_VALUE_F) + shotdata.gunpos.x;
            stanhit.y = (shotdata.dir.y * M_U16_MAX_VALUE_F) + shotdata.gunpos.y;
            stanhit.z = (shotdata.dir.z * M_U16_MAX_VALUE_F) + shotdata.gunpos.z;
            finalpos = &stanhit;
        }

        if (finalpos != 0)
        {
            if (createSpark)
            {
                recall_joy2_hits_edit_flag(shotdata.weapon, finalpos, besttexture);

                if (besttexture < 0 || besttexture >= gevrTextureCount()
                    || (g_Textures[besttexture].hitTexture != 5 && g_Textures[besttexture].hitTexture != 6))
                {
                    rooms[0] = bestroom;
                    rooms[1] = 255;
                    explosionCreate(0, finalpos, hittile, 1, 0, get_cur_playernum(), rooms, 0);
                }
            }

#ifdef GEVR
            if (g_gevrStereo)
            {
                /*
                 * The flat game backs the spark off toward the shooter along
                 * the shot, which there is the eye's line of sight. In stereo
                 * the shot line runs from the hand, so that put the spark
                 * below the hole as seen from the head (user, 2026-10-02):
                 * back it off toward the eye instead, and only 4 units: two
                 * eyes see the 26 units the flat game floats it off the wall
                 * (logged), so it hung in mid-air (explosion.c GEVR_HIT_PULL).
                 */
                extern coord3d *gevrEyePosition(void);   /* bondview2.c */
                coord3d *eye = gevrEyePosition();
                f32 ex = eye->x - finalpos->x, ey = eye->y - finalpos->y, ez = eye->z - finalpos->z;
                f32 el = sqrtf(ex * ex + ey * ey + ez * ez);

                if (el > 4.0f)
                {
                    finalpos->x += 4.0f * ex / el;
                    finalpos->y += 4.0f * ey / el;
                    finalpos->z += 4.0f * ez / el;
                }
            }
            else
#endif
            {
            finalpos->x -= 26.0f * shotdata.dir.x;
            finalpos->y -= 26.0f * shotdata.dir.y;
            finalpos->z -= 26.0f * shotdata.dir.z;
            }

            gunSetTracerTarget(finalpos);

            if (createSpark)
            {
                bullet_spark_create(finalpos, 1, 26.0f, bestroom);
#ifdef GEVR
                { extern void gevrDlightSpark(f32 x, f32 y, f32 z, s32 room); gevrDlightSpark((finalpos)->x, (finalpos)->y, (finalpos)->z, bestroom); }   /* #386 */
#endif
            }
        }
    }
}


/**
 * Address: 7F03B9C0
 *
 * Hitscans gather candidate hits along the bullet path. This function records each candidate hit into shotdata
 * and enforces pentration limits and removes hits that should be blocked by closer objects.
 */
/* GEVR: unk44, the node hit, was an s32 here as on the N64, which cut its
 * pointer in half on 64-bit builds: objHit's door-window and camera-glass
 * tests never matched (no 100x damage on a camera's glass). BulletHit keeps
 * it as the ModelNode * it is. */
void chrpropAddBulletHit(struct ShotData *shotdata, PropRecord *prop, f32 dist, s32 hitpart, ModelNode *node, struct HitThing *hitthing, s32 room, ModelNode *unk44, Model *model, bool countsAsPenetration, s32 blocksFurtherHits)
{
    s32 pad;
    s32 i;
    s32 furthestindex;
    f32 prevfurthest;
    s32 numPenetratedObjects;
    f32 furthest;
    struct ShotData *localshot; // Assigned but never used, required for matching.

    /**
     * If countsAsPenetration is true, then this hit is on an object that bullets may pass through,
     * and it counts against the weapon's shoot-through object limit.
     */
    if (countsAsPenetration)
    {
        furthest = 0.0f;
        prevfurthest = furthest;
        furthestindex = 0;
        numPenetratedObjects = 0;
        localshot = shotdata;

        for (i = 0; i < ARRAYCOUNT(shotdata->hits); i++)
        {
            if (shotdata->hits[i].prop != NULL && shotdata->hits[i].countsAsPenetration)
            {
                numPenetratedObjects++;

                if (furthest < shotdata->hits[i].dist)
                {
                    prevfurthest = furthest;
                    furthest = shotdata->hits[i].dist;
                    furthestindex = i;
                }
            }
        }

        /**
         * The bullet has reached the max number of objects it can penetrate.
         */
        if (numPenetratedObjects >= bondwalkItemGetObjectsShootThrough(shotdata->weapon))
        {
            // Make room for this new hit.
            shotdata->hits[furthestindex].prop = NULL;
            shotdata->maxdist = prevfurthest;

            // Update the shot's useful distance.
            if (prevfurthest < dist)
            {
                shotdata->maxdist = dist;
            }

            // Remove hits that are beyond the penetration limit.
            for (i = 0; i < ARRAYCOUNT(shotdata->hits); i++)
            {
                if (shotdata->hits[i].prop != NULL && (!shotdata->hits[i].countsAsPenetration) && prevfurthest < shotdata->hits[i].dist)
                {
                    shotdata->hits[i].prop = NULL;
                }
            }
        }
        else
        {
            /**
             * This hit is the final allowed penetrable object.
             */
            if (numPenetratedObjects + 1 == bondwalkItemGetObjectsShootThrough(shotdata->weapon))
            {
                if (dist < shotdata->maxdist)
                {
                    shotdata->maxdist = dist;
                }
            }
        }
    }

    /**
     * If true, this stops the bullets for all weapons except the Cougar Magnum and Silver PP7.
     * Any already recorded hits farther than this one are removed,
     * and the shot's max distance is clamped to this hit distance.
     * Used by bulletproof glass.
    */
    if (blocksFurtherHits)
    {
#ifdef GEVR
        /* Goldfinger's glass stops all but its Ruger- and Spectre-file guns */
        if (shotdata->weapon != gevrRomGlassPen(0) && shotdata->weapon != gevrRomGlassPen(1))
#else
        if (shotdata->weapon != ITEM_RUGER && shotdata->weapon != ITEM_SILVERWPPK)
#endif
        {
            for (i = 0; i < ARRAYCOUNT(shotdata->hits); i++)
            {
                if (shotdata->hits[i].prop != NULL && dist < shotdata->hits[i].dist)
                {
                    shotdata->hits[i].prop = NULL;
                }
            }

            shotdata->maxdist = dist;
        }
    }

    for (i = 0; i < ARRAYCOUNT(shotdata->hits); i++)
    {
        if (shotdata->hits[i].prop == NULL)
        {
            shotdata->hits[i].dist = dist;
            shotdata->hits[i].prop = prop;
            shotdata->hits[i].hitpart = hitpart;
            shotdata->hits[i].node = node;
            shotdata->hits[i].hit = *hitthing;
            shotdata->hits[i].room = room;
            shotdata->hits[i].unk44 = unk44;
            shotdata->hits[i].model = model;
            shotdata->hits[i].countsAsPenetration = countsAsPenetration;
            break;
        }
    }
}


#ifdef GEVR
/*
 * The online punch below (a target off the on-screen list): the blow's
 * direction as the on-screen path gives it, a unit vector (the shot's path,
 * bullet_path_from_screen_center). The victim is pushed twice it a tick
 * (bondview2.c record_damage_kills). The raw distance to the target, as this
 * passed up to v0.5.27, is up to 100 units: a push 100 times the game's,
 * which threw flat players slapped beside a wall into it (Slappers only,
 * 2026-11-25). Right on top of the target: the way the puncher faces.
 */
static void gevrPunchDir(f32 dx, f32 dy, f32 dz, f32 sintheta, f32 costheta, coord3d *out)
{
    f32 len = sqrtf(dx * dx + dy * dy + dz * dz);

    if (!(len > 0.001f))
    {
        dx = -sintheta;
        dy = 0.0f;
        dz = costheta;
        len = 1.0f;
    }
    out->x = dx / len;
    out->y = dy / len;
    out->z = dz / len;
}
#endif

#ifdef GEVR
/*
 * The Blood patch's melee blood (gevr_blood.c gevrBloodMeleeHit): a knife's
 * slash or a gun butt's blow bleeds; a fist, a karate chop and the taser
 * don't. g_gevrChopBleeds: the headset's swing (bondview2.c), which hands
 * gevrChopHit the fist's damage for a gun butt.
 */
s32 g_gevrChopBleeds = 0;

static s32 gevrMeleeBleeds(s32 item_id)
{
    const s32 held = getCurrentWeaponOrItem();

    if (GEVR_ITEM_AS(item_id) == ITEM_TASER || GEVR_ITEM_AS(held) == ITEM_TASER)
    {
        return 0;
    }
    return item_id == ITEM_KNIFE || (held != ITEM_UNARMED && held != ITEM_FIST);
}
#endif

void chraiFistAttackHandler(s32 hand, s32 item_id)
{
    PropRecord *playerprop;
    f32 ducking;
    s32 hit;
    PropRecord *prop;
    PropRecord **propptr;
    ChrRecord *chr;
    f32 max0;
    f32 min0;
    f32 max1;
    f32 min1;
    f32 max2;
    f32 min2;
    s32 hitpart;
    StandTile *tile;
    coord3d from;
    coord3d vector;
    f32 reach;

    hit = 0;
    playerprop = getCurrentPlayerProp();
    ducking = bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer);

    for (propptr = g_LastOnScreenProp - 1; propptr >= g_OnScreenPropList; propptr--)
    {
        prop = *propptr;

        if (prop == NULL)
        {
            continue;
        }

        if (!(prop->zDepth < 500.0f))
        {
            continue;
        }

        if (prop->type != PROP_TYPE_CHR)
        {
            if (prop->type != PROP_TYPE_VIEWER)
            {
                continue;
            }

            if (prop->chr == NULL)
            {
                continue;
            }

            if (getPlayerPointerIndex(prop) == get_cur_playernum())
            {
                continue;
            }
        }

        reach = 50.0f;
        chr = prop->chr;

        if (getCurrentWeaponOrItem() == ITEM_SNIPERRIFLE)
        {
            reach = 100.0f;
        }

        modelGetAxisExtents(chr->model, &max0, &min0, 0);

        if (!(0.0f <= max0))
        {
            continue;
        }

        if (!(min0 <= 0.0f))
        {
            continue;
        }

        modelGetAxisExtents(chr->model, &max1, &min1, 1);

        if (!(0.0f <= max1))
        {
            continue;
        }

        if (!(min1 <= 0.0f))
        {
            continue;
        }

        modelGetAxisExtents(chr->model, &max2, &min2, 2);

        if (!(min2 <= 0.0f))
        {
            continue;
        }

        if (!((-reach) <= max2))
        {
            continue;
        }

        tile = playerprop->stan;

        if (!stanTestLineUnobstructed(&tile, playerprop->pos.x, playerprop->pos.z, prop->pos.x, prop->pos.z, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, ducking, ducking, 0.0f, 1.0f))
        {
            continue;
        }

        if (tile != prop->stan) {
            continue;
        }

        hitpart = HIT_CHEST;

        if (currentPlayerGetCrouchPos() == CROUCH_HALF) {
            hitpart = HIT_GENERAL;
        }
        else if (currentPlayerGetCrouchPos() == CROUCH_SQUAT)
        {
            hitpart = HIT_GENERALHALF;
        }

        if (g_musicSfxBufferPtr && g_musicSfxBufferPtr);

        bullet_path_from_screen_center(&from, &vector, hand);
        mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &vector);

        if (handles_shot_actors(chr, hitpart, &vector, item_id, 1))
        {
            recall_joy2_hits_edit_detail_edit_flag(item_id, prop, -1);
            hit = 1;
#ifdef GEVR
            if (gevrMeleeBleeds(item_id)) gevrBloodMeleeHit(chr, hitpart, &vector);
#endif
        }
    }

#ifdef GEVR
    /* Online opponents can be absent from the current room's on-screen list
     * for a tick while their network position crosses a portal. A close punch
     * should still be able to hit the player, subject to reach, facing and the
     * same solid-world line test as the normal melee path. */
    if (!hit)
    {
        extern bool netIsActive(void);
        extern int netGetLocalSlot(void);
        extern bool netSlotOccupied(int slot);
        extern int gevrNetOwnsSlot(int slot);
        /* the local player's punch, or the host's bot's (net_core.c netSlotOwned) */
        if (netIsActive() && gevrNetOwnsSlot(get_cur_playernum()))
        {
            for (s32 slot = 0; slot < getPlayerCount(); slot++)
            {
                struct player *target;
                f32 dx, dy, dz, dist2, facing;
                if (slot == get_cur_playernum() || !netSlotOccupied(slot)) continue;
                target = g_playerPointers[slot];
                if (!target || !target->prop || !target->prop->chr || target->bonddead) continue;
                prop = target->prop;
                dx = prop->pos.x - playerprop->pos.x;
                dy = prop->pos.y - playerprop->pos.y;
                dz = prop->pos.z - playerprop->pos.z;
                dist2 = dx * dx + dz * dz;
                if (dist2 > 100.0f * 100.0f || fabsf(dy) > 100.0f) continue;
                /* the way they face is (-sin, cos), as the walk's (bondview2.c): the other way
                 * round, a slap hit whoever stood behind and passed through the one in front (#443) */
                facing = dz * g_CurrentPlayer->vv_costheta - dx * g_CurrentPlayer->vv_sintheta;
                if (facing < 0.25f * sqrtf(dist2)) continue;
                tile = playerprop->stan;
                if (!stanTestLineUnobstructed(&tile, playerprop->pos.x, playerprop->pos.z,
                                              prop->pos.x, prop->pos.z,
                                              CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER,
                                              ducking, ducking, 0.0f, 1.0f)) continue;
                gevrPunchDir(dx, dy, dz, g_CurrentPlayer->vv_sintheta, g_CurrentPlayer->vv_costheta, &vector);
                if (handles_shot_actors(prop->chr, HIT_CHEST, &vector, item_id, 1))
                {
                    recall_joy2_hits_edit_detail_edit_flag(item_id, prop, -1);
                    hit = 1;
                    if (gevrMeleeBleeds(item_id)) gevrBloodMeleeHit(prop->chr, HIT_CHEST, &vector);
                    break;
                }
            }
        }
    }
#endif
    if ((!hit) && (item_id == ITEM_FIST))
    {
#ifdef GEVR
        extern bool netIsActive(void);
        extern int netGetLocalSlot(void);

        if (netIsActive() && get_cur_playernum() != netGetLocalSlot())
        {
            /* another player's swing, heard from where they stand, a few metres (propobj.c) */
            extern void gevrSndPlaceFromProp(ALSoundState *state, PropRecord *source, coord3d *pos, f32 low, f32 high);

            gevrSndPlaceFromProp(sndPlaySfx(g_musicSfxBufferPtr, PUNCHING_AIR_SFX, 0), playerprop, &playerprop->pos, 400.0f, 1200.0f);
            return;
        }
#endif
        sndPlaySfx(g_musicSfxBufferPtr, PUNCHING_AIR_SFX, 0);
    }
}

#ifdef GEVR
/*
 * Issue #55: a blow of the hand (bondview2.c gevrHandChopTick). The fist
 * above, round the hand instead of the view: the same guards, line and tile
 * checks, hit part and ITEM_FIST damage, but the guard's box (view space, as
 * above) must come within touch of the segment from..to - the hand, or the
 * sniper club from the hand to its end - not straddle the view's centre line
 * within reach. dir is the blow's direction in view space; item_id is the
 * damage, ITEM_FIST or the knife's, as the fist's caller passes.
 *
 * A guard is struck only by a hand moving into him at `need` m/s or more: vel
 * (the hand's, view space, m/s) toward the nearest point of his box, or from
 * inside it toward his middle across the floor, or down onto him. Lifting the
 * hand off him after a chop, or pulling it back, is no blow (user: the upswing
 * chopped). The fastest of those speeds goes to *into.
 *
 * Returns 0 with no guard in touch, 1 with one in touch that the hand is not
 * moving into, 2 moving into one: struck if `land`, else only reported (the
 * hand is still recovering from its last blow). The whiff is the caller's.
 *
 * The hand comes in view units, world units times D_800364CC (0.2 on the Dam
 * and Surface), but a guard's box from his model's matrices carries no scale:
 * the segment and touch are divided by it first, as the grip gestures do
 * (gevrHandViewScale). Without it a blow on the Dam reached a fifth as far
 * as in Facility (user, 2026-10-04: harder to melee on the Dam).
 */
static f32 gevrHandViewScale(void);

s32 gevrChopHit(const f32 fromview[3], const f32 toview[3], f32 touchview, const f32 dir[3], s32 item_id,
                const f32 vel[3], f32 need, s32 land, f32 *into)
{
    PropRecord *playerprop = getCurrentPlayerProp();
    f32 ducking = bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer);
    PropRecord **propptr;
    s32 hit = 0;
    f32 s = gevrHandViewScale();
    f32 from[3], to[3];
    f32 touch = touchview / s;
    s32 i;

    for (i = 0; i < 3; i++)
    {
        from[i] = fromview[i] / s;
        to[i] = toview[i] / s;
    }

    *into = 0.0f;

    for (propptr = g_LastOnScreenProp - 1; propptr >= g_OnScreenPropList; propptr--)
    {
        PropRecord *prop = *propptr;
        ChrRecord *chr;
        StandTile *tile;
        coord3d vector;
        f32 max0, min0, max1, min1, max2, min2;
        f32 lo[3], hi[3], t0, t1;
        s32 hitpart;
        s32 k;

        if (prop == NULL || !(prop->zDepth < 500.0f))
        {
            continue;
        }

        if (prop->type != PROP_TYPE_CHR)
        {
            if (prop->type != PROP_TYPE_VIEWER || prop->chr == NULL
                || getPlayerPointerIndex(prop) == get_cur_playernum())
            {
                continue;
            }
        }

        chr = prop->chr;
        modelGetAxisExtents(chr->model, &max0, &min0, 0);
        modelGetAxisExtents(chr->model, &max1, &min1, 1);
        modelGetAxisExtents(chr->model, &max2, &min2, 2);

        /* the segment against the box grown by touch, slab by slab */
        lo[0] = min0 - touch; hi[0] = max0 + touch;
        lo[1] = min1 - touch; hi[1] = max1 + touch;
        lo[2] = min2 - touch; hi[2] = max2 + touch;
        t0 = 0.0f;
        t1 = 1.0f;
        for (k = 0; k < 3 && t0 <= t1; k++)
        {
            f32 d = to[k] - from[k];

            if (d > -1e-6f && d < 1e-6f)
            {
                if (from[k] < lo[k] || from[k] > hi[k])
                {
                    t0 = 2.0f;
                }
            }
            else
            {
                f32 a = (lo[k] - from[k]) / d;
                f32 b = (hi[k] - from[k]) / d;

                if (a > b)
                {
                    f32 swap = a;

                    a = b;
                    b = swap;
                }
                if (a > t0) t0 = a;
                if (b < t1) t1 = b;
            }
        }
        if (t0 > t1)
        {
            continue;
        }

        tile = playerprop->stan;

        if (!stanTestLineUnobstructed(&tile, playerprop->pos.x, playerprop->pos.z, prop->pos.x, prop->pos.z, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, ducking, ducking, 0.0f, 1.0f))
        {
            continue;
        }

        if (tile != prop->stan)
        {
            continue;
        }

        /* moving into him: from where the segment first comes in touch */
        {
            f32 p[3], n[3], len, speed;

            for (k = 0; k < 3; k++)
            {
                p[k] = from[k] + t0 * (to[k] - from[k]);
            }
            n[0] = (p[0] < min0 ? min0 : p[0] > max0 ? max0 : p[0]) - p[0];
            n[1] = (p[1] < min1 ? min1 : p[1] > max1 ? max1 : p[1]) - p[1];
            n[2] = (p[2] < min2 ? min2 : p[2] > max2 ? max2 : p[2]) - p[2];
            len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (len < 1e-3f)
            {
                /* inside the box */
                n[0] = 0.5f * (min0 + max0) - p[0];
                n[1] = 0.0f;
                n[2] = 0.5f * (min2 + max2) - p[2];
                len = sqrtf(n[0] * n[0] + n[2] * n[2]);
            }
            speed = len < 1e-3f ? -vel[2] : (vel[0] * n[0] + vel[1] * n[1] + vel[2] * n[2]) / len;
            if (-vel[1] > speed)
            {
                speed = -vel[1];
            }
            if (speed > *into)
            {
                *into = speed;
            }
            if (speed < need)
            {
                if (hit == 0)
                {
                    hit = 1;
                }
                continue;
            }
        }

        if (!land)
        {
            hit = 2;
            continue;
        }

        hitpart = HIT_CHEST;

        if (currentPlayerGetCrouchPos() == CROUCH_HALF)
        {
            hitpart = HIT_GENERAL;
        }
        else if (currentPlayerGetCrouchPos() == CROUCH_SQUAT)
        {
            hitpart = HIT_GENERALHALF;
        }

        vector.x = dir[0];
        vector.y = dir[1];
        vector.z = dir[2];
        mtx4RotateVecInPlace(currentPlayerGetViewToWorldMtxf(), &vector);

        if (handles_shot_actors(chr, hitpart, &vector, item_id, 1))
        {
            recall_joy2_hits_edit_detail_edit_flag(item_id, prop, -1);
            hit = 2;
            /* the Blood patch: a blade's or a gun butt's blow bleeds, a fist's not */
            if (item_id == ITEM_KNIFE || g_gevrChopBleeds) gevrBloodMeleeHit(chr, hitpart, &vector);
        }
    }

    return hit;
}


/*
 * GEVR PC's grip gestures (CONTROLS.md, vr450..vr453; bondview2.c
 * gevrGripGestureTry): what the hand is touching. Like gevrChopHit above, in
 * view space, among this frame's on-screen props, whose model matrices are
 * this frame's floats here (lv.c runs it beside the chop): the distance from
 * the point to the nearest bounding box of the model, each box taken in its
 * own node's frame (an axis-aligned box in view space would reach far past a
 * door seen at an angle). View units; a large number with no box.
 */
/* the point's distance to a box in the frame of matrix m (p = m[3] + x m[0] + y m[1] + z m[2]) */
static f32 gevrHandBoxDistance(const struct bbox *b, const Mtxf *m, const f32 p[3])
{
    f32 d[3], loc[3], c[3], q[3], det;
    f32 a00 = m->m[0][0], a01 = m->m[1][0], a02 = m->m[2][0];
    f32 a10 = m->m[0][1], a11 = m->m[1][1], a12 = m->m[2][1];
    f32 a20 = m->m[0][2], a21 = m->m[1][2], a22 = m->m[2][2];
    s32 k;

    for (k = 0; k < 3; k++)
    {
        d[k] = p[k] - m->m[3][k];
    }
    det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
    if (!(det > 1e-12f || det < -1e-12f))
    {
        return 1e30f;
    }
    loc[0] = (d[0] * (a11 * a22 - a12 * a21) - a01 * (d[1] * a22 - a12 * d[2]) + a02 * (d[1] * a21 - a11 * d[2])) / det;
    loc[1] = (a00 * (d[1] * a22 - a12 * d[2]) - d[0] * (a10 * a22 - a12 * a20) + a02 * (a10 * d[2] - d[1] * a20)) / det;
    loc[2] = (a00 * (a11 * d[2] - d[1] * a21) - a01 * (a10 * d[2] - d[1] * a20) + d[0] * (a10 * a21 - a11 * a20)) / det;

    /* the box's nearest point, back in view space */
    c[0] = loc[0] < b->xmin ? b->xmin : loc[0] > b->xmax ? b->xmax : loc[0];
    c[1] = loc[1] < b->ymin ? b->ymin : loc[1] > b->ymax ? b->ymax : loc[1];
    c[2] = loc[2] < b->zmin ? b->zmin : loc[2] > b->zmax ? b->zmax : loc[2];
    for (k = 0; k < 3; k++)
    {
        q[k] = m->m[3][k] + c[0] * m->m[0][k] + c[1] * m->m[1][k] + c[2] * m->m[2][k] - p[k];
    }
    return sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
}

static f32 gevrHandModelDistance(Model *model, const f32 p[3])
{
    ModelNode *node;
    f32 best = 1e30f;

    if (model == NULL || model->obj == NULL)
    {
        return best;
    }

    node = model->obj->RootNode;

    while (node)
    {
        if ((node->Opcode & 0xFF) == MODELNODE_OPCODE_BBOX)
        {
            Mtxf *m = modelFindNodeMtx(model, node, 0);

            if (m != NULL)
            {
                f32 dist = gevrHandBoxDistance(&node->Data->BoundingBox.Bounds, m, p);

                if (dist < best)
                {
                    best = dist;
                }
            }
        }

        if (node->Child)
        {
            node = node->Child;
        }
        else
        {
            while (node)
            {
                if (node->Next)
                {
                    node = node->Next;
                    break;
                }
                node = node->Parent;
            }
        }
    }

    return best;
}

/*
 * The hand is in view units, world units times D_800364CC in stereo (0.2 on
 * the Dam), but the props' camera-space matrices carry no scale (see
 * gevrViewToWorldPos): the hand point is divided by it before the props are
 * measured, and their distances multiplied back, so callers keep the hand's
 * units. Without it a touched console measured 1.2 m away on the Dam (user).
 * gevrChopHit measures the guards the same way.
 */
static f32 gevrHandViewScale(void)
{
    extern s32 g_gevrStereo;
    extern f32 D_800364CC;

    return g_gevrStereo && D_800364CC > 1e-6f ? D_800364CC : 1.0f;
}

/* a door's own box (projectileLineTestModel's door test) on its root matrix, when its model has none */
static f32 gevrHandDoorDistance(DoorRecord *door, const f32 p[3])
{
    f32 dist = gevrHandModelDistance(door->model, p);

    if (dist > 1e29f && door->model != NULL && door->model->render_pos != NULL)
    {
        dist = gevrHandBoxDistance(&door->bbox.Bounds, (Mtxf *) door->model->render_pos, p);
    }
    return dist;
}

static s32 gevrIsMineItem(s32 item)
{
    return item == ITEM_REMOTEMINE || item == ITEM_PROXIMITYMINE || item == ITEM_TIMEDMINE;
}

/*
 * The nearest on-screen prop of a kind within reach of p (view space):
 * GEVR_HAND_USE a door, switch or console B would use (doorTestForInteract's
 * and objTestForInteract's rules, less their reach and facing), GEVR_HAND_PICKUP
 * something to collect off the floor, GEVR_HAND_MINE one of the player's own
 * remote mines, or a proximity mine still arming (GEVR PC vr450.2: not live
 * grenades or armed traps).
 */
f32 g_gevrHandFindDist;   /* the last find's distance, view units (bondview2.c logs it) */
extern s32 gevrPullSightClear(f32 x, f32 y, f32 z, StandTile **end);   /* gevr_forcepull.c */

PropRecord *gevrHandFindProp(const f32 p[3], f32 reach, s32 kind)
{
    PropRecord **ptr;
    PropRecord *best = NULL;
    f32 bestdist = kind == GEVR_HAND_PICKUP ? 1.4f * reach : reach;   /* a pickup may be under the hand (below) */
    coord3d up = { 0.0f, 1.0f, 0.0f };
    f32 len;
    f32 s = gevrHandViewScale();
    f32 q[3];

    q[0] = p[0] / s;   /* the props' units */
    q[1] = p[1] / s;
    q[2] = p[2] / s;

    /* the room's up in view space, for a pickup the hand is held over */
    mtx4RotateVecInPlace(camGetWorldToScreenMtxf(), &up);
    len = sqrtf(up.x * up.x + up.y * up.y + up.z * up.z);
    if (len > 1e-6f)
    {
        up.x /= len;
        up.y /= len;
        up.z /= len;
    }

    for (ptr = g_LastOnScreenProp - 1; ptr >= g_OnScreenPropList; ptr--)
    {
        PropRecord *prop = *ptr;
        ObjectRecord *obj;
        f32 dist;

        if (prop == NULL || !(prop->flags & PROPFLAG_ONSCREEN))
        {
            continue;
        }

        if (kind == GEVR_HAND_USE)
        {
            if (prop->type == PROP_TYPE_DOOR)
            {
                DoorRecord *door = prop->door;

                if ((door->flags & PROPFLAG_CANNOT_ACTIVATE) || !(door->maxFrac > 0))
                {
                    continue;
                }
            }
            else if (prop->type == PROP_TYPE_OBJ || prop->type == PROP_TYPE_WEAPON)
            {
                obj = prop->obj;
                if (!((obj->type == PROP_TYPE_PLAYER) || (obj->flags & PROPFLAG_00080000)
                      || (obj->runtime_bitflags & (RUNTIMEBITFLAG_00000001 | RUNTIMEBITFLAG_00000002 | RUNTIMEBITFLAG_TAGGED)))
                    || !objIsHealthy(obj) || (obj->flags & PROPFLAG_CANNOT_ACTIVATE))
                {
                    continue;
                }
            }
            else
            {
                continue;
            }
        }
        else if (prop->type == PROP_TYPE_WEAPON || prop->type == PROP_TYPE_OBJ)
        {
            obj = prop->obj;
            if (!objIsCollectable((PropDefHeaderRecord *) obj) || (obj->flags & PROPFLAG_UNCOLLECTABLE))
            {
                continue;
            }
            if (kind == GEVR_HAND_MINE)
            {
                WeaponObjRecord *wep = (WeaponObjRecord *) obj;

                if (prop->type != PROP_TYPE_WEAPON || obj->type != PROPDEF_COLLECTABLE
                    || RUNTIME_OWNER(obj->runtime_bitflags) != get_cur_playernum()
                    || !((wep->weaponnum == ITEM_REMOTEMINE && wep->timer >= 1)
                         || (wep->weaponnum == ITEM_PROXIMITYMINE && wep->timer > 1)))
                {
                    continue;
                }
            }
            else if (prop->parent != NULL || obj->type == PROPDEF_HAT)
            {
                continue;   /* a guard's own gun or hat, or a thing fixed to another */
            }
            else if (prop->type == PROP_TYPE_WEAPON && gevrIsMineItem(((WeaponObjRecord *) obj)->weaponnum)
                     && ((WeaponObjRecord *) obj)->timer >= 0)
            {
                continue;   /* a thrown mine is the re-grab's, not a pickup */
            }
        }
        else
        {
            continue;
        }

        dist = s * (prop->type == PROP_TYPE_DOOR ? gevrHandDoorDistance(prop->door, q) : gevrHandModelDistance(prop->obj->model, q));
        if (kind == GEVR_HAND_PICKUP && dist >= bestdist && prop->obj->model->render_pos != NULL)
        {
            /*
             * Seated (user), the hand can't get down to Bond's floor: a hand
             * held over the gun counts, within 1.4 reaches across, however far
             * above it. Measured to the model's origin.
             */
            Mtxf *m0 = (Mtxf *) prop->obj->model->render_pos;
            f32 d[3], vert, horiz;
            s32 k;

            for (k = 0; k < 3; k++)
            {
                d[k] = m0->m[3][k] - q[k];
            }
            vert = d[0] * up.x + d[1] * up.y + d[2] * up.z;
            for (k = 0; k < 3; k++)
            {
                d[k] -= vert * up.f[k];
            }
            horiz = s * sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (vert < 0.0f && horiz < bestdist)
            {
                dist = horiz;
            }
        }
        if (dist < bestdist && kind == GEVR_HAND_PICKUP && !gevrPullSightClear(prop->pos.x, prop->pos.y, prop->pos.z, NULL))
        {
            continue;   /* the hand through a window or a wall: the player can't see it (gevr_forcepull.c) */
        }
        if (dist < bestdist)
        {
            bestdist = dist;
            best = prop;
        }
    }

    g_gevrHandFindDist = bestdist;
    return best;
}

/*
 * Tuning (bondview2.c logs it when a grip takes nothing): the nearest
 * on-screen object, door or weapon to p, whatever its flags, so a switch the
 * grip skipped says why.
 */
s32 g_gevrHandNearestScanned;   /* the last gevrHandNearestAny's props looked at, and those with a box */
s32 g_gevrHandNearestBoxed;

PropRecord *gevrHandNearestAny(const f32 p[3], f32 *distOut)
{
    PropRecord **ptr;
    PropRecord *best = NULL;
    f32 bestdist = 1e30f;
    f32 s = gevrHandViewScale();
    f32 q[3];

    q[0] = p[0] / s;
    q[1] = p[1] / s;
    q[2] = p[2] / s;
    g_gevrHandNearestScanned = 0;
    g_gevrHandNearestBoxed = 0;

    for (ptr = g_LastOnScreenProp - 1; ptr >= g_OnScreenPropList; ptr--)
    {
        PropRecord *prop = *ptr;
        f32 dist;

        if (prop == NULL || !(prop->flags & PROPFLAG_ONSCREEN)
            || (prop->type != PROP_TYPE_OBJ && prop->type != PROP_TYPE_WEAPON && prop->type != PROP_TYPE_DOOR))
        {
            continue;
        }
        dist = s * (prop->type == PROP_TYPE_DOOR ? gevrHandDoorDistance(prop->door, q) : gevrHandModelDistance(prop->obj->model, q));
        g_gevrHandNearestScanned++;
        if (dist < 1e29f * s)
        {
            g_gevrHandNearestBoxed++;
        }
        if (dist < bestdist)
        {
            bestdist = dist;
            best = prop;
        }
    }
    *distOut = bestdist;
    return best;
}

/* the hand's distance to one prop's model, view units (a large number with no box) */
f32 gevrHandPropDistance(PropRecord *prop, const f32 p[3])
{
    if (prop == NULL || (prop->type != PROP_TYPE_DOOR && prop->type != PROP_TYPE_OBJ && prop->type != PROP_TYPE_WEAPON))
    {
        return 1e30f;
    }
    /* A model's render matrices (doors' too) hold only for a tick it was seen
     * in, as the game's own readers check (objTick sets them and the flag
     * together): off screen they are an old frame's buffer, by then other data. Read as the Dam boat's hull they
     * put it in Bond's hand from across the level, boarding him (user,
     * 2026-10-14: shooting guards, warped into the boat on the dock). */
    if (!(prop->flags & PROPFLAG_ONSCREEN))
    {
        return 1e30f;
    }
    {
        f32 s = gevrHandViewScale();
        f32 q[3];

        q[0] = p[0] / s;
        q[1] = p[1] / s;
        q[2] = p[2] / s;
        return s * (prop->type == PROP_TYPE_DOOR ? gevrHandDoorDistance(prop->door, q) : gevrHandModelDistance(prop->obj->model, q));
    }
}

static void gevrInteractObjectOnline(PropRecord *prop);   /* below */

/* B's own use of one prop (bond_interact_object): the door or the object's rules. */
s32 gevrHandInteract(PropRecord *prop)
{
    TICKOP tickop = TICKOP_NONE;

    if (prop == NULL || gevrSpectating() || gevrCoopLocalDowned())
    {
        return FALSE;
    }
    switch (prop->type)
    {
        case PROP_TYPE_OBJ:
        case PROP_TYPE_WEAPON:
            tickop = propobjInteract(prop);
#ifdef GEVR
            gevrInteractObjectOnline(prop);   /* online: the host's scripts, a switch's door */
#endif
            break;
        case PROP_TYPE_DOOR:
            tickop = propdoorInteract(prop);
            break;
        default:
            return FALSE;
    }
    propExecuteTickOperation(prop, tickop);
    return TRUE;
}

/*
 * Collect one prop as walking over it does (propsTickPlayer): objTickPlayer's
 * rules (full ammo, the safe, the dual pairs, armour) and the online pickup
 * message, without its reach, its line of sight or its look-down cutoff:
 * propobj.c lets g_gevrHandGrabProp through those, and with mine set also
 * through the thrown-mine rule. Returns whether it was collected.
 */
s32 gevrHandPickup(PropRecord *prop, s32 mine)
{
    extern PropRecord *g_gevrHandGrabProp;
    extern s32 g_gevrHandGrabMine;
    extern void netSendObjectPickup(ObjectRecord *obj, s32 tickop);
    extern void netSendSpecialTaken(s32 item);
    TICKOP op;

    if (prop == NULL || isBondInTank() || g_PlayerInvincible || gevrSpectating() || gevrCoopLocalDowned())
    {
        return FALSE;
    }
    g_gevrHandGrabProp = prop;
    g_gevrHandGrabMine = mine;
    op = prop->type == PROP_TYPE_WEAPON ? weaponTickPlayer(prop) : objTickPlayer(prop);
    g_gevrHandGrabProp = NULL;
    g_gevrHandGrabMine = FALSE;
    if (op == TICKOP_NONE)
    {
        return FALSE;
    }
    /* as propsTickPlayer: the other headsets take it away too */
    netSendObjectPickup(prop->obj, op);
    if (prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL)
    {
        netSendSpecialTaken(prop->weapon->weaponnum);
    }
    propExecuteTickOperation(prop, op);
    return TRUE;
}

#endif


void chraiDefaultWeaponFireHandler(s32);

/**
 * Address 0x7F03C0F0.
*/
void chraiCheckUseHeldItem(s32 hand)
{
    s32 item_id;
    s32 i;

    if (get_hands_firing_status(hand) != 0)
    {
#ifdef GEVR
        extern void netBeginLocalShot(void);
        extern void netEndLocalShot(void);
        netBeginLocalShot();
#endif
        item_id = getCurrentPlayerWeaponId(hand);

        if (item_id == ITEM_TRIGGER)
        {
            trigger_remote_mine_detonation();
        }
        else if (item_id == ITEM_GRENADELAUNCH
            || item_id == ITEM_ROCKETLAUNCH
            || item_id == ITEM_GRENADE
            || item_id == ITEM_THROWKNIFE
            || item_id == ITEM_REMOTEMINE
            || item_id == ITEM_PROXIMITYMINE
            || item_id == ITEM_TIMEDMINE
            || item_id == ITEM_FLAREPISTOL
            || item_id == ITEM_PITONGUN
            || item_id == ITEM_BOMBCASE
            || item_id == ITEM_BUG
            || item_id == ITEM_MICROCAMERA
            || item_id == ITEM_GOLDENEYEKEY
            || item_id == ITEM_TOKEN
            || item_id == ITEM_PLASTIQUE
        )
        {
            // nothing to do
        }
        else if (item_id == ITEM_TANKSHELLS)
        {
            gunFireTankShell(hand);
        }
        else if (item_id == ITEM_FIST || item_id == ITEM_KNIFE)
        {
            chraiFistAttackHandler(hand, item_id);
        }
#ifdef GEVR
        else if (GEVR_ITEM_AS(item_id) == ITEM_TASER && g_gevrStereo)
        {
            /*
             * The headset's taser reaches as far as the arm (user: GoldenEye's
             * shot as far as a gun): the guard its tip touches, else GoldenEye's
             * own melee reach - the fist's handler, with the taser's damage.
             */
            extern s32 gevrTaserTouch(s32 hand);   /* bondview2.c */

            inc_curplayer_hitcount_with_weapon(item_id, SHOT_REGISTER_TOTAL);
            if (!gevrTaserTouch(hand))
            {
                chraiFistAttackHandler(hand, item_id);
            }
        }
#endif
        else if (item_id == ITEM_SHOTGUN || item_id == ITEM_AUTOSHOT)
        {
            inc_curplayer_hitcount_with_weapon(item_id, SHOT_REGISTER_TOTAL);

#ifdef GEVR
            gevrRagdollVolley(1);
#endif
            for (i=0; i<NUMBER_SHOTGUN_BULLETS; i++)
            {
                chraiDefaultWeaponFireHandler(hand);
            }
#ifdef GEVR
            gevrRagdollVolley(0);
#endif
        }
        else if (item_id == ITEM_CAMERA)
        {
            objectiveTakePictureHandler();
        }
        else if (item_id == ITEM_WATCHMAGNETATTRACT)
        {
            g_CurrentPlayer->magnetattracttime = 0;
        }
        else
        {
            inc_curplayer_hitcount_with_weapon(item_id, SHOT_REGISTER_TOTAL);
            chraiDefaultWeaponFireHandler(hand);
        }
#ifdef GEVR
        netEndLocalShot();
#endif
    }
}


/**
 * Address 0x7F03C294.
*/
void chraiCheckUseHeldItems(void)
{
#ifdef GEVR
    extern s32 g_gevrShotHand;   /* gunfire.c gunSetTracerTarget: each gun's own tracer */

    g_gevrShotHand = GUNRIGHT;
    chraiCheckUseHeldItem(GUNRIGHT);
    g_gevrShotHand = GUNLEFT;
    chraiCheckUseHeldItem(GUNLEFT);
    g_gevrShotHand = -1;
#else
    chraiCheckUseHeldItem(GUNRIGHT);
    chraiCheckUseHeldItem(GUNLEFT);
#endif
}


void propExecuteTickOperation(PropRecord *prop, TICKOP op)
{
    ObjectRecord *propobj;

    if (op == TICKOP_FREE)
    {
        if ((prop->type == PROP_TYPE_WEAPON) || (prop->type == PROP_TYPE_OBJ))
        {
            propobj = prop->obj;
            if (prop->obj->state & PROPSTATE_RESPAWN) //matches only if called directly (not propobj)
            {
                #ifndef VERSION_EU
                prop->timetoregen = 0x4B0;
                #else
                prop->timetoregen = 0x3E8;
                #endif
                propobj->runtime_bitflags |= RUNTIMEBITFLAG_00000800;
                propobj->runtime_bitflags &= ~RUNTIMEBITFLAG_REMOVE;
                propobj->state &= ~0x80;
                propobj->maxdamage = 0.0f;
#ifdef GEVR
                if (propobj->type == PROPDEF_AMMO) gevrAmmoResetPickup(propobj);
#endif
                chrpropDeregisterRooms(prop);
                chrpropDisable(prop);
                return;
            }
        }
        chrpropDeregisterRooms(prop);
        chrpropDelist(prop);
        chrpropDisable(prop);
        chrpropFree(prop);
    }
    else if (op == TICKOP_DISABLE)
    {
        chrpropDeregisterRooms(prop);
        chrpropDelist(prop);
        chrpropDisable(prop);
    }
    else if (op == TICKOP_GIVETOPLAYER)
    {
        chrpropDeregisterRooms(prop);
        chrpropDelist(prop);
        chrpropDisable(prop);
        objDetach(prop);
        objFreeEmbedmentOrProjectile(prop);
        chrpropReparent(prop, getCurrentPlayerProp());
    }
}


PropRecord *propFindForInteract(void)
{
    PropRecord **ptr;
    s32 i;
    bool checkmore = TRUE;

    g_InteractProp = NULL;

    // Iterate onscreen list near to far
    for (ptr = g_LastOnScreenProp - 1; ptr >= g_OnScreenPropList; ptr--)
    {
        PropRecord *prop = *ptr;

        if (prop)
        {
            if (prop->type == PROP_TYPE_CHR)
            {
                // empty
            }
            else if (prop->type == PROP_TYPE_OBJ || prop->type == PROP_TYPE_WEAPON)
            {
                checkmore = objTestForInteract(prop);
            }
            else if (prop->type == PROP_TYPE_DOOR)
            {
                checkmore = doorTestForInteract(prop);
            }
            else if (prop->type == PROP_TYPE_EXPLOSION)
            {
                // empty
            }
            else if (prop->type == PROP_TYPE_SMOKE)
            {
                // empty
            }

            if (!checkmore)
            {
                break;
            }
        }
    }

    return g_InteractProp;
}


#ifdef GEVR
/*
 * This headset's player pressed an object (B, or the hand): the online rest
 * of it. A tagged one goes to the co-op host, whose scripts ask whether it
 * was activated (net_coop.c, #357). A switch's door (Dam, Facility, Aztec:
 * propobjInteract -> sub_GAME_7F03E6A0) moves on the others too, as a door
 * the player uses does (propdoorInteract). Only from the player's own press:
 * a received door runs the switch link on each headset (gevrNetDoorApply),
 * and a co-op host's doors already go out from doorActivate.
 */
static void gevrInteractObjectOnline(PropRecord *prop)
{
    extern void gevrCoopReportActivate(ObjectRecord *obj);
    extern bool netIsActive(void);
    extern bool netIsHost(void);
    extern int netCoopActive(void);
    extern void netSendDoorState(ObjectRecord *door, s32 state);
    extern int gevrNetSlotIsLocalHuman(int slot);
    struct LinkRecord *link;

    gevrCoopReportActivate(prop->obj);
    if (!netIsActive() || (netCoopActive() && netIsHost()) || !gevrNetSlotIsLocalHuman(get_cur_playernum()) || prop->type != PROP_TYPE_OBJ ||
        !(prop->obj->runtime_bitflags & RUNTIMEBITFLAG_00000001))
    {
        return;
    }
    for (link = g_LevelLoadPropSwitch; link != NULL; link = link->next)
    {
        if (link->first == prop && link->second != NULL && link->second->door != NULL)
        {
            netSendDoorState(link->second->obj, link->second->door->openstate);
        }
    }
}

/*
 * A gadget used on an object (gunfire.c: door decoder, bomb defuser, data
 * thief, explosive floppy, DAT tape). The use starts in the move tick, but
 * the on-screen props there are the last barrel pass's (lv.c), traced along
 * the gun, not what the player looks at, so the floppy found nothing in front
 * of Aztec's drive (#357). The search waits for the frame's own view, where
 * the B press makes it (lv.c, after chraiUpdateOnscreenPropCount).
 */
static s32 s_gevrGadgetUseAt[4];   /* g_GlobalTimer + 1 of a use waiting, 0 none */

void gevrGadgetUseQueue(void)
{
    s32 p = get_cur_playernum();

    if (p >= 0 && p < 4)
    {
        s_gevrGadgetUseAt[p] = g_GlobalTimer + 1;
    }
}

void gevrGadgetUseFlush(void)
{
    extern void gevrCoopReportGadgetUse(ObjectRecord *obj);
    s32 p = get_cur_playernum();
    s32 at;
    PropRecord *prop;

    if (p < 0 || p >= 4 || s_gevrGadgetUseAt[p] == 0)
    {
        return;
    }
    at = s_gevrGadgetUseAt[p] - 1;
    s_gevrGadgetUseAt[p] = 0;
    if (g_GlobalTimer < at || g_GlobalTimer - at > 10)
    {
        return;   /* a use from before a pause or a stage change (the clock starts again) */
    }
    prop = propFindForInteract();
    if (prop != NULL && prop->obj != NULL)
    {
        prop->obj->state |= PROPSTATE_ACTIVATED;
        gevrCoopReportGadgetUse(prop->obj);   /* co-op: the host's script is what opens the door */
    }
}
#endif

bool bond_interact_object(void)
{
#ifdef GEVR
    if (gevrSpectating() || gevrCoopLocalDowned()) return FALSE;
#endif
    PropRecord *prop;
    TICKOP tickop;

    prop = propFindForInteract();
    tickop = TICKOP_NONE;

    if (prop)
    {
        switch (prop->type)
        {
            case PROP_TYPE_OBJ:
            case PROP_TYPE_WEAPON:
                tickop = propobjInteract(prop);
#ifdef GEVR
                gevrInteractObjectOnline(prop);   /* online: the host's scripts, a switch's door */
#endif
                break;
            case PROP_TYPE_DOOR:
                tickop = propdoorInteract(prop);
                break;
            case PROP_TYPE_CHR:
            case PROP_TYPE_PLAYER:
            case PROP_TYPE_EXPLOSION:
            case PROP_TYPE_SMOKE:
                break;
        }

        propExecuteTickOperation(prop, tickop);

        return FALSE;
    }

    return TRUE;
}


/**
* Returns true when the given prop isn't within 400 units of any player prop.
*/
s32 chrpropIsFarFromPlayers(PropRecord* prop)
{
    PropRecord* player_prop;
    coord3d pos_diff;
    s32 uninitialized; // needed for match
    s32 rc;
    s32 i;
    s32 player_count;

    player_count = getPlayerCount();
    rc = 1;

    for (i = 0; i < player_count; i++)
    {
        player_prop = g_playerPointers[i]->prop;
        pos_diff.x = player_prop->pos.x - prop->pos.x;
        pos_diff.y = player_prop->pos.y - prop->pos.y;
        pos_diff.z = player_prop->pos.z - prop->pos.z;
        if (sqrtf((pos_diff.x * pos_diff.x) + (pos_diff.y * pos_diff.y) + (pos_diff.z * pos_diff.z)) < 400.0f)
        {
            rc = 0;
            break;
        }
    }

    return rc;
}


/**
 * Per-frame tick for chrprop-managed props.
 *
 * 1) Advance all AI act states.
 * 2) Update NPC bullet tracers.
 * 3) Handle MP pickup respawns.
 * 4) Update autogun bullet tracers.
 * 5) Tick explosions and smoke.
 * 6) Update MP character bullet tracers.
 * 7) Handle prop delisting or activation.
 */
void chrpropTick(void)
{
    PropRecord *prop;
    ObjectRecord *obj;
    PropRecord *prev;
    PropRecord *next;
    ChrRecord *chr;
    bool skip_regen_sfx;
    TICKOP tickop;
    bool is_under_60;
    struct ObjectRecord *autogun;
    s32 cmdindex;
    s32 pad;
    ObjectRecord *setupobj;

#ifdef GEVR
    { extern void gevrAllyTick(void); gevrAllyTick(); }
#endif
    // Advance AI states e.g. attacking, walking, dying, etc...
#ifdef GEVR
    /* co-op (#94): a client's background AI is the host's to run */
    if (!gevrCoopPuppets())
#endif
    chrlvAllChrTick();

    prop = chrpropGetActiveTail();

    while (prop != NULL)
    {
        prev = prop->prev;
        tickop = TICKOP_NONE;

        if (prop->type == PROP_TYPE_CHR)
        {
            chr = prop->chr;

            // Update NPC bullet tracers.
            gunAdvanceBeamTimer(&chr->beams[0]);
            gunAdvanceBeamTimer(&chr->beams[1]);
        }
        else if (((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_WEAPON)) || (prop->type == PROP_TYPE_DOOR))
        {
            obj = prop->obj;
            skip_regen_sfx = FALSE;

            if (prop->timetoregen > 0)
            {
                is_under_60 = TRUE;

                if (prop->timetoregen >= CHROBJ_TIMETOREGEN)
                {
                    is_under_60 = FALSE;
                }

                prop->timetoregen -= g_ClockTimer;

                if (prop->timetoregen < CHROBJ_TIMETOREGEN)
                {
                    if (!is_under_60)
                    {
                        if (!chrpropIsFarFromPlayers(prop))
                        {
                            prop->timetoregen += CHROBJ_TIMETOREGEN;
                        }
                    }
                }

                if (prop->timetoregen <= 0)
                {
                    prop->timetoregen = 0;
                    if (obj->state & PROPSTATE_10)
                    {
                        obj->runtime_bitflags |= RUNTIMEBITFLAG_00001000;
                    }
                    else
                    {
                        obj->runtime_bitflags &= ~RUNTIMEBITFLAG_00001000;
                    }
                }
                else if ((prop->timetoregen < CHROBJ_TIMETOREGEN) && (!is_under_60))
                {
#ifdef GEVR
                    if (obj->type == PROPDEF_AMMO) gevrAmmoResetPickup(obj);
#endif
                    if ((obj->maxdamage == 0.0f) && (!(obj->state & PROPSTATE_DESTROYED)))
                    {
                        if (obj->flags & PROPFLAG_INSIDEANOTHEROBJ)
                        {
                            chrpropDeregisterRooms(prop);
                            chrpropDelist(prop);

                            obj->runtime_bitflags &= ~RUNTIMEBITFLAG_00000800;
                            cmdindex = setupGetCommandIndexByProp(prop);
                            pad = obj->pad;
                            setupobj = setupCommandGetObject(lvlGetCurrentStageToLoad(), cmdindex + pad);

                            if ((setupobj != NULL) && (setupobj->prop != NULL))
                            {
                                modelSetScale(obj->model, obj->model->scale);
                                chrpropReparent(obj->prop, setupobj->prop);
                                skip_regen_sfx = TRUE;
                            }
#ifdef DEBUG
                            else
                            {
                                osSyncPrintf("inobj link not found for object number %d\n", cmdindex + 1);
                            }
#endif
                        }
                        else
                        {
                            chrpropEnable(prop);
                            sub_GAME_7F03E134(prop);
                            obj->runtime_bitflags &= ~RUNTIMEBITFLAG_00000800;
                        }
                    }
                    else
                    {
                        if (obj->state & PROPSTATE_EXT_COLISION_BLOCK)
                        {
                            obj->flags |= PROPFLAG_00000100;
                        }
                        else
                        {
                            obj->flags &= ~PROPFLAG_00000100;
                        }

                        obj->maxdamage = 0.0f;
                        obj->state &= ~PROPSTATE_DESTROYED;
                        sub_GAME_7F050DE8(obj->model);
                    }

                    if (obj->type == PROPDEF_ARMOUR)
                    {
                        ((BodyArmourRecord *) obj)->amount = ((BodyArmourRecord *) obj)->initialamount;
                    }

                    if (!skip_regen_sfx)
                    {
                        chrobjSndCreatePostEventDefault(sndPlaySfx(g_musicSfxBufferPtr, OBJ_REGEN_SFX, NULL), &prop->pos);
                    }

                }
            }

            // Update autogun bullet tracers.
            if (obj->type == PROPDEF_AUTOGUN)
            {
                autogun = prop->obj;
                gunAdvanceBeamTimer((BeamRecord *) ((AutogunRecord *) autogun)->beam);
            }
        }
        else if (prop->type == PROP_TYPE_EXPLOSION)
        {
            tickop = explosionTick(prop);
        }
        else if (prop->type == PROP_TYPE_SMOKE)
        {
            tickop = explosionSmokeTick(prop);
        }
        else
        {
            if (prop->type == PROP_TYPE_VIEWER)
            {
                s32 playernum;
                playernum = getPlayerPointerIndex(prop);
                gunAdvanceBeamTimer(&g_playerPointers[playernum]->hands[0].weapon_beam);
                playernum = getPlayerPointerIndex(prop);
                gunAdvanceBeamTimer(&g_playerPointers[playernum]->hands[1].weapon_beam);

                // Update MP character bullet tracers.
                if (prop->chr != NULL)
                {
                    if (getPlayerCount() >= 2)
                    {
                        chr = prop->chr;
                        gunAdvanceBeamTimer(&chr->beams[0]);
                        gunAdvanceBeamTimer(&chr->beams[1]);
                    }
                }
            }
        }

        // The tick restructured the prop list which made prop->prev stale. Resume from the prev captured before the tick.
        if (tickop == TICKOP_CHANGEDLIST)
        {
          next = prev;
        }
        else
        {
            next = prop->prev;
            if (tickop == TICKOP_RETICK)
            {
                chrpropDelist(prop);
                chrpropActivateThisFrame(prop);

                if (next == NULL)
                {
                    next = prop;
                }
            }
            else
            {
                propExecuteTickOperation(prop, tickop);
            }
        }

        prop = next;
    }
}


/*
* Address: 0x7F03CA30
* PD: propsTick (src/game/proptick.c)
*/
void propsTick(void)
{
    TICKOP tickop;
    PropRecord *prop;
    PropRecord *prev;
    PropRecord *propprev;

    prop = chrpropGetActiveTail();

    while (prop != NULL)
    {
        tickop = TICKOP_NONE;
        prev = prop->prev;

        if (prop->type == PROP_TYPE_CHR)
        {
            tickop = chrTick(prop);
        }
        else if ((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_WEAPON) || (prop->type == PROP_TYPE_DOOR))
        {
            tickop = objTick(prop);
        }
        else if (prop->type == PROP_TYPE_EXPLOSION)
        {
            tickop = explosionChrpropExplosionTick(prop);
        }
        else if (prop->type == PROP_TYPE_SMOKE)
        {
            tickop = explosionChrpropSmokeTick(prop);
        }
        else if (prop->type == PROP_TYPE_VIEWER)
        {
            tickop = playerTick(prop);
        }

		if (tickop == TICKOP_CHANGEDLIST)
        {
			propprev = prev;
		}
        else
        {
			propprev = prop->prev;

			if (tickop == TICKOP_RETICK)
            {
				chrpropDelist(prop);
				chrpropActivateThisFrame(prop);

				if (propprev == NULL)
                {
					propprev = prop;
				}
			}
            else
            {
				propExecuteTickOperation(prop, tickop);
			}
		}

		prop = propprev;
    }

    if (get_player_position_in_shuffled(get_cur_playernum()) == 0)
    {
        handle_alarm_gas_timer_calldamage();
        loop_set_sound_effect_all_slots();
        propsDefragRoomProps();
    }
}


/**
 * Copies stan roomids from prop to array. The list is terminated
 * with an entry of -1.
 *
 * @param self: prop
 * @param roomids: out parameter. Must contain enough space to store room ids.
 *
 * Address 0x7F03CB8C.
*/
void chraiGetPropRoomIds(PropRecord *self, s32 *roomids)
{
    StandTile *stan;
    s32 i;

    stan = self->stan;

    if (stan == NULL)
    {
        roomids[0] = -1;
    }
    else if ((self->type == PROP_TYPE_VIEWER) && (self->obj == NULL))
    {
        roomids[0] = stan->room;
        roomids[1] = -1;
    }
    else
    {
        /* rooms is PROPRECORD_STAN_ROOM_LEN long and roomids is the same
         * size, so never scan or write past it even if a terminator is
         * missing. */
        for (i=0; i < PROPRECORD_STAN_ROOM_LEN - 1 && self->rooms[i] != 0xff; i++)
        {
            roomids[i] = self->rooms[i];
        }

        roomids[i] = -1;
    }
}


/**
 * @param arg0:
 * @param arg1: out parameter. Bounding coords (x,z) by (x,z).
 * @param arg2: out parameter.
 * @param arg3: out parameter. Maybe ymin. (ground)
 * @param arg4: out parameter. Maybe ymax. (ground + chr/object height)
 *
 * Address 0x7F03CC20.
*/
void chraiGetCollisionBounds(PropRecord *prop, struct rect4f **polygon, s32 *edges, f32 *top, f32 *bottom)
{
    *polygon = NULL;
    *edges = 0;

    if (prop->type == PROP_TYPE_CHR)
    {
        chrUpdateCollisionBounds(prop, polygon, edges, top, bottom);
    }
    else if (prop->type == PROP_TYPE_VIEWER)
    {
        bondviewGetPropHeightRelatedValues(prop, polygon, edges, top, bottom);
    }
    else if (prop->type == PROP_TYPE_WEAPON)
    {
        // nothing to do
    }
    else if ((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_DOOR))
    {
        sub_GAME_7F04F244(prop, polygon, edges, top, bottom);
    }
    else if (prop->type == PROP_TYPE_PLAYER)
    {
        // nothing to do
    }
    else if (prop->type == PROP_TYPE_NUL)
    {
        // nothing to do
    }

    return;
}





/**
 * Same as @see chraiGetCollisionBounds, but throws away arg3 and arg4.
 *
 * @param arg0:
 * @param arg1: out parameter. Bounding coords (x,z) by (x,z).
 * @param arg2: out parameter.
 *
 * Address 0x7F03CCB0.
*/
void chraiGetCollisionBoundsWithoutY(PropRecord *prop, struct rect4f **polygon, s32 *edges)
{
    f32 sp24;
    f32 sp20;

    chraiGetCollisionBounds(prop, polygon, edges, &sp24, &sp20);
}





/**
 * @param point: 3d point to test if inside polygon. Only uses (x,z).
 * @param polygon: Convex polygon. Iterates edges and checks that
 * point is oriented correctly inside all of them.
 * @param edges: Number of edges to iterate in polygon.
 * Address 0x7F03CCD8.
*/
s32 chrpropTestPointInPolygon(coord3d *point, struct rect4f *polygon, s32 edges)
{
    /**
     * Stack overflow:
     *
     * In any case, for any convex polygon (including rectangle) the test is
     * very simple: check each edge of the polygon, assuming each edge is
     * oriented in counterclockwise direction, and test whether the point lies
     * to the left of the edge (in the left-hand half-plane). If all edges pass
     * the test - the point is inside. If at least one fails - the point is outside.
     *
     * In order to test whether the point (xp, yp) lies on the left-hand
     * side of the edge (x1, y1) - (x2, y2), you just need to calculate
     *
     * D = (x2 - x1) * (yp - y1) - (xp - x1) * (y2 - y1)
     *
     * https://stackoverflow.com/a/2752753/1462295
    */

    /**
     * Assuming the above is correct, I think that means rectangles (polygons)
     * are clockwise oriented.
    */

    f32 diff;
    s32 i;
    s32 ret = -1;

    if (edges <= 0)
    {
        return 0;
    }

    for (i=0; i<edges; i++)
    {
        // curse you compiler loop unroller
        diff = (    (polygon->points[(i+1) % edges].f[1] - polygon->points[i].f[1]) * (point->f[0] - polygon->points[i].f[0]))
                 - ((polygon->points[(i+1) % edges].f[0] - polygon->points[i].f[0]) * (point->f[2] - polygon->points[i].f[1]));

        if (diff != 0.0f)
        {
            if (i == 0 || ret < 0)
            {
                ret = (diff > 0.0f);

                continue;
            }

            if ((ret != 0) && (diff < 0.0f))
            {
                return 0;
            }

            if ((ret == 0) && (diff > 0.0f))
            {
                return 0;
            }
        }
    }

    return 1;
}





/**
 * @param arg0: prop
 * @param collision_radius: out parameter, will be set to character width or player collision radius.
 * @param height: out parameter, will be set to height
 * @param always_20: out parameter, will be set to either 20 or 30.
 *
 * Address 0x7F03CF88.
*/
void chrpropGetCollisionBounds(PropRecord *arg0, f32 *collision_radius, f32 *height, f32 *arg3)
{
    if (arg0->type == PROP_TYPE_CHR)
    {
        chrGetChrWidthHeight(arg0, collision_radius, height, arg3);
        return;
    }

    if (arg0->type == PROP_TYPE_VIEWER)
    {
        bondviewGetCollisionRadius(arg0, collision_radius, height, arg3);
        return;
    }

    *collision_radius = 0.0f;
}




/**
 * Address 0x7F03CFE8.
*/
f32 sub_GAME_7F03CFE8(PropRecord *arg0)
{
    if (arg0->type == PROP_TYPE_CHR)
    {
        return chrGetChrGround(arg0);
    }

    if (arg0->type == PROP_TYPE_VIEWER)
    {
        return bondviewGetPlayerStanHeight(g_playerPointers[getPlayerPointerIndex(arg0)]);
    }

    return 0.0f;
}






void sub_GAME_7F03D058(PropRecord *prop, bool unset) //#MATCH
{
    if (prop->type == PROP_TYPE_CHR)
    {
        chrSetMoving(prop->chr, unset);
    }
    else if (prop->type == PROP_TYPE_VIEWER)
    {
        bondviewUpdateGuardTankFlagsRelated(prop, unset);
    }
    else if ((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_DOOR) || (prop->type == PROP_TYPE_WEAPON))
    {
        sub_GAME_7F04F218(prop, unset);
    }
}



/**
 * NTSC address: 0x7F03D0D4.
*/
void propsTickPlayer(void)
{
#ifdef GEVR
    if (gevrSpectating() || gevrCoopLocalDowned()) return;
#endif
    PropRecord *prop;
    PropRecord *propprev;
    bool isCollected = FALSE;

    if (!isBondInTank() && !g_PlayerInvincible)
    {
        //for each prop in setup
        for (prop = chrpropGetActiveTail(); prop != NULL; prop = propprev)
        {
            isCollected = FALSE;

            if (prop->timetoregen <= 0)
            {
                switch (prop->type)
                {
                    case PROP_TYPE_DOOR:
                    case PROP_TYPE_CHR:
                    case PROP_TYPE_PLAYER:
                    case PROP_TYPE_VIEWER:
                    case PROP_TYPE_EXPLOSION:
                    case PROP_TYPE_SMOKE:
                         break;

                    case PROP_TYPE_OBJ:
                        isCollected = objTickPlayer(prop);
                        break;

                    case PROP_TYPE_WEAPON:
                        isCollected = weaponTickPlayer(prop);
                        break;
                }
            }
            propprev = prop->prev; //not sure why rare put this here and not in the for statement

#ifdef GEVR
            /* online: the other headsets take the pickup away too (net_core.c) */
            if (isCollected && ((prop->type == PROP_TYPE_OBJ) || (prop->type == PROP_TYPE_WEAPON)))
            {
                extern void netSendObjectPickup(ObjectRecord *obj, s32 tickop);
                extern void netSendSpecialTaken(s32 item);

                netSendObjectPickup(prop->obj, isCollected);
                if (prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL)
                {
                    /* the flag or the Golden Gun: into this player's copy's hands on the others' headsets */
                    netSendSpecialTaken(prop->weapon->weaponnum);
                }
            }
#endif
            propExecuteTickOperation(prop, isCollected);
        }
    }
}


/**
 * Address: 7F03D188
 *
 * Calculates an auto-aim score for a given prop based roughly on how close it is to the center of the screen.
 * Higher scores are better, with 1.0 being the best possible score.
 */
f32 chrpropScoreAutoAimTarget(PropRecord *targetprop, coord3d *aimpos, f32 *world_xbounds, f32 *world_ybounds, coord2d *out_screen)
{
    f32 aim_screen[2];
    coord3d testpos;
    f32 screen_left_edge[2];
    f32 screen_right_edge[2];
    f32 screen_top_edge[2];
    f32 screen_bottom_edge[2];
    f32 crosshair_x;
    f32 crosshair_y;
    f32 autoaim_top;
    f32 autoaim_bottom;
    f32 autoaim_left;
    f32 autoaim_right;
    f32 score;
    bool passes_horizontal_check;
    f32 horizontal_tolerance;
    PropRecord *playerprop;
    StandTile* line_stan;
    f32 player_los_height;

    /**
     * Define a central auto-aim acceptance region.
     * The sweet spot is 65% vertically in favor of the top of the screen and 50% horizontally.
     */
    autoaim_top = getPlayer_c_screentop() + getPlayer_c_screenheight() * 0.175f;
    autoaim_bottom = getPlayer_c_screentop() + getPlayer_c_screenheight() * 0.825f;
    autoaim_left = getPlayer_c_screenleft() + getPlayer_c_screenwidth() * 0.25f;
    autoaim_right = getPlayer_c_screenleft() + getPlayer_c_screenwidth() * 0.75f;

    score = -2.0f;

    transform3Dto2DCoords(aimpos, (coord3d*)aim_screen);
    testpos.x = world_xbounds[0];
    testpos.y = aimpos->y;
    testpos.z = aimpos->z;
    transform3Dto2DCoords(&testpos, (coord3d*)screen_left_edge);
    testpos.x = world_xbounds[1];
    testpos.y = aimpos->y;
    testpos.z = aimpos->z;
    transform3Dto2DCoords(&testpos, (coord3d*)screen_right_edge);
    testpos.x = aimpos->x;
    testpos.y = world_ybounds[1];
    testpos.z = aimpos->z;
    transform3Dto2DCoords(&testpos, (coord3d*)screen_top_edge);
    testpos.x = aimpos->x;
    testpos.y = world_ybounds[0];
    testpos.z = aimpos->z;
    transform3Dto2DCoords(&testpos, (coord3d*)screen_bottom_edge);

    if (screen_bottom_edge[1] >= autoaim_top && autoaim_bottom >= screen_top_edge[1])
    {
        passes_horizontal_check = FALSE;
        get_bullet_angle(&crosshair_x, &crosshair_y);
        screen_left_edge[0] = floorFloat(screen_left_edge[0]);
        screen_right_edge[0] = ceilFloat(screen_right_edge[0]);

        if (currentPlayerGetXAutoAimEnabledRedirect())
        {
            if (screen_left_edge[0] <= autoaim_right && autoaim_left <= screen_right_edge[0])
            {
                horizontal_tolerance = (screen_right_edge[0] - screen_left_edge[0]) * 1.5f;

                if (getPlayerCount() == 1)
                {
                    horizontal_tolerance = horizontal_tolerance * difficulty;
                }

                passes_horizontal_check = getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth() >= (screen_left_edge[0] + screen_right_edge[0]) * 0.5f - horizontal_tolerance
                    && getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth() <= (screen_left_edge[0] + screen_right_edge[0]) * 0.5f + horizontal_tolerance
                    && autoaim_left <= aim_screen[0]
                    && autoaim_right >= aim_screen[0];
            }
        }
        else
        {
            passes_horizontal_check = screen_left_edge[0] <= crosshair_x && crosshair_x <= screen_right_edge[0];
        }

        if (passes_horizontal_check)
        {
            playerprop = getCurrentPlayerProp();
            line_stan = playerprop->stan;
            player_los_height = bondviewGetPlayerDuckingHeightRelated(g_CurrentPlayer);
            bondviewUpdateGuardTankFlagsRelated(playerprop, FALSE);

            // Can auto-aim see the target?
            if ((stanTestLineUnobstructed(&line_stan, playerprop->pos.f[0], playerprop->pos.f[2], targetprop->pos.f[0], targetprop->pos.f[2], CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER, player_los_height, player_los_height, 0.0f, 1.0f) != 0))
            {
                if (line_stan == targetprop->stan)
                {
                    f32 clamped_screen_y = aim_screen[1];

                    if (clamped_screen_y < autoaim_top)
                    {
                        clamped_screen_y = autoaim_top;
                    }
                    else if (clamped_screen_y > autoaim_bottom)
                    {
                        clamped_screen_y = autoaim_bottom;
                    }

                    out_screen->y = clamped_screen_y;

                    if (currentPlayerGetXAutoAimEnabledRedirect())
                    {
                        f32 clamped_screen_x = aim_screen[0];

                        if (clamped_screen_x < autoaim_left)
                        {
                            clamped_screen_x = autoaim_left;
                        }
                        else if (clamped_screen_x > autoaim_right)
                        {
                            clamped_screen_x = autoaim_right;
                        }

                        out_screen->x = clamped_screen_x;
                    }

                    /** If the screen's center x-coord overlaps the target's horizontal span, give it the best possible score of 1.0.
                     *  If this happens, this function's caller, chrpropUpdateAutoaimTarget, treats this as the winning prop and stops searching.
                     */
                    if (getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth() >= screen_left_edge[0] && getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth() <= screen_right_edge[0])
                    {
                        score = 1.0f;
                    }
                    // If the target is towards the left side of the screen, penalize it based on how far towards the left.
                    else if (getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth() >= screen_left_edge[0])
                    {
                        score = 1.0f - ((getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth()) - screen_right_edge[0]) / horizontal_tolerance;
                    }
                    // If the target is towards the right side of the screen, penalize it based on how far towards the right.
                    else
                    {
                        score = 1.0f - (screen_left_edge[0] - (getPlayer_c_screenleft() + 0.5f * getPlayer_c_screenwidth())) / horizontal_tolerance;
                    }
                }
            }

            bondviewUpdateGuardTankFlagsRelated(playerprop, TRUE);
        }
    }

    return score;
}


/**
 * Iterates on screen props to find autoaim target.
 *
 * US address 7F03D78C.
*/
void chrpropUpdateAutoaimTarget(void)
{
    f32 best_score;
    struct coord2d best_screen_aim; // Winning target's screen space aim point.
    f32 candidate_score;
    struct PropRecord **onscreen_prop_iter;
    struct coord3d target_aimpos;
    struct coord2d target_world_xbounds;
    struct coord2d target_world_ybounds;
    struct PropRecord *candidate_prop;
    struct coord2d candidate_screen_aim;
    struct PropRecord *best_prop;
    struct ChrRecord *candidate_chr;

    best_prop = NULL;
    best_screen_aim = g_DefaultAutoAimCoord;

    if (currentPlayerGetYAutoAimEnabledRedirect() != FALSE)
    {
        best_score = -1.0f;

        // Search all on screen props and record the best target.
        for (onscreen_prop_iter = g_LastOnScreenProp - 1; onscreen_prop_iter >= &g_OnScreenPropList[0]; onscreen_prop_iter--)
        {
            candidate_prop = *onscreen_prop_iter;

            if (candidate_prop == NULL)
            {
                continue;
            }

            if ((candidate_prop->type != PROP_TYPE_CHR)
                    && ((candidate_prop->type != PROP_TYPE_VIEWER)
                        || (candidate_prop->obj == NULL)
                        || (getPlayerPointerIndex(candidate_prop) == get_cur_playernum())))
            {
                continue;
            }
#ifdef GEVR
            /* co-op (#94): the auto-aim leaves teammates alone */
            if (candidate_prop->type == PROP_TYPE_VIEWER && gevrCoopActive())
            {
                continue;
            }
#endif

            candidate_chr = candidate_prop->chr;

            // Characters not holding a weapon are exempt from being a target.
            if (((chrGetEquippedWeaponProp(candidate_chr, GUNRIGHT) == 0) && (chrGetEquippedWeaponProp(candidate_chr, GUNLEFT) == 0)))
            {
                continue;
            }

            if ((chrGetOnscreenRenderBounds(candidate_prop, &target_aimpos, &target_world_xbounds, &target_world_ybounds) == 0))
            {
                continue;
            }

            // Score the candidate based on how close it is to the center of the screen.
            candidate_score = chrpropScoreAutoAimTarget(candidate_prop, &target_aimpos, &target_world_xbounds.x, &target_world_ybounds.x, &candidate_screen_aim.x);

            if (best_score < candidate_score)
            {
                best_score = candidate_score;

                best_prop = candidate_prop;
                best_screen_aim.x = candidate_screen_aim.x;
                best_screen_aim.y = candidate_screen_aim.y;

                // If we find a score of 1.0, we can't do any better, so break out of this search.
                if (1.0f <= candidate_score)
                {
                    break;
                }
            }
        }
    }

    if (best_prop != NULL)
    {
        // Fake but needed for matching.
        if (best_screen_aim.x > 1.0f);

        bondviewUpdateYAutoAimTime(best_prop, ((best_screen_aim.y - getPlayer_c_screentop()) / (getPlayer_c_screenheight() * 0.5f)) - 1.0f);

        if (currentPlayerGetXAutoAimEnabledRedirect() != FALSE)
        {
            bondviewUpdateXAutoAimTime(best_prop, ((best_screen_aim.x - getPlayer_c_screenleft()) / (getPlayer_c_screenwidth() * 0.5f)) - 1.0f);
        }
    }
    else
    {
        bondviewUpdateYAutoAimTime(NULL, 0.0f);
        bondviewUpdateXAutoAimTime(NULL, 0.0f);
    }
}


/*
* Address: 7F03D9EC
*/
s32 propDoorGetCdTypes(PropRecord* prop)
{
    s32 var_v1;

    if (prop->door->openPosition <= 0.0f)
    {
        var_v1 = CDTYPE_CLOSEDDOORS;
    }
    else
    {
        var_v1 = (prop->door->maxFrac <= prop->door->openPosition)
            ? CDTYPE_OPENDOORS
            : CDTYPE_AJARDOORS;
    }

    if (((s32)prop->door->flags2 * 4) < 0)
    {
        var_v1 |= CDTYPE_DOORSLOCKEDTOAI;
    }

    return var_v1;
}


/*
* Address: 7F03DA50
* PD: prop_is_of_cd_type
*/
s32 propIsOfCdType(PropRecord* prop, s32 cdtypes) {
    s32 ret;
    ObjectRecord *obj;
    ret = 1;

#ifdef GEVR
    /* the race's ghost (gevr_ghost.c) is a picture of a run: nothing walks into it */
    {
        extern s32 gevrGhostIsChr(ChrRecord *chr);
        if (prop->type == PROP_TYPE_CHR && gevrGhostIsChr(prop->chr)) {
            return 0;
        }
    }
#endif

    if (prop->type == PROP_TYPE_DOOR) {
        if ((cdtypes & CDTYPE_AIOPAQUE)) {
            obj = prop->obj;

            if (obj->flags & PROPFLAG_04000000) {
                ret = 0;
            }
        }

        if (!(cdtypes & CDTYPE_DOORS)) {
            if (!(propDoorGetCdTypes(prop) & cdtypes)) {
                ret = 0;
            }
        }
    } else if (prop->type == PROP_TYPE_VIEWER) {
#ifdef GEVR
        /* Co-op allocates four player props even for a host alone. Empty,
         * loading and departed slots have no actor in the network world. */
        extern bool netIsActive(void);
        extern int gevrSlotInWorld(int slot);   /* online: occupied; a couch match: seated */
        if (!gevrSlotInWorld(getPlayerPointerIndex(prop))) {
            return 0;
        }
#endif
        if (!(cdtypes & CDTYPE_PLAYERS)) {
            ret = 0;
        }
    } else if (prop->type == PROP_TYPE_CHR) {
        if (!(cdtypes & CDTYPE_CHRS)) {
            ret = 0;
        }
    } else {
        obj = prop->obj;

        if ((cdtypes & CDTYPE_AIOPAQUE) && (obj->flags & PROPFLAG_04000000)) {
            ret = 0;
        }

        if ((cdtypes & CDTYPE_OBJSIMMUNETOEXPLOSIONS) && !(obj->flags & PROPFLAG_INVINCIBLE)) {
            ret = 0;
        }

        if (obj->flags & PROPFLAG_00000800) {
            if (!(cdtypes & CDTYPE_PATHBLOCKER)) {
                ret = 0;
            }
        } else if (!(cdtypes & CDTYPE_OBJS)) {
            ret = 0;
        }
    }

    return ret;
}



/* I think the arguments are lists of roomids but I'm not certain. This function checks if any item in the two lists match */
s32 sub_GAME_7F03DB70(s32* roomids1, s32* roomids2)
{
    s32* itr1;
    s32* itr2;
    s32 itr1_val;
    s32 itr2_val;

    itr1 = roomids1;
    itr1_val = *itr1;
    while (itr1_val >= 0)
    {
        itr2 = roomids2;
        itr2_val = *itr2;
        while(itr2_val >= 0)
        {
            if (itr1_val == itr2_val) { return 1; }
            itr2++;
            itr2_val = *itr2;
        }
        itr1++;
        itr1_val = *itr1;
    }

    return 0;
}


#define MAXBLOCKS 256
#define ROOMLISTMAX 256
/*
* Address: 0x7F03DBCC
* PD: prop_try_add_to_chunk
* block: canonical name
*/
s32 chrpropInsertPropnum(s16 propnum, s32 block)
{
    s32 i;
    #ifdef DEBUG
    assert(block<MAXBLOCKS); //prop.c line 2136
    #endif
    // Note: The size of the propnums array is 16, but we're only iterating over the first 15 elements.
    //       Is this because the last element is always -1? Seems like a waste.
    for (i = 0; i < 15; i++)
    {
        if (RoomPropListBlocks[block].propnums[i] < 0)
        {
            RoomPropListBlocks[block].propnums[i] = propnum;
            return 1;
        }
    }

    return 0;
}



/*
* Address: 0x7F03DCB8
* canonical name newblockforroom
* Description: Find an emtpy chunk that can be assigned to a room
* PD: room_allocate_prop_list_chunk
* room: canonical name
* prevblock: canonical name
*/
s32 chrpropInitializeNewChunkForRoom(s32 room, s32 prevblock)
{
    s32 i;
#ifdef DEBUG
    assert(room < g_MaxNumRooms); // roomnumber
    assert(prevblock<MAXBLOCKS);
#endif
    for (i = 0; i < MAXBLOCKS; i++)
    {
        if (RoomPropListBlocks[i].propnums[0] == -2)
        {
            // This chunk is allowed to be erased
            s32 j;
            for (j = 0; j < 16; j++)
            {
                RoomPropListBlocks[i].propnums[j] = -1;
            }

            if (prevblock >= 0)
            {
                RoomPropListBlocks[prevblock].propnums[0xF] = i;
            }
            else
            {
                RoomPropListBlockIndices[room] = i;
            }

            return i;
        }
    }
#ifdef DEBUG
    osSyncPrintf("newblockforroom: no free blocks!\n");
#endif
    return -1;
}




/*
* Address: 0x7F03DD9C
* PD: prop_register_room
* PD adds an upper bound check to make sure room is not above the max number of rooms
*/
void chrpropRegisterRoom(PropRecord *prop, s16 room)
{
   	s32 prevchunk = -1;
#ifdef DEBUG
    assert(room < g_MaxNumRooms); // roomnumber
#endif
    if (room < 0)
    {
        return;
    }
    else
    {
        // Find which chunk to start at
        s32 block = RoomPropListBlockIndices[room];
        s16 propnum = (prop - g_Props);
#ifdef DEBUG
        assert(block<MAXBLOCKS);
#endif

        while (block >= 0)
        {
            if (chrpropInsertPropnum(propnum, block))
            {
                return;
            }

            prevchunk = block;
            block     = RoomPropListBlocks[block].propnums[0xF];
#ifdef DEBUG
            assert(block<MAXBLOCKS);
#endif
        }

        // Allocate a new chunk
        block = chrpropInitializeNewChunkForRoom(room, prevchunk);

        if (block >= 0)
        {
            chrpropInsertPropnum(propnum, block);
        }
    }
}




/*
* Address: 0x7F03DE94
* PD: prop_deregister_room
* PD adds an upper bound check to make sure room is not above the max number of rooms
*/
void chrpropDeregisterRoom(PropRecord* prop, s16 room) {
    bool removed = 0;
    s32 prev = -1;
#ifdef DEBUG
        assert(room < g_MaxNumRooms); // roomnumber
#endif

    if (room >= 0)
    {
        s16 block = RoomPropListBlockIndices[room];
        s16 propIndex = (prop - g_Props);
#ifdef DEBUG
        assert(block<MAXBLOCKS);
#endif

        while (block >= 0)
        {
            bool populated = 0;
            s32 var_s0_2;

            // Check each prop entry in the chunk
            for (var_s0_2 = 0; var_s0_2 < 15; var_s0_2++)
            {
                if (propIndex == RoomPropListBlocks[block].propnums[var_s0_2])
                {
                    RoomPropListBlocks[block].propnums[var_s0_2] = -1; // Mark entry as empty
                    removed = 1;
                }
                else if (!populated && RoomPropListBlocks[block].propnums[var_s0_2] >= 0)
                {
                    populated = 1;
                }
            }

            if (!populated) // not matching
            {
                // This chunk is empty, so it can be marked as available
                RoomPropListBlocks[block].propnums[0] = -2;

                if (prev >= 0)
                {
                    RoomPropListBlocks[prev].propnums[0xF] = RoomPropListBlocks[block].propnums[0xF];
                }
                else
                {
                    RoomPropListBlockIndices[room] = RoomPropListBlocks[block].propnums[0xF];
                }
            }
            else
            {
                prev = block; // not matching
            }

            if (removed)
            {
                return;
            }

            block = RoomPropListBlocks[block].propnums[0xF];
#ifdef DEBUG
            assert(block<MAXBLOCKS);
#endif

        }
    }
}



void sub_GAME_7F03E134(PropRecord* p)
{
    if (p->type == PROP_TYPE_CHR)
    {
        chrDetectRooms(p->chr);
    } else if ((p->type == PROP_TYPE_OBJ) || (p->type == PROP_TYPE_WEAPON))
    {
        setupUpdateObjectRoomPosition((ObjectRecord* ) p->obj);
    }
}



// Duplicate of the below function with a small extension.
void chrpropDeregisterRooms(PropRecord *prop)
{
    u8  room;
    u8 *roomIter;

    roomIter = prop->rooms;
    room     = roomIter[0];

    while (room != (u8)-1)
    {
        chrpropDeregisterRoom(prop, room);
        roomIter += 1;
        room = *roomIter;
    }
    if (!(prop->flags & PROPFLAG_00000010))
    {
        prop->rooms[0] = -1; //hide room
    }
}




void chrpropRegisterRooms(PropRecord *prop)
{
    u8  room;
    u8 *roomIter;

    roomIter = prop->rooms;
    room     = roomIter[0];

    while (room != (u8)-1)
    {
        chrpropRegisterRoom(prop, room);
        roomIter += 1;
        room = *roomIter;
    }
}


/*
* Address: 0x7F03E27C
*
* Recalculate the prop's room list with rooms it is found to be overlapping.
*/
void chrpropUpdateRoomList(PropRecord *prop, coord3d *bbmin, coord3d *bbmax, f32 radius)
{
    ObjectRecord *obj;
    s32 rooms[7]; // Room payload only, no terminator.
    StandTile *tile;
    s32 count;
    s32 i;
    u8 *src;

    count = 0;
    obj = NULL;

    if (prop->flags & PROPFLAG_00000008) {
        // Seed from the prop's existing room list.
        if (prop->type == PROP_TYPE_OBJ || prop->type == PROP_TYPE_WEAPON || prop->type == PROP_TYPE_DOOR) {
            obj = prop->obj;
        }

        if (obj != NULL
            && obj->runtime_bitflags & 0x80
            && obj->projectile->flags & PROJECTILEFLAG_00000008) {
            src = obj->projectile->unkCC;
        } else {
            src = prop->rooms;
        }

        for (i = 0; src[i] != 0xff; i++) {
            rooms[i] = src[i];
        }

        count = i;
    } else {
        // Seed from the stan tile locus around the prop's X/Z position.
        tile = prop->stan;
        count = 0;
        sub_GAME_7F0B21B0(&tile, prop->pos.x, prop->pos.z, radius, rooms, &count, 7);
    }

    // Update the room list with neighboring rooms reachable through portals and overlapped by the bounding box.
    sub_GAME_7F0BA2D4(bbmin, bbmax, rooms, &count, 7);

    /*
     * The local rooms[] holds up to 7, which is what the two collectors above
     * are allowed to produce, but prop->rooms is PROPRECORD_STAN_ROOM_LEN
     * bytes and one of those has to be the terminator. Copying count entries
     * unclamped wrote up to eight bytes into a four-byte array - over unk30,
     * and with no terminator left inside it, so chraiGetPropRoomIds then
     * scanned past the array and overran its caller's stack buffer. That is
     * the __stack_chk_fail in chrpropsRenderPass.
     */
    if (count > PROPRECORD_STAN_ROOM_LEN - 1) {
        count = PROPRECORD_STAN_ROOM_LEN - 1;
    }

    for (i = 0; i < count; i++) {
        prop->rooms[i] = rooms[i];
    }

    // Commit the rebuilt room list to the prop, terminated by -1.
    prop->rooms[i] = -1;
}


/**
 * Given a list of rooms (terminated by -1), populate the propnums
 * list based on which props are in any of those rooms.
 * PD: roomGetProps
 */
void roomGetProps(s32 *rooms)
{
    s16 *writeptr = ptr_list_object_lookup_indices;
    s32 room;
    s32 i;
    s32 j;
#ifdef GEVR
    /* A mark per propnum replaces the "already in the list" scan, which made each call
     * quadratic in the props of the rooms. The list and its order are unchanged. */
    static u8 seen[MAX_PROPS];
    s16 *ptr;
#endif

    room = *rooms;

    // Iterate rooms
    while (room >= 0)
    {
        // Find the chunk to start at
        s32 chunkindex = RoomPropListBlockIndices[room];

        // Iterate the chunks
        while (chunkindex >= 0)
        {
            // Iterate the propnums within each chunk
            for (i = 0; i < 15; i++)
            {
                s32 propnum = RoomPropListBlocks[chunkindex].propnums[i];

                if (propnum >= 0)
                {
#ifdef GEVR
                    /* The list holds PTR_LIST_OBJECT_LOOKUP_INDICES_LEN entries with its -1; past that,
                     * props are left out rather than written over the memory that follows it. */
                    if (propnum < MAX_PROPS && !seen[propnum]
                        && writeptr < ptr_list_object_lookup_indices + PTR_LIST_OBJECT_LOOKUP_INDICES_LEN - 1)
                    {
                        seen[propnum] = 1;
#else
                    // Check if it's in the list already
                    s16 *ptr = ptr_list_object_lookup_indices;

                    while (ptr < writeptr)
                    {
                        if (*ptr == propnum) { break; }
                        ptr++;
                    }

                    if (ptr == writeptr)
                    {
#endif
                        // Prop is not in the list, so insert it
                        *writeptr = propnum;
                        writeptr++;
                    }
                }
            }

            chunkindex = RoomPropListBlocks[chunkindex].propnums[15];
        }

        rooms++;
        room = *rooms;
    }

#ifdef GEVR
    for (ptr = ptr_list_object_lookup_indices; ptr < writeptr; ptr++)
    {
        seen[*ptr] = 0;
    }
#endif

    *writeptr = -1;
    writeptr++;
    num_obj_position_data_entries = writeptr - ptr_list_object_lookup_indices;
    #ifdef DEBUG
    assert(roomspropnum<ROOMLISTMAX-1); //num_obj_position_data_entries
    #endif
}


void propsDefragRoomProps(void)
{
	s32 i;
	s32 j;
	s32 k;

	// Iterate rooms
#ifdef GEVR
	for (i = 0; i < gevrHouseRoomTableSize(g_MaxNumRooms); i++)   /* the house's rooms too */
#else
	for (i = 0; i < g_MaxNumRooms; i++)
#endif
    {
		s32 previndex = RoomPropListBlockIndices[i];

		if (previndex >= 0)
        {
			s32 nextindex = RoomPropListBlocks[previndex].propnums[0xF];

			// Iterate this room's chunks but skip the first
			while (nextindex >= 0)
            {
				// Iterate propnums within this chunk
				for (j = 0; j < 15; j++)
                {
					// If this propnum is unallocated
					if (RoomPropListBlocks[previndex].propnums[j] < 0)
                    {
						// Iterate forward through the chunk list and find a
						// propnum to move back to the prev chunk
						for (k = 0; k < 15; k++)
                        {
							if (RoomPropListBlocks[nextindex].propnums[k] >= 0)
                            {
								RoomPropListBlocks[previndex].propnums[j] = RoomPropListBlocks[nextindex].propnums[k];
								RoomPropListBlocks[nextindex].propnums[k] = -1;
								break;
							}
						}

						// Check if there are more propnums in the future chunk
						for (; k < 15; k++)
                        {
							if (RoomPropListBlocks[nextindex].propnums[k] >= 0)
                            {
								break;
							}
						}

						if (k == 15)
                        {
							// There's no more propnums, so this chunk can be removed
							RoomPropListBlocks[nextindex].propnums[0] = -2;
							RoomPropListBlocks[previndex].propnums[15] = RoomPropListBlocks[nextindex].propnums[15];

							nextindex = RoomPropListBlocks[previndex].propnums[15];

							if (nextindex < 0)
                            {
								break;
							}
						}
					}
				}

				if (nextindex >= 0)
                {
					previndex = nextindex;
					nextindex = RoomPropListBlocks[nextindex].propnums[15];
				}
			}
		}
	}
}


void removed_debug_roomblocks_feature(void)
{

}
//end of prop.c, now chrprop.c

/**
 * NTSC address 0x7F03E6A0.
*/
void sub_GAME_7F03E6A0(PropRecord *prop)
{
    struct LinkRecord *link;
    struct ObjectRecord *obj;

    obj = prop->obj;

    if (obj->runtime_bitflags & RUNTIMEBITFLAG_00000001)
    {
        for (link = g_LevelLoadPropSwitch; link != NULL; link = link->next)
        {
            if (prop == link->first)
            {
                if (link->second != NULL)
                {
                    doorActivateWrapper(link->second);
                }
            }
        }
    }
}



bool doorIsPadlockFree(DoorRecord* door)
{
    if (door->runtime_bitflags & RUNTIMEBITFLAG_PADLOCKEDDOOR)
    {
        LockDoorRecord *padlockeddoor = g_LevelLoadPropLockDoor;

        while (padlockeddoor)
        {
            if (door == padlockeddoor->door
                    && padlockeddoor->lock
                    && padlockeddoor->lock->prop
                    && objIsHealthy(padlockeddoor->lock)) {
                return FALSE;
            }

            padlockeddoor = padlockeddoor->next;
        }
    }

    return TRUE;
}


bool objCanPickupFromSafe(ObjectRecord *obj)
{
    if (obj->flags2 & PROPFLAG2_LINKEDTOSAFE)
    {
        SafeObjectRecord *link = g_LevelLoadPropSafeItem;

        while (link)
        {
            ObjectRecord *loopobj = link->item;

            if (obj == link->item && link->door && link->door->prop)
            {
                if (link->door->openPosition <= 0.5f)
                {
                    return FALSE;
                }
            }

            link = link->next;
        }
    }

    return TRUE;
}


void sub_GAME_7F03E830(ObjectRecord* arg0)
{
    PropRecord* prop = arg0->prop;
    stanGetPositionYValue(prop->stan, prop->pos.x, prop->pos.z);
}

f32 chrpropBBOXGetXmin(ModelRoData_BoundingBoxRecord *modelBoundingBox)
{
    return modelBoundingBox->Bounds.xmin;
}

f32 chrpropBBOXGetYmin(ModelRoData_BoundingBoxRecord *modelBoundingBox)
{
    return modelBoundingBox->Bounds.ymin;
}

f32 chrpropBBOXGetYmax(ModelRoData_BoundingBoxRecord *modelBoundingBox)
{
    return modelBoundingBox->Bounds.ymax;
}
f32 chrpropBBOXGetZmin(ModelRoData_BoundingBoxRecord *modelBoundingBox)
{
    return modelBoundingBox->Bounds.zmin;
}







/**
 * Address 0x7F03E87C.
*/
f32 chrpropSumMatrixPosX(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][0] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][0]);
    }

    if (arg1->m[1][0] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][0]);
    }

    if (arg1->m[2][0] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][0]);
    }

    return phi_f2;
}




/**
 * Address 0x7F03E91C.
*/
f32 chrpropSumMatrixNegX(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][0] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][0]);
    }

    if (arg1->m[1][0] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][0]);
    }

    if (arg1->m[2][0] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][0]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][0]);
    }

    return phi_f2;
}




/**
 * Address 0x7F03E9BC.
*/
f32 chrpropSumMatrixPosY(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][1] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][1]);
    }

    if (arg1->m[1][1] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][1]);
    }

    if (arg1->m[2][1] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][1]);
    }

    return phi_f2;
}



/**
 * Address 0x7F03EA5C.
*/
f32 chrpropSumMatrixNegY(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][1] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][1]);
    }

    if (arg1->m[1][1] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][1]);
    }

    if (arg1->m[2][1] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][1]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][1]);
    }

    return phi_f2;
}



/**
 * Address 0x7F03EAFC.
*/
f32 chrpropSumMatrixPosZ(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][2] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][2]);
    }

    if (arg1->m[1][2] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][2]);
    }

    if (arg1->m[2][2] >= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][2]);
    }

    return phi_f2;
}



/**
 * Address 0x7F03EB9C.
*/
f32 chrpropSumMatrixNegZ(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1)
{
    f32 phi_f2;

    phi_f2 = 0.0f;

    if (arg1->m[0][2] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.xmin * arg1->m[0][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.xmax * arg1->m[0][2]);
    }

    if (arg1->m[1][2] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.ymin * arg1->m[1][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.ymax * arg1->m[1][2]);
    }

    if (arg1->m[2][2] <= 0.0f)
    {
        phi_f2 += (bbox->Bounds.zmin * arg1->m[2][2]);
    }
    else
    {
        phi_f2 += (bbox->Bounds.zmax * arg1->m[2][2]);
    }

    return phi_f2;
}




/**
 * Unreferenced.
 * 0x7F03EC3C.
*/
void sub_GAME_7F03EC3C(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *arg1, struct coord3d *arg2)
{
    if (arg1->m[0][2] <= 0.0f)
    {
        arg2->f[0] = bbox->Bounds.xmin;
    }
    else
    {
        arg2->f[0] = bbox->Bounds.xmax;
    }

    if (arg1->m[1][2] <= 0.0f)
    {
        arg2->f[1] = bbox->Bounds.ymin;
    }
    else
    {
        arg2->f[1] = bbox->Bounds.ymax;
    }

    if (arg1->m[2][2] <= 0.0f)
    {
        arg2->f[2] = bbox->Bounds.zmin;
    }
    else
    {
        arg2->f[2] = bbox->Bounds.zmax;
    }
}


void sub_GAME_7F03ECC0(f32 x1, f32 x2, f32 y1, f32 y2, f32 z1, f32 z2, Mtxf *m, struct rect4f *poly, struct collision_data *collision)
{
    f64 pts[8][2];
    f64 pad[1];
    s32 i;
    s32 lim;
    s32 minxi = 0;
    s32 maxxi = 0;
    s32 minzi;
    s32 maxzi = 0;
#ifdef GEVR
    /* GoldenEye PC D490: coincident extrema leave more than four candidates.
     * The N64's stack padding absorbed the extra writes. On ARM64 they
     * overwrite pts[0] and can put a phantom edge in a collision hull. */
    s32 rem[8];
#else
    s32 rem[4];
#endif
    s32 cnt;
    f64 x1d = x1;
    f64 x2d = x2;
    f64 y1d = y1;
    f64 y2d = y2;
    f64 z1d = z1;
    f64 z2d = z2;
    f64 m00 = m->m[0][0];
    f64 m02 = m->m[0][2];
    f64 m10 = m->m[1][0];
    f64 m12 = m->m[1][2];
    f64 m20 = m->m[2][0];
    f64 m22 = m->m[2][2];
    minzi = 0;
    pts[0][0] = ((m00 * x1d) + (m10 * y1d)) + (m20 * z1d);
    pts[0][1] = ((m02 * x1d) + (m12 * y1d)) + (m22 * z1d);
    pts[1][0] = ((m00 * x1d) + (m10 * y1d)) + (m20 * z2d);
    pts[1][1] = ((m02 * x1d) + (m12 * y1d)) + (m22 * z2d);
    pts[2][0] = ((m00 * x1d) + (m10 * y2d)) + (m20 * z1d);
    pts[2][1] = ((m02 * x1d) + (m12 * y2d)) + (m22 * z1d);
    pts[3][0] = ((m00 * x1d) + (m10 * y2d)) + (m20 * z2d);
    pts[3][1] = ((m02 * x1d) + (m12 * y2d)) + (m22 * z2d);
    pts[4][0] = ((m00 * x2d) + (m10 * y1d)) + (m20 * z1d);
    pts[4][1] = ((m02 * x2d) + (m12 * y1d)) + (m22 * z1d);
    pts[5][0] = ((m00 * x2d) + (m10 * y1d)) + (m20 * z2d);
    pts[5][1] = ((m02 * x2d) + (m12 * y1d)) + (m22 * z2d);
    pts[6][0] = ((m00 * x2d) + (m10 * y2d)) + (m20 * z1d);
    pts[6][1] = ((m02 * x2d) + (m12 * y2d)) + (m22 * z1d);
    pts[7][0] = ((m00 * x2d) + (m10 * y2d)) + (m20 * z2d);
    pts[7][1] = ((m02 * x2d) + (m12 * y2d)) + (m22 * z2d);

    for (i = 1; i < 8; i++)
    {
        if ((pts[i][0] < pts[minxi][0]) || ((pts[i][0] == pts[minxi][0]) && (pts[i][1] < pts[minxi][1])))
        {
            minxi = i;
        }
    }

    for (i = 1; i < 8; i++)
    {
        if ((pts[maxzi][1] < pts[i][1]) || ((pts[i][1] == pts[maxzi][1]) && (pts[i][0] < pts[maxzi][0])))
        {
            maxzi = i;
        }
    }

    for (i = 1; i < 8; i++)
    {
        if ((pts[maxxi][0] < pts[i][0]) || ((pts[i][0] == pts[maxxi][0]) && (pts[maxxi][1] < pts[i][1])))
        {
            maxxi = i;
        }
    }

    for (i = 1; i < 8; i++)
    {
        if ((pts[i][1] < pts[minzi][1]) || ((pts[i][1] == pts[minzi][1]) && (pts[minzi][0] < pts[i][0])))
        {
            minzi = i;
        }
    }

    lim = 8;
    cnt = 0;
    i = 0;

filterloop:
    if ((((i != minxi) && (i != maxxi)) && (i != maxzi)) && (i != minzi))
    {
        rem[cnt] = i;
        cnt++;
    }

    i++;

    if (i < lim)
    {
        goto filterloop;
    }

    cnt = 0;
    poly->points[cnt].x = pts[minxi][0];
    poly->points[cnt].y = pts[minxi][1];
    cnt++;

    for (i = 0; i < 4; i++)
    {
        s32 index = rem[i];

        if (((pts[index][0] - pts[minzi][0]) * (pts[minxi][1] - pts[minzi][1])) < ((pts[minxi][0] - pts[minzi][0]) * (pts[index][1] - pts[minzi][1])))
        {
            poly->points[cnt].x = pts[index][0];
            poly->points[cnt].y = pts[index][1];
            cnt++;
            break;
        }
    }

    poly->points[cnt].x = pts[minzi][0];
    poly->points[cnt].y = pts[minzi][1];
    cnt++;

    for (i = 0; i < 4; i++)
    {
        s32 index = rem[i];

        if (((pts[index][0] - pts[maxxi][0]) * (pts[minzi][1] - pts[maxxi][1])) < ((pts[minzi][0] - pts[maxxi][0]) * (pts[index][1] - pts[maxxi][1])))
        {
            poly->points[cnt].x = pts[index][0];
            poly->points[cnt].y = pts[index][1];
            cnt++;
            break;
        }
    }

    poly->points[cnt].x = pts[maxxi][0];
    poly->points[cnt].y = pts[maxxi][1];
    cnt++;

    for (i = 0; i < 4; i++)
    {
        s32 index = rem[i];

        if (((pts[index][0] - pts[maxzi][0]) * (pts[maxxi][1] - pts[maxzi][1])) < ((pts[maxxi][0] - pts[maxzi][0]) * (pts[index][1] - pts[maxzi][1])))
        {
            poly->points[cnt].x = pts[index][0];
            poly->points[cnt].y = pts[index][1];
            cnt++;
            break;
        }
    }

    poly->points[cnt].x = pts[maxzi][0];
    poly->points[cnt].y = pts[maxzi][1];
    cnt++;

    for (i = 0; i < 4; i++)
    {
        s32 index = rem[i];

        if (((pts[index][0] - pts[minxi][0]) * (pts[maxzi][1] - pts[minxi][1])) < ((pts[maxzi][0] - pts[minxi][0]) * (pts[index][1] - pts[minxi][1])))
        {
            poly->points[cnt].x = pts[index][0];
            poly->points[cnt].y = pts[index][1];
            cnt++;
            break;
        }
    }

    collision->edges = cnt;

    for (i = 0; i < cnt; i++)
    {
        poly->points[i].x += m->m[3][0];
        poly->points[i].y += m->m[3][2];
    }
}


void sub_GAME_7F03F540(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf* arg1, struct rect4f* arg2, struct collision_data* arg3)
{
    sub_GAME_7F03ECC0(bbox->Bounds.xmin, bbox->Bounds.xmax, bbox->Bounds.ymin, bbox->Bounds.ymax, bbox->Bounds.zmin, bbox->Bounds.zmax, arg1, arg2, arg3);
}


/**
 * Address: 7F03F598
 *
 * Tests whether a world-space point is inside a bound pad's local bbox plus
 * a padding on all axes defined by the radius parameter.
 */
bool chrpropTestPointInPaddedBoundPad(coord3d *pos, f32 radius, BoundPadRecord *pad)
{
    f32 dx;
    f32 dy;
    f32 dz;
    f32 side[3];
    f32 d;

    dx = pos->x - pad->pos.x;
    dy = pos->y - pad->pos.y;
    dz = pos->z - pad->pos.z;

    side[0] = (pad->up.y * pad->look.z) - (pad->look.y * pad->up.z);
    side[1] = (pad->up.z * pad->look.x) - (pad->look.z * pad->up.x);
    side[2] = (pad->up.x * pad->look.y) - (pad->look.x * pad->up.y);

    d = (pad->look.z * dz) + ((dx * pad->look.x) + (dy * pad->look.y));
    if ((pad->bbox.zmax + radius < d) || (d < pad->bbox.zmin - radius))
    {
        return FALSE;
    }

    d = (pad->up.z * dz) + ((dx * pad->up.x) + (dy * pad->up.y));
    if ((pad->bbox.ymax + radius < d) || (d < pad->bbox.ymin - radius))
    {
        return FALSE;
    }

    d = (dx * side[0]) + (dy * side[1]) + (side[2] * dz);
    if ((pad->bbox.xmax + radius < d) || (d < pad->bbox.xmin - radius))
    {
        return FALSE;
    }

    return TRUE;
}


/*
* Address: 7F03F748
*/
void modelGetAxisExtents(Model* model, f32* max, f32* min, s32 axis)
{
    ModelNode *node = model->obj->RootNode;
    bool first = TRUE;

    while (node)
    {
        u32 type = node->Opcode & 0xFF;

        if (type == MODELNODE_OPCODE_BBOX)
        {
            struct ModelRoData_BoundingBoxRecord *bbox = &node->Data->BoundingBox;
            Mtxf *mtx = modelFindNodeMtx(model, node, 0);
            f32 dist1;
            f32 dist2;

            if (axis == 0)
            {
                dist1 = chrpropSumMatrixNegX(bbox, mtx) + mtx->m[3][0];
                dist2 = chrpropSumMatrixPosX(bbox, mtx) + mtx->m[3][0];
            }
            else if (axis == 1)
            {
                dist1 = chrpropSumMatrixNegY(bbox, mtx) + mtx->m[3][1];
                dist2 = chrpropSumMatrixPosY(bbox, mtx) + mtx->m[3][1];
            }
            else
            {
                dist1 = chrpropSumMatrixNegZ(bbox, mtx) + mtx->m[3][2];
                dist2 = chrpropSumMatrixPosZ(bbox, mtx) + mtx->m[3][2];
            }

            if (first || dist1 > *max)
            {
                *max = dist1;
            }

            if (first || dist2 < *min)
            {
                *min = dist2;
            }

            first = FALSE;
        }
        else
        {
            // empty
        }

        if (node->Child)
        {
            node = node->Child;
        }
        else
        {
            while (node)
            {
                if (node->Next)
                {
                    node = node->Next;
                    break;
                }

                node = node->Parent;
            }
        }
    }
}


void modelGetXYExtents(Model *model, f32 *arg1, f32 *arg2, f32 *arg3, f32 *arg4)
{
    modelGetAxisExtents(model, arg1, arg2, 0);
    modelGetAxisExtents(model, arg3, arg4, 1);
}


/**
 * NTSC address 0x7F03F948.
 * Project rectangle corners to screen
*/
void projectRectCornersTo2D(struct coord3d *center, struct coord2d *arg1, struct coord2d *arg2, struct coord2d *arg3, struct coord2d *arg4)
{
    struct coord3d sp24;
    struct coord2d tout;

    sp24.f[0] = arg1->f[0];
    sp24.f[1] = center->f[1];
    sp24.f[2] = center->f[2];
    transform3Dto2DCoords(&sp24, &tout);
    arg3->f[0] = tout.f[0];

    sp24.f[0] = arg1->f[1];
    sp24.f[1] = center->f[1];
    sp24.f[2] = center->f[2];
    transform3Dto2DCoords(&sp24, &tout);
    arg4->f[0] = tout.f[0];

    sp24.f[0] = center->f[0];
    sp24.f[1] = arg2->f[1];
    sp24.f[2] = center->f[2];
    transform3Dto2DCoords(&sp24, &tout);
    arg3->f[1] = tout.f[1];

    sp24.f[0] = center->f[0];
    sp24.f[1] = arg2->f[0];
    sp24.f[2] = center->f[2];
    transform3Dto2DCoords(&sp24, &tout);
    arg4->f[1] = tout.f[1];
}




/*
* Address: 0x7F03FA44
*/
ObjectRecord *scan_position_data_table_for_normal_object_at_preset(s32 PadId) {
    PropRecord *prop;
    s16 tempPadId = PadId;

    prop = chrpropGetActiveTail();
    while (prop != NULL)
    {
        if (prop->type == PROP_TYPE_OBJ)
        {
            if (tempPadId == prop->obj->pad)
            {
                return prop->obj;
            }
        }

        prop = prop->prev;
    }

    return NULL;
}




ObjectRecord * sub_GAME_7F03FAB0(struct coord3d *pos, s32 RoomID)
{
    s32 unused;
    rect4f * polygon;
    s32 edges;
    PropRecord * prop;

    prop = chrpropGetActiveTail();
    while (prop != NULL)
    {
        if ((prop->type == PROP_TYPE_OBJ) && (RoomID == prop->stan->room))
        {
            chraiGetCollisionBoundsWithoutY(prop, &polygon, &edges);
            if (chrpropTestPointInPolygon(pos, polygon, edges) != 0)
            {
                return (ObjectRecord *) prop->chr;
            }
        }
        prop = prop->prev;
    }

    return NULL;
}
