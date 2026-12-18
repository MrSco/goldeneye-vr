/*
 * The Multiplayer Options folder's rows in an online match (mpmenu.c draws
 * and drives them, docs/in-game-match-setup.md): GoldenEye's own folder
 * (Players, Scenario, Level, Game Length, Weapons, Character, Health) and the
 * online match's rows after them; Horde's run (its map, first wave, friendly
 * fire, AI ally) and the player's character. The host's rows show at every
 * seat, dimmed where they cannot be changed, as the original dimmed a locked
 * row.
 */
#include "gevr_mpoptions.h"

static int add(unsigned char *ids, unsigned char *hostonly, int n, int id, int host)
{
    ids[n] = (unsigned char)id;
    hostonly[n] = (unsigned char)(host != 0);
    return n + 1;
}

int gevrMpOptionsRowSet(const GevrSetupState *s, unsigned char *ids, unsigned char *hostonly)
{
    int n = 0;

    if (s == 0) return 0;
    switch (s->mode)
    {
        case GEVR_SETUP_MODE_DEATHMATCH:
            break;
        case GEVR_SETUP_MODE_HORDE:
            /* PvE: no handicaps (the waves set the damage), no teams, votes or bots */
            n = add(ids, hostonly, n, GEVR_SETUP_HORDE_MAP, 1);
            n = add(ids, hostonly, n, GEVR_SETUP_STARTING_WAVE, 1);
            n = add(ids, hostonly, n, GEVR_SETUP_FRIENDLY_FIRE, 1);
            n = add(ids, hostonly, n, GEVR_SETUP_DROP_WEAPON, 1);
            n = add(ids, hostonly, n, GEVR_SETUP_FACES, 1);
            if (s->ally) n = add(ids, hostonly, n, GEVR_SETUP_AI_ALLY, 1);
            n = add(ids, hostonly, n, GEVR_SETUP_CHARACTER, 0);
            if (s->split && s->guest) n = add(ids, hostonly, n, GEVR_SETUP_DROP_OUT, 0);
            if (!s->guest) n = add(ids, hostonly, n, GEVR_SETUP_FULL_MENU, 0);
            return n;
        default:
            return 0;   /* co-op: the party's own menus (net_coop_menu.c) */
    }
    /* a team scenario takes its own size */
    if (!s->teams) n = add(ids, hostonly, n, GEVR_SETUP_PLAYERS, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_SCENARIO, 1);
    /* while the next round is voted, the map is everyone's vote */
    n = add(ids, hostonly, n, s->voting ? GEVR_SETUP_NEXT_MAP : GEVR_SETUP_LEVEL, !s->voting);
    if (!s->yolt) n = add(ids, hostonly, n, GEVR_SETUP_LENGTH, 1);
    if (!s->own_weapons)
    {
        if (s->voting) n = add(ids, hostonly, n, GEVR_SETUP_NEXT_WEAPONS, 0);
        else
        {
            n = add(ids, hostonly, n, GEVR_SETUP_WEAPONS, 1);
            if (s->custom) n = add(ids, hostonly, n, GEVR_SETUP_CUSTOM, 1);
        }
    }
    n = add(ids, hostonly, n, GEVR_SETUP_CHARACTER, 0);
    n = add(ids, hostonly, n, GEVR_SETUP_HEALTH, 0);
    n = add(ids, hostonly, n, GEVR_SETUP_HANDICAPS, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_FACES, 1);
    if (s->teams) n = add(ids, hostonly, n, GEVR_SETUP_TEAMS, 0);
    n = add(ids, hostonly, n, GEVR_SETUP_DUAL_WIELD, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_LOADOUTS, 1);
    if (s->loadouts) n = add(ids, hostonly, n, GEVR_SETUP_LOADOUT, 0);
    /* bots change between rounds, and only the host sees them (net_core.c gevrNetBotRowsEditable) */
    if (s->host && !s->playing) n = add(ids, hostonly, n, GEVR_SETUP_BOTS, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_NEXT_ROUND, 1);
    if (s->teams) n = add(ids, hostonly, n, GEVR_SETUP_FRIENDLY_FIRE, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_LOBBY, 1);
    if (s->lobby_rule) n = add(ids, hostonly, n, GEVR_SETUP_WARMUP, 1);
    /* in the lobby, RETURN is the countdown's cancel */
    if (s->host && s->can_return) n = add(ids, hostonly, n, GEVR_SETUP_RETURN, 1);
    /* a player's own: a spectator from the next round, the host's seat too (#396); never a split screen's */
    if (s->watch && !s->split) n = add(ids, hostonly, n, GEVR_SETUP_WATCH, 0);
    if (s->split && s->guest) n = add(ids, hostonly, n, GEVR_SETUP_DROP_OUT, 0);
    /* the lobby has no pause window: leaving is a row of its own */
    if (!s->guest) n = add(ids, hostonly, n, s->lobby ? GEVR_SETUP_LEAVE : GEVR_SETUP_FULL_MENU, 0);
    return n;
}
