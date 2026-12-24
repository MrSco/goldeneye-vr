/*
 * Bots online: player slots the host runs, as GoldenEye's own split-screen
 * runs its players, with the controller filled in by an AI instead of a
 * person. The game moves them (MoveBond: walls, doors, steps), fires their
 * guns and judges their shots (the copy's view pass, lv.c gevrViewPass),
 * hurts, kills, respawns and scores them; the net layer sends each as an
 * owner sends its player (net_player_sync.c netSyncSendBotMove), so the
 * other headsets see an ordinary remote player.
 *
 * Perfect Dark's simulants are the model (bot.c): their target choice,
 * reaction time and aim error by difficulty. PD's own netplay runs no
 * simulants online, so the wiring is this port's.
 *
 * A bot's pad is 1.1 Honey's (joy.c gevrSlotPad): stick Y walks, C-left and
 * C-right strafe, Z fires, B opens doors and reloads. Its view is set
 * directly, as PD turns a simulant (bot.c botTick).
 *
 * Personalities (the host's pick per bot, net_core.c netBotPersonality;
 * GE32's EDIT BOT), each PD simulant type's own code where PD has one:
 *  - Normal: PD's GeneralSim, as above.
 *  - Rusher: PD's KazeSim. It attacks on sight, whatever it was fetching
 *    (bot.c: "KazeSims will attack on sight"), from KAZE's distances,
 *    150 to 250 (botcmd.c BOTDISTCFG_KAZE).
 *  - Sniper: PD's distances with the FarSight, 1000 to 2000
 *    (BOTDISTCFG_FARSIGHT), whatever is in hand, and RocketSim's weapon
 *    weighting (botinv.c: extra + 300 down for the kind it favours) given
 *    to the long guns instead of the explosives.
 *  - Camper: PD has none; the nearest is TurtleSim, slow (bot.c
 *    botCalculateMaxSpeed: 3.5 against Normal's 7.6). Armed, it holds the
 *    spot it stands on: PD's distance mode OK in sight, never Advance or
 *    Go to, back to its spot when pushed off, turning to look round.
 *  - Vengeful: PD's VengeSim. Its target is the player who killed it
 *    last, seen or not (bot.c: "Attack the last player who killed the bot").
 */

#include <ultra64.h>
#include <math.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondview.h"
#include "player.h"
#include "gun.h"
#include "gevr_bot.h"
#include "net_game.h"
#include "gevr_ctf.h"
#include "gevr_snd.h"
#include "explosion.h"

extern bool netIsActive(void);
extern bool netIsHost(void);
extern s32 g_gevrStereo;
extern s32 g_ClockTimer;
extern s32 g_GlobalTimer;
extern s32 lvlGetControlsLockedFlag(void);                                       /* lv.c */
extern void gevrBotRespawn(void);       /* bondview2.c */
extern void sysLogPrintf(s32 level, const char *fmt, ...);
extern PadRecord *g_Startpad[];
extern s32 startpadcount;
extern bool netSlotOccupied(int slot);
extern int netPlayerIsSpectator(int slot);   /* a spectator (a dedicated server's seat): nobody to fight or step round */
extern int bondinvHasInvItem(ITEM_IDS item);
extern int bondinvAddInvItem(ITEM_IDS item);
extern s32 get_ammo_count_for_weapon(ITEM_IDS weapon);
extern s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon);
extern PropRecord *chrpropGetActiveTail(void);
extern PropRecord *sub_GAME_7F0B1410(StandTile *tile, f32 x, f32 z, f32 x2, f32 z2, s32 cdtypes);   /* stan.c */
extern void doorsChooseSwingDirection(PropRecord *chrprop, DoorRecord *door);   /* propobj.c */
extern void doorActivate(DoorRecord *door, DOORSTATE state);
extern bool doorIsPadlockFree(DoorRecord *door);                                 /* chrprop.c */
extern bool doorIsClosed(DoorRecord *door);                                      /* propobj.c */
extern void netSendDoorState(ObjectRecord *door, s32 state);                     /* net_core.c */
extern MPSCENARIOS get_scenario(void);
extern bool bondinvIsAliveWithFlag(void);
extern s32 stanTestLineUnobstructed(StandTile **pTile, f32 p_x, f32 p_z, f32 dest_x, f32 dest_z, s32 cdtypes,
                                    f32 unkHeight, f32 unkA, f32 unkB, f32 unkC);
extern f32 stanGetPositionYValue(StandTile *tile, f32 p_x, f32 p_z);
extern void chraiGetCollisionBounds(PropRecord *prop, struct rect4f **polygon, s32 *edges, f32 *arg3, f32 *arg4);

/*
 * Perfect Dark's simulant difficulties (bot.c g_BotDifficulties), NTSC
 * ticks: the reaction (shootdelay: ticks of sight before the first shot),
 * the aim error's range in radians while the target is fresh (unk04, unk08)
 * and the ticks of sight that settle it (unk0c), the error turning adds
 * (unk10), and its floor (unk18). Meat to Dark.
 */
typedef struct GevrBotDifficulty {
    s32 shootdelay;
    f32 errmin, errmax;
    s32 settle;
    f32 turnerr;
    f32 cloakerr;
    f32 errfloor;
} GevrBotDifficulty;

static const GevrBotDifficulty s_difficulties[NET_BOT_DIFF_COUNT] = {
    /* meat */ { 90, 0.26175770163536f,  0.52351540327072f,  600, 10, 0.69802051782608f, 0.34901025891304f },
    /* easy */ { 60, 0.12215359508991f,  0.24430719017982f,  360, 10, 0.49733963608742f, 0.13960410654545f },
    /* norm */ { 30, 0.069802053272724f, 0.13960410654545f,  180, 4,  0.34901025891304f, 0.08725256472826f },
    /* hard */ { 15, 0.026175770908594f, 0.069802053272724f, 90,  2,  0.24430719017982f, 0.034901026636362f },
    /* perf */ { 0,  0,                  0.034901026636362f, 45,  1,  0.17450512945652f, 0 },
    /* dark */ { 0,  0,                  0,                  0,   0,  0.13960410654545f, 0 },
};

/* PD's distance modes (botcmd.c botcmdTickDistMode) */
enum { BOT_DIST_NONE = -1, BOT_DIST_BACKUP, BOT_DIST_OK, BOT_DIST_ADVANCE, BOT_DIST_GOTO };

/* PD's distance configs (botcmd.c g_BotDistConfigs): the closest and farthest
 * a sim attacks from with a weapon of the kind */
enum { BOT_DISTCFG_CLOSE, BOT_DISTCFG_PISTOL, BOT_DISTCFG_DEFAULT, BOT_DISTCFG_SHOOTEXPLOSIVE, BOT_DISTCFG_THROWEXPLOSIVE };
static const f32 s_distconfigs[][2] = {
    { 0, 120 }, { 300, 450 }, { 300, 600 }, { 600, 1200 }, { 450, 700 },
};

/*
 * Perfect Dark's weapon preferences (botinv.c g_AibotWeaponPreferences):
 * the score a sim gives a gun (unk00) and its distance config, taken from
 * the row of PD's own copy of each GoldenEye gun (its classic weapons: PP9i,
 * CC13, KL01313, KF7 Special, ZZT, DMC, AR53, RC-P45) or of PD's gun of the
 * same kind. The critical ammo is the row's criticalammopri. A score of 0:
 * a bot never picks it (mines, the watch's laser, gadgets).
 */
typedef struct GevrBotWeapon {
    u8 score;
    u8 distconfig;
    u8 critical;
} GevrBotWeapon;

static const GevrBotWeapon s_weapons[ITEM_REMOTEMINE + 1] = {
    [ITEM_UNARMED]       = { 13,  BOT_DISTCFG_CLOSE, 0 },
    [ITEM_FIST]          = { 13,  BOT_DISTCFG_CLOSE, 0 },
    [ITEM_KNIFE]         = { 20,  BOT_DISTCFG_CLOSE, 0 },              /* combat knife */
    [ITEM_THROWKNIFE]    = { 20,  BOT_DISTCFG_CLOSE, 0 },
    [ITEM_WPPK]          = { 56,  BOT_DISTCFG_PISTOL, 10 },            /* PP9i */
    [ITEM_WPPKSIL]       = { 52,  BOT_DISTCFG_PISTOL, 10 },            /* Falcon 2 silencer */
    [ITEM_TT33]          = { 56,  BOT_DISTCFG_PISTOL, 10 },            /* CC13 */
    [ITEM_SKORPION]      = { 56,  BOT_DISTCFG_DEFAULT, 10 },           /* KL01313 */
    [ITEM_AK47]          = { 124, BOT_DISTCFG_DEFAULT, 30 },           /* KF7 Special */
    [ITEM_UZI]           = { 116, BOT_DISTCFG_DEFAULT, 30 },           /* ZZT */
    [ITEM_MP5K]          = { 124, BOT_DISTCFG_DEFAULT, 30 },           /* DMC */
    [ITEM_MP5KSIL]       = { 120, BOT_DISTCFG_DEFAULT, 30 },
    [ITEM_SPECTRE]       = { 120, BOT_DISTCFG_DEFAULT, 50 },           /* Cyclone */
    [ITEM_M16]           = { 156, BOT_DISTCFG_DEFAULT, 30 },           /* AR53 */
    [ITEM_FNP90]         = { 164, BOT_DISTCFG_DEFAULT, 40 },           /* RC-P45 */
    [ITEM_SHOTGUN]       = { 140, BOT_DISTCFG_PISTOL, 8 },
    [ITEM_AUTOSHOT]      = { 144, BOT_DISTCFG_PISTOL, 8 },
    [ITEM_SNIPERRIFLE]   = { 28,  BOT_DISTCFG_DEFAULT, 10 },
    [ITEM_RUGER]         = { 68,  BOT_DISTCFG_PISTOL, 8 },             /* DY357 Magnum */
    [ITEM_GOLDENGUN]     = { 180, BOT_DISTCFG_PISTOL, 6 },             /* DY357-LX */
    [ITEM_SILVERWPPK]    = { 60,  BOT_DISTCFG_PISTOL, 10 },
    [ITEM_GOLDWPPK]      = { 180, BOT_DISTCFG_PISTOL, 6 },
    [ITEM_LASER]         = { 112, BOT_DISTCFG_DEFAULT, 0 },
    [ITEM_GRENADELAUNCH] = { 160, BOT_DISTCFG_SHOOTEXPLOSIVE, 1 },      /* rocket launcher's row */
    [ITEM_ROCKETLAUNCH]  = { 160, BOT_DISTCFG_SHOOTEXPLOSIVE, 1 },
    [ITEM_GRENADE]       = { 36,  BOT_DISTCFG_THROWEXPLOSIVE, 2 },
};

/* PD's simulant turn (bot.c botTick): 0.0616 rad, 3.5 degrees, a tick */
#define BOT_TURN_PER_TICK 3.529f
#define BOT_STICK_FULL 70

typedef struct GevrBot {
    OSContPad pad;          /* this frame's controller */
    u16 pressed;            /* the buttons new this frame */
    s32 started;            /* the view below holds the bot's */
    f32 theta, verta;       /* the view the bot wants: degrees, the game's vv_theta/vv_verta */
    s32 stereo;             /* g_gevrStereo, put back after the bot's tick */
    s32 deadticks;          /* 60 Hz ticks since it died */
    GevrBotRoute route;     /* where it is walking */
    s32 routeticks;         /* since the route was planned */
    coord3d goal;           /* the route's end */
    coord3d lastpos;        /* for the stuck check */
    s32 stillticks;         /* walking without getting anywhere */
    s32 doorticks;          /* to the next look for a door on the way */
    DoorRecord *lastdoor;   /* the door it opened last, and when (frame60) */
    s32 lastdoor60;
    DoorRecord *closeddoor; /* the open door it shut out of its way last, and when */
    s32 closeddoor60;
    f32 lastdooropen;       /* how far the door it opened had come, the last tick */
    s32 spawn60;            /* frame60 when it last came into the round (0 at a stage's start) */
    s32 unstickticks;       /* sidestepping out of it */
    s32 unstickdir;
    s32 leafsteps;          /* steps off an open door's leaf in a row at one place */
    PropRecord *skipprop[4];   /* pickups it failed to reach, each passed over a minute */
    s32 skip60[4];
    coord3d leafpos;        /* where the first of them was */
    s32 creepticks;         /* walking ticks since it last got 40 units from creeppos */
    const void *blastlogged;   /* the blast it last logged keeping off */
    coord3d creeppos;
    /* Perfect Dark's aibot fields (bot.c), by the same names */
    s32 frame60;            /* the bot's own clock, 60 Hz ticks */
    s32 queryslot;          /* the player the next sight check is for */
    s8 insight[MAX_PLAYER_COUNT];
    s32 lastseen60[MAX_PLAYER_COUNT];
    f32 distance[MAX_PLAYER_COUNT];
    s32 target;             /* a slot, -1 none */
    s32 targetinsight;
    s32 shootdelaytimer60;
    f32 targetinsighttemperature;
    u32 random3;
    s32 random3ttl60;
    f32 extraanglebase, extraanglerate, extraangle;   /* radians */
    f32 speedtheta;         /* PD's turn speed measure, for the turning error */
    s32 distmode;
    s32 distmodettl60;
    s32 weapon;             /* the gun it wants in hand */
    s32 changeguntimer60;   /* PD's: no change again before this runs out */
    PropRecord *gotoprop;   /* a pickup it is fetching (PD's gotoprop) */
    s32 gotottl60;
    s32 fleettl60;          /* Flag Tag: until it picks a new place to run to */
    s32 lastseenanytarget60;    /* PD's: the last tick a foe was in sight */
    s32 reloadwait60;       /* since its last B for a reload */
    PropRecord *glass;      /* the pane it last shot at (gevrBotBreakGlass), for the log */
    s32 armsticks, dryticks, shots, wildshots, heldnear, heldblocked;   /* gevrBotArmsLog's stretch */
    s32 armslog60;
    s32 fetchwait60;        /* gevrBotFetchesFirst: to its next look for a pickup it can walk to */
} GevrBot;

static GevrBot s_bots[MAX_PLAYER_COUNT];

/* PD's aibot->lastkilledbyplayernum, for VengeSims: who killed each player last
 * (gevrBotNoteKill, bondview2.c's kill), -1 none; a stage's start forgets */
static s8 s_killedby[MAX_PLAYER_COUNT];

/* Per personality (gevr_bot.c's header): the camper's spot, and each bot's
 * reckoning for the log (gevrBotPersonalityLog) */
typedef struct GevrBotHold {
    s32 camped;             /* a camper: its spot is set */
    coord3d camp;           /* where it holds */
    s32 log60;              /* to the next log line */
    f32 farthest;           /* a camper: the farthest it went from its spot, this stretch */
    f32 distsum;            /* the distance to its target in sight, summed over the ticks */
    s32 distn;
    f32 firstdist;          /* the stretch's first and last distance to a target in sight */
    f32 lastdist;
    s32 chased;             /* a vengeful bot: ticks its target was its killer, this stretch */
    coord3d lastpos;        /* where it stood the tick before, */
    s32 lasttarget;         /* and the target it had in sight then (-1 none) */
    f32 toward, away;       /* its own steps toward and away from a target in sight 300 to 1000 off */
} GevrBotHold;

static GevrBotHold s_hold[MAX_PLAYER_COUNT];

/* A stage loaded: the bots start over (their pickups and routes were the last stage's) */
static PropRecord *s_blockdoor[MAX_PLAYER_COUNT];   /* below: the door each player's moves last ran into */
static u32 s_blockdoorframe[MAX_PLAYER_COUNT];

/* gevr_cheat.txt "botsstill" / "botsgo" (bondview2.c): the live bots stand where they are, facing
 * as they were, so a play test's camera in front of one finds it there (test_bot_face_play.py);
 * 2 ("botsfire"): and fire s_fireitem (test_online_tracers_play.py) */
s32 g_gevrBotsStill;
static s32 s_fireitem;

void gevrBotStageLoaded(void)
{
    g_gevrBotsStill = FALSE;
    memset(s_bots, 0, sizeof(s_bots));
    memset(s_killedby, -1, sizeof(s_killedby));
    memset(s_hold, 0, sizeof(s_hold));
    for (s32 i = 0; i < MAX_PLAYER_COUNT; i++) s_hold[i].lasttarget = -1;
    memset(s_blockdoor, 0, sizeof(s_blockdoor));
    gevrBotNavForget();
}

/* The host runs this slot */
static s32 gevrBotRuns(s32 slot)
{
    return slot >= 0 && slot < MAX_PLAYER_COUNT && netIsActive() && netIsHost() &&
           gevrNetSlotIsBot(slot) && gevrNetOwnsSlot(slot) && g_playerPointers[slot] != NULL;
}

/* gevr_cheat.txt "botsfire<N>" (bondview2.c): every bot this machine runs takes item N with 400 of
 * its rounds, stands still, draws it and holds its trigger (gevrBotTick). How many bots */
s32 gevrBotsFire(s32 item, s32 *first)
{
    const s32 was = get_cur_playernum();
    s32 slot, n = 0;

    for (slot = 0; item > ITEM_FIST && item < ITEM_IDS_MAX && slot < MAX_PLAYER_COUNT; slot++)
    {
        if (!gevrBotRuns(slot))
        {
            continue;
        }
        set_cur_player(slot);
        bondinvAddInvItem((ITEM_IDS) item);
        give_cur_player_ammo(get_ptr_item_statistics((ITEM_IDS) item)->AmmoType, 400);
        s_bots[slot].changeguntimer60 = 0;
        if (n++ == 0 && first != NULL)
        {
            *first = slot;
        }
    }
    set_cur_player(was);
    if (n > 0)
    {
        s_fireitem = item;
        g_gevrBotsStill = 2;
    }
    return n;
}

/* joy.c: a bot's controller, for any slot; NULL when the slot is not a bot */
OSContPad *gevrBotPad(s32 slot, u16 *pressed)
{
    if (!gevrBotRuns(slot))
    {
        return NULL;
    }
    if (pressed != NULL)
    {
        *pressed = s_bots[slot].pressed;
    }
    return &s_bots[slot].pad;
}

/* The player's view, and what the game derives from it, as the move tick leaves them */
static void gevrBotSetView(struct player *pl, f32 theta, f32 verta)
{
    while (theta >= 360.0f) theta -= 360.0f;
    while (theta < 0.0f) theta += 360.0f;
    if (verta > 80.0f) verta = 80.0f;
    if (verta < -80.0f) verta = -80.0f;
    pl->vv_theta = theta;
    pl->vv_verta = verta;
    pl->vv_verta360 = verta < 0 ? verta + 360.0f : verta;
    pl->vv_costheta = cosf(theta * (M_PI_F / 180.0f));
    pl->vv_sintheta = sinf(theta * (M_PI_F / 180.0f));
    pl->vv_cosverta = cosf(verta * (M_PI_F / 180.0f));
    pl->vv_sinverta = sinf(verta * (M_PI_F / 180.0f));
    pl->speedtheta = 0.0f;
    pl->speedverta = 0.0f;
    pl->field_488.theta_transform.x = -pl->vv_sintheta;
    pl->field_488.theta_transform.y = 0.0f;
    pl->field_488.theta_transform.z = pl->vv_costheta;
    pl->field_488.applied_view.x = -pl->vv_sintheta * pl->vv_cosverta;
    pl->field_488.applied_view.y = pl->vv_sinverta;
    pl->field_488.applied_view.z = pl->vv_costheta * pl->vv_cosverta;
    pl->field_488.applied_view2.x = pl->vv_sintheta * pl->vv_sinverta;
    pl->field_488.applied_view2.y = pl->vv_cosverta;
    pl->field_488.applied_view2.z = -pl->vv_costheta * pl->vv_sinverta;
}

static u32 s_botRandom = 0x2545F491u;

/* The bots' own numbers: the game's generator is the match's, shared by seed */
static u32 gevrBotRandom(void)
{
    s_botRandom ^= s_botRandom << 13;
    s_botRandom ^= s_botRandom >> 17;
    s_botRandom ^= s_botRandom << 5;
    return s_botRandom;
}

static f32 gevrBotWrap(f32 degrees)
{
    while (degrees >= 180.0f) degrees -= 360.0f;
    while (degrees < -180.0f) degrees += 360.0f;
    return degrees;
}

/* The view turned toward theta (degrees) at the turn rate; the turn left */
static f32 gevrBotTurnTo(GevrBot *bot, f32 theta, f32 rate)
{
    f32 diff = gevrBotWrap(theta - bot->theta);
    f32 step = rate * (g_ClockTimer > 0 ? g_ClockTimer : 1);

    if (diff > step) bot->theta += step;
    else if (diff < -step) bot->theta -= step;
    else bot->theta = theta;
    return diff;
}

/* The heading to a point: the game's theta (forward is -sin, cos in x, z) */
static f32 gevrBotHeading(const coord3d *from, const coord3d *to)
{
    return atan2f(-(to->x - from->x), to->z - from->z) * (180.0f / M_PI_F);
}

/*
 * Walk toward a point with the view where it is: stick Y for the part of the
 * way ahead, C-left/C-right for the part across (the right is -cos, -sin in
 * x, z: radar.c).
 */
static void gevrBotMoveToward(struct player *pl, GevrBot *bot, const coord3d *to, OSContPad *pad)
{
    f32 dx = to->x - pl->prop->pos.x;
    f32 dz = to->z - pl->prop->pos.z;
    f32 len = sqrtf(dx * dx + dz * dz);
    f32 rad = bot->theta * (M_PI_F / 180.0f);
    f32 ahead;
    f32 across;

    if (len < 1.0f)
    {
        return;
    }
    ahead = (dx * -sinf(rad) + dz * cosf(rad)) / len;
    across = (dx * -cosf(rad) + dz * -sinf(rad)) / len;
    if (ahead > 0.2f || ahead < -0.2f)
    {
        s32 stick = (s32)(ahead * BOT_STICK_FULL * 1.4f);

        pad->stick_y = (s8)(stick > BOT_STICK_FULL ? BOT_STICK_FULL : stick < -BOT_STICK_FULL ? -BOT_STICK_FULL : stick);
    }
    if (across > 0.38f) pad->button |= R_CBUTTONS;
    else if (across < -0.38f) pad->button |= L_CBUTTONS;
}

/* A start pad to walk to while there is nothing better (PD's sims roam the
 * same way, to pads, when they have no target: bot.c MA_AIBOTGOTOPOS) */
static s32 gevrBotPickRoam(struct player *pl, GevrBot *bot)
{
    s32 tries;

    for (tries = 0; tries < 4 && startpadcount > 0; tries++)
    {
        PadRecord *roam = g_Startpad[gevrBotRandom() % startpadcount];

        if (roam == NULL || roam->stan == NULL)
        {
            continue;
        }
        if (gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, roam->stan, &roam->pos))
        {
            bot->goal = roam->pos;
            bot->routeticks = 0;
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * The side of an open door's leaf its last moves ran into (bondview2.c
 * gevrBotNoteBlockingDoor), as a sidestep: 0 left, 1 right (the
 * gevrBotUnstick convention). -1 when it is not held by an open leaf.
 */
static s32 gevrBotOpenLeafSide(s32 slot, struct player *pl, GevrBot *bot)
{
    PropRecord *doorprop = s_blockdoor[slot];
    DoorRecord *door;
    struct rect4f *polygon = NULL;
    s32 edges = 0;
    f32 unused1;
    f32 unused2;
    f32 cx = 0.0f;
    f32 cz = 0.0f;
    f32 rad = bot->theta * (M_PI_F / 180.0f);
    s32 i;

    if (doorprop == NULL || (u32)g_GlobalTimer - s_blockdoorframe[slot] >= 30 || doorprop->type != PROP_TYPE_DOOR
        || (door = doorprop->door) == NULL || doorIsClosed(door) || door->openstate == DOORSTATE_CLOSING)
    {
        return -1;
    }
    chraiGetCollisionBounds(doorprop, &polygon, &edges, &unused1, &unused2);
    if (polygon == NULL || edges <= 0)
    {
        return -1;
    }
    for (i = 0; i < edges; i++)
    {
        cx += polygon->points[i].f[0];
        cz += polygon->points[i].f[1];
    }
    cx = cx / edges - pl->prop->pos.x;
    cz = cz / edges - pl->prop->pos.z;
    /* as gevrBotAvoidPlayers: away from it */
    return cx * -cosf(rad) + cz * -sinf(rad) > 0.0f ? 0 : 1;
}

/*
 * Pickups a bot set out for and did not reach (its time ran out, or an open
 * door's leaf held it at one place): each passed over for a minute. Surface
 * II's gun up on the hill above the antenna drew unarmed bots again and
 * again, never reached (test_ctf_bot_arms.py, 2026-12-16).
 */
/* and every bot passes one over for two minutes once any has failed it:
 * each found the same unreachable gun for itself, a minute unarmed apiece */
static PropRecord *s_unreached[8];
static u32 s_unreachedframe[8];
#define BOT_UNREACHED_FRAMES (60 * 120)

static void gevrBotSkipPickup(GevrBot *bot, PropRecord *prop)
{
    s32 i;
    s32 oldest = 0;

    if (prop == NULL)
    {
        return;
    }
    for (i = 0; i < 8; i++)
    {
        if (s_unreached[i] == prop || (u32)g_GlobalTimer - s_unreachedframe[i] >= BOT_UNREACHED_FRAMES)
        {
            oldest = i;
            break;
        }
        if (s_unreachedframe[i] < s_unreachedframe[oldest])
        {
            oldest = i;
        }
    }
    s_unreached[oldest] = prop;
    s_unreachedframe[oldest] = (u32)g_GlobalTimer;
    oldest = 0;
    for (i = 0; i < 4; i++)
    {
        if (bot->skipprop[i] == prop || bot->skip60[i] <= 0)
        {
            oldest = i;
            break;
        }
        if (bot->skip60[i] < bot->skip60[oldest])
        {
            oldest = i;
        }
    }
    bot->skipprop[oldest] = prop;
    bot->skip60[oldest] = 60 * 60;
}

static s32 gevrBotSkipsPickup(const GevrBot *bot, const PropRecord *prop)
{
    s32 i;

    for (i = 0; i < 8; i++)
    {
        if (s_unreached[i] == prop && (u32)g_GlobalTimer - s_unreachedframe[i] < BOT_UNREACHED_FRAMES)
        {
            return TRUE;
        }
    }
    for (i = 0; i < 4; i++)
    {
        if (bot->skipprop[i] == prop && bot->skip60[i] > 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * Round an open door's leaf: a point past its free end (the corner of its
 * collision polygon farthest from the door's position), put first on the
 * route. Surface II's swinging door by start pad 0 stands open across the
 * way from the pad's side, and a bot stepping off the leaf walked straight
 * back into it for a minute (test_ctf_bot_arms.py, 2026-12-15); a player
 * walks round the end. FALSE when there is no leaf or no room on the route.
 */
static s32 gevrBotRoundLeaf(s32 slot, struct player *pl, GevrBot *bot)
{
    PropRecord *doorprop = s_blockdoor[slot];
    struct rect4f *polygon = NULL;
    s32 edges = 0;
    f32 unused1;
    f32 unused2;
    f32 cx = 0.0f;
    f32 cz = 0.0f;
    f32 best = -1.0f;
    f32 ex = 0.0f;
    f32 ez = 0.0f;
    f32 dx;
    f32 dz;
    f32 len;
    s32 i;

    if (doorprop == NULL || doorprop->type != PROP_TYPE_DOOR || bot->route.count <= 0 ||
        bot->route.count >= GEVR_BOT_ROUTE_POINTS || bot->route.next < 0 || bot->route.next >= bot->route.count)
    {
        return FALSE;
    }
    chraiGetCollisionBounds(doorprop, &polygon, &edges, &unused1, &unused2);
    if (polygon == NULL || edges <= 0)
    {
        return FALSE;
    }
    for (i = 0; i < edges; i++)
    {
        f32 px = polygon->points[i].f[0];
        f32 pz = polygon->points[i].f[1];
        f32 d = (px - doorprop->pos.x) * (px - doorprop->pos.x) + (pz - doorprop->pos.z) * (pz - doorprop->pos.z);

        cx += px;
        cz += pz;
        if (d > best)
        {
            best = d;
            ex = px;
            ez = pz;
        }
    }
    cx /= edges;
    cz /= edges;
    dx = ex - cx;
    dz = ez - cz;
    len = sqrtf(dx * dx + dz * dz);
    if (len < 1.0f)
    {
        return FALSE;
    }
    for (i = bot->route.count; i > bot->route.next; i--)
    {
        bot->route.points[i] = bot->route.points[i - 1];
    }
    bot->route.points[bot->route.next].x = ex + dx / len * 60.0f;
    bot->route.points[bot->route.next].y = pl->prop->pos.y;
    bot->route.points[bot->route.next].z = ez + dz / len * 60.0f;
    bot->route.count++;
    sysLogPrintf(1, "bots: slot %d goes round the open door's leaf by %.0f,%.0f", slot,
                 bot->route.points[bot->route.next].x, bot->route.points[bot->route.next].z);
    return TRUE;
}

/*
 * Not getting anywhere while walking: something B opens (one press: a
 * second toggles a door shut again), else a sidestep and a new route. The
 * doors on its route a bot opens itself (gevrBotOpenDoors).
 *
 * Held by an open door's leaf, it steps off the leaf instead, at once and
 * keeping its route: B shut the door on it, gevrBotOpenDoors opened the
 * closing door again, and the leaf swung back into it, each swing nudging it
 * enough to start its stuck count again, so it never got to the sidestep
 * (Facility, dedicated server, 2026-10-29: one bot opened one door 50 times
 * in 14 minutes, pressed against the hinge end of the open leaf from inside
 * the doorway, where gevrBotCloseDoorInWay does not shut it).
 */
static void gevrBotUnstick(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    f32 dx = pl->prop->pos.x - bot->lastpos.x;
    f32 dy = pl->prop->pos.y - bot->lastpos.y;   /* climbing is getting somewhere: Facility's ladder (2026-10-08) */
    f32 dz = pl->prop->pos.z - bot->lastpos.z;
    s32 moving = pad->stick_y != 0 || (pad->button & (L_CBUTTONS | R_CBUTTONS));


    if (bot->unstickticks > 0)
    {
        bot->unstickticks -= g_ClockTimer;
        pad->stick_y = -BOT_STICK_FULL / 2;
        pad->button = (pad->button & ~(L_CBUTTONS | R_CBUTTONS)) | (bot->unstickdir ? R_CBUTTONS : L_CBUTTONS);
        return;
    }
    /* the first three seconds in the round don't count: a bot stands still a
     * moment as the round starts, and every bot was logged stuck at its pad */
    if (!moving || lvlGetControlsLockedFlag() || bot->frame60 - bot->spawn60 < 60 * 3)
    {
        bot->creepticks = 0;
        bot->creeppos = pl->prop->pos;
    }
    else
    {
        /* Creeping is stuck too: under 40 units in three seconds of walking.
         * A bot creeping along a wall a unit at a time (Surface II, by start
         * pad 0's door, toward a point 1.7 m below it for 15 s, 2026-12-16)
         * moved 2 a tick about once a second and never counted stuck. Not in
         * the stuck count below: 40 units in its third of a second also
         * caught a bot waiting on a double door's swing, which stepped off
         * one leaf and then the other for minutes (Bunker II, CTF, 2026-12-16) */
        const f32 cx = pl->prop->pos.x - bot->creeppos.x;
        const f32 cy = pl->prop->pos.y - bot->creeppos.y;
        const f32 cz = pl->prop->pos.z - bot->creeppos.z;

        if (cx * cx + cy * cy + cz * cz > 40.0f * 40.0f)
        {
            bot->creepticks = 0;
            bot->creeppos = pl->prop->pos;
        }
        else
        {
            bot->creepticks += g_ClockTimer < 4 ? g_ClockTimer : 4;
        }
        if (bot->creepticks >= 60 * 3)
        {
            sysLogPrintf(1, "bots: slot %d creeps at %.0f,%.0f,%.0f; sidestepping, new route",
                         slot, pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z);
            bot->creepticks = 0;
            bot->creeppos = pl->prop->pos;
            bot->stillticks = 0;
            bot->unstickticks = 30;
            bot->unstickdir = gevrBotRandom() & 1;
            bot->route.count = 0;
            return;
        }
    }
    if (!moving || lvlGetControlsLockedFlag() || bot->frame60 - bot->spawn60 < 60 * 3
        || dx * dx + dy * dy + dz * dz > 2.0f * 2.0f * (g_ClockTimer > 0 ? g_ClockTimer : 1))
    {
        bot->stillticks = 0;
        bot->lastpos = pl->prop->pos;
        return;
    }
    bot->stillticks += g_ClockTimer < 4 ? g_ClockTimer : 4;   /* a long frame (a stage's load) is not a stuck spell */
    if (bot->stillticks >= 20)
    {
        s32 side = gevrBotOpenLeafSide(slot, pl, bot);

        /* no B (it shuts the door on the bot); gevrBotCloseDoorInWay has
         * 10 ticks to shut a leaf it may, to open it again the other way */
        if (side >= 0 && bot->stillticks < 30)
        {
            return;
        }
        if (side >= 0)
        {
            /* The same leaf again and again: the route led straight back into
             * it (Surface II, 2026-12-15: one bot stepped off one leaf for a
             * minute after its respawn, never reaching a gun). The second
             * time at one place it goes round the leaf's end; the fourth, it
             * takes a new route as a stuck bot does, to another pickup. */
            const f32 lx = pl->prop->pos.x - bot->leafpos.x;
            const f32 lz = pl->prop->pos.z - bot->leafpos.z;

            /* 250: a double door's two leaves are one place (Bunker II's, 185 apart) */
            if (bot->leafsteps > 0 && lx * lx + lz * lz < 250.0f * 250.0f)
            {
                bot->leafsteps++;
            }
            else
            {
                bot->leafsteps = 1;
                bot->leafpos = pl->prop->pos;
            }
            sysLogPrintf(1, "bots: slot %d steps off an open door's leaf at %.0f,%.0f,%.0f%s",
                         slot, pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z,
                         bot->leafsteps >= 4 ? "; the fourth time here, new route" : "");
            bot->stillticks = 0;
            bot->unstickticks = 30;
            bot->unstickdir = side;
            if (bot->leafsteps == 2)
            {
                gevrBotRoundLeaf(slot, pl, bot);   /* the second time: round its end */
            }
            s_blockdoor[slot] = NULL;
            if (bot->leafsteps >= 4)
            {
                /* the route there runs through this leaf: another pickup */
                bot->leafsteps = 0;
                bot->route.count = 0;
                gevrBotSkipPickup(bot, bot->gotoprop);
            }
            return;
        }
    }
    if (bot->stillticks >= 20 && bot->stillticks < 30)
    {
        pad->button |= B_BUTTON;
    }
    if (bot->stillticks >= 80)
    {
        sysLogPrintf(1, "bots: slot %d stuck at %.0f,%.0f,%.0f; sidestepping, new route",
                     slot, pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z);
        bot->stillticks = 0;
        bot->unstickticks = 30;
        bot->unstickdir = gevrBotRandom() & 1;
        bot->route.count = 0;
    }
}

/* A player the bot may fight now: in the level, alive, a foe */
static s32 gevrBotFoe(s32 slot, s32 other)
{
    struct player *op;

    if (other < 0 || other >= MAX_PLAYER_COUNT || other == slot || !netSlotOccupied(other) || netPlayerIsSpectator(other) || !gevrNetBotFoes(slot, other))
    {
        return FALSE;
    }
    op = g_playerPointers[other];
    return op != NULL && op->prop != NULL && op->prop->stan != NULL && !op->bonddead;
}

/* bondview2.c, a player killed another (the owner of the dead one counts it, so the
 * host for its bots): PD's lastkilledbyplayernum */
void gevrBotNoteKill(s32 killer, s32 victim)
{
    if (victim >= 0 && victim < MAX_PLAYER_COUNT)
    {
        s_killedby[victim] = (s8)(killer >= 0 && killer < MAX_PLAYER_COUNT && killer != victim ? killer : -1);
    }
}

/*
 * Line of sight, as a guard sees Bond (chraction.c chrCanSeeBond): the
 * floor walks unbroken from eye to eye, past no door, object or opaque
 * scenery, and ends on the other's tile. Players do not block it.
 */
static s32 gevrBotCanSee(struct player *pl, struct player *op)
{
    StandTile *tile = pl->prop->stan;
    f32 height = pl->eyeheight - 20.0f;

    if (height < 40.0f)
    {
        height = 40.0f;
    }
    return stanTestLineUnobstructed(&tile, pl->prop->pos.x, pl->prop->pos.z, op->prop->pos.x, op->prop->pos.z,
                                    CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_AIOPAQUE,
                                    height, height, 0.0f, 1.0f)
        && tile == op->prop->stan;
}

/* PD's botSetTarget: the reaction clock runs while the target is in sight */
static void gevrBotSetTarget(GevrBot *bot, s32 target)
{
    bot->targetinsight = target >= 0 && bot->insight[target];
    if (bot->target != target)
    {
        bot->target = target;
        bot->shootdelaytimer60 = 0;
        bot->route.count = 0;
    }
    else if (bot->targetinsight)
    {
        bot->shootdelaytimer60 += g_ClockTimer;
    }
    else
    {
        bot->shootdelaytimer60 -= g_ClockTimer;
        if (bot->shootdelaytimer60 < 0) bot->shootdelaytimer60 = 0;
    }
}

/* PD's bot0f192a74: the aim error, wide while the target is fresh in sight,
 * settling as it stays there, unsettled by turning */
static void gevrBotAimError(GevrBot *bot, s32 diff)
{
    const GevrBotDifficulty *d = &s_difficulties[diff];
    f32 lo;
    f32 hi;
    f32 turning;
    s32 i;

    bot->random3ttl60 -= g_ClockTimer;
    if (bot->random3ttl60 <= 0)
    {
        bot->random3 = gevrBotRandom();
        bot->random3ttl60 = 20 + gevrBotRandom() % 20;
    }
    bot->targetinsighttemperature += bot->targetinsight ? g_ClockTimer : -g_ClockTimer;
    turning = d->turnerr * bot->speedtheta * g_ClockTimer;
    bot->targetinsighttemperature -= turning < 0 ? -turning : turning;
    if (bot->targetinsighttemperature > bot->shootdelaytimer60) bot->targetinsighttemperature = bot->shootdelaytimer60;
    if (bot->targetinsighttemperature < 0) bot->targetinsighttemperature = 0;
    if (bot->targetinsighttemperature >= d->settle)
    {
        bot->targetinsighttemperature = d->settle;
        lo = hi = 0.0f;
    }
    else
    {
        f32 left = (d->settle - bot->targetinsighttemperature) / d->settle;

        lo = d->errmin * left;
        hi = d->errmax * left;
    }
    if (hi < d->errfloor) hi = d->errfloor;
    bot->extraanglebase = (hi - lo) * (bot->random3 & 0xffff) * 0.000015259021893144f + lo;
    if (bot->random3 & 0x10000) bot->extraanglebase = -bot->extraanglebase;
    for (i = 0; i < g_ClockTimer * 4; i++)
    {
        bot->extraanglerate = bot->extraanglerate * 0.97500002384186f + bot->extraanglebase;
    }
    bot->extraangle = bot->extraanglerate * 0.024999976158142f;
}

/*
 * PD's botChooseGeneralTarget: one sight check a tick, round the players;
 * keep a target in sight, else the nearest foe in sight, else (Meat and Easy
 * at once, the others when no one is in sight) the nearest foe anywhere.
 */
static void gevrBotChooseTarget(s32 slot, struct player *pl, GevrBot *bot, s32 diff)
{
    s32 order[MAX_PLAYER_COUNT];
    s32 count = 0;
    s32 i;
    s32 j;
    s32 nearest = -1;
    s32 q;

    q = bot->queryslot = (bot->queryslot + 1) % MAX_PLAYER_COUNT;
    if (gevrBotFoe(slot, q))
    {
        struct player *op = g_playerPointers[q];
        f32 dx = op->prop->pos.x - pl->prop->pos.x;
        f32 dy = op->prop->pos.y - pl->prop->pos.y;
        f32 dz = op->prop->pos.z - pl->prop->pos.z;

        bot->distance[q] = sqrtf(dx * dx + dy * dy + dz * dz);
        bot->insight[q] = gevrBotCanSee(pl, op);
    }
    else
    {
        bot->insight[q] = FALSE;
    }
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        if (!gevrBotFoe(slot, i))
        {
            bot->insight[i] = FALSE;
            continue;
        }
        if (bot->insight[i]) bot->lastseen60[i] = bot->lastseenanytarget60 = bot->frame60;
        for (j = count; j > 0 && bot->distance[order[j - 1]] > bot->distance[i]; j--) order[j] = order[j - 1];
        order[j] = i;
        count++;
    }
    gevrBotAimError(bot, diff);
    if (bot->target >= 0 && !gevrBotFoe(slot, bot->target))
    {
        bot->target = -1;
    }
    if (netBotPersonality(slot) == NET_PERS_VENGEFUL && gevrBotFoe(slot, s_killedby[slot]))
    {
        /* VengeSim: the last player who killed it, whoever else is in sight */
        gevrBotSetTarget(bot, s_killedby[slot]);
        return;
    }
    if (bot->target >= 0 && bot->insight[bot->target])
    {
        gevrBotSetTarget(bot, bot->target);
        return;
    }
    for (i = 0; i < count; i++)
    {
        if (bot->insight[order[i]])
        {
            gevrBotSetTarget(bot, order[i]);
            return;
        }
        if (nearest < 0) nearest = order[i];
    }
    if (bot->target < 0 || diff <= NET_BOT_EASY)
    {
        gevrBotSetTarget(bot, nearest);
        return;
    }
    gevrBotSetTarget(bot, bot->target);
}

static const GevrBotWeapon *gevrBotWeaponPref(s32 item)
{
    static const GevrBotWeapon none = { 0, BOT_DISTCFG_DEFAULT, 0 };

    return item >= 0 && item <= ITEM_REMOTEMINE ? &s_weapons[item] : &none;
}

/*
 * The score the bot gives a gun: PD's table's, but a sniper weights the long
 * guns as PD's RocketSim weights the explosives (botinv.c: the favourite
 * extra + 300 and down, extra 100 for Meat and 50 for Easy): the sniper
 * rifle, then the rifles.
 */
static s32 gevrBotWeaponScore(s32 slot, s32 item)
{
    const s32 score = gevrBotWeaponPref(item)->score;

    if (score > 0 && netBotPersonality(slot) == NET_PERS_SNIPER)
    {
        const s32 diff = gevrNetBotDifficulty();
        const s32 extra = diff == NET_BOT_MEAT ? 100 : diff == NET_BOT_EASY ? 50 : 0;

        switch (item)
        {
            case ITEM_SNIPERRIFLE: return extra + 300;
            case ITEM_M16:         return extra + 299;
            case ITEM_AK47:        return extra + 280;
            case ITEM_FNP90:       return extra + 279;
            default: break;
        }
    }
    return score;
}

/* The ammo the bot has for a gun: what is loaded and what is carried (none for fists and knives) */
static s32 gevrBotAmmo(struct player *pl, s32 item)
{
    s32 ammo;

    if (gevrBotWeaponPref(item)->distconfig == BOT_DISTCFG_CLOSE && item != ITEM_THROWKNIFE)
    {
        return 1;
    }
    ammo = get_ammo_count_for_weapon(item);
    if (pl->hands[GUNRIGHT].weaponnum == item)
    {
        ammo += pl->hands[GUNRIGHT].weapon_ammo_in_magazine;
    }
    return ammo;
}

/*
 * Dab's Mod's knife rule (botinv.c botinvTick): a bot with two or more
 * throwing knives throws them from range rather than closing to stab, and
 * keeps its distance as with a gun (the knife's throw is its DEFAULT
 * distance config). With the last one it closes in as before.
 */
static s32 gevrBotThrowsKnife(struct player *pl, GevrBot *bot)
{
    return bot->weapon == ITEM_THROWKNIFE && pl->hands[GUNRIGHT].weaponnum == ITEM_THROWKNIFE &&
           gevrBotAmmo(pl, ITEM_THROWKNIFE) >= 2;
}

/*
 * PD's botinvTick, simplified to GoldenEye's one inventory: the best scored
 * gun it has with ammo, swapped in the game's own way (the draw animation
 * plays), not again for a second.
 */
static void gevrBotChooseWeapon(s32 slot, struct player *pl, GevrBot *bot)
{
    s32 best = ITEM_UNARMED;
    s32 item;

    if (bondinvIsAliveWithFlag())
    {
        /* Flag Tag: the flag is the hand's (lv.c puts it back) */
        bot->weapon = ITEM_TOKEN;
        return;
    }

    for (item = ITEM_FIST; item <= ITEM_REMOTEMINE; item++)
    {
        if (s_weapons[item].score == 0 || gevrBotWeaponScore(slot, item) <= gevrBotWeaponScore(slot, best))
        {
            continue;
        }
        if (bondinvHasInvItem(item) && gevrBotAmmo(pl, item) > 0)
        {
            best = item;
        }
    }
    bot->weapon = best;
    if (bot->changeguntimer60 > 0)
    {
        bot->changeguntimer60 -= g_ClockTimer;
        return;
    }
    /* with nothing left to fire, the fists (an empty gun only clicks) */
    if (pl->hands[GUNRIGHT].weaponnum != best &&
        (best != ITEM_UNARMED || gevrBotAmmo(pl, pl->hands[GUNRIGHT].weaponnum) <= 0))
    {
        currentPlayerEquipWeaponWrapper(GUNRIGHT, best);
        bot->changeguntimer60 = 60;
    }
}

/*
 * Whether a gun's shot at a foe this far off is worth its round (#432). Bots
 * fired at anything in sight: across Surface II's open ground, Snipers' rifles
 * emptied into foes 50 m and more off, then their pistols, and they ran the
 * rest of the match with fists. Past the far edge of the distance modes
 * (gevrBotDistMode: 4500, where a bot stops fighting and walks to its foe)
 * only the sniper rifle shoots (its scope is for that). A launcher's blast
 * reaches its own feet: not within BOT_BLAST_CLEAR, the rocket's damage
 * range (its blast is explosion.c g_ExplosionTypes[13], 480) with room for
 * the body's width and a round bursting short of its foe (at 450, three quarters of the distance
 * config's closest, a round that killed its foe still hurt the bot,
 * test_ctf_bot_arms.py, 2026-12-16).
 */
#define BOT_REACH_FAR 4500.0f
#define BOT_BLAST_CLEAR 900.0f   /* a launcher's round, kept this far from the bot */
static s32 gevrBotInReach(s32 item, f32 dist)
{
    const s32 cfg = gevrBotWeaponPref(item)->distconfig;

    if (cfg == BOT_DISTCFG_SHOOTEXPLOSIVE && dist < BOT_BLAST_CLEAR)
    {
        return FALSE;
    }
    return item == ITEM_SNIPERRIFLE || dist <= BOT_REACH_FAR;
}

/*
 * Whether a launcher's round clears the ground and walls for its blast's
 * reach. Sight walks the floor (gevrBotCanSee), so a foe over the crest of a
 * rise is in sight while the rise stands in the round's path: on Surface II a
 * bot fired up a slope at a foe 42 m off and the round burst a few metres out,
 * killing it (test_ctf_bot_arms.py, 2026-12-15). Along the line from the
 * muzzle to the foe's chest, the floor a step at a time must stay under it.
 */
#define BOT_BLAST_STEP 50.0f
static s32 gevrBotLaunchClear(struct player *pl, struct player *op)
{
    StandTile *tile = pl->prop->stan;
    const f32 dx = op->prop->pos.x - pl->prop->pos.x;
    const f32 dz = op->prop->pos.z - pl->prop->pos.z;
    const f32 flat = sqrtf(dx * dx + dz * dz);
    const f32 from = pl->prop->pos.y - 60.0f;   /* the gun, low in the hand: the position is the eye; at
                                                 * 20 below it rounds aimed down a slope still clipped it */
    const f32 to = op->prop->pos.y - 30.0f;     /* its chest, where the bot aims (gevrBotPitchAt) */
    const f32 reach = flat < BOT_BLAST_CLEAR ? flat : BOT_BLAST_CLEAR;
    f32 x = pl->prop->pos.x;
    f32 z = pl->prop->pos.z;
    f32 s;
    PropRecord *prop;

    if (tile == NULL || flat < 1.0f)
    {
        return FALSE;
    }
    /* nor anyone else, alive or fallen, by the line within it: a round burst
     * on the body of the foe the bot had just killed beside it (2026-12-16;
     * a player's body is a character of its own where it fell) */
    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        f32 ox;
        f32 oz;
        f32 along;

        if ((prop->type != PROP_TYPE_CHR && prop->type != PROP_TYPE_VIEWER) || prop == pl->prop || prop == op->prop)
        {
            continue;
        }
        ox = prop->pos.x - pl->prop->pos.x;
        oz = prop->pos.z - pl->prop->pos.z;
        along = (ox * dx + oz * dz) / flat;
        if (along > -50.0f && along < reach && ox * ox + oz * oz - along * along < 80.0f * 80.0f)
        {
            return FALSE;
        }
    }
    for (s = BOT_BLAST_STEP; s <= reach; s += BOT_BLAST_STEP)
    {
        const f32 nx = pl->prop->pos.x + dx * s / flat;
        const f32 nz = pl->prop->pos.z + dz * s / flat;

        if (!stanTestLineUnobstructed(&tile, x, z, nx, nz, CDTYPE_OBJS | CDTYPE_DOORS | CDTYPE_PATHBLOCKER | CDTYPE_AIOPAQUE,
                                      pl->eyeheight, pl->eyeheight, 0.0f, 1.0f) || tile == NULL)
        {
            return FALSE;   /* a wall, a door or an object (a round burst on one at once, 2026-12-16) */
        }
        if (stanGetPositionYValue(tile, nx, nz) + 40.0f > from + (to - from) * s / flat)
        {
            return FALSE;   /* the ground rises into the round's path */
        }
        x = nx;
        z = nz;
    }
    return TRUE;
}

/*
 * Whether pulling the trigger now does anything (PD's sims fire only a gun
 * with loadedammo, and fists and knives within reach, bot.c
 * botTickUnpaused). An empty gun left with the trigger up is the game's to
 * swap for the next (gunfire.c: the swap waits for a released trigger), and
 * a magazine with carried ammo reloads by itself.
 */
static s32 gevrBotCanFire(struct player *pl, GevrBot *bot)
{
    struct hand *hand = &pl->hands[GUNRIGHT];
    s32 item = hand->weaponnum;

    if (item == ITEM_TOKEN || (hand->weapon_action_state >= GUN_ANIM_STATE_RELOAD_START &&
                               hand->weapon_action_state <= GUN_ANIM_STATE_RELOAD_RAISE))
    {
        return FALSE;
    }
    /* Thrown items leave the hand when the trigger is let go (gunfire.c:
     * THROWKNIFE_DRAW waits for the release; a grenade in TRIGGER_PRESS
     * cooks until it, or goes off in the hand after four seconds), and each
     * is a one-round magazine the next fills once the trigger is up. Bots
     * held the trigger: knives stood drawn back for good (Oddjob Hats,
     * 2026-12-04: 7 bots, 1 kill in 75 s) and grenades blew up their
     * throwers. Wound up, the bot lets go. */
    if ((item == ITEM_THROWKNIFE || item == ITEM_GRENADE) &&
        (hand->weapon_ammo_in_magazine <= 0 ||
         hand->weapon_action_state == (item == ITEM_THROWKNIFE ? GUN_ANIM_STATE_THROWKNIFE_DRAW
                                                                : GUN_ANIM_STATE_TRIGGER_PRESS)))
    {
        return FALSE;
    }
    if (gevrBotThrowsKnife(pl, bot) && bot->target >= 0 && bot->distance[bot->target] > 200.0f &&
        bot->distance[bot->target] < 1500.0f)
    {
        return TRUE;
    }
    if (item <= ITEM_KNIFE || gevrBotWeaponPref(item)->distconfig == BOT_DISTCFG_CLOSE)
    {
        return bot->target >= 0 && bot->distance[bot->target] < 150.0f;
    }
    if (gevrBotWeaponPref(item)->distconfig == BOT_DISTCFG_SHOOTEXPLOSIVE)
    {
        /* A launcher fires only at a live foe, measured now (bot->distance
         * is one player a tick, round the slots). The foe it just killed
         * cleared its target, and the old test let a target-less bot fire:
         * the round burst on the body falling beside it and killed the bot
         * (test_ctf_bot_arms.py, 2026-12-15). */
        struct player *op;
        f32 dx, dy, dz;

        if (bot->target < 0 || (op = g_playerPointers[bot->target]) == NULL || op->prop == NULL || op->bonddead)
        {
            return FALSE;
        }
        dx = op->prop->pos.x - pl->prop->pos.x;
        dy = op->prop->pos.y - pl->prop->pos.y;
        dz = op->prop->pos.z - pl->prop->pos.z;
        if (!gevrBotInReach(item, sqrtf(dx * dx + dy * dy + dz * dz)))
        {
            return FALSE;
        }
        if (!gevrBotLaunchClear(pl, op))
        {
            return FALSE;
        }
    }
    else if (bot->target >= 0 && !gevrBotInReach(item, bot->distance[bot->target]))
    {
        return FALSE;
    }
    return hand->weapon_ammo_in_magazine > 0;
}

/*
 * PD's reload rule (bot.c botTickUnpaused): an empty magazine, or under half
 * of one with no foe seen for two seconds, is reloaded with ammo carried.
 * The bot presses B, as a player reloads; the game does the rest. The
 * host's own reload scheme (the hand gesture) is the local player's only.
 */
static void gevrBotReload(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    struct hand *hand = &pl->hands[GUNRIGHT];
    s32 item = hand->weaponnum;
    WeaponStats *stats;

    bot->reloadwait60 += g_ClockTimer;
    if (item <= ITEM_FIST || item > ITEM_REMOTEMINE || gevrBotWeaponPref(item)->distconfig == BOT_DISTCFG_CLOSE ||
        hand->weapon_action_state != GUN_ANIM_STATE_IDLE || bot->reloadwait60 < 45)
    {
        return;
    }
    stats = get_ptr_item_statistics(item);
    if (stats == NULL || stats->MagSize <= 1 || get_ammo_count_for_weapon(item) <= 0)
    {
        return;
    }
    if (hand->weapon_ammo_in_magazine > 0 &&
        (hand->weapon_ammo_in_magazine >= stats->MagSize / 2 || bot->frame60 - bot->lastseenanytarget60 < 120))
    {
        return;
    }
    pad->button |= B_BUTTON;
    bot->reloadwait60 = 0;
    sysLogPrintf(1, "bots: slot %d reloads item %d (%d of %d loaded, %d carried)",
                 slot, item, hand->weapon_ammo_in_magazine, stats->MagSize, get_ammo_count_for_weapon(item));
}

/* Whether the bot carries a gun that takes ammo (its loadout's, empty or not) */
static s32 gevrBotCarriesGun(void)
{
    s32 item;

    for (item = ITEM_FIST + 1; item <= ITEM_REMOTEMINE; item++)
    {
        if (s_weapons[item].score > 0 && s_weapons[item].distconfig != BOT_DISTCFG_CLOSE && bondinvHasInvItem(item))
        {
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * PD's botFindPickup: the nearest gun lying on the floor that scores above
 * what the bot has, or, when it is short of ammo (PD's criticalammopri) or
 * hurt, an ammo crate or body armour; ANY when it has nothing else to do.
 */
static PropRecord *gevrBotFindPickup(s32 slot, struct player *pl, GevrBot *bot, s32 any)
{
    const GevrBotWeapon *have = gevrBotWeaponPref(bot->weapon);
    /* fists alone (a loadout's guns run dry, #432): any gun, or ammo when it
     * carries a gun to load it in, and no 30 m limit; the nearest is still the pick */
    const s32 dry = bot->weapon <= ITEM_FIST;
    s32 short_of_ammo = dry ? gevrBotCarriesGun() : have->critical > 0 && gevrBotAmmo(pl, bot->weapon) <= have->critical;
    s32 hurt = pl->bondhealth < 0.5f && pl->bondarmour <= 0.0f;
    PropRecord *best = NULL;
    f32 bestdist = dry ? 1e30f : 3000.0f * 3000.0f;
    PropRecord *prop;

    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        s32 wanted = FALSE;
        f32 dx;
        f32 dz;
        f32 d;

        if (prop->timetoregen > 0 || prop->parent != NULL || prop->stan == NULL || !(prop->flags & PROPFLAG_ENABLED) ||
            gevrBotSkipsPickup(bot, prop))
        {
            continue;
        }
        if (prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL)
        {
            s32 item = prop->weapon->weaponnum;

            /* a gun it fires: not Capture the flag's flag lying at its base (a
             * weapon of item 0, #432: an unarmed bot stood on its own flag all
             * match "fetching" it), nor a gadget a bot never picks */
            wanted = item > ITEM_FIST && item <= ITEM_REMOTEMINE && s_weapons[item].score > 0 &&
                     (gevrBotWeaponScore(slot, item) > gevrBotWeaponScore(slot, bot->weapon) || any ||
                      (short_of_ammo && item == bot->weapon));
        }
        else if (prop->type == PROP_TYPE_OBJ && prop->obj != NULL)
        {
            /* fists alone, ANY is a gun: a crate it has no gun for, or armour
             * it does not need, sent unarmed bots across Surface II and back
             * for a minute (test_ctf_bot_arms.py, 2026-12-15) */
            wanted = (prop->obj->type == PROPDEF_AMMO && (short_of_ammo || (any && !dry))) ||
                     (prop->obj->type == PROPDEF_ARMOUR && (hurt || (any && !dry)));
        }
        if (!wanted)
        {
            continue;
        }
        dx = prop->pos.x - pl->prop->pos.x;
        dz = prop->pos.z - pl->prop->pos.z;
        d = dx * dx + dz * dz;
        if (dry)
        {
            /* a climb counts three times over: Surface II's guns up on the
             * hills and roofs took an unarmed bot a minute and more to reach
             * while one on its own level lay nearer by the path (2026-12-15) */
            const f32 dy = (prop->pos.y - pl->prop->pos.y) * 3.0f;

            d += dy * dy;
        }
        if (d < bestdist)
        {
            bestdist = d;
            best = prop;
        }
    }
    return best;
}

/*
 * The scenario's prize (PD's hold-the-briefcase branch, bot.c
 * botTickUnpaused, as the model): Flag Tag's flag, the Golden Gun. NULL
 * when it is not lying on the floor; *holder is who has it, or -1.
 */
static PropRecord *gevrBotPrize(s32 item, s32 *holder)
{
    PropRecord *prop;
    s32 i;

    *holder = -1;
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        struct player *op = g_playerPointers[i];

        if (netSlotOccupied(i) && op != NULL && !op->bonddead && op->hands[GUNRIGHT].weaponnum == item)
        {
            *holder = i;
            return NULL;
        }
    }
    for (prop = chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        if (prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL && prop->weapon->weaponnum == item &&
            prop->parent == NULL && prop->stan != NULL && prop->timetoregen <= 0 && (prop->flags & PROPFLAG_ENABLED))
        {
            return prop;
        }
    }
    return NULL;
}

/* Flag Tag with the flag: run to the start pad farthest from the nearest foe */
static void gevrBotFlee(s32 slot, struct player *pl, GevrBot *bot)
{
    s32 nearest = -1;
    f32 neardist = 0;
    f32 bestdist = -1;
    PadRecord *best = NULL;
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        if (gevrBotFoe(slot, i) && (nearest < 0 || bot->distance[i] < neardist))
        {
            nearest = i;
            neardist = bot->distance[i];
        }
    }
    for (i = 0; i < startpadcount; i++)
    {
        PadRecord *pad = g_Startpad[i];
        f32 dx;
        f32 dz;
        f32 d;

        if (pad == NULL || pad->stan == NULL)
        {
            continue;
        }
        if (nearest < 0)
        {
            d = (f32)(gevrBotRandom() % 1000);
        }
        else
        {
            dx = pad->pos.x - g_playerPointers[nearest]->prop->pos.x;
            dz = pad->pos.z - g_playerPointers[nearest]->prop->pos.z;
            d = dx * dx + dz * dz;
        }
        if (d > bestdist)
        {
            bestdist = d;
            best = pad;
        }
    }
    if (best != NULL)
    {
        gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, best->stan, &best->pos);
        bot->routeticks = 0;
    }
}

/* PD's botcmdTickDistMode (botcmd.c), the distances by the gun in hand; a
 * KazeSim's by its own (BOTDISTCFG_KAZE), a sniper's the FarSight's */
static s32 gevrBotDistMode(s32 slot, struct player *pl, GevrBot *bot, s32 diff)
{
    static const f32 kaze[2] = { 150, 250 };
    static const f32 farsight[2] = { 1000, 2000 };
    const s32 personality = netBotPersonality(slot);
    const f32 *limits = personality == NET_PERS_RUSHER ? kaze
                      : personality == NET_PERS_SNIPER && bot->weapon > ITEM_THROWKNIFE ? farsight
                      : s_distconfigs[gevrBotThrowsKnife(pl, bot) ? BOT_DISTCFG_DEFAULT
                                                                  : gevrBotWeaponPref(bot->weapon)->distconfig];
    f32 mindist = limits[0];
    f32 maxdist = limits[1];
    f32 dist = bot->distance[bot->target];
    /* the gun in the hand, as gevrBotCanFire has it: bot->weapon is the next one while they change */
    const s32 launcher = gevrBotWeaponPref(pl->hands[GUNRIGHT].weaponnum)->distconfig == BOT_DISTCFG_SHOOTEXPLOSIVE;

    if (diff == NET_BOT_MEAT) mindist *= 0.35f;
    else if (diff == NET_BOT_EASY) mindist *= 0.5f;
    if (launcher)
    {
        /* A launcher holds its fire within BOT_BLAST_CLEAR (gevrBotInReach): content to stand from
         * PD's 600, two bots in sight of each other between the two stood still for the rest of the
         * match (Bunker II, 2026-12-24). It stands only where it fires. */
        if (mindist < BOT_BLAST_CLEAR + 50.0f) mindist = BOT_BLAST_CLEAR + 50.0f;
        if (maxdist < mindist + 300.0f) maxdist = mindist + 300.0f;
    }
    if (bot->distmode == BOT_DIST_BACKUP) mindist += 25.0f;
    else if (bot->distmode == BOT_DIST_ADVANCE || bot->distmode == BOT_DIST_GOTO) maxdist -= 25.0f;
    if (dist < mindist) return bot->targetinsight ? BOT_DIST_BACKUP : BOT_DIST_ADVANCE;
    if (dist < maxdist)
    {
        /* nor where a launcher's round would burst on something in its way (gevrBotCanFire): it walks on */
        if (launcher && bot->targetinsight &&
            g_playerPointers[bot->target] != NULL && g_playerPointers[bot->target]->prop != NULL &&
            !gevrBotLaunchClear(pl, g_playerPointers[bot->target]))
        {
            return BOT_DIST_ADVANCE;
        }
        return bot->targetinsight ? BOT_DIST_OK : BOT_DIST_ADVANCE;
    }
    if (dist < 4500.0f) return BOT_DIST_ADVANCE;
    return BOT_DIST_GOTO;
}

/*
 * A closed door on the way, opened as GoldenEye's guards open one
 * (chraction.c, the waypoint walk): every ten ticks, the door the line to
 * the next point meets, if within 2 m, swings away from the walker and
 * opens. A bot pressing B, as a player does, fared badly at Facility's doors
 * (user report, 2026-10-08): B toggles a door, so a second press shut one
 * still opening; a door swung into the bot stalled against it; and B needs
 * the door ahead of the view, which a bot fighting has elsewhere. Only the
 * doors a player could open; it goes to the other headsets as a player's
 * door does (propobj.c propdoorInteract).
 *
 * Only a shut door, and not the same one again for four seconds. The
 * guards' search also finds open and ajar doors, and opening one again
 * chose its swing afresh: a bot stuck by an open door's leaf threw it back
 * across the doorway six times a second, trapping a player in Facility's
 * toilets (user, 2026-10-08; one door opened 44 times in two minutes).
 */
/*
 * Stuck against an open door's leaf: Facility's swinging doors stand open
 * a metre into the room, and a route over the floor knows nothing of
 * them, so a bot came at the leaf from beyond its end again and again
 * (user, 2026-10-08: bots stuck in doorways). A player would press B
 * twice: shut it, then open it again, swung away from them, to the far
 * side. A bot stuck 20 ticks with an open door across the line to its
 * next point shuts it, once per door per four seconds; shut, it is
 * opened again by gevrBotOpenDoors, away from the bot.
 */
/* bondview2.c, a move refused for a door: the door, and when, for each player
 * (the line to the next point can pass the end of a leaf the body can't) */
void gevrBotNoteBlockingDoor(s32 slot, PropRecord *doorprop)
{
    if (slot >= 0 && slot < MAX_PLAYER_COUNT)
    {
        s_blockdoor[slot] = doorprop;
        s_blockdoorframe[slot] = (u32)g_GlobalTimer;
    }
}

static void gevrBotCloseDoorInWay(s32 slot, struct player *pl, GevrBot *bot, const coord3d *aim)
{
    PropRecord *doorprop;
    DoorRecord *door;
    f32 dx;
    f32 dz;

    if (bot->stillticks < 20)
    {
        return;
    }
    doorprop = sub_GAME_7F0B1410(pl->prop->stan, pl->prop->pos.x, pl->prop->pos.z, aim->x, aim->z, CDTYPE_OPENDOORS);
    if (doorprop == NULL && s_blockdoor[slot] != NULL && (u32)g_GlobalTimer - s_blockdoorframe[slot] < 30)
    {
        doorprop = s_blockdoor[slot];   /* what its last moves ran into */
    }
    if (doorprop == NULL || doorprop->type != PROP_TYPE_DOOR || (door = doorprop->door) == NULL)
    {
        return;
    }
    /* only a two-way door swings the other way when opened again
     * (propobj.c doorsChooseSwingDirection): a one-way one lands back in the way */
    if (!(door->flags & PROPFLAG_DOOR_TWOWAY) || (door->flags & PROPFLAG_CANNOT_ACTIVATE) || door->keyflags != 0
        || !doorIsPadlockFree(door)
        || (door->openstate != DOORSTATE_STATIONARY && door->openstate != DOORSTATE_WAITING) || door->openPosition <= 0.0f
        || (door == bot->closeddoor && bot->frame60 - bot->closeddoor60 < 60 * 4))
    {
        return;
    }
    dx = doorprop->pos.x - pl->prop->pos.x;
    dz = doorprop->pos.z - pl->prop->pos.z;
    /* not from the doorway itself: shut, the door closed on the bot and held
     * it there (a bot pinned 20 s in Facility's doorway, 2026-10-08) */
    if (dx * dx + dz * dz >= 200.0f * 200.0f || dx * dx + dz * dz < 90.0f * 90.0f)
    {
        return;
    }
    doorActivate(door, DOORSTATE_CLOSING);
    door->runtime_bitflags |= RUNTIMEBITFLAG_ACTIVATED;
    netSendDoorState((ObjectRecord *)door, door->openstate);
    bot->closeddoor = door;
    bot->closeddoor60 = bot->frame60;
    bot->lastdoor = NULL;   /* shut, it may be opened again at once, the other way */
    s_blockdoor[slot] = NULL;
    sysLogPrintf(1, "bots: slot %d shuts the open door at %.0f,%.0f,%.0f in its way", slot, doorprop->pos.x, doorprop->pos.y, doorprop->pos.z);
}

static void gevrBotOpenDoors(s32 slot, struct player *pl, GevrBot *bot, const coord3d *aim)
{
    PropRecord *doorprop;
    DoorRecord *door;
    f32 dx;
    f32 dy;
    f32 dz;

    bot->doorticks -= g_ClockTimer;
    if (bot->doorticks > 0)
    {
        return;
    }
    bot->doorticks = 10;
    doorprop = sub_GAME_7F0B1410(pl->prop->stan, pl->prop->pos.x, pl->prop->pos.z, aim->x, aim->z,
                                 CDTYPE_CLOSEDDOORS | CDTYPE_AJARDOORS);
    if (doorprop == NULL && s_blockdoor[slot] != NULL && (u32)g_GlobalTimer - s_blockdoorframe[slot] < 30)
    {
        /* the door it is pressed against: from inside a doorway the line to
         * the next point can miss the door that holds it */
        PropRecord *pressed = s_blockdoor[slot];

        if (pressed->type == PROP_TYPE_DOOR && pressed->door != NULL
            && (doorIsClosed(pressed->door) || pressed->door->openstate == DOORSTATE_CLOSING))
        {
            doorprop = pressed;
        }
    }
    if (doorprop == NULL || doorprop->type != PROP_TYPE_DOOR || (door = doorprop->door) == NULL)
    {
        gevrBotCloseDoorInWay(slot, pl, bot, aim);
        return;
    }
    if ((doorprop->obj->flags2 & PROPFLAG_DOOR_OPENTOFRONT) || (door->flags & PROPFLAG_CANNOT_ACTIVATE)
        || door->keyflags != 0 || !doorIsPadlockFree(door)
        || (!doorIsClosed(door) && door->openstate != DOORSTATE_CLOSING)
        || (door == bot->lastdoor
            && bot->frame60 - bot->lastdoor60 < (door->openstate == DOORSTATE_CLOSING ? 60 : 60 * 4)))
    {
        return;
    }
    dx = doorprop->pos.x - pl->prop->pos.x;
    dy = doorprop->pos.y - pl->prop->pos.y;
    dz = doorprop->pos.z - pl->prop->pos.z;
    if (dx * dx + dy * dy + dz * dz >= 200.0f * 200.0f)
    {
        return;
    }
    if (door->openstate != DOORSTATE_CLOSING)
    {
        doorsChooseSwingDirection(pl->prop, door);   /* a closing door keeps its swing, as B leaves it */
    }
    doorActivate(door, DOORSTATE_OPENING);
    door->runtime_bitflags |= RUNTIMEBITFLAG_ACTIVATED;
    netSendDoorState((ObjectRecord *)door, door->openstate);
    bot->lastdoor = door;
    bot->lastdoor60 = bot->frame60;
    bot->lastdooropen = door->openPosition;
    sysLogPrintf(1, "bots: slot %d opens the door at %.0f,%.0f,%.0f", slot, doorprop->pos.x, doorprop->pos.y, doorprop->pos.z);
}

/*
 * On a route through glass (gevrBotNavPlan: no other way), the pane between
 * the bot and its next point is shot out, as a player shut in there does:
 * stand, face it, aim at its middle and fire. Broken glass no longer blocks
 * (the next plan goes round nothing). TRUE while it is at it.
 */
static s32 gevrBotBreakGlass(s32 slot, struct player *pl, GevrBot *bot, const coord3d *aim, OSContPad *pad)
{
    struct hand *hand = &pl->hands[GUNRIGHT];
    PropRecord *glass;
    f32 dx;
    f32 dz;
    f32 flat;
    f32 off;

    if (!bot->route.glass)
    {
        return FALSE;
    }
    glass = sub_GAME_7F0B1410(pl->prop->stan, pl->prop->pos.x, pl->prop->pos.z, aim->x, aim->z, CDTYPE_PATHBLOCKER);
    if (glass == NULL || glass->type != PROP_TYPE_OBJ || glass->obj == NULL || !(glass->obj->flags & PROPFLAG_00000800))
    {
        return FALSE;
    }
    dx = glass->pos.x - pl->prop->pos.x;
    dz = glass->pos.z - pl->prop->pos.z;
    flat = sqrtf(dx * dx + dz * dz);
    if (flat > 300.0f)
    {
        return FALSE;   /* walk up to it first */
    }
    off = gevrBotTurnTo(bot, gevrBotHeading(&pl->prop->pos, &glass->pos), BOT_TURN_PER_TICK * 2.0f);
    /* the game's atan2f runs 0..2 pi (math_atan2f.c): glass below is near 360, not below 0 */
    bot->verta = gevrBotWrap(atan2f(glass->pos.y - pl->prop->pos.y, flat > 1.0f ? flat : 1.0f) * (180.0f / M_PI_F));
    if (off < 10.0f && off > -10.0f && hand->weapon_action_state < GUN_ANIM_STATE_RELOAD_START
        && (hand->weaponnum <= ITEM_KNIFE ? flat < 120.0f : hand->weapon_ammo_in_magazine > 0))
    {
        pad->button |= Z_TRIG;
    }
    if (glass != bot->glass)
    {
        bot->glass = glass;
        sysLogPrintf(1, "bots: slot %d shoots the glass at %.0f,%.0f,%.0f in its way", slot, glass->pos.x, glass->pos.y, glass->pos.z);
    }
    return TRUE;
}

/* Walk the route toward a goal, turning to face along it unless told where to look */
static void gevrBotWalkRoute(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad, s32 face)
{
    coord3d aim;

    if (!gevrBotNavNext(&bot->route, &pl->prop->pos, pl->prop->stan, &aim))
    {
        bot->route.count = 0;
        return;
    }
    if (gevrBotBreakGlass(slot, pl, bot, &aim, pad))
    {
        return;
    }
    gevrBotOpenDoors(slot, pl, bot, &aim);
    /*
     * A door it opened that swings its way stalls against it (propobj.c: a
     * blocked door holds still), and a one-way door can't be swung the other
     * way: a bot leaned on Facility's door for half a minute (user,
     * 2026-10-08). While the door it opened is opening but not moving and the
     * bot is close, it steps back out of the swing, as a player would.
     */
    if (bot->lastdoor == NULL && s_blockdoor[slot] != NULL && s_blockdoor[slot]->type == PROP_TYPE_DOOR
        && (u32)g_GlobalTimer - s_blockdoorframe[slot] < 30 && s_blockdoor[slot]->door != NULL
        && s_blockdoor[slot]->door->openstate == DOORSTATE_OPENING)
    {
        /* a door someone else opened, swinging into this bot */
        bot->lastdoor = s_blockdoor[slot]->door;
        bot->lastdoor60 = bot->frame60;
        bot->lastdooropen = -1.0f;
    }
    if (bot->lastdoor != NULL && bot->lastdoor->openstate == DOORSTATE_OPENING
        && bot->frame60 - bot->lastdoor60 < 60 * 2)
    {
        PropRecord *dp = bot->lastdoor->prop;
        f32 open = bot->lastdoor->openPosition;
        s32 stalled = open <= bot->lastdooropen + 0.001f;

        bot->lastdooropen = open;
        if (stalled && dp != NULL)
        {
            f32 ddx = dp->pos.x - pl->prop->pos.x;
            f32 ddz = dp->pos.z - pl->prop->pos.z;

            if (ddx * ddx + ddz * ddz < 160.0f * 160.0f)
            {
                pad->stick_y = -BOT_STICK_FULL / 2;
                bot->stillticks = 0;
                return;
            }
        }
    }
    if (face)
    {
        f32 turn = gevrBotTurnTo(bot, gevrBotHeading(&pl->prop->pos, &aim), BOT_TURN_PER_TICK * 2.0f);

        bot->verta *= 0.9f;
        if (turn > 60.0f || turn < -60.0f)
        {
            return;
        }
    }
    gevrBotMoveToward(pl, bot, &aim, pad);
    (void)slot;
}

/*
 * Players pass through one another online, pushed apart (bondview2.c
 * gevrSoftPlayerCollision), but a bot about to walk into one still steps
 * round it, as a player would: to the side away from it, slowing if it is
 * right ahead.
 */
static void gevrBotAvoidPlayers(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    f32 rad = bot->theta * (M_PI_F / 180.0f);
    s32 i;

    if (pad->stick_y == 0 && !(pad->button & (L_CBUTTONS | R_CBUTTONS)))
    {
        return;
    }
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        struct player *op = g_playerPointers[i];
        f32 dx;
        f32 dz;
        f32 dist;
        f32 ahead;
        f32 across;

        if (i == slot || op == NULL || op->prop == NULL || op->bonddead || !netSlotOccupied(i) || netPlayerIsSpectator(i))
        {
            continue;
        }
        dx = op->prop->pos.x - pl->prop->pos.x;
        dz = op->prop->pos.z - pl->prop->pos.z;
        dist = sqrtf(dx * dx + dz * dz);
        if (dist > 110.0f || dist < 1.0f)
        {
            continue;
        }
        ahead = (dx * -sinf(rad) + dz * cosf(rad)) / dist;
        across = (dx * -cosf(rad) + dz * -sinf(rad)) / dist;
        if (ahead < 0.3f || pad->stick_y <= 0)
        {
            continue;
        }
        /* it is ahead: sidestep away from it, and stop pressing into it */
        pad->button = (pad->button & ~(L_CBUTTONS | R_CBUTTONS)) | (across > 0.0f ? L_CBUTTONS : R_CBUTTONS);
        if (dist < 80.0f)
        {
            pad->stick_y = 0;
        }
        return;
    }
}

/* The pitch at a foe's chest (degrees; the game's atan2f runs 0..2 pi, math_atan2f.c, so wrapped) */
static f32 gevrBotPitchAt(struct player *pl, struct player *op)
{
    f32 dx = op->prop->pos.x - pl->prop->pos.x;
    f32 dz = op->prop->pos.z - pl->prop->pos.z;
    f32 dy = (op->prop->pos.y - 30.0f) - pl->prop->pos.y;
    f32 flat = sqrtf(dx * dx + dz * dz);

    return gevrBotWrap(atan2f(dy, flat > 1.0f ? flat : 1.0f) * (180.0f / M_PI_F));
}

/* The bot's controller and view for this tick */
/* Along its route; a foe in sight, it shoots back while it walks (fetching
 * under fire, or Capture the flag's runs) */
static void gevrBotWalkFighting(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad, s32 diff)
{
    if (bot->target >= 0 && bot->targetinsight)
    {
        struct player *op = g_playerPointers[bot->target];
        f32 heading = gevrBotHeading(&pl->prop->pos, &op->prop->pos) + bot->extraangle * (180.0f / M_PI_F);
        f32 off = gevrBotTurnTo(bot, heading, BOT_TURN_PER_TICK);

        /* pitched at its chest, as the fight's own aim (#432: the walk's level
         * view sent Capture the flag's runs' rounds over or under a foe up or
         * down a slope) */
        bot->verta = gevrBotPitchAt(pl, op);
        if (bot->shootdelaytimer60 >= s_difficulties[diff].shootdelay && off < 45.0f && off > -45.0f &&
            gevrBotCanFire(pl, bot))
        {
            pad->button |= Z_TRIG;
        }
        gevrBotWalkRoute(slot, pl, bot, pad, FALSE);
    }
    else
    {
        gevrBotWalkRoute(slot, pl, bot, pad, TRUE);
    }
}

/*
 * A camper (TurtleSim's pace, PD's distance mode OK held): armed, the spot it
 * stands on is its own until it dies; it fetches nothing more unless its gun
 * runs dry. Whether it is camping now: armed, with nothing else to fetch.
 */
static s32 gevrBotCamping(s32 slot, struct player *pl, GevrBot *bot)
{
    GevrBotHold *h = &s_hold[slot];

    if (netBotPersonality(slot) != NET_PERS_CAMPER || bot->weapon <= ITEM_FIST)
    {
        h->camped = FALSE;
        return FALSE;
    }
    if (!h->camped && bot->gotoprop == NULL)
    {
        h->camped = TRUE;
        h->camp = pl->prop->pos;
        h->farthest = 0.0f;
        sysLogPrintf(1, "bots: slot %d camper: holds %.0f %.0f", slot, h->camp.x, h->camp.z);
    }
    return h->camped;
}

static void gevrBotCamp(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad, s32 diff)
{
    GevrBotHold *h = &s_hold[slot];
    f32 dx = h->camp.x - pl->prop->pos.x;
    f32 dz = h->camp.z - pl->prop->pos.z;
    f32 off = sqrtf(dx * dx + dz * dz);

    bot->distmode = BOT_DIST_OK;
    bot->route.count = 0;
    if (bot->target >= 0 && bot->targetinsight)
    {
        /* in sight: face it and fire, as Normal does in mode OK */
        struct player *op = g_playerPointers[bot->target];
        f32 ddx = op->prop->pos.x - pl->prop->pos.x;
        f32 ddz = op->prop->pos.z - pl->prop->pos.z;
        f32 dy = (op->prop->pos.y - 30.0f) - pl->prop->pos.y;
        f32 flat = sqrtf(ddx * ddx + ddz * ddz);
        f32 heading = gevrBotHeading(&pl->prop->pos, &op->prop->pos) + bot->extraangle * (180.0f / M_PI_F);
        f32 turn = gevrBotTurnTo(bot, heading, BOT_TURN_PER_TICK);

        bot->verta = gevrBotWrap(atan2f(dy, flat > 1.0f ? flat : 1.0f) * (180.0f / M_PI_F));
        if (bot->shootdelaytimer60 >= s_difficulties[diff].shootdelay && turn < 45.0f && turn > -45.0f &&
            gevrBotCanFire(pl, bot))
        {
            pad->button |= Z_TRIG;
        }
    }
    else
    {
        /* nothing in sight: look round, a quarter turn every two seconds */
        if ((bot->frame60 / 120) % 2 == 0) gevrBotTurnTo(bot, bot->theta + 30.0f, BOT_TURN_PER_TICK * 0.5f);
        bot->verta *= 0.9f;
    }
    if (off > 60.0f)
    {
        /* pushed off its spot: back, at TurtleSim's pace (3.5 of Normal's 7.6) */
        gevrBotMoveToward(pl, bot, &h->camp, pad);
        pad->stick_y = (s8)(pad->stick_y * 35 / 76);
    }
    if (off > h->farthest) h->farthest = off;
}

/*
 * Every five seconds a line per bot of how its personality played (the
 * play test reads them): a camper's farthest from its spot, the distance to
 * a target in sight at the stretch's start and end and on average, the bot's
 * own steps toward and away from a target in sight between 300 and 1000 off
 * (past a rusher's 250, short of a sniper's 1000: the one closes, the other
 * backs off; its own steps, not the target's), and a vengeful bot's killer
 * and the ticks it went after them.
 */
static void gevrBotPersonalityLog(s32 slot, struct player *pl, GevrBot *bot)
{
    GevrBotHold *h = &s_hold[slot];
    const s32 personality = netBotPersonality(slot);

    if (bot->target >= 0 && bot->targetinsight && g_playerPointers[bot->target] != NULL &&
        g_playerPointers[bot->target]->prop != NULL)
    {
        const f32 d = bot->distance[bot->target];
        const coord3d *at = &g_playerPointers[bot->target]->prop->pos;

        if (h->distn == 0) h->firstdist = d;
        h->lastdist = d;
        h->distsum += d;
        h->distn++;
        if (h->lasttarget == bot->target && d >= 300.0f && d <= 1000.0f)
        {
            const f32 tx = at->x - pl->prop->pos.x;
            const f32 tz = at->z - pl->prop->pos.z;
            const f32 len = sqrtf(tx * tx + tz * tz);
            const f32 step = len > 0.0f ? ((pl->prop->pos.x - h->lastpos.x) * tx + (pl->prop->pos.z - h->lastpos.z) * tz) / len : 0.0f;

            /* a respawn's jump is no step */
            if (step > 0.0f && step < 100.0f) h->toward += step;
            if (step < 0.0f && step > -100.0f) h->away -= step;
        }
        h->lasttarget = bot->target;
    }
    else
    {
        h->lasttarget = -1;
    }
    h->lastpos = pl->prop->pos;
    if (personality == NET_PERS_VENGEFUL && bot->target >= 0 && bot->target == s_killedby[slot]) h->chased++;
    h->log60 -= g_ClockTimer;
    if (h->log60 > 0)
    {
        return;
    }
    h->log60 = 60 * 5;
    if (personality != NET_PERS_NORMAL)
    {
        sysLogPrintf(1, "bots: slot %d %s: camped %d, farthest %.0f; target %d, in sight %d ticks at %.0f to %.0f, mean %.0f; toward %.0f, away %.0f; killed by %d, after them %d ticks",
                     slot, netBotPersonalityName(personality), h->camped, h->farthest, bot->target, h->distn,
                     h->firstdist, h->lastdist, h->distn > 0 ? h->distsum / h->distn : 0.0f, h->toward, h->away,
                     s_killedby[slot], h->chased);
    }
    h->toward = 0.0f;
    h->away = 0.0f;
    h->farthest = 0.0f;
    h->distsum = 0.0f;
    h->distn = 0;
    h->chased = 0;
}

/*
 * A scenario's objective (Capture the flag, Search and destroy) waits while the
 * bot has only its fists and is on its way to a gun or ammo (the pickup
 * walk below takes it there). With none it can walk to, the objective, and
 * another look in three seconds: #432's unarmed bots of both sides fell
 * through to the deathmatch's fight, closed to punching range and met in the
 * middle of Surface II; and a pickup with no route there (the floor search's
 * budget across Surface II) left two bots unarmed and idle a whole match.
 */
/* A pickup the bot sets out for (test_ctf_bot_arms.py reads where bots go for guns) */
static void gevrBotFetchLog(s32 slot, struct player *pl, PropRecord *prop)
{
    const f32 dx = prop->pos.x - pl->prop->pos.x;
    const f32 dz = prop->pos.z - pl->prop->pos.z;

    sysLogPrintf(1, "bots: slot %d fetches %s %d at %.0f,%.0f,%.0f (floor %.0f), %.0f away", slot,
                 prop->type == PROP_TYPE_WEAPON ? "item" : "object",
                 prop->type == PROP_TYPE_WEAPON && prop->weapon != NULL ? prop->weapon->weaponnum
                 : prop->obj != NULL ? prop->obj->type : -1,
                 prop->pos.x, prop->pos.y, prop->pos.z,
                 prop->stan != NULL ? stanGetPositionYValue(prop->stan, prop->pos.x, prop->pos.z) : -1.0f,
                 sqrtf(dx * dx + dz * dz));
}

static s32 gevrBotFetchesFirst(s32 slot, struct player *pl, GevrBot *bot)
{
    PropRecord *pickup;

    if (bot->weapon > ITEM_FIST)
    {
        return FALSE;
    }
    if (bot->gotoprop != NULL)
    {
        return TRUE;
    }
    if (bot->fetchwait60 > 0)
    {
        bot->fetchwait60 -= g_ClockTimer;
        return FALSE;
    }
    pickup = gevrBotFindPickup(slot, pl, bot, TRUE);
    if (pickup != NULL && gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, pickup->stan, &pickup->pos))
    {
        bot->gotoprop = pickup;
        bot->gotottl60 = 60 * 15;
        bot->routeticks = 0;
        bot->distmode = BOT_DIST_NONE;
        gevrBotFetchLog(slot, pl, pickup);
        return TRUE;
    }
    bot->fetchwait60 = 60 * 3;
    return FALSE;
}

/*
 * Every ten seconds a line per bot of its arms (#432, the play test reads it):
 * its ticks alive, those with only fists, the trigger presses at a foe and
 * how many were pitched more than 10 degrees off it; and those it stood still
 * with a loaded launcher and a foe in sight, not firing: too near for the
 * blast, or the round's way not clear.
 */
static void gevrBotArmsLog(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    bot->armsticks++;
    if (bot->weapon <= ITEM_FIST) bot->dryticks++;
    if ((pad->button & Z_TRIG) && bot->target >= 0 && bot->targetinsight && g_playerPointers[bot->target] != NULL &&
        g_playerPointers[bot->target]->prop != NULL)
    {
        f32 off = gevrBotWrap(gevrBotPitchAt(pl, g_playerPointers[bot->target]) - bot->verta);

        bot->shots++;
        if (off > 10.0f || off < -10.0f) bot->wildshots++;
    }
    if (gevrBotWeaponPref(pl->hands[GUNRIGHT].weaponnum)->distconfig == BOT_DISTCFG_SHOOTEXPLOSIVE &&
        pl->hands[GUNRIGHT].weapon_ammo_in_magazine > 0 && bot->target >= 0 && bot->targetinsight &&
        pad->stick_y == 0 && !(pad->button & (Z_TRIG | L_CBUTTONS | R_CBUTTONS)))
    {
        if (bot->distance[bot->target] < BOT_BLAST_CLEAR) bot->heldnear++;
        else bot->heldblocked++;
    }
    bot->armslog60 -= g_ClockTimer;
    if (bot->armslog60 > 0) return;
    bot->armslog60 = 60 * 10;
    sysLogPrintf(1, "bots: slot %d arms: %d ticks, %d with fists alone; %d shots, %d pitched over 10 degrees off; "
                 "stood with a launcher held: %d too near, %d blocked",
                 slot, bot->armsticks, bot->dryticks, bot->shots, bot->wildshots, bot->heldnear, bot->heldblocked);
    bot->armsticks = bot->dryticks = bot->shots = bot->wildshots = bot->heldnear = bot->heldblocked = 0;
}

/*
 * Not into a live blast: a blast burns for up to three seconds and reaches
 * its type's damage range (explosion.c g_ExplosionTypes). A bot charging its
 * foe down a slope fired three rockets and ran into its own, killing itself
 * two seconds after its last (test_ctf_bot_arms.py, 2026-12-16). In one's
 * reach, it walks straight away from it, whoever set it off.
 */
extern s_explosiontype g_ExplosionTypes[];
static void gevrBotKeepOffBlasts(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    const f32 rad = bot->theta * (M_PI_F / 180.0f);
    const f32 fx = -sinf(rad);   /* gevrBotHeading's forward */
    const f32 fz = cosf(rad);
    s32 i;

    if (g_ExplosionBuffer == NULL)
    {
        return;
    }
    for (i = 0; i < EXPLOSION_BUFFER_LEN; i++)
    {
        struct Explosion *e = &g_ExplosionBuffer[i];
        const s_explosiontype *type;
        f32 dx;
        f32 dz;
        f32 reach;

        if (e->prop == NULL || e->harmless || e->explosion_type < 0)
        {
            continue;
        }
        type = &g_ExplosionTypes[(s32)e->explosion_type];
        if (type->damage <= 0.0f)
        {
            continue;
        }
        dx = e->prop->pos.x - pl->prop->pos.x;
        dz = e->prop->pos.z - pl->prop->pos.z;
        reach = type->dmg_range + 300.0f;   /* its edge still hurt a bot at +150 */
        if (dx * dx + dz * dz < reach * reach)
        {
            /* straight away from it, ahead or back, no sidestep across it */
            pad->stick_y = dx * fx + dz * fz > 0.0f ? -BOT_STICK_FULL / 2 : BOT_STICK_FULL / 2;
            pad->button &= ~(L_CBUTTONS | R_CBUTTONS);
            if (bot->blastlogged != e)
            {
                bot->blastlogged = e;
                sysLogPrintf(1, "bots: slot %d keeps off a blast at %.0f,%.0f,%.0f from %.0f,%.0f,%.0f (%.0f away, age %d)",
                             slot, e->prop->pos.x, e->prop->pos.y, e->prop->pos.z,
                             pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z, sqrtf(dx * dx + dz * dz), (s32)e->age);
            }
            return;
        }
    }
}

static void gevrBotThink(s32 slot, struct player *pl, GevrBot *bot, OSContPad *pad)
{
    s32 diff = gevrNetBotDifficulty();
    f32 oldtheta = bot->theta;

    s32 scenario = get_scenario();
    s32 prizeitem = scenario == SCENARIO_TLD ? ITEM_TOKEN : scenario == SCENARIO_MWTGG ? ITEM_GOLDENGUN : ITEM_UNARMED;
    PropRecord *prize = NULL;
    s32 holder = -1;
    s32 k;

    for (k = 0; k < 4; k++)
    {
        if (bot->skip60[k] > 0) bot->skip60[k] -= g_ClockTimer;   /* pickups it failed to reach */
    }
    bot->frame60 += g_ClockTimer;
    bot->routeticks += g_ClockTimer;
    gevrBotChooseTarget(slot, pl, bot, diff);
    if (slot != netCatchOddjob())   /* Catch Oddjob's Oddjob stays unarmed (gevr_catch.c) */
    {
        gevrBotChooseWeapon(slot, pl, bot);
        gevrBotReload(slot, pl, bot, pad);
    }

    if (slot == netCatchOddjob())
    {
        /* Catch Oddjob's Oddjob: unarmed, he runs, as the flag's holder does, to
         * the start pad farthest from the nearest hunter, again every three
         * seconds or sooner with one within 8 m */
        s32 near = 0;
        s32 i;

        for (i = 0; i < MAX_PLAYER_COUNT; i++)
        {
            if (gevrBotFoe(slot, i) && bot->distance[i] < 800.0f) near = 1;
        }
        bot->fleettl60 -= g_ClockTimer;
        if (bot->route.count == 0 || bot->fleettl60 <= 0 || (near && bot->fleettl60 < 60 * 2))
        {
            gevrBotFlee(slot, pl, bot);
            bot->fleettl60 = 60 * 3;
        }
        bot->gotoprop = NULL;
        gevrBotWalkRoute(slot, pl, bot, pad, TRUE);
        gevrBotKeepOffBlasts(slot, pl, bot, pad);   /* every path: off live blasts */
        gevrBotUnstick(slot, pl, bot, pad);
        return;
    }
    if (netSndPlaying() && !gevrBotFetchesFirst(slot, pl, bot))
    {
        /*
         * Search and destroy (gevr_snd.c gevrSndBotGoal, GE32's bots): to the
         * round's site or the bomb, armed first; standing on it, the host
         * counts its plant or defuse while it fights from there.
         */
        coord3d goal;
        StandTile *goalstan = NULL;
        const s32 go = gevrSndBotGoal(slot, &goal, &goalstan);

        if (go == 2)
        {
            bot->route.count = 0;
            bot->gotoprop = NULL;
            bot->distmode = BOT_DIST_NONE;
            gevrBotWalkFighting(slot, pl, bot, pad, diff);
            gevrBotKeepOffBlasts(slot, pl, bot, pad);
            return;
        }
        if (go == 1)
        {
            bot->fleettl60 -= g_ClockTimer;
            if (bot->route.count == 0 || bot->fleettl60 <= 0)
            {
                gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, goalstan, &goal);
                bot->routeticks = 0;
                bot->fleettl60 = 60 * 2;
            }
            bot->gotoprop = NULL;
            bot->distmode = BOT_DIST_NONE;
            if (bot->route.count == 0)
            {
                gevrBotTurnTo(bot, gevrBotHeading(&pl->prop->pos, &goal), BOT_TURN_PER_TICK * 2.0f);
                gevrBotMoveToward(pl, bot, &goal, pad);
            }
            else
            {
                gevrBotWalkFighting(slot, pl, bot, pad, diff);
            }
            gevrBotAvoidPlayers(slot, pl, bot, pad);
            gevrBotKeepOffBlasts(slot, pl, bot, pad);
            gevrBotUnstick(slot, pl, bot, pad);
            return;
        }
    }
    if (netCtfPlaying() && (gevrBotFetchesFirst(slot, pl, bot) == 0 || gevrCtfCarries(slot)))
    {
        /*
         * Capture the flag (gevr_ctf.c gevrCtfBotGoal, PD's Capture the Case
         * bots): home with the flag, after its own flag's carrier, to its own
         * flag down, or for the other flag; armed first (a bot with no gun
         * fetches one as in a deathmatch). The route again every two seconds,
         * the goal moving; shooting back on the way.
         */
        coord3d goal;
        StandTile *goalstan = NULL;
        s32 chase = -1;

        if (gevrCtfBotGoal(slot, &goal, &goalstan, &chase))
        {
            if (chase >= 0 && gevrBotFoe(slot, chase))
            {
                gevrBotSetTarget(bot, chase);
            }
            bot->fleettl60 -= g_ClockTimer;
            if (bot->route.count == 0 || bot->fleettl60 <= 0)
            {
                gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, goalstan, &goal);
                bot->routeticks = 0;
                bot->fleettl60 = 60 * 2;
            }
            bot->gotoprop = NULL;
            bot->distmode = BOT_DIST_NONE;
            if (bot->route.count == 0)
            {
                /* no floor to it from here: straight at it */
                gevrBotTurnTo(bot, gevrBotHeading(&pl->prop->pos, &goal), BOT_TURN_PER_TICK * 2.0f);
                gevrBotMoveToward(pl, bot, &goal, pad);
            }
            else
            {
                gevrBotWalkFighting(slot, pl, bot, pad, diff);
            }
            gevrBotAvoidPlayers(slot, pl, bot, pad);
            gevrBotKeepOffBlasts(slot, pl, bot, pad);
            gevrBotUnstick(slot, pl, bot, pad);
            return;
        }
    }
    if (prizeitem != ITEM_UNARMED)
    {
        prize = gevrBotPrize(prizeitem, &holder);
        if (holder == slot && prizeitem == ITEM_TOKEN)
        {
            /* the flag scores by the second: keep it away from everyone, no gun to fire */
            bot->fleettl60 -= g_ClockTimer;
            if (bot->route.count == 0 || bot->fleettl60 <= 0)
            {
                gevrBotFlee(slot, pl, bot);
                bot->fleettl60 = 60 * 4;
            }
            bot->gotoprop = NULL;
            gevrBotWalkRoute(slot, pl, bot, pad, TRUE);
            gevrBotKeepOffBlasts(slot, pl, bot, pad);   /* every path: off live blasts */
            gevrBotUnstick(slot, pl, bot, pad);
            return;
        }
        if (holder >= 0 && gevrBotFoe(slot, holder))
        {
            /* a foe has the prize: it is the target, seen or not */
            gevrBotSetTarget(bot, holder);
        }
        if (prize != NULL && bot->gotoprop != prize &&
            gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, prize->stan, &prize->pos))
        {
            /* the prize on the floor beats any other pickup */
            bot->gotoprop = prize;
            bot->gotottl60 = 60 * 20;
            bot->routeticks = 0;
            bot->distmode = BOT_DIST_NONE;
        }
    }

    /*
     * PD's main loop order (bot.c botTickUnpaused): a gun better than the
     * one in hand, or ammo it is short of, comes first unless a foe is in
     * sight and armed against; with nothing to fight, any pickup.
     */
    if (bot->gotoprop != NULL &&
        (bot->gotoprop->timetoregen > 0 || bot->gotoprop->parent != NULL || bot->gotottl60 <= 0 ||
         !(bot->gotoprop->flags & PROPFLAG_ENABLED)))
    {
        if (bot->gotottl60 <= 0)
        {
            gevrBotSkipPickup(bot, bot->gotoprop);   /* not reached in its time: another pickup */
        }
        if (bot->weapon <= ITEM_FIST && bot->gotottl60 <= 0)
        {
            sysLogPrintf(1, "bots: slot %d gives up its fetch at %.0f,%.0f,%.0f, still %.0f off", slot,
                         pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z,
                         sqrtf((bot->gotoprop->pos.x - pl->prop->pos.x) * (bot->gotoprop->pos.x - pl->prop->pos.x) +
                               (bot->gotoprop->pos.z - pl->prop->pos.z) * (bot->gotoprop->pos.z - pl->prop->pos.z)));
        }
        bot->gotoprop = NULL;
        bot->route.count = 0;
    }
    if (bot->gotoprop == NULL && (bot->target < 0 || !bot->targetinsight ||
                                  (bot->weapon <= ITEM_FIST && netBotPersonality(slot) != NET_PERS_RUSHER)) &&
        !gevrBotCamping(slot, pl, bot))
    {
        PropRecord *pickup = gevrBotFindPickup(slot, pl, bot, bot->target < 0);

        if (pickup != NULL && gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, pickup->stan, &pickup->pos))
        {
            bot->gotoprop = pickup;
            bot->gotottl60 = 60 * 15;
            bot->routeticks = 0;
            bot->distmode = BOT_DIST_NONE;
            if (bot->weapon <= ITEM_FIST) gevrBotFetchLog(slot, pl, pickup);
        }
    }
    if (bot->gotoprop != NULL)
    {
        bot->gotottl60 -= g_ClockTimer;
        /* a KazeSim attacks on sight, armed or not (bot.c botTickUnpaused) */
        if (bot->gotoprop != prize && bot->target >= 0 && bot->targetinsight &&
            (bot->weapon > ITEM_FIST || netBotPersonality(slot) == NET_PERS_RUSHER))
        {
            bot->gotoprop = NULL;
            bot->route.count = 0;
        }
    }

    if (bot->gotoprop != NULL)
    {
        gevrBotWalkFighting(slot, pl, bot, pad, diff);
        if (bot->route.count == 0)
        {
            if (bot->weapon <= ITEM_FIST)
            {
                sysLogPrintf(1, "bots: slot %d route ends at %.0f,%.0f,%.0f, its fetch %.0f off", slot,
                             pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z,
                             sqrtf((bot->gotoprop->pos.x - pl->prop->pos.x) * (bot->gotoprop->pos.x - pl->prop->pos.x) +
                                   (bot->gotoprop->pos.z - pl->prop->pos.z) * (bot->gotoprop->pos.z - pl->prop->pos.z)));
            }
            bot->gotoprop = NULL;
        }
    }
    else if (gevrBotCamping(slot, pl, bot))
    {
        gevrBotCamp(slot, pl, bot, pad, diff);
    }
    else if (bot->target >= 0)
    {
        struct player *op = g_playerPointers[bot->target];
        s32 mode = gevrBotDistMode(slot, pl, bot, diff);

        if (bot->targetinsight)
        {
            /* face the target, off by the aim error (bot.c botTick); pitch straight at its chest */
            f32 dx = op->prop->pos.x - pl->prop->pos.x;
            f32 dz = op->prop->pos.z - pl->prop->pos.z;
            f32 dy = (op->prop->pos.y - 30.0f) - pl->prop->pos.y;
            f32 flat = sqrtf(dx * dx + dz * dz);
            f32 heading = gevrBotHeading(&pl->prop->pos, &op->prop->pos) + bot->extraangle * (180.0f / M_PI_F);
            f32 off = gevrBotTurnTo(bot, heading, BOT_TURN_PER_TICK);

            /* the game's atan2f runs 0..2 pi (math_atan2f.c): a target below is near 360, not below 0 */
            bot->verta = gevrBotWrap(atan2f(dy, flat > 1.0f ? flat : 1.0f) * (180.0f / M_PI_F));
            /* PD's fire rule (bot.c botTickUnpaused): in sight, reacted, within 45 degrees */
            if (bot->shootdelaytimer60 >= s_difficulties[diff].shootdelay && off < 45.0f && off > -45.0f &&
                gevrBotCanFire(pl, bot))
            {
                pad->button |= Z_TRIG;
            }
        }
        if (mode != bot->distmode || bot->distmodettl60 <= 0)
        {
            bot->distmode = mode;
            bot->distmodettl60 = 60;
            if (mode == BOT_DIST_ADVANCE || mode == BOT_DIST_GOTO)
            {
                if (gevrBotNavPlan(&bot->route, pl->prop->stan, &pl->prop->pos, op->prop->stan, &op->prop->pos))
                {
                    bot->routeticks = 0;
                }
                else
                {
                    /* no floor to it from here (a lift, or the search's budget):
                     * roam meanwhile, not stand still all match */
                    gevrBotPickRoam(pl, bot);
                }
            }
            else
            {
                bot->route.count = 0;
            }
        }
        bot->distmodettl60 -= g_ClockTimer;
        if (mode == BOT_DIST_BACKUP)
        {
            coord3d away = pl->prop->pos;

            away.x += pl->prop->pos.x - op->prop->pos.x;
            away.z += pl->prop->pos.z - op->prop->pos.z;
            gevrBotMoveToward(pl, bot, &away, pad);
        }
        else if (mode != BOT_DIST_OK)
        {
            gevrBotWalkRoute(slot, pl, bot, pad, !bot->targetinsight);
        }
    }
    else
    {
        bot->distmode = BOT_DIST_NONE;
        if (bot->route.count == 0 || bot->routeticks > 60 * 20)
        {
            gevrBotPickRoam(pl, bot);
        }
        gevrBotWalkRoute(slot, pl, bot, pad, TRUE);
    }
    gevrBotAvoidPlayers(slot, pl, bot, pad);
    gevrBotKeepOffBlasts(slot, pl, bot, pad);
    gevrBotUnstick(slot, pl, bot, pad);
    gevrBotPersonalityLog(slot, pl, bot);
    /* PD's speedtheta: the turn, radians a tick, scaled as bot.c scales it */
    bot->speedtheta = gevrBotWrap(bot->theta - oldtheta) * (M_PI_F / 180.0f) / (g_ClockTimer > 0 ? g_ClockTimer : 1) * 16.236389160156f;
}

/*
 * Before the bot's move tick (boss.c), as the current player: its brain fills
 * the pad the tick reads, its view is set, and the tick runs the flat game's
 * paths, the headset's being the local player's alone. Returns whether the
 * slot is a bot this tick (gevrBotTickEnd's argument).
 */
s32 gevrBotTickBegin(s32 slot)
{
    struct player *pl;
    GevrBot *bot;
    OSContPad pad;

#ifdef GEVR_HEADLESS
    extern int gevrServerIdle(void);   /* server_host.c: nobody connected, the bots stand still */
#endif

    if (!gevrBotRuns(slot) || g_playerPointers[slot]->prop == NULL
#ifdef GEVR_HEADLESS
        || gevrServerIdle()
#endif
       )
    {
        if (slot >= 0 && slot < MAX_PLAYER_COUNT)
        {
            s_bots[slot].started = FALSE;
        }
        return FALSE;
    }
    pl = g_playerPointers[slot];
    bot = &s_bots[slot];
    if (!bot->started)
    {
        memset(bot, 0, sizeof(*bot));
        memset(s_unreached, 0, sizeof(s_unreached));   /* a new match's props: none failed yet */
        bot->started = TRUE;
        bot->target = -1;
        bot->distmode = BOT_DIST_NONE;
        bot->theta = pl->vv_theta;
        bot->verta = 0.0f;
    }
    memset(&pad, 0, sizeof(pad));
    if (pl->bonddead)
    {
        /* PD's simulant fades out and is back after 90 ticks (chraction.c chrTickDead) */
        bot->deadticks += g_ClockTimer;
        s_hold[slot].camped = FALSE;   /* a camper finds a new spot where it comes back */
        if (bot->deadticks >= 90)
        {
            gevrBotRespawn();
        }
        if (!pl->bonddead)
        {
            bot->theta = pl->vv_theta;
            bot->verta = 0.0f;
            bot->route.count = 0;
            bot->target = -1;
            bot->distmode = BOT_DIST_NONE;
            bot->targetinsighttemperature = 0;
        }
    }
    else
    {
        if (bot->deadticks > 0)
        {
            bot->stillticks = 0;   /* back from the dead: not stuck where it died */
            bot->lastpos = pl->prop->pos;
            bot->spawn60 = bot->frame60;
        }
        bot->deadticks = 0;
        if (!g_gevrBotsStill)
        {
            gevrBotThink(slot, pl, bot, &pad);
            gevrBotArmsLog(slot, pl, bot, &pad);
        }
        else if (g_gevrBotsStill == 2 && pl->hands[GUNRIGHT].weaponnum != s_fireitem)
        {
            /* "botsfire": its gun drawn first, the game's own way (gevrBotChooseWeapon) */
            bot->changeguntimer60 -= g_ClockTimer;
            if (bot->changeguntimer60 <= 0)
            {
                currentPlayerEquipWeaponWrapper(GUNRIGHT, s_fireitem);
                bot->changeguntimer60 = 60;
            }
        }
        else if (g_gevrBotsStill == 2 && pl->hands[GUNRIGHT].weapon_ammo_in_magazine <= 0)
        {
            gevrBotReload(slot, pl, bot, &pad);   /* empty: reloaded as it would, then fires on */
        }
        else if (g_gevrBotsStill == 2)
        {
            pad.button |= Z_TRIG;
        }
    }
    bot->pressed = pad.button & ~bot->pad.button;
    bot->pad = pad;
    pl->cur_player_control_type_0 = CONTROLLER_CONFIG_HONEY;
    if (!pl->bonddead)
    {
        gevrBotSetView(pl, bot->theta, bot->verta);
    }
    bot->stereo = g_gevrStereo;
    g_gevrStereo = FALSE;
    return TRUE;
}

/* After the bot's move tick: the headset's mode back, and the bot's own view
 * over the auto-aim and look-ahead the tick applied */
void gevrBotTickEnd(s32 slot, s32 began)
{
    struct player *pl;

    if (!began)
    {
        return;
    }
    g_gevrStereo = s_bots[slot].stereo;
    pl = g_playerPointers[slot];
    if (pl != NULL && !pl->bonddead)
    {
        gevrBotSetView(pl, s_bots[slot].theta, s_bots[slot].verta);
    }
}
