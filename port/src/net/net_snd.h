/*
 * Search and destroy (net_rules.h NET_SCENARIO_SND), its rules alone: pure, so
 * the native checks run them (port/tests/net_core_native.c).
 *
 * GE32's scenario (its strings, play.ge32.net, read 2026-12-04): one side
 * attacks ("JANUS - ATTACK", "plant at A or B"), the other defends ("MI6 -
 * DEFEND", "guard A and B"); an attacker holds the use button at site A or B
 * to plant the bomb ("HOLD E (pad A) TO PLANT", "PLANTING %d%%"), a defender
 * at the bomb to defuse it ("TO DEFUSE", "DEFUSING %d%%"); the round ends
 * with "attackers eliminated", "defenders eliminated", "bomb defused" or "the
 * bomb went off" ("ROUND WON", "ROUND LOST"), and the dead wait for the next
 * ("DEAD - you're back next round"). Ours: red attacks, blue defends (the
 * lobby's sides, as Capture the flag keeps them). What its strings do not say
 * is Perfect Dark's Hack That Mac for the held action (dabs-mod
 * hackthatmac.inc: in reach or it starts again) and Counter-Strike's
 * round for the rest: a round that runs out unplanted is the defenders'; a
 * planted bomb is the attackers' unless defused, the attackers all dead or
 * not; the defenders all dead is the attackers' round, planted or not.
 *
 * The host runs it (net_core.c netSndHostStep, with the players as it has
 * them, gevr_snd.c) and sends the state (NET_MSG_SND_STATE); a plant or a
 * defuse is held on the player's own machine and asked of the host
 * (NET_MSG_SND_ACT), which checks it against its own copy of them.
 */
#ifndef GEVR_NET_SND_H
#define GEVR_NET_SND_H
#include <stdint.h>
#include <string.h>

#define NET_SND_START_MS 3000u      /* a round's first seconds: everyone back on their side, no plant yet */
#define NET_SND_ROUND_MS 120000u    /* unplanted this long: the defenders' round */
#define NET_SND_BOMB_MS 40000u      /* planted: it goes off after this */
#define NET_SND_END_MS 5000u        /* the result on screen before the next round */
#define NET_SND_PLANT_MS 3000u      /* the use button held this long at a site (the player's machine) */
#define NET_SND_DEFUSE_MS 6000u     /* and at the bomb */
#define NET_SND_SITE_CM 300.0f      /* across: a site's reach from its spot (world units are cm) */
#define NET_SND_BOMB_CM 150.0f      /* across: the bomb's, to defuse it */
#define NET_SND_HIGH_CM 220.0f      /* up or down: the same floor, not the one below */
#define NET_SND_SLACK 1.5f          /* the host's check: its copy of a player is a little behind */
#define NET_SND_BACK_MS 5000u       /* play's first seconds: a member not seen back yet still counts alive */
#define NET_SND_NONE 0xFF
enum { NET_SND_ATTACK = 0, NET_SND_DEFEND = 1 };   /* the sides: red, blue */
enum { NET_SND_WAIT, NET_SND_START, NET_SND_PLAY, NET_SND_PLANTED, NET_SND_END };
enum { NET_SND_R_NONE, NET_SND_R_ATTACKERS_DEAD, NET_SND_R_DEFENDERS_DEAD, NET_SND_R_DEFUSED, NET_SND_R_EXPLODED,
       NET_SND_R_TIME };
enum { NET_SND_EV_NONE, NET_SND_EV_ROUND, NET_SND_EV_PLANTED, NET_SND_EV_END };
enum { NET_SND_ACT_PLANT = 1, NET_SND_ACT_DEFUSE = 2 };

typedef struct {
    uint16_t round;           /* 1.. (0: not begun) */
    uint8_t phase;            /* NET_SND_WAIT .. END */
    uint32_t ms;              /* the phase's time left */
    float site[2][3];         /* A, B */
    uint8_t sites;            /* the sites are set */
    uint8_t bomb_site;        /* planted at: 0 A, 1 B, NET_SND_NONE */
    float bomb[3];
    uint8_t result, winner;   /* the last round's (NET_SND_R_*), its side (NET_SND_NONE: none yet) */
    uint16_t wins[2];         /* each side's rounds: its score */
    uint16_t seq;             /* the last event's number, and the event */
    uint8_t ev, ev_slot;      /* the planter, the defuser; NET_SND_NONE otherwise */
} NetSndState;

typedef struct {
    uint8_t member;           /* in the match on a side (team 0, 1), alive or not */
    uint8_t in;               /* and alive */
    uint8_t team;
    float pos[3];
    uint8_t back;             /* a member the host has not seen alive this round yet: their machine's
                                 respawn is still on its way (a headset taken off, a hidden browser tab,
                                 a slow network stalled it through the round's first seconds) */
} NetSndPlayer;

static inline void netSndClear(NetSndState *s) {
    memset(s, 0, sizeof(*s));
    s->bomb_site = s->winner = s->ev_slot = NET_SND_NONE;
}

static inline void netSndSetSites(NetSndState *s, const float a[3], const float b[3]) {
    for (int i = 0; i < 3; i++) { s->site[0][i] = a[i]; s->site[1][i] = b[i]; }
    s->sites = 1;
}

static inline int netSndNear(const float a[3], const float b[3], float across, float slack) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    const float r = across * slack, h = NET_SND_HIGH_CM * slack;
    return dx * dx + dz * dz <= r * r && dy <= h && dy >= -h;
}

/* the site a place is at, or -1 */
static inline int netSndSiteAt(const NetSndState *s, const float pos[3], float slack) {
    if (!s->sites) return -1;
    for (int k = 0; k < 2; k++)
        if (netSndNear(pos, s->site[k], NET_SND_SITE_CM, slack)) return k;
    return -1;
}

static inline void netSndEvent(NetSndState *s, int ev, int slot) {
    s->seq++;
    s->ev = (uint8_t)ev;
    s->ev_slot = slot >= 0 && slot < 8 ? (uint8_t)slot : NET_SND_NONE;
}

static inline void netSndBeginRound(NetSndState *s) {
    if (s->round < 0xFFFF) s->round++;
    s->phase = NET_SND_START;
    s->ms = NET_SND_START_MS;
    s->bomb_site = NET_SND_NONE;
    memset(s->bomb, 0, sizeof(s->bomb));
    netSndEvent(s, NET_SND_EV_ROUND, -1);
}

static inline void netSndEndRound(NetSndState *s, int winner, int result, int slot) {
    if (s->wins[winner] < 0xFFFF) s->wins[winner]++;
    s->winner = (uint8_t)winner;
    s->result = (uint8_t)result;
    s->phase = NET_SND_END;
    s->ms = NET_SND_END_MS;
    netSndEvent(s, NET_SND_EV_END, slot);
}

/*
 * One step of the host's, dt_ms since the last, with the players as the host
 * has them (n of them, by slot). A side with no members is never
 * eliminated (the rounds run on the clock). Returns whether anything but the
 * time left changed, for the host to send.
 */
static inline int netSndStep(NetSndState *s, const NetSndPlayer *p, int n, uint32_t dt_ms) {
    int members[2] = { 0, 0 }, alive[2] = { 0, 0 };
    if (!s->sites) return 0;
    if (n > 8) n = 8;
    /* one not back yet is waited for through play's first seconds, then counted dead */
    const int waiting = s->phase == NET_SND_PLAY && NET_SND_ROUND_MS - s->ms < NET_SND_BACK_MS;
    for (int i = 0; i < n; i++) {
        if (!p[i].member || p[i].team > 1) continue;
        members[p[i].team]++;
        if (p[i].in || (p[i].back && waiting)) alive[p[i].team]++;
    }
    const int attackers_dead = members[NET_SND_ATTACK] > 0 && alive[NET_SND_ATTACK] == 0;
    const int defenders_dead = members[NET_SND_DEFEND] > 0 && alive[NET_SND_DEFEND] == 0;
    const int over = s->ms <= dt_ms;
    s->ms = over ? 0 : s->ms - dt_ms;
    switch (s->phase) {
    case NET_SND_WAIT:
        netSndBeginRound(s);
        return 1;
    case NET_SND_START:
        if (!over) return 0;
        s->phase = NET_SND_PLAY;
        s->ms = NET_SND_ROUND_MS;
        return 1;
    case NET_SND_PLAY:
        if (defenders_dead) netSndEndRound(s, NET_SND_ATTACK, NET_SND_R_DEFENDERS_DEAD, -1);
        else if (attackers_dead) netSndEndRound(s, NET_SND_DEFEND, NET_SND_R_ATTACKERS_DEAD, -1);
        else if (over) netSndEndRound(s, NET_SND_DEFEND, NET_SND_R_TIME, -1);
        else return 0;
        return 1;
    case NET_SND_PLANTED:
        if (defenders_dead) netSndEndRound(s, NET_SND_ATTACK, NET_SND_R_DEFENDERS_DEAD, -1);
        else if (over) netSndEndRound(s, NET_SND_ATTACK, NET_SND_R_EXPLODED, -1);
        else return 0;
        return 1;
    case NET_SND_END:
        if (!over) return 0;
        netSndBeginRound(s);
        return 1;
    }
    return 0;
}

/* An attacker's plant, held at pos (slack: the host's check is looser than
 * the player's own); 1 when it is planted */
static inline int netSndPlant(NetSndState *s, int slot, int team, const float pos[3], float slack) {
    if (s->phase != NET_SND_PLAY || team != NET_SND_ATTACK || slot < 0 || slot >= 8) return 0;
    const int site = netSndSiteAt(s, pos, slack);
    if (site < 0) return 0;
    s->phase = NET_SND_PLANTED;
    s->ms = NET_SND_BOMB_MS;
    s->bomb_site = (uint8_t)site;
    memcpy(s->bomb, pos, sizeof(s->bomb));
    netSndEvent(s, NET_SND_EV_PLANTED, slot);
    return 1;
}

/* A defender's defuse, held at pos; 1 when the round is theirs */
static inline int netSndDefuse(NetSndState *s, int slot, int team, const float pos[3], float slack) {
    if (s->phase != NET_SND_PLANTED || team != NET_SND_DEFEND || slot < 0 || slot >= 8) return 0;
    if (!netSndNear(pos, s->bomb, NET_SND_BOMB_CM, slack)) return 0;
    netSndEndRound(s, NET_SND_DEFEND, NET_SND_R_DEFUSED, slot);
    return 1;
}

/* What a player may hold the use button for here, NET_SND_ACT_*, or 0 */
static inline int netSndActionAt(const NetSndState *s, int team, const float pos[3]) {
    if (s->phase == NET_SND_PLAY && team == NET_SND_ATTACK && netSndSiteAt(s, pos, 1.0f) >= 0) return NET_SND_ACT_PLANT;
    if (s->phase == NET_SND_PLANTED && team == NET_SND_DEFEND && netSndNear(pos, s->bomb, NET_SND_BOMB_CM, 1.0f))
        return NET_SND_ACT_DEFUSE;
    return 0;
}

/*
 * A player's held use button, on their own machine (gevr_snd.c): act what they
 * may do where they stand (netSndActionAt, 0 nothing), held the button down,
 * seq the state's event, dt_ms the frame. Let go, moved off or another act, it
 * starts again (PD's uplink). Done, it is asked of the host (returned); asked,
 * it waits for the state's event to change. One the host refused (its copy of
 * them a little behind, still out of reach) changes nothing, so while the same
 * hold goes on it is asked again every NET_SND_ASK_AGAIN_MS.
 */
#define NET_SND_ASK_AGAIN_MS 500u
typedef struct {
    uint8_t act;          /* NET_SND_ACT_*, 0 none */
    uint8_t asked;        /* done and asked of the host: wait for its word */
    uint16_t seq;         /* the state's event when asked */
    uint32_t ms;          /* held this long */
    uint32_t wait;        /* asked this long ago */
} NetSndHold;

static inline int netSndHoldStep(NetSndHold *h, int act, int held, uint16_t seq, uint32_t dt_ms) {
    held = held && act != 0;
    if (!held || h->act != act || (h->asked && h->seq != seq)) {
        if (!held || h->act != act) h->ms = 0;
        h->act = (uint8_t)(held ? act : 0);
        h->asked = 0;
        if (!held) return 0;
    }
    if (h->asked) {
        h->wait += dt_ms;
        if (h->wait < NET_SND_ASK_AGAIN_MS) return 0;
        h->wait = 0;
        return act;
    }
    const uint32_t need = act == NET_SND_ACT_PLANT ? NET_SND_PLANT_MS : NET_SND_DEFUSE_MS;
    h->ms += dt_ms;
    if (h->ms < need) return 0;
    h->ms = need;
    h->asked = 1;
    h->seq = seq;
    h->wait = 0;
    return act;
}

/* A player's machine puts them back on their side once a round (gevr_snd.c): a round it has not
 * respawned them for, begun or already live (a machine that stalled through the round's first
 * seconds is sent its START and PLAY together, the later replacing the earlier before it ticks);
 * not one already over */
static inline int netSndRoundRespawn(const NetSndState *s, uint16_t seen) {
    return s->round != 0 && s->round != seen &&
           (s->phase == NET_SND_START || s->phase == NET_SND_PLAY || s->phase == NET_SND_PLANTED);
}

/* A received state is whole and sane */
static inline int netSndValid(const NetSndState *s) {
    if (s->phase > NET_SND_END || s->sites > 1 || s->result > NET_SND_R_TIME || s->ev > NET_SND_EV_END) return 0;
    if (s->ms > NET_SND_ROUND_MS) return 0;
    if (s->bomb_site != NET_SND_NONE && s->bomb_site > 1) return 0;
    if (s->phase == NET_SND_PLANTED && s->bomb_site > 1) return 0;
    if (s->winner != NET_SND_NONE && s->winner > 1) return 0;
    if (s->ev_slot != NET_SND_NONE && s->ev_slot >= 8) return 0;
    return 1;
}
#endif
