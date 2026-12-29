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
    /* 2 v 2 and its like take their own size; Capture the Flag and Search and Destroy any */
    if (!s->fixed_size) n = add(ids, hostonly, n, GEVR_SETUP_PLAYERS, 1);
    n = add(ids, hostonly, n, GEVR_SETUP_SCENARIO, 1);
    /* while the next round is voted, the map is everyone's vote; the lobby has both: the host's
     * is what is played when nobody votes */
    if (!s->voting || s->lobby) n = add(ids, hostonly, n, GEVR_SETUP_LEVEL, 1);
    if (s->voting) n = add(ids, hostonly, n, GEVR_SETUP_NEXT_MAP, 0);
    if (!s->yolt) n = add(ids, hostonly, n, GEVR_SETUP_LENGTH, 1);
    if (!s->own_weapons)
    {
        if (!s->voting || s->lobby)
        {
            n = add(ids, hostonly, n, GEVR_SETUP_WEAPONS, 1);
            if (s->custom) n = add(ids, hostonly, n, GEVR_SETUP_CUSTOM, 1);
        }
        if (s->voting) n = add(ids, hostonly, n, GEVR_SETUP_NEXT_WEAPONS, 0);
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
    if (s->host && s->can_return) n = add(ids, hostonly, n, GEVR_SETUP_RETURN, 1);
    /* a player's own: a spectator from the next round, the host's seat too (#396); never a split screen's */
    if (s->watch && !s->split) n = add(ids, hostonly, n, GEVR_SETUP_WATCH, 0);
    if (s->split && s->guest) n = add(ids, hostonly, n, GEVR_SETUP_DROP_OUT, 0);
    if (!s->guest) n = add(ids, hostonly, n, GEVR_SETUP_FULL_MENU, 0);
    return n;
}

int gevrLobbyPageParent(int page)
{
    switch (page)
    {
        case GEVR_LOBBY_ROOT: return -1;
        case GEVR_LOBBY_RULES:
        case GEVR_LOBBY_SCENARIO:
        case GEVR_LOBBY_CUSTOM:
        case GEVR_LOBBY_BOTS: return GEVR_LOBBY_MATCH;
        case GEVR_LOBBY_SOUND:
        case GEVR_LOBBY_LOADOUT: return GEVR_LOBBY_YOU;
        case GEVR_LOBBY_KICK: return GEVR_LOBBY_PLAYER;
        default: return GEVR_LOBBY_ROOT;
    }
}

int gevrLobbyRowPage(int id)
{
    switch (id)
    {
        case GEVR_SETUP_PLAYERS:
        case GEVR_SETUP_SCENARIO:
        case GEVR_SETUP_LEVEL:
        case GEVR_SETUP_NEXT_MAP:
        case GEVR_SETUP_LENGTH:
        case GEVR_SETUP_WEAPONS:
        case GEVR_SETUP_CUSTOM:
        case GEVR_SETUP_NEXT_WEAPONS:
        case GEVR_SETUP_HEALTH:
        case GEVR_SETUP_BOTS: return GEVR_LOBBY_MATCH;
        case GEVR_SETUP_HANDICAPS:
        case GEVR_SETUP_FACES:
        case GEVR_SETUP_DUAL_WIELD:
        case GEVR_SETUP_LOADOUTS:
        case GEVR_SETUP_NEXT_ROUND:
        case GEVR_SETUP_FRIENDLY_FIRE:
        case GEVR_SETUP_LOBBY:
        case GEVR_SETUP_WARMUP: return GEVR_LOBBY_RULES;
        case GEVR_SETUP_CHARACTER:
        case GEVR_SETUP_TEAMS:
        case GEVR_SETUP_LOADOUT:
        case GEVR_SETUP_WATCH: return GEVR_LOBBY_YOU;
        default: return -1;
    }
}

int gevrLobbyPageBox(int k, int n, float aspect, int units, int box[4])
{
    const float page = 4.0f / 3.0f;
    float w = 1.0f;   /* the player's part of the screen */
    float h = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float shape;

    box[0] = box[1] = 0;
    box[2] = box[3] = units;
    if (n < 2 || aspect <= 0.0f) return 0;
    if (n > 2)
    {
        w = h = 0.5f;
        x = (k & 1) * 0.5f;
        y = ((k >> 1) & 1) * 0.5f;
    }
    else
    {
        w = 0.5f;   /* side by side: the most of a 4:3 page two can have on a screen no narrower than one */
        x = k * 0.5f;
    }
    shape = aspect * w / h;
    if (shape > page)
    {
        x += w * (1.0f - page / shape) * 0.5f;
        w *= page / shape;
    }
    else
    {
        y += h * (1.0f - shape / page) * 0.5f;
        h *= shape / page;
    }
    box[0] = (int)(x * units + 0.5f);
    box[1] = (int)(y * units + 0.5f);
    box[2] = (int)(w * units + 0.5f);
    box[3] = (int)(h * units + 0.5f);
    return 1;
}
