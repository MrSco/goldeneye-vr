/*
 * Capture the flag (GE32's scenario; net_ctf.h has the rules, net_core.c the
 * host's state every machine plays by): the bases, each side's spawns, the
 * two flags drawn where they are, the host's step, the line along the top of
 * the screen and where a bot goes.
 *
 * GE32's own strings give its look (play.ge32.net, read 2026-12-04):
 * "%s took the %s flag", "%s dropped the %s flag", "%s returned the %s flag",
 * "%s CAPTURED the %s flag", "%s%s flag returned", "YOU HAVE THE FLAG",
 * "%s HAS YOUR FLAG", "YOUR FLAG IS DOWN", "MI6 %d - %d JANUS". Its sides are
 * MI6 and Janus; ours keep the lobby's Red and Blue (front.c's Red Team, Blue
 * Team), the flags tinted to match. Perfect Dark's Capture the Case is the
 * model for the rest (dabs-mod capturethecase.inc, bot.c).
 *
 * The bases: the two start pads farthest apart (red the one listed first),
 * each side spawning on the pads nearer its own (PD's per-team spawn pads,
 * which GoldenEye's setups do not have). The flags are GoldenEye's Flag Tag
 * flag (PROP_FLAG), made as Horde makes its markers (propobj.c
 * gevrCreateItemInstanceIn): standing at the base, lying where it fell, or
 * on the carrier's back.
 */
#include <ultra64.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondview.h"
#include "player.h"
#include "stan.h"
#include "gevr_ctf.h"
#include "gevr_snd.h"
#include "net_game.h"
#include "net_rules.h"
#include "system.h"

extern bool netIsHost(void);
extern int netGetLocalSlot(void);
extern bool netSlotOccupied(int slot);
extern int netPlayerIsSpectator(int slot);
extern const char *netGetSlotName(int slot);
extern PadRecord *g_Startpad[];
extern s32 startpadcount;
extern s32 g_GlobalTimer;
extern ObjectRecord *gevrCreateItemInstanceIn(WeaponObjRecord *obj, PROP modelnum, s32 weaponid);
extern void setupUpdateObjectRoomPosition(ObjectRecord *obj);
extern void chrpropActivate(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
extern void chrpropDisable(PropRecord *prop);
extern void matrix_4x4_set_position_and_rotation_around_y(f32 *position, f32 angle, Mtxf *matrix);
extern void matrix_scalar_multiply(f32 scalar, f32 *matrix);
extern const char *gevrHudDirection(struct player *pl, const coord3d *to);   /* gevr_catch.c */
extern s32 gevrHudMetres(struct player *pl, const coord3d *to);

#define CTF_SPAWN_CLEAR_CM 1000.0f    /* a respawn pad with no foe this near, where there is one */
#define CTF_DEFEND_CM 800.0f          /* a defending bot back to its base past this */
#define CTF_NOTICE_TICKS 180          /* an event on the line this long (60 a second) */
#define CTF_CARRY_LIFT_CM 90.0f       /* a carried flag's foot over the carrier's floor */
#define CTF_CARRY_BACK_CM 30.0f       /* and behind him */
#define CTF_FLAG_SIZE 1.5f            /* the flag drawn larger than Flag Tag's, a base's mark across a map */
#define CTF_FLAG_FOOT 46.0f           /* PflagZ's pole reaches this far below its origin (cm, at its own size) */
#define CTF_TINT_A 0x90               /* the side's colour blended in at least this much (gevrCtfPlace) */
#define CTF_SPIN_TICKS 480u           /* a flag at rest turns once in this long (8 s) */

static const char *const s_sides[2] = { "RED", "BLUE" };
static const u8 s_tint[2][3] = { { 0xFF, 0x48, 0x40 }, { 0x50, 0x78, 0xFF } };

/* --- the bases and the sides' spawns --- */

static s32 s_base[2] = { -1, -1 };

static f32 gevrCtfPadDist2(const PadRecord *a, const PadRecord *b)
{
    const f32 dx = a->pos.x - b->pos.x, dy = a->pos.y - b->pos.y, dz = a->pos.z - b->pos.z;

    return dx * dx + dz * dz + 4.0f * dy * dy;   /* a floor apart counts for more than its height */
}

/* the two start pads farthest apart: red's, then blue's; FALSE with fewer than two */
static s32 gevrCtfFindBases(void)
{
    f32 best = -1.0f;
    s32 i;
    s32 j;

    s_base[0] = s_base[1] = -1;
    for (i = 0; i < startpadcount; i++)
    {
        if (g_Startpad[i] == NULL || g_Startpad[i]->stan == NULL) continue;
        for (j = i + 1; j < startpadcount; j++)
        {
            f32 d;

            if (g_Startpad[j] == NULL || g_Startpad[j]->stan == NULL) continue;
            d = gevrCtfPadDist2(g_Startpad[i], g_Startpad[j]);
            if (d > best)
            {
                best = d;
                s_base[0] = i;
                s_base[1] = j;
            }
        }
    }
    return s_base[0] >= 0;
}

/* a side's start pads, those nearer its base than the other's, the nearest first */
static s32 gevrCtfSidePads(s32 team, s32 *out)
{
    s32 n = 0;
    s32 i;

    for (i = 0; i < startpadcount; i++)
    {
        f32 mine;
        s32 k;

        if (g_Startpad[i] == NULL || g_Startpad[i]->stan == NULL) continue;
        mine = gevrCtfPadDist2(g_Startpad[i], g_Startpad[s_base[team]]);
        if (mine >= gevrCtfPadDist2(g_Startpad[i], g_Startpad[s_base[1 - team]]) && i != s_base[team]) continue;
        for (k = n; k > 0 && gevrCtfPadDist2(g_Startpad[out[k - 1]], g_Startpad[s_base[team]]) > mine; k--)
        {
            out[k] = out[k - 1];
        }
        out[k] = i;
        n++;
    }
    return n;
}

/* the sides' bases and pads, for Search and destroy too (gevr_snd.c) */
s32 gevrSidesBases(s32 *red, s32 *blue)
{
    if (!gevrCtfFindBases()) return FALSE;
    *red = s_base[0];
    *blue = s_base[1];
    return TRUE;
}

s32 gevrSidesPads(s32 team, s32 *out)
{
    return s_base[0] >= 0 && startpadcount <= 64 ? gevrCtfSidePads(team, out) : 0;
}

/* the scenarios played on sides with bases: Capture the flag, Search and destroy */
static s32 gevrCtfSided(void)
{
    return netCtfScenario() || netSndScenario();
}

/*
 * A stage's placing (every machine places every slot): the side's pads in
 * turn by the slot's place among its side's, the same on every machine;
 * share: how many before it took that pad (bondview_r.c stands it beside).
 */
s32 gevrCtfStartPad(s32 slot, s32 *share)
{
    s32 pads[64];
    s32 team;
    s32 n;
    s32 idx = 0;
    s32 i;

    if (!gevrCtfSided() || startpadcount > 64 || !gevrCtfFindBases()) return -1;
    team = netGetActiveSlotTeam(slot);
    if (team != NET_TEAM_RED && team != NET_TEAM_BLUE) return -1;
    n = gevrCtfSidePads(team, pads);
    if (n <= 0) return -1;
    for (i = 0; i < slot && i < MAX_PLAYER_COUNT; i++)
    {
        if (netGetActiveSlotTeam(i) == team) idx++;
    }
    if (share != NULL) *share = idx / n;
    {
        /* once a placing (bondview_r.c asks twice: the pad, then its share) */
        static s32 s_logged = -1;
        const s32 key = slot * 64 + pads[idx % n];

        if (key != s_logged)
        {
            s_logged = key;
            sysLogPrintf(LOG_NOTE, "%s: slot %d (side %d) starts at pad %d, %d of %d on its side",
                         netSndScenario() ? "snd" : "ctf", slot, team,
                         pads[idx % n], idx, n);
        }
    }
    return pads[idx % n];
}

/* A respawn: the side's pads in turn, the first with no foe within 10 m, as
 * bondviewGetRandomSpawnPadIndex keeps players apart */
s32 gevrCtfRespawnPad(void)
{
    s32 pads[64];
    const s32 slot = get_cur_playernum();
    s32 team;
    s32 n;
    s32 start;
    s32 k;

    if (!gevrCtfSided() || startpadcount > 64 || !gevrCtfFindBases()) return -1;
    team = netGetActiveSlotTeam(slot);
    if (team != NET_TEAM_RED && team != NET_TEAM_BLUE) return -1;
    n = gevrCtfSidePads(team, pads);
    if (n <= 0) return -1;
    start = g_CurrentPlayer->field_29E0++;
    if (start < 0) start = -start;
    for (k = 0; k < n; k++)
    {
        PadRecord *pad = g_Startpad[pads[(start + k) % n]];
        s32 clear = TRUE;
        s32 i;

        for (i = 0; i < MAX_PLAYER_COUNT && clear; i++)
        {
            struct player *op = g_playerPointers[i];
            f32 dx;
            f32 dz;

            if (i == slot || op == NULL || op->prop == NULL || op->bonddead || !netSlotOccupied(i) ||
                netGetActiveSlotTeam(i) == team) continue;
            dx = op->prop->pos.x - pad->pos.x;
            dz = op->prop->pos.z - pad->pos.z;
            clear = dx * dx + dz * dz >= CTF_SPAWN_CLEAR_CM * CTF_SPAWN_CLEAR_CM;
        }
        if (clear) break;
    }
    k = pads[(start + (k < n ? k : 0)) % n];
    sysLogPrintf(LOG_NOTE, "%s: slot %d (side %d) respawns at pad %d", netSndScenario() ? "snd" : "ctf", slot, team, k);
    return k;
}

/* --- the flags on screen --- */

static WeaponObjRecord s_flagrec[2];   /* their own records, outside the game's weapon slots */
static ObjectRecord *s_flag[2];
static s32 s_frame = -1;
static u16 s_seq;                      /* the last event seen, and when */
static s32 s_seqat = -100000;
static s32 s_said;                     /* the bases' log line, once a stage */
static s32 s_placed;                   /* logged once: each flag's place (bits 0-1), each flag and state drawn (2-7) */

void gevrCtfStageLoaded(void)
{
    s_flag[0] = s_flag[1] = NULL;
    s_frame = -1;
    s_said = FALSE;
    s_placed = 0;
}

/*
 * The flag in place: standing on the floor below at, lifted, turned yaw
 * (radians), tinted its side's. GoldenEye's flag (PflagZ) is modelled lying
 * down, its pole along the model's z (Flag Tag's lies on the floor, flat to
 * it, and here sank into it): its z turns up, its y back, its cloth (x) stays
 * across; CTF_FLAG_SIZE times the model's own size. The tint is the shade
 * colour, which objRender blends in as fog by its alpha (force pull's glow,
 * gevr_forcepull.c), so the alpha is raised to show it in a lit room.
 */
/* one of the two flags, whose tint is its shade colour (propobj.c keeps it on a Bean model, #441) */
s32 gevrCtfIsFlag(ObjectRecord *obj)
{
    return obj != NULL && (obj == s_flag[0] || obj == s_flag[1]);
}

static void gevrCtfPlace(s32 f, const coord3d *at, f32 lift, f32 yaw)
{
    ObjectRecord *obj = s_flag[f];
    coord3d pos = *at;
    coord3d probe = *at;
    f32 floor = at->y;
    StandTile *tile = stanFindTileBelowPos(&probe, NULL, &floor);
    const f32 scale = obj->model->scale * CTF_FLAG_SIZE;
    const f32 c = cosf(yaw);
    const f32 s = sinf(yaw);
    s32 k;

    if (tile != NULL) pos.y = floor + lift + CTF_FLAG_FOOT * CTF_FLAG_SIZE;
    matrix_4x4_set_position_and_rotation_around_y(pos.f, yaw, &obj->mtx);
    obj->mtx.m[1][0] = -s;
    obj->mtx.m[1][1] = 0.0f;
    obj->mtx.m[1][2] = -c;
    obj->mtx.m[2][0] = 0.0f;
    obj->mtx.m[2][1] = 1.0f;
    obj->mtx.m[2][2] = 0.0f;
    matrix_scalar_multiply(scale, obj->mtx.m[0]);
    obj->runtime_pos = pos;
    obj->prop->pos = pos;
    if (tile != NULL) obj->prop->stan = tile;
    setupUpdateObjectRoomPosition(obj);
    for (k = 0; k < 3; k++)
    {
        obj->shadecol.rgba[k] = obj->nextcol.rgba[k] = s_tint[f][k];
    }
    if (obj->shadecol.a < CTF_TINT_A) obj->shadecol.a = obj->nextcol.a = CTF_TINT_A;
    chrpropEnable(obj->prop);
    if (!(s_placed & (1 << f)))
    {
        /* once a stage: where each flag first stands (test_ctf_play.py) */
        s_placed |= 1 << f;
        sysLogPrintf(LOG_NOTE, "ctf: the %s flag stands at %.0f %.0f %.0f (floor %s, room %d, scale %.3f)", f == 0 ? "red" : "blue",
                     pos.x, pos.y, pos.z, tile != NULL ? "found" : "none", obj->prop->rooms[0], obj->model->scale);
    }
}

static void gevrCtfDrawFlags(const NetCtfState *s)
{
    s32 f;

    for (f = 0; f < 2; f++)
    {
        const NetCtfFlag *fl = &s->flag[f];
        coord3d at;

        if (s_flag[f] != NULL && s_flag[f]->prop == NULL) s_flag[f] = NULL;   /* freed under us: make it again */
        if (s_flag[f] == NULL)
        {
            s_flag[f] = gevrCreateItemInstanceIn(&s_flagrec[f], PROP_FLAG, ITEM_UNARMED);
            if (s_flag[f] == NULL || s_flag[f]->prop == NULL || s_flag[f]->model == NULL)
            {
                s_flag[f] = NULL;
                continue;
            }
            /* to look at, not to take, shoot or bump into */
            s_flag[f]->flags |= PROPFLAG_UNCOLLECTABLE | PROPFLAG_INVINCIBLE;
            s_flag[f]->flags &= ~PROPFLAG_00000100;
            chrpropActivate(s_flag[f]->prop);
        }
        if (!s->bases)
        {
            chrpropDisable(s_flag[f]->prop);
            continue;
        }
        if (fl->state == NET_CTF_CARRIED)
        {
            struct player *pl = fl->carrier < MAX_PLAYER_COUNT ? g_playerPointers[fl->carrier] : NULL;
            f32 theta;

            if (pl == NULL || pl->prop == NULL)
            {
                chrpropDisable(s_flag[f]->prop);
                continue;
            }
            /* on his back: behind him, facing as he does (the view's heading, degrees) */
            theta = pl->vv_theta * (M_PI_F / 180.0f);
            at = pl->prop->pos;
            at.x += sinf(theta) * CTF_CARRY_BACK_CM;
            at.z -= cosf(theta) * CTF_CARRY_BACK_CM;
            gevrCtfPlace(f, &at, CTF_CARRY_LIFT_CM, theta);
        }
        else
        {
            at.x = fl->pos[0];
            at.y = fl->pos[1];
            at.z = fl->pos[2];
            /* turning slowly: the cloth is flat, so edge-on from one side it was a pole alone */
            gevrCtfPlace(f, &at, 0.0f, (f32)((u32)g_GlobalTimer % CTF_SPIN_TICKS) * (2.0f * M_PI_F / CTF_SPIN_TICKS));
        }
        if ((s_flag[f]->prop->flags & PROPFLAG_ONSCREEN) && !(s_placed & (4 << (f * 3 + fl->state))))
        {
            /* once a stage for each flag and state: in a view (test_ctf_play.py) */
            s_placed |= 4 << (f * 3 + fl->state);
            sysLogPrintf(LOG_NOTE, "ctf: the %s flag is drawn (%s)", f == 0 ? "red" : "blue",
                         fl->state == NET_CTF_CARRIED ? "carried" : fl->state == NET_CTF_DROPPED ? "down" : "at its base");
        }
    }
}

/* --- the host's step, every machine's frame --- */

static void gevrCtfHostTick(void)
{
    NetCtfPlayer p[MAX_PLAYER_COUNT];
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        struct player *pl = g_playerPointers[i];
        const s32 team = netGetActiveSlotTeam(i);

        p[i].in = netSlotOccupied(i) && !netPlayerIsSpectator(i) && pl != NULL && pl->prop != NULL && !pl->bonddead;
        p[i].team = (u8)(team == NET_TEAM_RED || team == NET_TEAM_BLUE ? team : 0xFF);
        p[i].pos[0] = p[i].in ? pl->prop->pos.x : 0.0f;
        p[i].pos[1] = p[i].in ? pl->prop->pos.y : 0.0f;
        p[i].pos[2] = p[i].in ? pl->prop->pos.z : 0.0f;
    }
    netCtfHostStep(p, MAX_PLAYER_COUNT);
}

/*
 * Each tick of a player (bondview2.c, beside Catch Oddjob's): once a frame,
 * this machine's bases (until the host's come), the host's step on its own
 * player's tick, and the flags drawn where they are.
 */
void gevrCtfTick(void)
{
    const NetCtfState *s;

    if (netSndScenario() && s_frame != g_GlobalTimer && gevrCtfFindBases() && !s_said && startpadcount <= 64)
    {
        /* Search and destroy's sides: each side's pads, as Capture the flag logs them (test_snd_play.py) */
        s32 pads[64];
        s32 t;

        s_said = TRUE;
        s_frame = g_GlobalTimer;
        for (t = 0; t < 2; t++)
        {
            char list[160];
            const s32 n = gevrCtfSidePads(t, pads);
            s32 k;
            u32 used = 0;

            list[0] = '\0';
            for (k = 0; k < n && used + 8 < sizeof(list); k++)
            {
                used += (u32)snprintf(list + used, sizeof(list) - used, " %d", pads[k]);
            }
            sysLogPrintf(LOG_NOTE, "snd: the %s side's pads:%s", t == 0 ? "red" : "blue", list);
        }
    }
    if (!netCtfScenario())
    {
        return;
    }
    if (netIsHost() && get_cur_playernum() == netGetLocalSlot() && netCtfPlaying())
    {
        gevrCtfHostTick();
    }
    if (s_frame == g_GlobalTimer)
    {
        return;
    }
    s_frame = g_GlobalTimer;
    if (gevrCtfFindBases())
    {
        const PadRecord *red = g_Startpad[s_base[0]];
        const PadRecord *blue = g_Startpad[s_base[1]];

        if (!s_said)
        {
            s_said = TRUE;
            sysLogPrintf(LOG_NOTE, "ctf: bases at start pads %d and %d of %d, %d m apart", s_base[0], s_base[1], startpadcount,
                         (s32)(sqrtf(gevrCtfPadDist2(red, blue)) / 100.0f));
            if (startpadcount <= 64)
            {
                /* each side's pads, nearest its base first (test_ctf_play.py checks the spawns against them) */
                s32 pads[64];
                s32 t;

                for (t = 0; t < 2; t++)
                {
                    char list[160];
                    const s32 n = gevrCtfSidePads(t, pads);
                    s32 k;
                    u32 used = 0;

                    list[0] = '\0';
                    for (k = 0; k < n && used + 8 < sizeof(list); k++)
                    {
                        used += (u32)snprintf(list + used, sizeof(list) - used, " %d", pads[k]);
                    }
                    sysLogPrintf(LOG_NOTE, "ctf: the %s side's pads:%s", t == 0 ? "red" : "blue", list);
                }
            }
        }
        if (netCtfPlaying())
        {
            netCtfOfferBases(red->pos.f, blue->pos.f);
        }
    }
    s = netCtfState();
    if (s->seq != s_seq)
    {
        s_seq = s->seq;
        s_seqat = g_GlobalTimer;
    }
    gevrCtfDrawFlags(s);
}

/* --- the line along the top --- */

static const char *gevrCtfName(s32 slot)
{
    const char *name = slot >= 0 && slot < MAX_PLAYER_COUNT ? netGetSlotName(slot) : NULL;

    return name != NULL && name[0] ? name : "?";
}

/* where a flag is now: its carrier, or its place */
static void gevrCtfFlagAt(const NetCtfFlag *fl, coord3d *at)
{
    if (fl->state == NET_CTF_CARRIED && fl->carrier < MAX_PLAYER_COUNT && g_playerPointers[fl->carrier] != NULL &&
        g_playerPointers[fl->carrier]->prop != NULL)
    {
        *at = g_playerPointers[fl->carrier]->prop->pos;
        return;
    }
    at->x = fl->pos[0];
    at->y = fl->pos[1];
    at->z = fl->pos[2];
}

/*
 * The line along the top (net_player_sync.c, when no other notice is up):
 * for three seconds each event as GE32 words it; then the carrier's way
 * home, the news of one's own flag, or the score and the way to the other
 * side's flag. narrow: a quarter split-screen view.
 */
void gevrCtfHudText(s32 slot, char *text, u32 size, s32 narrow)
{
    const NetCtfState *s = netCtfState();
    struct player *pl;
    s32 team;
    char where[48];
    char score[32];
    coord3d at;

    text[0] = '\0';
    if (!netCtfShown() || !s->bases || slot < 0 || slot >= MAX_PLAYER_COUNT)
    {
        return;
    }
    pl = g_playerPointers[slot];
    team = netGetActiveSlotTeam(slot);
    snprintf(score, sizeof(score), "RED %u - %u BLUE", s->captures[0], s->captures[1]);
    if (s->seq != 0 && s->ev != NET_CTF_EV_NONE && s->ev_flag < 2 && g_GlobalTimer - s_seqat < CTF_NOTICE_TICKS)
    {
        const char *side = s_sides[s->ev_flag];
        const char *who = s->ev_slot == slot ? "You" : gevrCtfName(s->ev_slot);

        switch (s->ev)
        {
        case NET_CTF_EV_TOOK:
            if (s->ev_slot == slot) snprintf(text, size, "%s", "YOU HAVE THE FLAG");
            else snprintf(text, size, "%s took the %s flag", who, side);
            return;
        case NET_CTF_EV_DROPPED: snprintf(text, size, "%s dropped the %s flag", who, side); return;
        case NET_CTF_EV_RETURNED: snprintf(text, size, "%s returned the %s flag", who, side); return;
        case NET_CTF_EV_CAPTURED:
            /* the score follows in three seconds: with it the line ran under the radar */
            if (narrow) snprintf(text, size, "%s CAPTURED", who);
            else snprintf(text, size, "%s CAPTURED the %s flag", who, side);
            return;
        case NET_CTF_EV_WENT_HOME: snprintf(text, size, "%s flag returned", side); return;
        }
    }
    if (pl == NULL || pl->prop == NULL || pl->bonddead || (team != NET_TEAM_RED && team != NET_TEAM_BLUE))
    {
        snprintf(text, size, "%s", score);
        return;
    }
    if (netCtfCarried(s, slot) >= 0)
    {
        at.x = s->base[team][0];
        at.y = s->base[team][1];
        at.z = s->base[team][2];
        snprintf(where, sizeof(where), "BASE %dm %s", gevrHudMetres(pl, &at), gevrHudDirection(pl, &at));
        /* no capture while its own flag is away (net_ctf.h): say so */
        if (s->flag[team].state != NET_CTF_HOME) snprintf(text, size, "%s", narrow ? "YOUR FLAG IS OUT" : "YOU HAVE THE FLAG - YOURS IS OUT");
        else snprintf(text, size, narrow ? "%s" : "YOU HAVE THE FLAG    %s", where);
        return;
    }
    gevrCtfFlagAt(&s->flag[team], &at);
    snprintf(where, sizeof(where), "%dm %s", gevrHudMetres(pl, &at), gevrHudDirection(pl, &at));
    if (s->flag[team].state == NET_CTF_CARRIED)
    {
        if (narrow) snprintf(text, size, "YOUR FLAG %s", where);
        else snprintf(text, size, "%s HAS YOUR FLAG    %s", gevrCtfName(s->flag[team].carrier), where);
        return;
    }
    if (s->flag[team].state == NET_CTF_DROPPED)
    {
        snprintf(text, size, narrow ? "YOUR FLAG DOWN %s" : "YOUR FLAG IS DOWN    %s", where);
        return;
    }
    if (s->flag[1 - team].state == NET_CTF_CARRIED)
    {
        snprintf(text, size, narrow ? "%s" : "%s    %s HAS THE FLAG", score, gevrCtfName(s->flag[1 - team].carrier));
        return;
    }
    gevrCtfFlagAt(&s->flag[1 - team], &at);
    snprintf(text, size, narrow ? "%s FLAG %dm %s" : "%s    FLAG %dm %s", narrow ? s_sides[1 - team] : score,
             gevrHudMetres(pl, &at), gevrHudDirection(pl, &at));
}

/* --- where a bot goes --- */

s32 gevrCtfCarries(s32 slot)
{
    return netCtfPlaying() && netCtfCarried(netCtfState(), slot) >= 0;
}

/* a place a bot can plan a route to: the floor under it */
static s32 gevrCtfGoal(const coord3d *at, coord3d *pos, StandTile **stan)
{
    coord3d probe = *at;
    f32 floor = at->y;

    *pos = *at;
    *stan = stanFindTileBelowPos(&probe, NULL, &floor);
    return *stan != NULL;
}

/*
 * PD's Capture the Case bots (bot.c, AIBOTCMD_GETCASE and _SAVECASE, and
 * botShouldReturnCtcToken): with the flag, home; its own flag carried off,
 * after the carrier (*chase); its own flag down, to it; otherwise every third
 * of a side defends its base, the rest go for the other flag (to their base
 * when a teammate has it). FALSE: nothing of the flags to do (a defender at
 * its base fights and roams as in a deathmatch).
 */
s32 gevrCtfBotGoal(s32 slot, coord3d *pos, StandTile **stan, s32 *chase)
{
    const NetCtfState *s = netCtfState();
    const s32 team = netGetActiveSlotTeam(slot);
    struct player *pl = slot >= 0 && slot < MAX_PLAYER_COUNT ? g_playerPointers[slot] : NULL;
    const NetCtfFlag *mine;
    const NetCtfFlag *theirs;
    coord3d at;
    s32 rank = 0;
    s32 i;

    *chase = -1;
    if (!netCtfPlaying() || !s->bases || pl == NULL || pl->prop == NULL || (team != NET_TEAM_RED && team != NET_TEAM_BLUE))
    {
        return FALSE;
    }
    mine = &s->flag[team];
    theirs = &s->flag[1 - team];
    if (netCtfCarried(s, slot) >= 0)
    {
        at.x = s->base[team][0];
        at.y = s->base[team][1];
        at.z = s->base[team][2];
        return gevrCtfGoal(&at, pos, stan);
    }
    if (mine->state == NET_CTF_CARRIED && mine->carrier < MAX_PLAYER_COUNT && g_playerPointers[mine->carrier] != NULL &&
        g_playerPointers[mine->carrier]->prop != NULL)
    {
        *chase = mine->carrier;
        *pos = g_playerPointers[mine->carrier]->prop->pos;
        *stan = g_playerPointers[mine->carrier]->prop->stan;
        return *stan != NULL;
    }
    if (mine->state == NET_CTF_DROPPED)
    {
        gevrCtfFlagAt(mine, &at);
        return gevrCtfGoal(&at, pos, stan);
    }
    for (i = 0; i < slot && i < MAX_PLAYER_COUNT; i++)
    {
        if (netSlotOccupied(i) && netGetActiveSlotTeam(i) == team) rank++;
    }
    at.x = s->base[team][0];
    at.y = s->base[team][1];
    at.z = s->base[team][2];
    if (rank % 3 == 2 || theirs->state == NET_CTF_CARRIED)
    {
        /* defending, or a teammate bringing the flag home: hold the base */
        const f32 dx = at.x - pl->prop->pos.x;
        const f32 dz = at.z - pl->prop->pos.z;

        if (dx * dx + dz * dz < CTF_DEFEND_CM * CTF_DEFEND_CM) return FALSE;
        return gevrCtfGoal(&at, pos, stan);
    }
    gevrCtfFlagAt(theirs, &at);
    return gevrCtfGoal(&at, pos, stan);
}
