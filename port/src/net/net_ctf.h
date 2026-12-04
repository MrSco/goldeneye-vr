/*
 * Capture the flag (net_rules.h NET_SCENARIO_CTF), its rules alone: pure, so
 * the native checks run them (port/tests/net_core_native.c).
 *
 * GE32's scenario; Perfect Dark's Capture the Case is the model for the rules
 * its strings do not give (dabs-mod src/game/mplayer/scenarios/capturethecase.inc
 * and mplayer/scenarios.c scenarioPickUpBriefcase): two sides, red (0) and
 * blue (1), each with a flag at its base. A player takes the other side's
 * flag by walking into it, at its base or where it fell, and scores by
 * bringing it to their own base while their own flag is there (PD: "players
 * cannot score unless their briefcase is at the home base"). A carrier who
 * dies, leaves or changes side drops it where they were; their foes' touch
 * takes it again, their own side's touch sends it home, and after
 * NET_CTF_RETURN_MS it goes home by itself (GE32: "%s took the %s flag",
 * "%s dropped the %s flag", "%s returned the %s flag", "%s CAPTURED the %s
 * flag", "%s flag returned"). The carrier keeps their guns, as in PD.
 *
 * The host runs it (net_core.c netCtfHostStep, from gevr_ctf.c's positions)
 * and sends the state (NET_MSG_CTF_STATE); every machine draws and says it.
 */
#ifndef GEVR_NET_CTF_H
#define GEVR_NET_CTF_H
#include <stdint.h>
#include <string.h>

#define NET_CTF_TOUCH_CM 120.0f        /* across: a step from the flag (world units are cm) */
#define NET_CTF_TOUCH_HIGH_CM 220.0f   /* up or down: the same floor, not the one below */
#define NET_CTF_RETURN_MS 30000u       /* a dropped flag goes home after this */
#define NET_CTF_NONE 0xFF
enum { NET_CTF_HOME, NET_CTF_CARRIED, NET_CTF_DROPPED };
enum { NET_CTF_EV_NONE, NET_CTF_EV_TOOK, NET_CTF_EV_DROPPED, NET_CTF_EV_RETURNED, NET_CTF_EV_CAPTURED,
       NET_CTF_EV_WENT_HOME };

typedef struct {
    uint8_t state, carrier;   /* carrier: a slot while carried, NET_CTF_NONE otherwise */
    float pos[3];             /* where it is: its base, the carrier, where it fell */
    uint32_t back_ms;         /* dropped: until it goes home by itself */
} NetCtfFlag;

typedef struct {
    NetCtfFlag flag[2];       /* flag t is side t's */
    float base[2][3];
    uint8_t bases;            /* the bases are set */
    uint16_t captures[2];     /* each side's: its score */
    uint8_t caps[8];          /* each player's own */
    uint16_t seq;             /* the last event's number, and the event */
    uint8_t ev, ev_slot, ev_flag;
} NetCtfState;

typedef struct {
    uint8_t in;               /* alive and playing this round */
    uint8_t team;             /* 0, 1; anything else plays for neither */
    float pos[3];
} NetCtfPlayer;

static inline void netCtfClear(NetCtfState *s) {
    memset(s, 0, sizeof(*s));
    s->flag[0].carrier = s->flag[1].carrier = NET_CTF_NONE;
    s->ev_slot = s->ev_flag = NET_CTF_NONE;
}

/* the bases, each flag home at its own (a new round's, or the host's) */
static inline void netCtfSetBases(NetCtfState *s, const float red[3], const float blue[3]) {
    for (int i = 0; i < 3; i++) { s->base[0][i] = red[i]; s->base[1][i] = blue[i]; }
    for (int t = 0; t < 2; t++) {
        s->flag[t].state = NET_CTF_HOME;
        s->flag[t].carrier = NET_CTF_NONE;
        s->flag[t].back_ms = 0;
        memcpy(s->flag[t].pos, s->base[t], sizeof(s->flag[t].pos));
    }
    s->bases = 1;
}

static inline int netCtfTouches(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return dx * dx + dz * dz <= NET_CTF_TOUCH_CM * NET_CTF_TOUCH_CM &&
           dy <= NET_CTF_TOUCH_HIGH_CM && dy >= -NET_CTF_TOUCH_HIGH_CM;
}

static inline void netCtfEvent(NetCtfState *s, int ev, int slot, int flag) {
    s->seq++;
    s->ev = (uint8_t)ev;
    s->ev_slot = slot >= 0 && slot < 8 ? (uint8_t)slot : NET_CTF_NONE;
    s->ev_flag = (uint8_t)flag;
}

static inline void netCtfHome(NetCtfState *s, int f) {
    s->flag[f].state = NET_CTF_HOME;
    s->flag[f].carrier = NET_CTF_NONE;
    s->flag[f].back_ms = 0;
    memcpy(s->flag[f].pos, s->base[f], sizeof(s->flag[f].pos));
}

/*
 * One step of the host's, dt_ms since the last, with the players as the host
 * has them (n of them, by slot). Each event bumps seq, and a step ends at its
 * first: the state carries one event, so a second in the same step (a carrier
 * killed on a defender's spot: dropped, then returned) would hide the first
 * from every log and screen. The next step, a frame later, has it. Returns
 * whether anything but a carried flag's position changed, for the host to
 * send.
 */
static inline int netCtfStep(NetCtfState *s, const NetCtfPlayer *p, int n, uint32_t dt_ms) {
    if (!s->bases) return 0;
    if (n > 8) n = 8;
    for (int f = 0; f < 2; f++) {
        NetCtfFlag *fl = &s->flag[f];
        if (fl->state == NET_CTF_CARRIED) {
            const int c = fl->carrier;
            if (c >= n || !p[c].in || p[c].team != 1 - f) {
                /* dead, gone, or on the flag's own side now: it falls where they last were */
                fl->state = NET_CTF_DROPPED;
                fl->carrier = NET_CTF_NONE;
                fl->back_ms = NET_CTF_RETURN_MS;
                netCtfEvent(s, NET_CTF_EV_DROPPED, c, f);
                return 1;
            } else {
                memcpy(fl->pos, p[c].pos, sizeof(fl->pos));
            }
        } else if (fl->state == NET_CTF_DROPPED) {
            if (fl->back_ms <= dt_ms) {
                netCtfHome(s, f);
                netCtfEvent(s, NET_CTF_EV_WENT_HOME, -1, f);
                return 1;
            } else {
                fl->back_ms -= dt_ms;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (!p[i].in || p[i].team > 1) continue;
        const int t = p[i].team, e = 1 - t;
        NetCtfFlag *mine = &s->flag[t], *theirs = &s->flag[e];
        if (mine->state == NET_CTF_DROPPED && netCtfTouches(p[i].pos, mine->pos)) {
            netCtfHome(s, t);
            netCtfEvent(s, NET_CTF_EV_RETURNED, i, t);
            return 1;
        }
        if (theirs->state == NET_CTF_CARRIED) {
            if (theirs->carrier == i && mine->state == NET_CTF_HOME && netCtfTouches(p[i].pos, s->base[t])) {
                if (s->captures[t] < 0xFFFF) s->captures[t]++;
                if (s->caps[i] < 0xFF) s->caps[i]++;
                netCtfHome(s, e);
                netCtfEvent(s, NET_CTF_EV_CAPTURED, i, e);
                return 1;
            }
        } else if (netCtfTouches(p[i].pos, theirs->pos)) {
            theirs->state = NET_CTF_CARRIED;
            theirs->carrier = (uint8_t)i;
            theirs->back_ms = 0;
            memcpy(theirs->pos, p[i].pos, sizeof(theirs->pos));
            netCtfEvent(s, NET_CTF_EV_TOOK, i, e);
            return 1;
        }
    }
    return 0;
}

/* the flag a slot carries, or -1 */
static inline int netCtfCarried(const NetCtfState *s, int slot) {
    for (int f = 0; f < 2; f++)
        if (s->flag[f].state == NET_CTF_CARRIED && s->flag[f].carrier == slot) return f;
    return -1;
}

/* A received state is whole and sane: states, carriers and slots in range */
static inline int netCtfValid(const NetCtfState *s) {
    for (int f = 0; f < 2; f++) {
        const NetCtfFlag *fl = &s->flag[f];
        if (fl->state > NET_CTF_DROPPED) return 0;
        if ((fl->state == NET_CTF_CARRIED) != (fl->carrier < 8)) return 0;
        if (fl->carrier != NET_CTF_NONE && fl->carrier >= 8) return 0;
        if (fl->back_ms > NET_CTF_RETURN_MS) return 0;
    }
    if (s->flag[0].state == NET_CTF_CARRIED && s->flag[1].state == NET_CTF_CARRIED &&
        s->flag[0].carrier == s->flag[1].carrier) return 0;
    if (s->ev > NET_CTF_EV_WENT_HOME || (s->ev_slot != NET_CTF_NONE && s->ev_slot >= 8) ||
        (s->ev != NET_CTF_EV_NONE && s->ev_flag > 1)) return 0;
    return 1;
}
#endif
