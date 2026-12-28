/*
 * The Diorama's figures on the game's own AI (docs/house-mixed-reality.md, step 7).
 *
 * A solo level played in the Diorama has the headset's room in it as a house
 * (gevr_house_level.c, GEVR_HOUSE_FIGURE_CM: a 180 cm guard stands 30 cm tall on the real
 * floor). A guard or Bond plucked off the table is held and thrown by vr_mr.cpp; once he
 * lands on the room's floor he is moved into that house and plays on there as himself: a
 * guard with chrTick (his ailist, his walk on the house's tiles and pads, his gunfire), Bond
 * with playerTick (the Diorama's stick walk, his own guns). Each frame his pose goes back to
 * vr_mr.cpp (vr_mr_room_set_real_pose) and chr.c's room pass draws him there. Picked up
 * again he stands still until he lands; put back on the table he goes home to where he was
 * plucked from.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "gevr_control.h"
#include "chr.h"
#include "chrai.h"
#include "chraction.h"
#include "stan.h"
#include "model.h"
#include "player.h"
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#include "system.h"
#include "chrai.h"
#include "propobj.h"
#include "matrixmath.h"
#include "dyn.h"
#include "gevr_toys.h"
#include "../../port/vr/vr_mr.h"

extern ChrRecord *g_ChrSlots;
extern s32 g_NumChrSlots;
extern s32 g_gevrStereo;
extern bool netIsActive(void);

#define FIGURE_NONE (-1)

typedef struct Figure {
    s32 entity;          /* who this slot moved into the house (entityId: 0 Bond), FIGURE_NONE */
    s32 landed;          /* moved there for this landing */
    coord3d home;        /* where he was plucked from */
    StandTile *homeStan;
    f32 homeYaw;         /* radians, the game's (forward (sin, 0, cos)) */
    f32 deadFor;         /* seconds dead in the room */
    s32 logTicks;
} Figure;

static Figure s_fig[VR_MR_ROOM_MAX_ACTORS] = {
    { FIGURE_NONE }, { FIGURE_NONE }, { FIGURE_NONE }, { FIGURE_NONE },
    { FIGURE_NONE }, { FIGURE_NONE }, { FIGURE_NONE }, { FIGURE_NONE },
};

static s32 figureIsCopy(s32 entity) { return entity >= VR_MR_TOY_ENTITY && entity < VR_MR_COPY_PLAYER; }
static const char *figureName(s32 entity) { return entity == 0 ? "Bond" : figureIsCopy(entity) ? "copy" : "guard"; }

extern s32 gevrTpPlayerHasBody(void);

extern ChrRecord *gevrMrEntityChr(s32 entity);   /* chr.c */
static ChrRecord *figureChr(s32 entity) { return gevrMrEntityChr(entity); }

static s32 figureDead(s32 entity, const ChrRecord *chr)
{
    if (entity == 0) return g_CurrentPlayer == NULL || g_CurrentPlayer->bonddead;
    return chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD;
}

/* the AI's own teleport (chrai.c AI_TRYTeleportingChrToPad) for a guard, bondview2.c's warp
 * hook (gevr_warp.txt) for Bond: to a spot and its floor tile */
static s32 figureWarp(s32 entity, ChrRecord *chr, const coord3d *to, StandTile *stan, f32 yaw)
{
    PropRecord *prop = chr->prop;
    coord3d pos = *to;
    s32 ok = 0;
    if (!prop || !stan) return 0;
    if (entity == 0) {
        extern void bondviewUpdatePlayerRoom(struct player *pl);
        extern void gevrNotifyTeleport(void);
        f32 deg = yaw * (180.0f / M_PI_F);
        sub_GAME_7F03D058(prop, FALSE);
        if (!chrAdjustPosForSpawn(&pos, &stan, yaw, TRUE) || stan == NULL) return 0;
        prop->pos = pos;
        prop->stan = stan;
        g_CurrentPlayer->field_488.collision_position = pos;
        g_CurrentPlayer->field_488.current_tile_ptr = stan;
        while (deg < 0.0f) deg += 360.0f;
        while (deg >= 360.0f) deg -= 360.0f;
        g_CurrentPlayer->vv_theta = deg;
        bondviewUpdatePlayerRoom(g_CurrentPlayer);
        gevrNotifyTeleport();
        return 1;
    }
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

/* where a figure stands, its floor tile and facing (Bond: his own, not his body model's) */
static void figureWhere(s32 entity, const ChrRecord *chr, coord3d *pos, StandTile **stan, f32 *yaw)
{
    if (entity == 0) {
        *pos = g_CurrentPlayer->field_488.collision_position;
        *stan = g_CurrentPlayer->field_488.current_tile_ptr;
        *yaw = g_CurrentPlayer->vv_theta * (M_PI_F / 180.0f);
        return;
    }
    *pos = chr->prop->pos;
    *stan = chr->prop->stan;
    *yaw = getsubroty(chr->model);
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

static void figureForget(Figure *f)
{
    f->entity = FIGURE_NONE;
    f->landed = 0;
    f->deadFor = 0.0f;
}

static void figureHome(s32 slot)
{
    Figure *f = &s_fig[slot];
    ChrRecord *chr = f->entity != FIGURE_NONE ? figureChr(f->entity) : NULL;
    if (figureIsCopy(f->entity)) chr = NULL;   /* no home: he goes (gevr_toys.c gevrToysTick) */
    if (chr && !figureDead(f->entity, chr) && f->homeStan) {
        if (figureWarp(f->entity, chr, &f->home, f->homeStan, f->homeYaw))
            sysLogPrintf(LOG_NOTE, "figures: %s %d back on the table at %.0f %.0f %.0f", figureName(f->entity), f->entity,
                         chr->prop->pos.x, chr->prop->pos.y, chr->prop->pos.z);
        else
            sysLogPrintf(LOG_WARNING, "figures: %s %d found no room to stand back on the table", figureName(f->entity), f->entity);
    }
    figureForget(f);
}

#define FIGURE_ON_FURNITURE_M 0.05f   /* stood this far over the floor's tile: on furniture */

/* landed on the real floor: into the room's house there, or back to the table off it. Stood on
 * furniture (a shelf, a desk: no tiles, the AI's ground is the floor), he waits there still as on
 * a palm until he is put on the floor (owner: "if placed on other hand or surface gently, they
 * stand up"); never dropped to the floor under it. */
static void figureLand(s32 slot, const GevrMrRoomActor *a, ChrRecord *chr)
{
    Figure *f = &s_fig[slot];
    coord3d probe, to;
    StandTile *tile;
    f32 world[3], yaw, y = 0.0f;
    figureToWorld(a->pos, a->yaw, world, &yaw);
    /* the floor under him (the house's tiles are its floors; its furniture is cover) */
    probe.x = world[0]; probe.y = world[1] + 50.0f; probe.z = world[2];
    tile = stanFindTileBelowPos(&probe, NULL, &y);
    if (tile && gevrHouseLevelIsRoom(tile->room) && world[1] - y > FIGURE_ON_FURNITURE_M * gevrHousePlaceCm(gevrHouseLevelPlace())) {
        return;   /* on furniture: he stands where he was put */
    }
    if (!tile || !gevrHouseLevelIsRoom(tile->room)) {
        sysLogPrintf(LOG_NOTE, "figures: %s %d landed off the scanned floor; back to the table", figureName(a->entityId), a->entityId);
        vr_mr_room_release(slot);
        if (f->entity == a->entityId) figureHome(slot);
        return;
    }
    if (f->entity != a->entityId) {
        f->entity = a->entityId;
        figureWhere(a->entityId, chr, &f->home, &f->homeStan, &f->homeYaw);
        f->deadFor = 0.0f;
    }
    to.x = world[0]; to.y = y; to.z = world[2];
    if (!figureWarp(a->entityId, chr, &to, tile, yaw)) {
        sysLogPrintf(LOG_NOTE, "figures: %s %d has no room to stand there; back to the table", figureName(a->entityId), a->entityId);
        vr_mr_room_release(slot);
        figureHome(slot);
        return;
    }
    f->landed = 1;
    gevrHouseFiguresUse();   /* the house's surfaces and the bodies' walls, the first time */
    /* real from this tick on: the Diorama's table holds where he was plucked from instead of
     * following his warp for a frame */
    vr_mr_room_set_real_pose(slot, a->pos, a->yaw, 0);
    {
        f32 house[3];
        gevrHouseFromWorld(gevrHouseLevelPlace(), world, house);
        sysLogPrintf(LOG_NOTE, "figures: %s %d lands in the room at house %.2f %.2f %.2f (world %.0f %.0f %.0f, room %d)",
                     figureName(a->entityId), a->entityId, house[0], house[1], house[2], to.x, to.y, to.z, tile->room);
    }
}

void gevrHouseFiguresHomeAll(void)
{
    s32 i;
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++)
        if (s_fig[i].entity != FIGURE_NONE) figureHome(i);
}

void gevrHouseFiguresForget(void)
{
    s32 i;
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) figureForget(&s_fig[i]);
}

/* Test hook (PC build, port/tests/test_house_figures.py): GEVR_FIGURE_DROP="<entity> <x> <z> [floor]"
 * (entity 0: the first living guard, -1: Bond; house metres on the ground floor) drops him
 * there once the level plays, as a hand would let go; more of them after a ';', each a guard of
 * his own; "~<metres>" after the floor: let go that high, a ragdoll, who gets up; "@": x to the right and z ahead of the head, not the house's; with
 * GEVR_FIGURE_COPY set or "copy" first, and online, a copy of him (gevr_toys.c; -2, -3...: player 0, 1...); GEVR_FIGURE_WATCH="<x> <z> [floor]" logs
 * a gevr_warp.txt "at" line for Bond there facing him (the test writes it); with
 * GEVR_FIGURE_BACK="<seconds>" he is put back on the table that long after he lands. The
 * headset has no environment: there files/gevr_figure.txt holds the drop line (read, then
 * deleted; each new line is another drop), and the saved Diorama setting loads the room. */
static u32 s_dropLines;

static const char *figureDropSpec(void)
{
    static char line[256];
    static u32 tick;
    const char *e = getenv("GEVR_FIGURE_DROP");
    if (e) return e;
    if ((++tick % 30) == 0) {
#ifdef GEVR_PC
        static const char path[] = "gevr_figure.txt";   /* in the copy's folder, as gevr_cheat.txt */
#else
        static const char path[] = "/sdcard/Android/data/com.gevr.port/files/gevr_figure.txt";
#endif
        FILE *fp = gevrControlOpen(path, "r");
        if (fp) {
            if (!fgets(line, sizeof(line), fp)) line[0] = '\0';
            fclose(fp);
            remove(path);
            if (line[0]) {
                s_dropLines++;
                sysLogPrintf(LOG_NOTE, "figures test: gevr_figure.txt: %s", line);
            }
        }
    }
    return line[0] ? line : NULL;
}

/* GEVR_FIGURE_HAT: a guard whose hat a shot knocks off (chraction.c: not a helmet, not the moon
 * suit's) */
static s32 figureHatOff(const ChrRecord *chr)
{
    HATTYPE type;
    if (chr->handle_positiondata_hat == NULL) return 0;
    type = get_hat_model(chr->handle_positiondata_hat);
    return type != HATTYPE_HELMATE && type != HATTYPE_MOON;
}

static void figuresTest(f32 dt)
{
    static s32 dropped, backDone, waited, watched, hatOff;
    static f32 since;
    static u32 lines;
    const char *e = figureDropSpec();
    s32 entity = 0, floor = 0, i, taken = 0;
    f32 x, z, high;
    if (lines != s_dropLines) {   /* another line from the file: another drop */
        lines = s_dropLines;
        dropped = backDone = 0;
        since = 0.0f;
    }
    if (!e || backDone) return;
    if (!dropped) {
        const s32 copy = strncmp(e, "copy ", 5) == 0 || getenv("GEVR_FIGURE_COPY") != NULL;
        const s32 ahead = strchr(e, '@') != NULL;
        f32 head[3];
        if (strncmp(e, "copy ", 5) == 0) e += 5;
        if (++waited < 120) return;
        if (strstr(e, "-1") && (!figureChr(0) || (!netIsActive() && !gevrTpPlayerHasBody()))) return;   /* Bond's body comes after the intro */
        for (; e != NULL; e = strchr(e, ';') ? strchr(e, ';') + 1 : NULL) {
        const char *up = strchr(e, '~'), *next = strchr(e, ';');
        s32 from = taken;
        entity = floor = 0;
        if (sscanf(e, "%d %f %f %d", &entity, &x, &z, &floor) < 3) return;
        if (ahead && vr_mr_head_play(head)) {
            const f32 at[3] = { head[0] + x, 0.0f, head[2] - z };
            f32 house[3];
            gevrHouseLevelFromPlay(at, house);
            x = house[0];
            z = house[2];
        }
        high = up != NULL && (next == NULL || up < next) ? (f32)atof(up + 1) : 0.0f;
        for (i = from; entity == 0 && g_ChrSlots != NULL && i < g_NumChrSlots; i++) {
            ChrRecord *c = &g_ChrSlots[i];
            if (c->model && c->prop && c->prop != g_CurrentPlayer->prop && c->actiontype != ACT_DIE
                && c->actiontype != ACT_DEAD && !(c->chrflags & CHRFLAG_HIDDEN) && !(c->hidden & CHRHIDDEN_REMOVE)
                && (!getenv("GEVR_FIGURE_HAT") || figureHatOff(c)))
                entity = taken = i + 1;
        }
        if (entity < -1) {
            entity = VR_MR_COPY_PLAYER - entity - 2;
        } else if (entity < 0) {
            entity = 0;   /* Bond: once he has his own body (third person builds it after the intro's goes) */
            if (!figureChr(0) || (!netIsActive() && !gevrTpPlayerHasBody())) return;
        } else if (entity == 0) {
            entity = FIGURE_NONE;
        }
        dropped = 1;
        if (entity != FIGURE_NONE && (netIsActive() || copy)) {
            extern PropRecord *gevrMrCopyProp(s32 id, s32 *player);
            s32 player;
            PropRecord *prop = gevrMrCopyProp(entity, &player);
            entity = gevrToyMake(entity, prop, player);
        }
        if (entity != FIGURE_NONE) {
            /* stood on that floor, as a hand puts him down gently (figureLand: one set down
             * over the floor, on furniture, stays there) */
            const f32 house[3] = { x, gevrHouseLevelFloorY(floor) + 0.01f + high, z };
            f32 play[3];
            gevrHouseLevelToPlay(house, play);
            if (high > 0.0f) {
                sysLogPrintf(LOG_NOTE, "figures test: %s %d let go %.1f m over house %.2f %.2f (slot %d)", figureName(entity), entity,
                             high, x, z, vr_mr_fig_test_let_go(entity, play));
            } else
            sysLogPrintf(LOG_NOTE, "figures test: drop %s %d over house %.2f %.2f (slot %d)", figureName(entity), entity, x, z,
                         vr_mr_room_test_drop(entity, entity == 0, play, g_gevrStereo != 0));
        }
        }
        return;
    }
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) if (s_fig[i].landed) break;
    if (i == VR_MR_ROOM_MAX_ACTORS) return;
    if (!watched && getenv("GEVR_FIGURE_WATCH") && sscanf(getenv("GEVR_FIGURE_WATCH"), "%f %f %d", &x, &z, &floor) >= 2) {
        ChrRecord *chr = figureChr(s_fig[i].entity);
        const f32 house[3] = { x, gevrHouseLevelFloorY(floor), z };
        f32 world[3];
        watched = 1;
        gevrHouseToWorld(gevrHouseLevelPlace(), house, world);
        if (chr)
            sysLogPrintf(LOG_NOTE, "figures test: watch at %.0f %.0f %.0f %.0f", world[0], world[1], world[2],
                         atan2f(-(chr->prop->pos.x - world[0]), chr->prop->pos.z - world[2]) * (180.0f / M_PI_F));
    }
    /* the PC can't aim at a hat: knocked off as chraction.c's hat shot does, a second after he lands */
    if (!hatOff && getenv("GEVR_FIGURE_HAT") && (since += dt) > 1.0f) {
        ChrRecord *chr = figureChr(s_fig[i].entity);
        hatOff = 1;
        since = 0.0f;
        if (chr && figureHatOff(chr)) {
            propobjSetDropped(chr->handle_positiondata_hat, DROPTYPE_HAT);
            chr->hidden |= CHRHIDDEN_DROP_HELD_ITEMS;
            sysLogPrintf(LOG_NOTE, "figures test: guard %d's hat knocked off", s_fig[i].entity);
        }
    }
    if (!getenv("GEVR_FIGURE_BACK")) return;
    since += dt;
    if (since < (f32)atof(getenv("GEVR_FIGURE_BACK"))) return;
    backDone = 1;
    sysLogPrintf(LOG_NOTE, "figures test: %s %d put back on the table", figureName(s_fig[i].entity), s_fig[i].entity);
    vr_mr_room_release(i);
}

/* gevrMrRoomTick, after the hands: each plucked figure into the house as he lands, his pose
 * out of it while there, home when let go */
void gevrHouseFiguresTick(f32 dt)
{
    s32 i;
    if (!gevrHouseLevelFigures()) return;
    figuresTest(dt);
    for (i = 0; i < VR_MR_ROOM_MAX_ACTORS; i++) {
        Figure *f = &s_fig[i];
        GevrMrRoomActor a;
        ChrRecord *chr;
        coord3d at;
        StandTile *stan;
        s32 dead, have = vr_mr_room_get_actor(i, &a);
        f32 world[3], play[3], yaw, facing;
        /* let go of, or another took the slot: back on the table */
        if (f->entity != FIGURE_NONE && (!have || a.entityId != f->entity)) figureHome(i);
        if (!have) continue;
        chr = figureChr(a.entityId);
        if (!chr && a.entityId == 0) continue;   /* Bond between bodies (the intro's goes, third person's comes) */
        if (!chr) {
            vr_mr_room_release(i);
            figureForget(f);
            continue;
        }
        dead = figureDead(a.entityId, chr);
        if (a.state == VR_MR_ROOM_ACTOR_HELD || a.state == VR_MR_ROOM_ACTOR_FALLING) {
            f->landed = 0;   /* picked up again: still until he lands */
            continue;
        }
        if (!f->landed) {
            /* a body carried about stays vr_mr.cpp's, and goes after a while; one stood on a palm
             * waits there, still, until he is put on the floor */
            if (dead && a.entityId != 0 && (f->deadFor += dt) > 12.0f) {
                vr_mr_room_release(i);
                figureForget(f);
            } else if (!dead && !a.onPalm) {
                figureLand(i, &a, chr);
            }
            continue;
        }
        if (a.entityId != 0 && (chr->hidden & CHRHIDDEN_REMOVE)) {
            vr_mr_room_release(i);
            figureForget(f);
            continue;
        }
        /* the pose: where he stands, the way his body faces (Bond's turns with his aim) */
        figureWhere(a.entityId, chr, &at, &stan, &facing);
        world[0] = at.x; world[1] = chr->ground; world[2] = at.z;
        figureToPlay(world, a.entityId == 0 ? g_CurrentPlayer->field_1280 * (M_PI_F / 180.0f) : getsubroty(chr->model),
                     play, &yaw);
        vr_mr_room_set_real_pose(i, play, yaw, dead);
        if (dead && a.entityId != 0) {
            f->deadFor += dt;
            if (f->deadFor > 12.0f) {   /* the body has had its fall; the slot is free again */
                vr_mr_room_release(i);
                figureForget(f);
            }
        }
        if (++f->logTicks % 120 == 0) {
            f32 house[3];
            gevrHouseFromWorld(gevrHouseLevelPlace(), world, house);
            sysLogPrintf(LOG_NOTE, "figures: %s %d at house %.2f %.2f %.2f, action %d%s; Bond's health %.3f",
                         figureName(a.entityId), a.entityId, house[0], house[1], house[2], (s32)chr->actiontype,
                         dead ? ", dead" : "", g_CurrentPlayer ? g_CurrentPlayer->bondhealth : -1.0f);
        }
    }
}

/*
 * The figures out of the table on the game's ragdoll (owner, 2026-12-21: "ragdoll while plucked
 * with grip but if placed on other hand or surface gently, they stand up and play animations
 * like normal. if they get dropped then they go ragdoll until they are placed up right nicely";
 * "We need to be reusing all these systems and all this code"). Each of vr_mr.cpp's figure
 * slots held or let go is one body of gevr_ragdoll.c in this house's world, made from his figure
 * posed where the slot has him (chr.c gevrMrFigureBodyMake): held, its collar pulled to the
 * pinch; let go, it falls on with the hand's speed onto the house's floors and furniture. Solo,
 * online and a spectator's alike, one body per figure, kept as he goes from hand to toy to hand.
 * Its pose goes back to vr_mr.cpp each tick (vr_mr_figure_body); standing (put down upright
 * and gently) or gone, the body goes, and the live figure is drawn standing instead.
 */
#define FIGURE_BODIES VR_MR_COPY_SLOTS
#define FIGURE_THROW_MPS 6.0f   /* the fastest a figure leaves the hand, in the room's metres a second */

#define FIGURE_FADE_S 0.5f      /* one who gets up on the table's level goes back to it so */

typedef struct FigureBody {
    s32 entity;       /* vr_mr.cpp's entity id, valid with serial */
    unsigned serial;  /* gevr_ragdoll.c's body, 0 none */
    s32 held;         /* held last tick */
    s32 rising;       /* getting up (gevr_ragdoll_rise.c) */
    f32 going;        /* up, and fading back to where he came from: seconds of it */
} FigureBody;

static FigureBody s_body[FIGURE_BODIES];

extern PropRecord *gevrMrFigureProp(s32 entity);   /* chr.c */
extern unsigned gevrMrFigureBodyMake(PropRecord *prop, const f32 world[3], f32 worldYaw, s32 room, f32 gravity);
extern int gevrRagdollFigureHold(unsigned serial, const float collar[3], const float *yaw, float dt);
extern void gevrRagdollFigureLetGo(unsigned serial, float maxSpeed);
extern int gevrRagdollFigurePose(unsigned serial, float feet[3], float head[3], float *yaw, float up[3], int *still);
extern void gevrRagdollFigureFade(unsigned serial, float solid);
extern void gevrRagdollFigureRemove(unsigned serial);
extern int gevrRagdollFigureRise(unsigned serial, const float at[3], float yaw);
extern int gevrRagdollFigureRising(unsigned serial, const float at[3], float yaw, int ticks60, int centre, float feet[3], float *faces);
extern int gevrRagdollFigureLies(unsigned serial, float hips[3], float *yaw);

static FigureBody *figureBodyOf(s32 entity)
{
    s32 i;
    for (i = 0; i < FIGURE_BODIES; i++)
        if (s_body[i].serial && s_body[i].entity == entity) return &s_body[i];
    return NULL;
}

static void figureBodyRemove(FigureBody *b)
{
    if (b->serial) gevrRagdollFigureRemove(b->serial);
    memset(b, 0, sizeof(*b));
}

static void figurePlayToWorld(const f32 play[3], f32 world[3])
{
    f32 house[3];
    gevrHouseLevelFromPlay(play, house);
    gevrHouseToWorld(gevrHouseLevelPlace(), house, world);
}

static void figureWorldToPlay(const f32 world[3], f32 play[3])
{
    f32 house[3];
    gevrHouseFromWorld(gevrHouseLevelPlace(), world, house);
    gevrHouseLevelToPlay(house, play);
}

/*
 * What the bodies land on besides the house's own floors, walls and furniture (owner,
 * 2026-12-21: "fallback to table, floor and palms only but either way also the map itself
 * should provide a surface for the ragdoll toy models to fall and be placed onto too", then:
 * "All of its surfaces, all of its geometry should interact with the rag dolls, just like their
 * level does in normal non diorama mode with ragdols on"): each open palm a thin box, and the
 * level shown on the table: the level's own ragdoll collision (floors, walls, ceilings, terrain,
 * its doors and objects), scaled and placed as the table shows it each tick, solid only where
 * the table shows it (pdphysLevelViewSet).
 */
#define FIGURE_PALM_HALF_M   0.05f   /* a palm's square */
#define FIGURE_PALM_THICK_M  0.005f

extern int gevrRagdollFigureBox(int which, const float centre[3], const float rot[4], const float half[3],
                                const int *rooms, int numrooms, float dt);
extern int gevrRagdollFigureLevel(const float levelAt[3], const float houseAt[3], const float rot[4], float scale,
                                  const int *rooms, int numrooms, const float clip[10], float dt);
extern f32 g_GlobalTimerDelta;
extern s32 g_ClockTimer;

static s32 figureRooms(const GevrHouseStanPlace *pl, int *rooms)
{
    s32 n = 0;
    while (n < pl->rooms && pl->firstRoom + n < MAXROOMCOUNT && n < 64) { rooms[n] = pl->firstRoom + n; n++; }
    return n;
}

/* a level spot in the house's world, through the table: 0 with no Diorama */
static s32 figureLevelToWorld(const f32 level[3], f32 world[3])
{
    f32 play[3];
    if (!vr_mr_world_to_play(level, play)) return 0;
    figurePlayToWorld(play, world);
    return 1;
}

/* the table's map from the level to the house's world at a level spot: where it lands, the
 * level's axes there (unit columns, house world: row major) and the house units to a level unit */
static s32 figureLevelMap(const f32 at[3], f32 origin[3], f32 basis[9], f32 *scale)
{
    const f32 d = 1000.0f;
    s32 i, k;
    f32 len[3];
    if (!figureLevelToWorld(at, origin)) return 0;
    for (i = 0; i < 3; i++) {
        f32 p[3] = { at[0], at[1], at[2] }, w[3];
        p[i] += d;
        if (!figureLevelToWorld(p, w)) return 0;
        len[i] = 0.0f;
        for (k = 0; k < 3; k++) { basis[k * 3 + i] = (w[k] - origin[k]) / d; len[i] += basis[k * 3 + i] * basis[k * 3 + i]; }
        len[i] = sqrtf(len[i]);
        if (len[i] < 1e-6f) return 0;
        for (k = 0; k < 3; k++) basis[k * 3 + i] /= len[i];
    }
    *scale = len[0];
    return 1;
}

/* a rotation matrix (row major) to a quaternion (x, y, z, w) */
static void figureQuat(const f32 m[9], f32 q[4])
{
    const f32 tr = m[0] + m[4] + m[8];
    f32 s, l;
    s32 i;
    if (tr > 0.0f) {
        s = sqrtf(tr + 1.0f) * 2.0f;
        q[3] = 0.25f * s; q[0] = (m[7] - m[5]) / s; q[1] = (m[2] - m[6]) / s; q[2] = (m[3] - m[1]) / s;
    } else if (m[0] > m[4] && m[0] > m[8]) {
        s = sqrtf(1.0f + m[0] - m[4] - m[8]) * 2.0f;
        q[3] = (m[7] - m[5]) / s; q[0] = 0.25f * s; q[1] = (m[1] + m[3]) / s; q[2] = (m[2] + m[6]) / s;
    } else if (m[4] > m[8]) {
        s = sqrtf(1.0f + m[4] - m[0] - m[8]) * 2.0f;
        q[3] = (m[2] - m[6]) / s; q[0] = (m[1] + m[3]) / s; q[1] = 0.25f * s; q[2] = (m[5] + m[7]) / s;
    } else {
        s = sqrtf(1.0f + m[8] - m[0] - m[4]) * 2.0f;
        q[3] = (m[3] - m[1]) / s; q[0] = (m[2] + m[6]) / s; q[1] = (m[5] + m[7]) / s; q[2] = 0.25f * s;
    }
    l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (i = 0; i < 4; i++) q[i] /= l;
}

/* the level shown on the table, placed as the table shows it now */
static void figureLevel(const GevrHouseStanPlace *pl, f32 dt)
{
    f32 at[3], origin[3], basis[9], scale, q[4], clip[10], det;
    int rooms[64];
    /* solid where the renderer draws the level: the cutaway's square, bottom to top, the
     * dollhouse cut */
    if (!vr_mr_diorama_solid(clip)) { gevrRagdollFigureLevel(NULL, NULL, NULL, 0.0f, NULL, 0, NULL, 0.0f); return; }
    at[0] = clip[0]; at[1] = clip[7]; at[2] = clip[1];
    if (!figureLevelMap(at, origin, basis, &scale)) { gevrRagdollFigureLevel(NULL, NULL, NULL, 0.0f, NULL, 0, NULL, 0.0f); return; }
    det = basis[0] * (basis[4] * basis[8] - basis[5] * basis[7]) - basis[1] * (basis[3] * basis[8] - basis[5] * basis[6])
        + basis[2] * (basis[3] * basis[7] - basis[4] * basis[6]);
    if (det < 0.5f) { gevrRagdollFigureLevel(NULL, NULL, NULL, 0.0f, NULL, 0, NULL, 0.0f); return; }   /* not a turn */
    figureQuat(basis, q);
    gevrRagdollFigureLevel(at, origin, q, scale, rooms, figureRooms(pl, rooms), clip, dt);
}

/* each open palm a thin box under the hand, facing the palm */
static void figurePalms(const GevrHouseStanPlace *pl, f32 dt)
{
    s32 h;
    for (h = 0; h < 2; h++) {
        f32 c[3], n[3], below[3], above[3], wc[3], wa[3], wn[3], q[4], len;
        int rooms[64];
        const f32 cm = gevrHousePlaceCm(pl);
        const f32 half[3] = { FIGURE_PALM_HALF_M * cm, FIGURE_PALM_THICK_M * cm, FIGURE_PALM_HALF_M * cm };
        s32 k;
        if (!vr_mr_palm_pose(h, c, n)) { gevrRagdollFigureBox(h, NULL, NULL, NULL, NULL, 0, 0.0f); continue; }
        for (k = 0; k < 3; k++) { below[k] = c[k] - n[k] * FIGURE_PALM_THICK_M; above[k] = c[k] + n[k] * 0.1f; }
        figurePlayToWorld(below, wc);
        figurePlayToWorld(above, wa);
        for (k = 0; k < 3; k++) wn[k] = wa[k] - wc[k];
        len = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
        if (len < 1e-6f) { gevrRagdollFigureBox(h, NULL, NULL, NULL, NULL, 0, 0.0f); continue; }
        for (k = 0; k < 3; k++) wn[k] /= len;
        /* the box's up (0, 1, 0) turned on to the palm's normal */
        q[0] = wn[2]; q[1] = 0.0f; q[2] = -wn[0]; q[3] = 1.0f + wn[1];
        len = sqrtf(q[0] * q[0] + q[2] * q[2] + q[3] * q[3]);
        if (len < 1e-6f) { q[0] = 1.0f; q[1] = q[2] = q[3] = 0.0f; } else for (k = 0; k < 4; k++) q[k] /= len;
        gevrRagdollFigureBox(h, wc, q, half, rooms, figureRooms(pl, rooms), dt);
    }
}

/* the palms and the table's level while any body is about; none else */
static void figureSurfaces(const GevrHouseStanPlace *pl, s32 any)
{
    f32 dt = g_GlobalTimerDelta / 60.0f;
    if (!any || pl == NULL) {
        gevrRagdollFigureBox(0, NULL, NULL, NULL, NULL, 0, 0.0f);
        gevrRagdollFigureBox(1, NULL, NULL, NULL, NULL, 0, 0.0f);
        gevrRagdollFigureLevel(NULL, NULL, NULL, 0.0f, NULL, 0, NULL, 0.0f);
        return;
    }
    if (dt < 0.004f) dt = 0.004f;
    if (dt > 0.05f) dt = 0.05f;
    figurePalms(pl, dt);
    figureLevel(pl, dt);
}

/* a stage's load (chr.c gevrMrStageReset): its ragdolls went with it */
void gevrHouseFigureBodiesForget(void)
{
    memset(s_body, 0, sizeof(s_body));
}

/* he has lain long enough: he gets up where he is (vr_mr.cpp vr_mr_fig_rise says on what) */
static void figureRise(FigureBody *b, s32 slot)
{
    f32 hips[3], play[3], at[3], yaw, pyaw, world[3], wyaw;
    s32 entity;
    if (!gevrRagdollFigureLies(b->serial, hips, &yaw)) return;
    figureToPlay(hips, yaw, play, &pyaw);
    slot = vr_mr_fig_rise(slot, play, pyaw);
    if (vr_mr_figure_state(slot, &entity, NULL, at, &pyaw) != VR_MR_FIG_RISE || entity != b->entity) return;
    figureToWorld(at, pyaw, world, &wyaw);
    if (gevrRagdollFigureRise(b->serial, world, wyaw)) {
        b->rising = 1;
        b->going = 0.0f;
    } else {
        figureBodyRemove(b);   /* no such animation (a hack's table): he is on his feet at once */
        if (!vr_mr_fig_risen(slot, at, pyaw)) vr_mr_copy_release(slot);
    }
}

/* a tick of it. FALSE when his body is done with: he stands there himself, or has gone back */
static s32 figureRising(FigureBody *b, s32 slot, const f32 feet[3], f32 yaw)
{
    f32 world[3], wyaw, up[3], upyaw, play[3], pyaw;
    s32 done;
    figureToWorld(feet, yaw, world, &wyaw);
    done = gevrRagdollFigureRising(b->serial, world, wyaw, g_ClockTimer, slot < 2, up, &upyaw);
    if (done == 0) return TRUE;
    if (done > 0 && b->going <= 0.0f) {
        figureToPlay(up, upyaw, play, &pyaw);
        if (vr_mr_fig_risen(slot, play, pyaw)) return FALSE;
    }
    b->going += g_ClockTimer / 60.0f;
    gevrRagdollFigureFade(b->serial, 1.0f - b->going / FIGURE_FADE_S);
    if (done > 0 && b->going < FIGURE_FADE_S) return TRUE;
    sysLogPrintf(LOG_NOTE, "figures: %s %d is up and goes back", figureName(b->entity), b->entity);
    vr_mr_copy_release(slot);
    return FALSE;
}

/* chr.c gevrMrRoomTick, each tick after the hands (and whenever the Diorama is off: then the
 * slots are empty and the bodies go) */
void gevrHouseFigureBodies(void)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    s32 keep[FIGURE_BODIES] = { 0 };
    s32 slot, i;
    if (!gevrHouseLevelFigures() || pl == NULL) {
        /* no house to fall in: no toys (a held one hangs from the hand, vr_mr.cpp) */
        for (slot = 0; slot < VR_MR_COPY_SLOTS; slot++)
            if (vr_mr_figure_state(slot, NULL, NULL, NULL, NULL) == VR_MR_FIG_FREE) vr_mr_copy_release(slot);
        for (i = 0; i < FIGURE_BODIES; i++) figureBodyRemove(&s_body[i]);
        figureSurfaces(pl, 0);
        return;
    }
    for (slot = 0; slot < VR_MR_COPY_SLOTS; slot++) {
        s32 entity = -1, still = 0;
        f32 collar[3], feet[3], yaw = 0.0f;
        const s32 st = vr_mr_figure_state(slot, &entity, collar, feet, &yaw);
        const s32 fresh = vr_mr_figure_take_fresh(slot);
        FigureBody *b;
        f32 wf[3], wh[3], wu[3], wyaw, tip[3], pf[3], ph[3], pt[3], pu[3], pyaw, len;
        if (st != VR_MR_FIG_HELD && st != VR_MR_FIG_FREE && st != VR_MR_FIG_RISE) continue;
        b = figureBodyOf(entity);
        if (st == VR_MR_FIG_RISE) {
            if (b == NULL || !b->rising) vr_mr_copy_release(slot);
            else keep[b - s_body] = figureRising(b, slot, feet, yaw);
            continue;
        }
        if (b != NULL && (fresh || b->rising)) {
            figureBodyRemove(b);   /* plucked anew, or as he got up: his old body (a toy of him) goes */
            b = NULL;
        }
        if (b == NULL) {
            PropRecord *prop = gevrMrFigureProp(entity);
            f32 world[3], worldYaw;
            for (i = 0; i < FIGURE_BODIES && s_body[i].serial; i++) {}
            if (prop == NULL || i == FIGURE_BODIES) {
                if (st == VR_MR_FIG_FREE) vr_mr_copy_release(slot);
                continue;
            }
            figureToWorld(feet, yaw, world, &worldYaw);
            s_body[i].serial = gevrMrFigureBodyMake(prop, world, worldYaw, pl->firstRoom, gevrHousePlaceCm(pl) / 100.0f);
            if (!s_body[i].serial) {
                if (st == VR_MR_FIG_FREE) vr_mr_copy_release(slot);
                continue;   /* held, he hangs from the hand as he is */
            }
            s_body[i].entity = entity;
            s_body[i].held = 0;
            b = &s_body[i];
            gevrHouseFiguresUse();   /* the house's surfaces and the bodies' walls */
        }
        keep[b - s_body] = 1;
        if (st == VR_MR_FIG_HELD) {
            f32 w[3], at[3], heading;
            figurePlayToWorld(collar, w);
            figureToWorld(feet, yaw, at, &heading);   /* his heading, the hand's turn (vr_mr_figure_state) */
            /* only while the physics steps: with the clock stopped each frame's pull would add up,
             * and he would be flung as it runs again */
            if (g_ClockTimer > 0) gevrRagdollFigureHold(b->serial, w, &heading, g_ClockTimer / 60.0f);
            b->held = 1;
        } else if (b->held) {
            gevrRagdollFigureLetGo(b->serial, FIGURE_THROW_MPS * gevrHousePlaceCm(pl));
            b->held = 0;
        }
        if (!gevrRagdollFigurePose(b->serial, wf, wh, &wyaw, wu, &still)) {
            figureBodyRemove(b);
            keep[b - s_body] = 0;
            if (st == VR_MR_FIG_FREE) vr_mr_copy_release(slot);
            continue;
        }
        figureToPlay(wf, wyaw, pf, &pyaw);
        figureWorldToPlay(wh, ph);
        for (i = 0; i < 3; i++) tip[i] = wf[i] + wu[i] * 100.0f;
        figureWorldToPlay(tip, pt);
        for (i = 0; i < 3; i++) pu[i] = pt[i] - pf[i];
        len = sqrtf(pu[0] * pu[0] + pu[1] * pu[1] + pu[2] * pu[2]);
        for (i = 0; i < 3; i++) pu[i] = len > 1e-6f ? pu[i] / len : (i == 1);
        vr_mr_figure_body(slot, pf, ph, pu, pyaw, still);
        /* lying still a while, he gets up again (vr_mr.cpp) */
        if (st == VR_MR_FIG_FREE && vr_mr_toy_rested(slot, g_ClockTimer / 60.0f)) {
            figureRise(b, slot);
            if (!b->serial) keep[b - s_body] = 0;
        }
    }
    for (i = 0; i < FIGURE_BODIES; i++)
        if (s_body[i].serial && !keep[i]) figureBodyRemove(&s_body[i]);
    {
        s32 any = 0;
        for (i = 0; i < FIGURE_BODIES; i++) any |= s_body[i].serial != 0;
        figureSurfaces(pl, any);
    }
}

/*
 * A sound at pos in the figures' room is heard by the player, who stands there, not by Bond, whom
 * the game listens with a level away (gevr_sndpath.c): where the player's head is in the room's
 * world and which way it looks. 0 for any other sound, and with no Diorama.
 */
s32 gevrHouseFigureListener(const f32 pos[3], f32 at[3], f32 fwd[3], f32 up[3])
{
    const GevrHouse *h = gevrHouseLevelFigures() && gevrHouseLevelUsed() ? gevrHouseLevelHouse() : NULL;
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    f32 head[3], house[3], f[3], u[3], tip[3], x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    s32 r, k;
    if (h == NULL || pl == NULL || !vr_mr_diorama_active() || !vr_mr_head_play(head) || !vr_mr_head_play_basis(f, u)) return 0;
    for (r = 0; r < h->roomCount; r++)
        for (k = 0; k < h->rooms[r].polyCount; k++) {
            const f32 *c = h->rooms[r].poly[k];
            if (c[0] < x0) x0 = c[0];
            if (c[0] > x1) x1 = c[0];
            if (c[1] < z0) z0 = c[1];
            if (c[1] > z1) z1 = c[1];
        }
    gevrHouseFromWorld(pl, pos, house);
    if (house[0] < x0 - 1.0f || house[0] > x1 + 1.0f || house[2] < z0 - 1.0f || house[2] > z1 + 1.0f) return 0;
    figurePlayToWorld(head, at);
    for (k = 0; k < 3; k++) tip[k] = head[k] + f[k];
    figurePlayToWorld(tip, fwd);
    for (k = 0; k < 3; k++) tip[k] = head[k] + u[k];
    figurePlayToWorld(tip, up);
    for (k = 0; k < 3; k++) {
        fwd[k] = (fwd[k] - at[k]) / gevrHousePlaceCm(pl);
        up[k] = (up[k] - at[k]) / gevrHousePlaceCm(pl);
    }
    return 1;
}

/* world cm in the figures' house -> play-space metres (row vectors, v' = v * M): the house's
 * world (GEVR_HOUSE_FIGURE_CM to the metre) laid on the real room's floor as its scan is */
static s32 figuresWorldToPlay(Mtxf *out)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    const f32 zero[3] = { 0.0f, 0.0f, 0.0f };
    f32 p0[3], e[3], pe[3], per;
    s32 k, j;
    if (!gevrHouseLevelFigures() || pl == NULL) return 0;
    per = 1.0f / gevrHousePlaceCm(pl);
    gevrHouseLevelToPlay(zero, p0);
    for (k = 0; k < 3; k++) {
        e[0] = e[1] = e[2] = 0.0f;
        e[k] = 1.0f;
        gevrHouseLevelToPlay(e, pe);
        for (j = 0; j < 3; j++) out->m[k][j] = (pe[j] - p0[j]) * per;
        out->m[k][3] = 0.0f;
    }
    for (j = 0; j < 3; j++)
        out->m[3][j] = p0[j] - (pl->origin[0] * out->m[0][j] + pl->origin[1] * out->m[1][j] + pl->origin[2] * out->m[2][j]);
    out->m[3][3] = 1.0f;
    return 1;
}

/*
 * The loose objects in the figures' house: a guard's gun dropped as he died, a hat shot off his
 * head, a grenade thrown there. The game's own: they fall and land on the house's tiles with
 * its projectile rules. Drawn as the level draws an object (propobj.c: its matrix with its place
 * through the view, modelUpdateRelationsQuick for its parts, sub_GAME_7F04AC20's two passes),
 * through view, unfogged as the room's figures are. Returns how many; logs where they lie.
 */
extern void sub_GAME_7F04AC20(PropRecord *prop, ModelRenderData *mrData, s32 arg2);
extern ModelRenderData D_80031FD0;
extern s32 gevrHouseFurnitureProp(PropRecord *prop);   /* gevr_house_setup.c */

/* What lies in the house's rooms: their own prop lists (chrprop.c chrpropRegisterRoom), not the
 * level's whole active list each frame (review R7). A prop in several rooms comes once, from the
 * first room it lies in. */
typedef struct FigureProps { s32 room, chunk, slot; } FigureProps;

static PropRecord *figuresNextProp(FigureProps *it)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    if (!pl || RoomPropListBlockIndices == NULL || RoomPropListBlocks == NULL) return NULL;
    while (it->room < pl->firstRoom + pl->rooms && it->room < MAXROOMCOUNT) {
        if (it->chunk == -2) {
            it->chunk = RoomPropListBlockIndices[it->room];
            it->slot = 0;
        }
        while (it->chunk >= 0) {
            while (it->slot < 15) {
                const s32 propnum = RoomPropListBlocks[it->chunk].propnums[it->slot++];
                if (propnum >= 0 && propnum < MAX_PROPS && g_Props[propnum].rooms[0] == it->room) return &g_Props[propnum];
            }
            it->chunk = RoomPropListBlocks[it->chunk].propnums[15];
            it->slot = 0;
        }
        it->room++;
        it->chunk = -2;
    }
    return NULL;
}

static Gfx *figuresDrawObjects(Gfx *gdl, Mtxf *view, s32 log, s32 *drawn)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    FigureProps it = { pl ? pl->firstRoom : MAXROOMCOUNT, -2, 0 };
    PropRecord *prop;
    for (prop = figuresNextProp(&it); prop != NULL; prop = figuresNextProp(&it)) {
        ObjectRecord *obj = prop->obj;
        Model *model;
        RenderPosView *saved;
        Mtxf at, *mtxs;
        u32 flags;
        s32 pass;
        if ((prop->type != PROP_TYPE_OBJ && prop->type != PROP_TYPE_WEAPON) || prop->parent != NULL || obj == NULL
            || (model = obj->model) == NULL || model->obj == NULL || !gevrHouseLevelIsRoom(prop->rooms[0])
            || gevrHouseFurnitureProp(prop))   /* the real furniture is seen instead */
            continue;
        mtxs = dynAllocate(model->obj->numMatrices * sizeof(Mtxf));
        if (mtxs == NULL) break;
        saved = model->render_pos;
        flags = prop->flags;
        model->render_pos = (RenderPosView *)mtxs;
        matrix_4x4_copy(&obj->mtx, &at);
        matrix_4x4_set_position(&obj->runtime_pos, &at);
        matrix_4x4_multiply_homogeneous(view, &at, mtxs);
        modelUpdateRelationsQuick(model, model->obj->RootNode);
        prop->flags |= PROPFLAG_ONSCREEN;
        for (pass = 0; pass < 2; pass++) {
            ModelRenderData rd = D_80031FD0;
            rd.flags = pass ? 2 : 1;
            rd.zbufferenabled = 1;
            rd.PropType = 9;
            rd.envcolour.word = 0;
            {
                /* #441: no floor shade on a model Bean draws (propobj.c gevrFloorShade) */
                rgba_u8 shade = gevrFloorShade(&obj->shadecol, model->obj);

                rd.fogcolour.word = ((u32)shade.rgba[0] << 24) | ((u32)shade.rgba[1] << 16)
                                  | ((u32)shade.rgba[2] << 8) | shade.rgba[3];
            }
            rd.gdl = gdl;
            sub_GAME_7F04AC20(prop, &rd, pass);   /* the second pass turns its matrices into the GPU's */
            gdl = rd.gdl;
        }
        prop->flags = flags;
        model->render_pos = saved;
        (*drawn)++;
        if (log) {
            f32 house[3];
            gevrHouseFromWorld(gevrHouseLevelPlace(), prop->pos.f, house);
            sysLogPrintf(LOG_NOTE, "figures' room: a %s at house %.2f %.2f %.2f",
                         prop->type == PROP_TYPE_WEAPON ? "gun" : obj->type == PROPDEF_HAT ? "hat" : "thing",
                         house[0], house[1], house[2]);
        }
    }
    return gdl;
}

/*
 * The room pass's part for the figures' house (chr.c gevrMrRoomRender, after the figures): what
 * lies in the house's rooms beside the level, which the level's own pass never draws, through
 * the house's world laid on the real floor (playToView: vr_mr_room_space_to_view_mtx at one
 * unit a metre). The bodies with Ragdolls on, the loose objects and the marks on its surfaces
 * (owner, 2026-12-05: a guard shot in the room vanished as he died; his hat, his gun and his
 * blood were not there).
 */
Gfx *gevrHouseFiguresRoomDraw(Gfx *gdl, const f32 playToView[16])
{
    extern Gfx *gevrRagdollRenderRoom(Gfx *gdl, const void *worldToView, int *drawn);
    extern Gfx *gevrHouseMarksDraw(Gfx *gdl, const Mtxf *worldToView, s32 *drawn);
    static s32 lastBodies = -1, lastObjects = -1, lastMarks = -1;
    static u32 draws;
    static s32 nameNext;   /* the count changed: say what each one is on the next draw */
    Mtxf toPlay, view;
    s32 r, c, k, bodies = 0, objects = 0, marks = 0;
    /* nothing has been in it yet: no body, object or mark to draw (review R7) */
    if (!gevrHouseLevelUsed()) return gdl;
    if (!figuresWorldToPlay(&toPlay)) return gdl;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++) {
            f32 sum = 0.0f;
            for (k = 0; k < 4; k++) sum += toPlay.m[r][k] * playToView[k * 4 + c];
            view.m[r][c] = sum;
        }
    gdl = gevrRagdollRenderRoom(gdl, &view, &bodies);
    /* where the objects lie, every couple of seconds (one eye's draw of 240) and on the draw
       after their count changes, so a thing seen only for a moment is named too */
    gdl = figuresDrawObjects(gdl, &view, (++draws % 240) == 0 || nameNext, &objects);
    nameNext = objects != lastObjects;
    /* the blood, bullet holes and scorches on its surfaces (gevr_house_decal.h) */
    gdl = gevrHouseMarksDraw(gdl, &view, &marks);
    if (bodies != lastBodies || objects != lastObjects || marks != lastMarks) {
        lastBodies = bodies;
        lastObjects = objects;
        lastMarks = marks;
        sysLogPrintf(LOG_NOTE, "figures' room pass: %d bodies, %d loose objects, %d marks", bodies, objects, marks);
    }
    return gdl;
}

/* PC play tests (GEVR_FIGURE_ROOMPASS): a flat screen has no room pass, so lv.c runs its
 * figures' part here each frame, the head at the play space's origin, into a list that is
 * thrown away; what it drew goes to the log */
#define FIGURES_TEST_GFX 65536
Gfx *gevrHouseFiguresRoomTest(Gfx *gdl)
{
    static Gfx *scratch;
    static const f32 headAtOrigin[16] = { 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 100, 0, 0, 0, 0, 1 };
    Gfx *end;
    if (g_gevrStereo || !gevrHouseLevelFigures() || !getenv("GEVR_FIGURE_ROOMPASS")) return gdl;
    if (scratch == NULL && (scratch = malloc(FIGURES_TEST_GFX * sizeof(Gfx))) == NULL) return gdl;
    end = gevrHouseFiguresRoomDraw(scratch, headAtOrigin);
    if (end - scratch > FIGURES_TEST_GFX) {
        sysLogPrintf(LOG_ERROR, "figures test: the room pass ran past its list (%d commands)", (s32)(end - scratch));
        abort();
    }
    return gdl;
}
