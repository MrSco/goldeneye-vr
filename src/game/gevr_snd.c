/*
 * Search and destroy (GE32's scenario; net_snd.h has the rules, net_core.c
 * the host's round every machine plays by): the sites, the held plant and
 * defuse, everyone back on their side each round, the bomb, the line along
 * the top of the screen and where a bot goes.
 *
 * GE32's own strings give its words (play.ge32.net, read 2026-12-04): "plant
 * at A or B", "guard A and B", "HOLD E (pad A) TO PLANT", "TO DEFUSE",
 * "PLANTING %d%%", "DEFUSING %d%%", "BOMB PLANTED AT %c %d:%02d", "BOMB %c %dm
 * %s", "A %dm %s B %dm %s", "ROUND %d", "ROUND WON", "ROUND LOST", "attackers
 * eliminated", "defenders eliminated", "bomb defused", "the bomb went off",
 * "DEAD - you're back next round". Its sides are Janus (attack) and MI6
 * (defend); ours keep the lobby's Red and Blue, red attacking.
 *
 * The sides start and respawn as Capture the flag's do (gevr_ctf.c: the two
 * start pads farthest apart are the sides' bases, each side on the pads
 * nearer its own); the sites are on the defenders' half: its two pads
 * farthest apart (any two pads but the attackers' base on a stage with
 * fewer), A the one nearer the attackers. The bomb is GoldenEye's bomb case
 * (PROP_CHRBOMBCASE), made as Capture the flag makes its flags.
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
#include "explosion.h"
#include "gevr_snd.h"
#include "net_game.h"
#include "net_rules.h"
#include "joy.h"
#include "system.h"

extern bool netIsHost(void);
extern int netGetLocalSlot(void);
extern bool netSlotOccupied(int slot);
extern bool netSlotIsBot(int slot);
extern int netPlayerIsSpectator(int slot);
extern const char *netGetSlotName(int slot);
extern PadRecord *g_Startpad[];
extern s32 startpadcount;
extern s32 g_GlobalTimer;
extern s32 g_ClockTimer;
extern s32 g_gevrStereo;
extern s_explosiontype g_ExplosionTypes[];
extern ObjectRecord *gevrCreateItemInstanceIn(WeaponObjRecord *obj, PROP modelnum, s32 weaponid);
extern void setupUpdateObjectRoomPosition(ObjectRecord *obj);
extern void chrpropActivate(PropRecord *prop);
extern void chrpropEnable(PropRecord *prop);
extern void chrpropDisable(PropRecord *prop);
extern void matrix_4x4_set_position_and_rotation_around_y(f32 *position, f32 angle, Mtxf *matrix);
extern void matrix_scalar_multiply(f32 scalar, f32 *matrix);
extern struct ModelRoData_BoundingBoxRecord *chrobjGetBboxFromObjectRecord(ObjectRecord *obj);
extern f32 chrpropSumMatrixPosY(struct ModelRoData_BoundingBoxRecord *bbox, Mtxf *mtx);
extern void mp_respawn_handler_round(void);                                   /* bondview2.c */
extern s32 gevrSidesBases(s32 *red, s32 *blue);                                /* gevr_ctf.c */
extern s32 gevrSidesPads(s32 team, s32 *out);
extern const char *gevrHudDirection(struct player *pl, const coord3d *to);     /* gevr_catch.c */
extern s32 gevrHudMetres(struct player *pl, const coord3d *to);
extern s32 inputLastDevice(void);                                              /* port/src/input.c */

#define SND_NOTICE_TICKS 180          /* an event on the line this long (60 a second) */
#define SND_GUARD_CM 600.0f           /* a defending bot roams this near its site; an attacking one, the bomb */
#define SND_BOMB_SIZE 2.0f            /* the bomb case this many times its own size: a briefcase is small at a distance */
#define SND_BLAST 0xD                /* the grenade's explosion, the bomb going off (no harm: the round is over) */

static const char *const s_side[2] = { "RED - ATTACK", "BLUE - DEFEND" };

/* --- the sites --- */

static s32 s_sitepad[2] = { -1, -1 };

static f32 gevrSndPadDist2(const PadRecord *a, const PadRecord *b)
{
    const f32 dx = a->pos.x - b->pos.x, dy = a->pos.y - b->pos.y, dz = a->pos.z - b->pos.z;

    return dx * dx + dz * dz + 4.0f * dy * dy;
}

/* the defenders' half's two pads farthest apart, A the nearer the attackers; FALSE with no two */
static s32 gevrSndFindSites(void)
{
    s32 pads[64];
    s32 red;
    s32 blue;
    s32 n;
    f32 best = -1.0f;
    s32 i;
    s32 j;

    s_sitepad[0] = s_sitepad[1] = -1;
    if (startpadcount > 64 || !gevrSidesBases(&red, &blue)) return FALSE;
    n = gevrSidesPads(1, pads);
    if (n < 2)
    {
        n = 0;
        for (i = 0; i < startpadcount; i++)
        {
            if (i != red && g_Startpad[i] != NULL && g_Startpad[i]->stan != NULL) pads[n++] = i;
        }
    }
    for (i = 0; i < n; i++)
    {
        for (j = i + 1; j < n; j++)
        {
            const f32 d = gevrSndPadDist2(g_Startpad[pads[i]], g_Startpad[pads[j]]);

            if (d > best)
            {
                best = d;
                s_sitepad[0] = pads[i];
                s_sitepad[1] = pads[j];
            }
        }
    }
    if (s_sitepad[0] < 0) return FALSE;
    if (gevrSndPadDist2(g_Startpad[s_sitepad[1]], g_Startpad[red]) < gevrSndPadDist2(g_Startpad[s_sitepad[0]], g_Startpad[red]))
    {
        const s32 t = s_sitepad[0];

        s_sitepad[0] = s_sitepad[1];
        s_sitepad[1] = t;
    }
    return TRUE;
}

/* --- the bomb on screen --- */

static WeaponObjRecord s_bombrec;    /* its own record, outside the game's weapon slots */
static ObjectRecord *s_bomb;
static s32 s_frame = -1;
static u16 s_seq;                    /* the last event seen, and when */
static s32 s_seqat = -100000;
static s32 s_said;                   /* the sites' log line, once a stage */
static s32 s_drawn;                  /* the bomb's drawn line, once a round */
static u16 s_seen_round[MAX_PLAYER_COUNT];   /* each owned slot's last round begun (its respawn) */
static u16 s_blown;                  /* the round whose bomb went off here */

/* the use button held: each owned slot's plant or defuse */
static struct
{
    u8 act;          /* NET_SND_ACT_*, 0 none */
    u8 asked;        /* done and asked of the host: wait for its word */
    u16 seq;         /* the state's event when asked */
    u32 ms;
} s_hold[MAX_PLAYER_COUNT];

void gevrSndStageLoaded(void)
{
    s_bomb = NULL;
    s_frame = -1;
    s_said = FALSE;
    s_drawn = 0;
    s_blown = 0;
    memset(s_seen_round, 0, sizeof(s_seen_round));
    memset(s_hold, 0, sizeof(s_hold));
}

static void gevrSndDrawBomb(const NetSndState *s)
{
    ObjectRecord *obj;
    coord3d probe;
    f32 floor;
    StandTile *tile;
    struct ModelRoData_BoundingBoxRecord *bbox;
    const s32 show =(s->phase == NET_SND_PLANTED || (s->phase == NET_SND_END && s->result == NET_SND_R_DEFUSED)) &&
                     s->bomb_site < 2;

    if (s_bomb != NULL && s_bomb->prop == NULL) s_bomb = NULL;   /* freed under us: make it again */
    if (!show)
    {
        if (s_bomb != NULL) chrpropDisable(s_bomb->prop);
        return;
    }
    if (s_bomb == NULL)
    {
        s_bomb = gevrCreateItemInstanceIn(&s_bombrec, PROP_CHRBOMBCASE, ITEM_UNARMED);
        if (s_bomb == NULL || s_bomb->prop == NULL || s_bomb->model == NULL)
        {
            s_bomb = NULL;
            return;
        }
        /* to look at, not to take, shoot or bump into */
        s_bomb->flags |= PROPFLAG_UNCOLLECTABLE | PROPFLAG_INVINCIBLE;
        s_bomb->flags &= ~PROPFLAG_00000100;
        chrpropActivate(s_bomb->prop);
    }
    obj = s_bomb;
    probe.x = s->bomb[0];
    probe.y = s->bomb[1];
    probe.z = s->bomb[2];
    floor = probe.y;
    tile = stanFindTileBelowPos(&probe, NULL, &floor);
    obj->runtime_pos.x = s->bomb[0];
    obj->runtime_pos.y = tile != NULL ? floor : s->bomb[1];
    obj->runtime_pos.z = s->bomb[2];
    /* lying on the floor (the bomb case is modelled lying down), the same way on every machine, SND_BOMB_SIZE times its size
       (a matrix of the translation alone drew it at no size at all) */
    matrix_4x4_set_position_and_rotation_around_y(obj->runtime_pos.f, 0.0f, &obj->mtx);
    matrix_scalar_multiply(obj->model->scale * SND_BOMB_SIZE, obj->mtx.m[0]);
    /* its origin is its middle: lifted by its lowest point's depth, it lies on the floor, not half in it */
    bbox = chrobjGetBboxFromObjectRecord(obj);
    if (bbox != NULL)
    {
        obj->runtime_pos.y -= chrpropSumMatrixPosY(bbox, &obj->mtx);
        obj->mtx.m[3][1] = obj->runtime_pos.y;
    }
    obj->prop->pos = obj->runtime_pos;
    if (tile != NULL) obj->prop->stan = tile;
    setupUpdateObjectRoomPosition(obj);
    chrpropEnable(obj->prop);
    if ((obj->prop->flags & PROPFLAG_ONSCREEN) && s_drawn != s->round)
    {
        /* once a round: the bomb in a view (test_snd_play.py) */
        s_drawn = s->round;
        sysLogPrintf(LOG_NOTE, "snd: the bomb is drawn at %.0f %.0f %.0f (round %u)", obj->runtime_pos.x, obj->runtime_pos.y,
                     obj->runtime_pos.z, s->round);
    }
}

/* the bomb goes off where it lay: the grenade's blast, harmless (the round is already the attackers') */
static void gevrSndBlast(const NetSndState *s)
{
    coord3d pos;
    coord3d probe;
    f32 floor;
    StandTile *tile;
    u8 rooms[2] = { 0xFF, 0xFF };
    const f32 damage = g_ExplosionTypes[SND_BLAST].damage;

    if (s_blown == s->round) return;
    s_blown = s->round;
    pos.x = probe.x = s->bomb[0];
    pos.y = probe.y = s->bomb[1];
    pos.z = probe.z = s->bomb[2];
    floor = pos.y;
    tile = stanFindTileBelowPos(&probe, NULL, &floor);
    if (tile == NULL) return;
    pos.y = floor + 20.0f;
    if (s_bomb != NULL && s_bomb->prop != NULL) rooms[0] = s_bomb->prop->rooms[0];
    g_ExplosionTypes[SND_BLAST].damage = 0.0f;
    explosionCreate(NULL, &pos, tile, SND_BLAST, 1, -1, rooms, 0);
    g_ExplosionTypes[SND_BLAST].damage = damage;
    sysLogPrintf(LOG_NOTE, "snd: the bomb went off at %.0f %.0f %.0f (round %u)", pos.x, pos.y, pos.z, s->round);
}

/* --- the held use button --- */

static s32 gevrSndOwns(s32 slot)
{
    return gevrNetOwnsSlot(slot) && !netPlayerIsSpectator(slot);
}

static s32 gevrSndTeam(s32 slot)
{
    const s32 team = netGetActiveSlotTeam(slot);

    return team == NET_TEAM_RED || team == NET_TEAM_BLUE ? team : -1;
}

/*
 * The current player's hold (a local human, or the host's bot, which holds
 * whenever it stands where it can): the use button down at a site or the
 * bomb; let go, moved off or dead, it starts again (PD's uplink). Done, it is
 * the host's to rule: at once on the host, asked of it otherwise.
 */
static void gevrSndHoldTick(s32 slot, const NetSndState *s)
{
    struct player *pl = g_CurrentPlayer;
    const s32 team = gevrSndTeam(slot);
    const s32 bot = netIsHost() && netSlotIsBot(slot);
    s32 act = 0;
    s32 held;
    u32 need;

    if (pl->prop != NULL && !pl->bonddead && team >= 0 && !pl->mpmenuon)
    {
        act = netSndActionAt(s, team, pl->prop->pos.f);
    }
    held = act != 0 && (bot || (joyGetButtons(slot, B_BUTTON) & B_BUTTON) != 0);
    if (!held || s_hold[slot].act != act || (s_hold[slot].asked && s_hold[slot].seq != s->seq))
    {
        if (!held || s_hold[slot].act != act) s_hold[slot].ms = 0;
        s_hold[slot].act = (u8)(held ? act : 0);
        s_hold[slot].asked = FALSE;
        if (!held) return;
    }
    if (s_hold[slot].asked) return;
    need = act == NET_SND_ACT_PLANT ? NET_SND_PLANT_MS : NET_SND_DEFUSE_MS;
    s_hold[slot].ms += (u32)g_ClockTimer * 1000u / 60u;
    if (s_hold[slot].ms < need) return;
    s_hold[slot].ms = need;
    s_hold[slot].asked = TRUE;
    s_hold[slot].seq = s->seq;
    sysLogPrintf(LOG_NOTE, "snd: slot %d %s held at %.0f %.0f %.0f", slot, act == NET_SND_ACT_PLANT ? "plant" : "defuse",
                 pl->prop->pos.x, pl->prop->pos.y, pl->prop->pos.z);
    if (netIsHost()) netSndHostAct(slot, team, act, pl->prop->pos.f, 1.0f);
    else netSndAsk(slot, act, pl->prop->pos.f);
}

/* --- the host's step, every machine's frame --- */

static void gevrSndHostTick(void)
{
    NetSndPlayer p[MAX_PLAYER_COUNT];
    s32 i;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        struct player *pl = g_playerPointers[i];
        const s32 team = gevrSndTeam(i);
        s32 act;

        p[i].member = netSlotOccupied(i) && !netPlayerIsSpectator(i) && team >= 0 && pl != NULL;
        p[i].in = p[i].member && pl->prop != NULL && !pl->bonddead;
        p[i].team = (u8)(team >= 0 ? team : 0xFF);
        p[i].pos[0] = p[i].in ? pl->prop->pos.x : 0.0f;
        p[i].pos[1] = p[i].in ? pl->prop->pos.y : 0.0f;
        p[i].pos[2] = p[i].in ? pl->prop->pos.z : 0.0f;
        /* a client's done hold: by the host's own copy of them, a little behind */
        act = netSndTakeAsk(i);
        if (act && p[i].in) netSndHostAct(i, team, act, p[i].pos, NET_SND_SLACK);
    }
    netSndHostStep(p, MAX_PLAYER_COUNT);
}

/*
 * Each tick of a player (bondview2.c, beside Capture the flag's): once a
 * frame the sites (until the host's come), the host's step on its own
 * player's tick, the bomb drawn; for a slot this machine owns, its round's
 * respawn and its hold.
 */
void gevrSndTick(void)
{
    const NetSndState *s;
    const s32 slot = get_cur_playernum();

    if (!netSndScenario())
    {
        return;
    }
    s = netSndState();
    if (netSndPlaying() && slot >= 0 && slot < MAX_PLAYER_COUNT && gevrSndOwns(slot))
    {
        if (s->round != 0 && s->round != s_seen_round[slot] && s->phase == NET_SND_START)
        {
            /* a new round: back on their side, alive and fresh, as every round begins */
            s_seen_round[slot] = s->round;
            sysLogPrintf(LOG_NOTE, "snd: slot %d (side %d) round %u respawn", slot, gevrSndTeam(slot), s->round);
            mp_respawn_handler_round();
        }
        gevrSndHoldTick(slot, s);
    }
    if (netIsHost() && slot == netGetLocalSlot() && netSndPlaying())
    {
        gevrSndHostTick();
    }
    if (s_frame == g_GlobalTimer)
    {
        return;
    }
    s_frame = g_GlobalTimer;
    if (gevrSndFindSites())
    {
        if (!s_said)
        {
            s_said = TRUE;
            sysLogPrintf(LOG_NOTE, "snd: sites A and B at start pads %d and %d of %d, %d m apart", s_sitepad[0], s_sitepad[1],
                         startpadcount,
                         (s32)(sqrtf(gevrSndPadDist2(g_Startpad[s_sitepad[0]], g_Startpad[s_sitepad[1]])) / 100.0f));
        }
        if (netSndPlaying())
        {
            netSndOfferSites(g_Startpad[s_sitepad[0]]->pos.f, g_Startpad[s_sitepad[1]]->pos.f);
        }
    }
    if (s->seq != s_seq)
    {
        s_seq = s->seq;
        s_seqat = g_GlobalTimer;
    }
    if (s->phase == NET_SND_END && s->result == NET_SND_R_EXPLODED && s->bomb_site < 2)
    {
        gevrSndBlast(s);
    }
    gevrSndDrawBomb(s);
}

/* The dead wait for the next round (bondview2.c's respawns: the owner's, a bot's) */
s32 gevrSndHoldsDead(void)
{
    return netSndPlaying();
}

/* --- the line along the top --- */

static const char *gevrSndName(s32 slot)
{
    const char *name = slot >= 0 && slot < MAX_PLAYER_COUNT ? netGetSlotName(slot) : NULL;

    return name != NULL && name[0] ? name : "?";
}

/* the use button's name where it was last pressed: E, the pad's or the Touch controllers' B, the touch USE */
static const char *gevrSndUseName(void)
{
    if (g_gevrStereo) return "B";
    switch (inputLastDevice())
    {
    case 0: return "E";
    case 2: return "USE";
    default: return "B";
    }
}

static const char *const s_result[] = { "", "attackers eliminated", "defenders eliminated", "bomb defused", "the bomb went off",
                                        "time is up" };

/*
 * The line along the top (net_player_sync.c, when no other notice is up):
 * the round's start and end as GE32 words them, the hold's progress, where
 * to plant or defuse, the bomb's clock, the way to the sites. narrow: a
 * quarter split-screen view.
 */
void gevrSndHudText(s32 slot, char *text, u32 size, s32 narrow)
{
    const NetSndState *s = netSndState();
    const u32 left = netSndMsLeft();
    const u32 secs = (left + 999u) / 1000u;
    struct player *pl;
    s32 team;
    coord3d a;
    coord3d b;

    text[0] = '\0';
    if (!netSndPlaying() || !s->sites || s->round == 0 || slot < 0 || slot >= MAX_PLAYER_COUNT)
    {
        return;
    }
    pl = g_playerPointers[slot];
    team = gevrSndTeam(slot);
    if (s->phase == NET_SND_END)
    {
        const char *won = s->winner > 1 ? "" : team < 0 ? (s->winner == 0 ? "RED WINS THE ROUND" : "BLUE WINS THE ROUND")
                        : s->winner == team ? "ROUND WON" : "ROUND LOST";
        const char *why = s->result <= NET_SND_R_TIME ? s_result[s->result] : "";

        if (narrow) snprintf(text, size, "%s", won);
        else snprintf(text, size, "%s - %s", won, why);
        return;
    }
    if (s->phase == NET_SND_START)
    {
        /* the score first (the round's end line has no room for it), then the side's task */
        if (narrow) snprintf(text, size, "ROUND %u  %u-%u", s->round, s->wins[0], s->wins[1]);
        else if (netSndMsLeft() > NET_SND_START_MS / 2u || team < 0)
            snprintf(text, size, "ROUND %u    RED %u - %u BLUE", s->round, s->wins[0], s->wins[1]);
        else snprintf(text, size, "ROUND %u    %s: %s", s->round, s_side[team], team == 0 ? "plant at A or B" : "guard A and B");
        return;
    }
    if (s->seq != 0 && s->ev == NET_SND_EV_PLANTED && g_GlobalTimer - s_seqat < SND_NOTICE_TICKS && s->bomb_site < 2)
    {
        if (s->ev_slot == slot) snprintf(text, size, "BOMB PLANTED AT %c", 'A' + s->bomb_site);
        else if (narrow) snprintf(text, size, "BOMB AT %c", 'A' + s->bomb_site);
        else snprintf(text, size, "%s planted the bomb at %c", gevrSndName(s->ev_slot), 'A' + s->bomb_site);
        return;
    }
    if (pl == NULL || pl->prop == NULL)
    {
        return;
    }
    if (pl->bonddead)
    {
        snprintf(text, size, "%s", narrow ? "DEAD" : "DEAD - you're back next round");
        return;
    }
    if (s_hold[slot].act != 0 && s_hold[slot].ms > 0)
    {
        const u32 need = s_hold[slot].act == NET_SND_ACT_PLANT ? NET_SND_PLANT_MS : NET_SND_DEFUSE_MS;

        snprintf(text, size, "%s  %u%%", s_hold[slot].act == NET_SND_ACT_PLANT ? "PLANTING" : "DEFUSING",
                 s_hold[slot].ms * 100u / need);
        return;
    }
    if (team >= 0)
    {
        const s32 act = netSndActionAt(s, team, pl->prop->pos.f);

        if (act != 0)
        {
            snprintf(text, size, "HOLD %s TO %s", gevrSndUseName(), act == NET_SND_ACT_PLANT ? "PLANT" : "DEFUSE");
            return;
        }
    }
    if (s->phase == NET_SND_PLANTED && s->bomb_site < 2)
    {
        a.x = s->bomb[0];
        a.y = s->bomb[1];
        a.z = s->bomb[2];
        if (narrow) snprintf(text, size, "BOMB %c %u:%02u", 'A' + s->bomb_site, secs / 60u, secs % 60u);
        else snprintf(text, size, "BOMB PLANTED AT %c    %u:%02u    %dm %s", 'A' + s->bomb_site, secs / 60u, secs % 60u,
                      gevrHudMetres(pl, &a), gevrHudDirection(pl, &a));
        return;
    }
    a.x = s->site[0][0];
    a.y = s->site[0][1];
    a.z = s->site[0][2];
    b.x = s->site[1][0];
    b.y = s->site[1][1];
    b.z = s->site[1][2];
    if (narrow) snprintf(text, size, "A %dm  B %dm", gevrHudMetres(pl, &a), gevrHudMetres(pl, &b));
    else snprintf(text, size, "%u:%02u    A  %dm %s        B  %dm %s", secs / 60u, secs % 60u, gevrHudMetres(pl, &a),
                  gevrHudDirection(pl, &a), gevrHudMetres(pl, &b), gevrHudDirection(pl, &b));
}

/* --- where a bot goes --- */

/* a place a bot can plan a route to: the floor under it */
static s32 gevrSndGoal(const f32 at[3], coord3d *pos, StandTile **stan)
{
    coord3d probe;
    f32 floor = at[1];

    probe.x = pos->x = at[0];
    probe.y = pos->y = at[1];
    probe.z = pos->z = at[2];
    *stan = stanFindTileBelowPos(&probe, NULL, &floor);
    return *stan != NULL;
}

static s32 gevrSndNear2(struct player *pl, const f32 at[3], f32 r)
{
    const f32 dx = at[0] - pl->prop->pos.x;
    const f32 dz = at[2] - pl->prop->pos.z;

    return dx * dx + dz * dz < r * r;
}

/*
 * GE32's bots ("attackers go for %c", "plants at %c", "defuses"): the
 * attackers all for one site a round, A and B in turn, and they stand on it
 * to plant; then they guard the bomb. The defenders guard a site each,
 * alternately A and B by their place on the side, and once it is planted go
 * to the bomb and stand on it to defuse. 0: nothing of the round to do (a
 * bot near its post fights and roams as in a deathmatch); 1: go to pos; 2:
 * stand (the host counts its hold, gevrSndHoldTick).
 */
s32 gevrSndBotGoal(s32 slot, coord3d *pos, StandTile **stan)
{
    const NetSndState *s = netSndState();
    const s32 team = gevrSndTeam(slot);
    struct player *pl = slot >= 0 && slot < MAX_PLAYER_COUNT ? g_playerPointers[slot] : NULL;
    s32 rank = 0;
    s32 i;

    if (!netSndPlaying() || !s->sites || pl == NULL || pl->prop == NULL || team < 0 ||
        (s->phase != NET_SND_PLAY && s->phase != NET_SND_PLANTED))
    {
        return 0;
    }
    if (s->phase == NET_SND_PLANTED && s->bomb_site < 2)
    {
        if (team == NET_SND_DEFEND)
        {
            if (netSndActionAt(s, team, pl->prop->pos.f) == NET_SND_ACT_DEFUSE &&
                gevrSndNear2(pl, s->bomb, NET_SND_BOMB_CM * 0.5f)) return 2;
            return gevrSndGoal(s->bomb, pos, stan);
        }
        if (gevrSndNear2(pl, s->bomb, SND_GUARD_CM)) return 0;
        return gevrSndGoal(s->bomb, pos, stan);
    }
    if (team == NET_SND_ATTACK)
    {
        const s32 site = s->round % 2;

        if (netSndActionAt(s, team, pl->prop->pos.f) == NET_SND_ACT_PLANT &&
            gevrSndNear2(pl, s->site[site], NET_SND_SITE_CM * 0.5f)) return 2;
        return gevrSndGoal(s->site[site], pos, stan);
    }
    for (i = 0; i < slot && i < MAX_PLAYER_COUNT; i++)
    {
        if (netSlotOccupied(i) && gevrSndTeam(i) == team) rank++;
    }
    if (gevrSndNear2(pl, s->site[rank % 2], SND_GUARD_CM)) return 0;
    return gevrSndGoal(s->site[rank % 2], pos, stan);
}
