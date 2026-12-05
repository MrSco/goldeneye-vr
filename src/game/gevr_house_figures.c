/*
 * The Diorama's figures on the game's own AI (docs/house-mixed-reality.md, step 7).
 *
 * A solo level played in the Diorama has the headset's room in it as a house
 * (gevr_house_level.c, GEVR_HOUSE_FIGURE_CM: a 180 cm guard stands 30 cm tall on the real
 * floor). A guard plucked off the table is held and thrown by vr_mr.cpp; once he lands on
 * the room's floor his level chr is moved into that house and plays on there with chrTick:
 * his ailist, his walk on the house's tiles and pads, his gunfire. Each frame his pose goes
 * back to vr_mr.cpp (vr_mr_room_set_real_pose) and chr.c's room pass draws him there.
 * Picked up again he stands still until he lands; put back on the table he goes home to
 * where he was plucked from.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include "chr.h"
#include "chrai.h"
#include "chraction.h"
#include "stan.h"
#include "model.h"
#include "player.h"
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#include "system.h"
#include "../../port/vr/vr_mr.h"

extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 g_gevrStereo;

typedef struct Figure {
    s32 entity;          /* the guard this slot moved into the house (entityId), 0 none */
    s32 landed;          /* moved there for this landing */
    coord3d home;        /* where he was plucked from */
    StandTile *homeStan;
    f32 homeYaw;
    f32 deadFor;         /* seconds dead in the room */
    s32 logTicks;
} Figure;

static Figure s_fig[VR_MR_ROOM_MAX_ACTORS];

static ChrRecord *figureChr(s32 entity)
{
    ChrRecord *chr;
    if (entity < 1 || g_ChrSlots == NULL || entity > g_NumChrSlots) return NULL;
    chr = &g_ChrSlots[entity - 1];
    return chr->prop != NULL && chr->model != NULL ? chr : NULL;
}

/* the AI's own teleport (chrai.c AI_TRYTeleportingChrToPad), to a spot and its floor tile */
static s32 figureWarp(ChrRecord *chr, const coord3d *to, StandTile *stan, f32 yaw)
{
    PropRecord *prop = chr->prop;
    coord3d pos = *to;
    s32 ok = 0;
    if (!prop || !stan) return 0;
    sub_GAME_7F03D058(prop, FALSE);
    if (chrAdjustPosForSpawn(&pos, &stan, yaw, TRUE) && stan != NULL) {
        prop->pos = pos;
        prop->stan = stan;
        chr->chrflags |= CHRFLAG_INIT;
        setsubroty(chr->model, yaw);
        setsuboffset(chr->model, &pos);
        chrDetectRooms(chr);
        ok = 1;
    }
    sub_GAME_7F03D058(prop, TRUE);
    return ok;
}

/* a play-space spot and facing (GevrMrRoomActor's yaw: forward (-sin, 0, cos)) in world
 * cm and the game's yaw (forward (sin, 0, cos)); and back */
static void figureToWorld(const f32 play[3], f32 yaw, f32 world[3], f32 *worldYaw)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    f32 ahead[3], house[3], houseAhead[3];
    ahead[0] = play[0] - sinf(yaw); ahead[1] = play[1]; ahead[2] = play[2] + cosf(yaw);
    gevrHouseLevelFromPlay(play, house);
    gevrHouseLevelFromPlay(ahead, houseAhead);
    gevrHouseToWorld(pl, house, world);
    *worldYaw = atan2f(houseAhead[0] - house[0], houseAhead[2] - house[2]);
}

static void figureToPlay(const f32 world[3], f32 worldYaw, f32 play[3], f32 *yaw)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    f32 house[3], houseAhead[3], ahead[3];
    gevrHouseFromWorld(pl, world, house);
    houseAhead[0] = house[0] + sinf(worldYaw); houseAhead[1] = house[1]; houseAhead[2] = house[2] + cosf(worldYaw);
    gevrHouseLevelToPlay(house, play);
    gevrHouseLevelToPlay(houseAhead, ahead);
    *yaw = atan2f(-(ahead[0] - play[0]), ahead[2] - play[2]);
}

static void figureHome(s32 slot)
{
    Figure *f = &s_fig[slot];
    ChrRecord *chr = figureChr(f->entity);
    if (chr && chr->actiontype != ACT_DIE && chr->actiontype != ACT_DEAD && f->homeStan) {
        if (figureWarp(chr, &f->home, f->homeStan, f->homeYaw))
            sysLogPrintf(LOG_NOTE, "figures: guard %d back on the table at %.0f %.0f %.0f", f->entity,
                         chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z);
        else
            sysLogPrintf(LOG_WARNING, "figures: guard %d found no room to stand back on the table", f->entity);
    }
    f->entity = 0;
    f->landed = 0;
}

/* landed on the real floor: into the room's house there, or back to the table off it */
static void figureLand(s32 slot, const GevrMrRoomActor *a, ChrRecord *chr)
{
    Figure *f = &s_fig[slot];
    coord3d probe, to;
    StandTile *tile;
    f32 world[3], yaw, y = 0.0f;
    figureToWorld(a->pos, a->yaw, world, &yaw);
    /* the floor under him: a figure put down on a table drops to the floor below it (the
     * house's tiles are its floors; its furniture is cover) */
    probe.x = world[0]; probe.y = world[1] + 50.0f; probe.z = world[2];
    tile = stanFindTileBelowPos(&probe, NULL, &y);
    if (!tile || !gevrHouseLevelIsRoom(tile->room)) {
        sysLogPrintf(LOG_NOTE, "figures: guard %d landed off the scanned floor; back to the table", a->entityId);
        vr_mr_room_release(slot);
        if (f->entity == a->entityId) figureHome(slot);
        return;
    }
    if (f->entity != a->entityId) {
        f->entity = a->entityId;
        f->home = chr->prop->pos;
        f->homeStan = chr->prop->stan;
        f->homeYaw = getsubroty(chr->model);
        f->deadFor = 0.0f;
    }
    to.x = world[0]; to.y = y; to.z = world[2];
    if (!figureWarp(chr, &to, tile, yaw)) {
        sysLogPrintf(LOG_NOTE, "figures: guard %d has no room to stand there; back to the table", a->entityId);
        vr_mr_room_release(slot);
        figureHome(slot);
        return;
    }
    f->landed = 1;
    {
        f32 house[3];
        gevrHouseFromWorld(gevrHouseLevelPlace(), world, house);
        sysLogPrintf(LOG_NOTE, "figures: guard %d lands in the room at house %.2f %.2f %.2f (world %.0f %.0f %.0f, room %d)",
                     a->entityId, house[0], house[1], house[2], to.x, to.y, to.z, tile->room);
    }
}

void gevrHouseFiguresHomeAll(void)
{
    s32 i;
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++)
        if (s_fig[i].entity) figureHome(i);
}

void gevrHouseFiguresForget(void)
{
    s32 i;
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        s_fig[i].entity = 0;
        s_fig[i].landed = 0;
    }
}

/* Test hook (PC build, port/tests/test_house_figures.py): GEVR_FIGURE_DROP="<entity> <x> <z>"
 * (entity 0: the first living guard; house metres on the ground floor) drops that guard
 * from 20 cm over that spot once the level plays, as a hand would let go; with
 * GEVR_FIGURE_BACK="<seconds>" he is put back on the table that long after he lands. */
static void figuresTest(f32 dt)
{
    static s32 dropped, backDone, waited, watched;
    static f32 since;
    const char *e = getenv("GEVR_FIGURE_DROP");
    s32 entity = 0, i;
    f32 x, z;
    if (!e || backDone) return;
    if (!dropped) {
        if (++waited < 120 || sscanf(e, "%d %f %f", &entity, &x, &z) != 3) return;
        for (i = 0; entity == 0 && g_ChrSlots != NULL && i < g_NumChrSlots; i++) {
            ChrRecord *c = &g_ChrSlots[i];
            if (c->model && c->prop && c->prop != g_CurrentPlayer->prop && c->actiontype != ACT_DIE
                && c->actiontype != ACT_DEAD && !(c->chrflags & CHRFLAG_HIDDEN) && !(c->hidden & CHRHIDDEN_REMOVE))
                entity = i + 1;
        }
        dropped = 1;
        if (entity > 0) {
            const f32 house[3] = { x, gevrHouseLevelFloorY(0) + 0.2f, z };
            f32 play[3];
            gevrHouseLevelToPlay(house, play);
            sysLogPrintf(LOG_NOTE, "figures test: drop guard %d over house %.2f %.2f (slot %d)", entity, x, z,
                         vr_mr_room_test_drop(entity, 0, play, g_gevrStereo != 0));
        }
        return;
    }
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) if (s_fig[i].landed) break;
    if (i == VR_MR_ROOM_MAX_ACTORS) return;
    /* GEVR_FIGURE_WATCH="<x> <z>": Bond there in the room's house (a gevr_warp.txt "at"
     * line the test writes), facing the guard: the game's own guard sees him and fights */
    if (!watched && getenv("GEVR_FIGURE_WATCH") && sscanf(getenv("GEVR_FIGURE_WATCH"), "%f %f", &x, &z) == 2) {
        ChrRecord *chr = figureChr(s_fig[i].entity);
        const f32 house[3] = { x, gevrHouseLevelFloorY(0), z };
        f32 world[3];
        watched = 1;
        gevrHouseToWorld(gevrHouseLevelPlace(), house, world);
        if (chr)
            sysLogPrintf(LOG_NOTE, "figures test: watch at %.0f %.0f %.0f %.0f", world[0], world[1], world[2],
                         atan2f(-(chr->prop->pos.x - world[0]), chr->prop->pos.z - world[2]) * (180.0f / M_PI_F));
    }
    if (!getenv("GEVR_FIGURE_BACK")) return;
    since += dt;
    if (since < (f32)atof(getenv("GEVR_FIGURE_BACK"))) return;
    backDone = 1;
    sysLogPrintf(LOG_NOTE, "figures test: guard %d put back on the table", s_fig[i].entity);
    vr_mr_room_release(i);
}

/* gevrMrRoomTick, after the hands: each plucked guard's chr into the house as he lands,
 * his pose out of it while there, home when let go */
void gevrHouseFiguresTick(f32 dt)
{
    s32 i;
    if (!gevrHouseLevelFigures()) return;
    figuresTest(dt);
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        Figure *f = &s_fig[i];
        GevrMrRoomActor a;
        ChrRecord *chr;
        s32 dead;
        f32 world[3], play[3], yaw;
        if (!vr_mr_room_get_actor(i, &a) || a.isBond) {
            /* let go of, or another took the slot: back on the table */
            if (f->entity && (!vr_mr_room_get_actor(i, &a) || a.entityId != f->entity)) figureHome(i);
            continue;
        }
        if (f->entity && a.entityId != f->entity) figureHome(i);
        chr = figureChr(a.entityId);
        if (!chr) {
            vr_mr_room_release(i);
            f->entity = 0;
            f->landed = 0;
            continue;
        }
        dead = chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD;
        if (a.state == VR_MR_ROOM_ACTOR_HELD || a.state == VR_MR_ROOM_ACTOR_FALLING) {
            f->landed = 0;   /* picked up again: still until he lands */
            continue;
        }
        if (!f->landed) {
            if (dead && f->entity == a.entityId) continue;   /* a body carried about: vr_mr.cpp's */
            if (!dead) figureLand(i, &a, chr);
            continue;
        }
        if (chr->hidden & CHRHIDDEN_REMOVE) {
            vr_mr_room_release(i);
            f->entity = 0;
            f->landed = 0;
            continue;
        }
        world[0] = chr->prop->pos.x; world[1] = chr->ground; world[2] = chr->prop->pos.z;
        figureToPlay(world, getsubroty(chr->model), play, &yaw);
        vr_mr_room_set_real_pose(i, play, yaw, dead);
        if (dead) {
            f->deadFor += dt;
            if (f->deadFor > 12.0f) {   /* the body has had its fall; the slot is free again */
                vr_mr_room_release(i);
                f->entity = 0;
                f->landed = 0;
            }
        }
        if (++f->logTicks % 120 == 0) {
            f32 house[3];
            gevrHouseFromWorld(gevrHouseLevelPlace(), world, house);
            sysLogPrintf(LOG_NOTE, "figures: guard %d at house %.2f %.2f %.2f, action %d%s; Bond's health %.3f", a.entityId,
                         house[0], house[1], house[2], (s32)chr->actiontype, dead ? ", dead" : "",
                         g_CurrentPlayer ? g_CurrentPlayer->bondhealth : -1.0f);
        }
    }
}
