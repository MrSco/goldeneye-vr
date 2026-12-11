/*
 * Catch Oddjob (GE32's scenario; net_rules.h has the rules, net_core.c the
 * round every machine plays by): the host's rounds, Oddjob kept unarmed, and
 * the line along the top of the screen.
 *
 * GE32's own strings give its look (play.ge32.net, read 2026-12-04):
 * "ROUND %d    ODDJOB: %s", "YOU ARE ODDJOB", "ODDJOB %dm %s    %d:%02d",
 * "%s CAUGHT ODDJOB", "ODDJOB ESCAPED", "ODDJOB IS DOWN". Its rules beyond
 * those are not in them; ours are in net_rules.h.
 */
#include <ultra64.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "bondview.h"
#include "player.h"
#include "gun.h"
#include "front.h"
#include "net_game.h"
#include "net_rules.h"
#include "system.h"

extern bool netIsHost(void);
extern int netGetLocalSlot(void);
extern bool netSlotOccupied(int slot);
extern bool netSlotOwned(int slot);
extern int netPlayerIsSpectator(int slot);
extern const char *netGetSlotName(int slot);
extern s32 currentPlayerEquipWeaponWrapper(GUNHAND hand, s32 next_weapon);
extern struct MP_selectable_chars mp_chr_setup[];
extern const s32 gevrMpCharRows;

/* the Oddjob row of the character list (front.c mp_chr_setup), -1 if a hack has none */
int gevrCatchOddjobChr(void)
{
    static s32 s_row = -2;

    if (s_row == -2)
    {
        s32 i;

        s_row = -1;
        for (i = 0; i < gevrMpCharRows; i++)
        {
            if (mp_chr_setup[i].body == BODY_Oddjob)
            {
                s_row = i;
                break;
            }
        }
    }
    return s_row;
}

/* who killed this round's Oddjob, as the kill was counted (bondview2.c) */
static s32 s_killer = -1;
static s32 s_killround = -1;

void gevrCatchNoteKill(s32 killer, s32 victim)
{
    if (victim >= 0 && victim == netCatchOddjob())
    {
        s_killer = killer;
        s_killround = netCatchRound();
    }
}

/*
 * The host, once a frame: the first round once two can play, a catch or a
 * fall when Oddjob dies, an escape when the clock runs out, and Oddjob gone
 * (left, or now watching) ends the round with no result. The next Oddjob is
 * the next player after the last (net_rules.h netCatchNextOddjob).
 */
static void gevrCatchHostTick(void)
{
    static s32 s_last = -1;
    const s32 oddjob = netCatchOddjob();
    unsigned eligible = 0;
    s32 i;

    if (!netCatchPlaying())
    {
        s_last = -1;
        return;
    }
    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        if (netSlotOccupied(i) && !netPlayerIsSpectator(i) && g_playerPointers[i] != NULL && g_playerPointers[i]->prop != NULL)
        {
            eligible |= 1u << i;
        }
    }
    if (oddjob == NET_CATCH_NONE)
    {
        const s32 next = netCatchNextOddjob(s_last, eligible, MAX_PLAYER_COUNT);

        if (next != NET_CATCH_NONE)
        {
            s_last = next;
            netCatchHostRound(next, NET_CATCH_RESULT_NONE, -1);
        }
        netCatchHostKeepSending();
        return;
    }
    s_last = oddjob;
    if (!((eligible >> oddjob) & 1))
    {
        netCatchHostRound(netCatchNextOddjob(oddjob, eligible, MAX_PLAYER_COUNT), NET_CATCH_RESULT_NONE, -1);
    }
    else if (g_playerPointers[oddjob]->bonddead)
    {
        const s32 caught = s_killround == netCatchRound() && s_killer >= 0 && s_killer != oddjob;

        sysLogPrintf(LOG_NOTE, "catch: Oddjob (slot %d) %s after %d ms", oddjob,
                     caught ? "caught" : "down", netCatchMsIn());
        netCatchHostRound(netCatchNextOddjob(oddjob, eligible, MAX_PLAYER_COUNT),
                          caught ? NET_CATCH_RESULT_CAUGHT : NET_CATCH_RESULT_DOWN, caught ? s_killer : -1);
    }
    else if (netCatchMsLeft() <= 0)
    {
        sysLogPrintf(LOG_NOTE, "catch: Oddjob (slot %d) escaped", oddjob);
        netCatchHostRound(netCatchNextOddjob(oddjob, eligible, MAX_PLAYER_COUNT), NET_CATCH_RESULT_ESCAPED, -1);
    }
    netCatchHostKeepSending();
}

/*
 * Each tick of a player (bondview2.c, beside Gun Game's): the host's rounds
 * on its own player's tick, and Oddjob, on the machine that owns him, kept
 * unarmed: what he picks up stays in his inventory for the next round.
 */
void gevrCatchTick(void)
{
    const s32 slot = get_cur_playernum();

    if (!netCatchScenario())
    {
        return;
    }
    if (netIsHost() && slot == netGetLocalSlot())
    {
        gevrCatchHostTick();
    }
    if (slot != netCatchOddjob() || !netSlotOwned(slot) || g_CurrentPlayer->bonddead)
    {
        return;
    }
    {
        /* once a round, his head start over: what he holds (test_catch_oddjob_play.py) */
        static s32 s_said = -1;

        if (!netCatchHeadStart() && s_said != netCatchRound())
        {
            s_said = netCatchRound();
            sysLogPrintf(LOG_NOTE, "catch: Oddjob (slot %d) holds items %d and %d", slot,
                         g_CurrentPlayer->hands[GUNRIGHT].weaponnum, g_CurrentPlayer->hands[GUNLEFT].weaponnum);
        }
    }
    if (g_CurrentPlayer->hands[GUNRIGHT].weaponnum != ITEM_UNARMED && g_CurrentPlayer->hands[GUNRIGHT].weapon_next_weapon != ITEM_UNARMED)
    {
        currentPlayerEquipWeaponWrapper(GUNRIGHT, ITEM_UNARMED);
    }
    if (g_CurrentPlayer->hands[GUNLEFT].weaponnum != ITEM_UNARMED && g_CurrentPlayer->hands[GUNLEFT].weapon_next_weapon != ITEM_UNARMED)
    {
        currentPlayerEquipWeaponWrapper(GUNLEFT, ITEM_UNARMED);
    }
}

/* where a point is from a player: ahead, right, behind or left of their view
 * (Catch Oddjob's line, Capture the flag's, gevr_ctf.c) */
const char *gevrHudDirection(struct player *pl, const coord3d *to)
{
    f32 heading = atan2f(-(to->x - pl->prop->pos.x), to->z - pl->prop->pos.z) * (180.0f / M_PI_F);
    f32 rel = heading - pl->vv_theta;

    while (rel > 180.0f) rel -= 360.0f;
    while (rel <= -180.0f) rel += 360.0f;
    return rel > -45.0f && rel < 45.0f ? "AHEAD" : rel >= 45.0f && rel < 135.0f ? "RIGHT"
         : rel <= -45.0f && rel > -135.0f ? "LEFT" : "BEHIND";
}

/* how far a point is from a player, across, in whole metres (world units are centimetres) */
s32 gevrHudMetres(struct player *pl, const coord3d *to)
{
    const f32 dx = to->x - pl->prop->pos.x;
    const f32 dz = to->z - pl->prop->pos.z;

    return (s32)(sqrtf(dx * dx + dz * dz) / 100.0f + 0.5f);
}

/*
 * The line along the top (net_player_sync.c, when no other notice is up):
 * through the head start, the last round's result and who is Oddjob now;
 * then for a hunter how far Oddjob is and which way, for Oddjob himself the
 * clock. narrow: a quarter split-screen view.
 */
void gevrCatchHudText(s32 slot, char *text, u32 size, s32 narrow)
{
    const s32 oddjob = netCatchOddjob();
    const s32 left = (netCatchMsLeft() + 999) / 1000;
    char result[64];
    char round[64];
    s32 catcher;

    text[0] = '\0';
    if (oddjob == NET_CATCH_NONE || slot < 0 || slot >= MAX_PLAYER_COUNT || g_playerPointers[slot] == NULL ||
        g_playerPointers[oddjob] == NULL || g_playerPointers[slot]->prop == NULL || g_playerPointers[oddjob]->prop == NULL)
    {
        return;
    }
    if (netCatchHeadStart())
    {
        const s32 res = netCatchResult(&catcher);
        const char *who = netGetSlotName(catcher);

        result[0] = '\0';
        if (res == NET_CATCH_RESULT_CAUGHT && who != NULL)
        {
            snprintf(result, sizeof(result), catcher == slot ? "YOU CAUGHT ODDJOB - " : "%s CAUGHT ODDJOB - ", who);
        }
        else if (res == NET_CATCH_RESULT_ESCAPED)
        {
            snprintf(result, sizeof(result), "%s", "ODDJOB ESCAPED - ");
        }
        else if (res == NET_CATCH_RESULT_DOWN)
        {
            snprintf(result, sizeof(result), "%s", "ODDJOB IS DOWN - ");
        }
        if (slot == oddjob)
        {
            if (narrow) snprintf(round, sizeof(round), "%s", "YOU ARE ODDJOB");
            else snprintf(round, sizeof(round), "ROUND %d    YOU ARE ODDJOB - RUN", netCatchRound());
        }
        else
        {
            const char *name = netGetSlotName(oddjob);

            if (narrow) snprintf(round, sizeof(round), "ODDJOB: %s", name ? name : "?");
            else snprintf(round, sizeof(round), "ROUND %d    ODDJOB: %s", netCatchRound(), name ? name : "?");
        }
        snprintf(text, size, "%s%s", narrow ? "" : result, round);
        return;
    }
    if (slot == oddjob)
    {
        snprintf(text, size, narrow ? "ODDJOB %d:%02d" : "YOU ARE ODDJOB    %d:%02d", left / 60, left % 60);
    }
    else if (g_playerPointers[oddjob]->bonddead)
    {
        snprintf(text, size, "%s", "ODDJOB IS DOWN");
    }
    else
    {
        struct player *pl = g_playerPointers[slot];
        const coord3d *at = &g_playerPointers[oddjob]->prop->pos;

        snprintf(text, size, narrow ? "ODDJOB %dm %s %d:%02d" : "ODDJOB %dm %s    %d:%02d", gevrHudMetres(pl, at),
                 gevrHudDirection(pl, at), left / 60, left % 60);
    }
}
