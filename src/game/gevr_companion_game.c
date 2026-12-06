#ifdef GEVR
/*
 * The watch companion's reader (port/include/gevr_companion.h,
 * docs/apple-watch.md): what this player's HUD shows, for the Apple Watch.
 *
 * Called from the HUD pass (bondview2.c, beside the speedrun timer), so
 * g_CurrentPlayer is the player being drawn. Only the local player's pass
 * gathers: online that is netGetLocalSlot()'s player, offline player 1 (split
 * screen's other views are other people). Every number comes from what the
 * game already shows: the ammo counter's rules (gunfire.c
 * generate_ammo_total_microcode), the pause page's arcs, radar, clock and
 * score (mpmenu.c, radar.c), the objectives page (objective_status.c).
 */
#include <ultra64.h>
#include <stdio.h>
#include <string.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "player.h"
#include "gun.h"
#include "objective_status.h"
#include "../../port/include/gevr_companion.h"
#include "../../port/vr/gevr_pause_menu.h"

extern bool netIsActive(void);
extern int netGetLocalSlot(void);
extern bool netLocalIsSpectator(void);
extern int netCoopActive(void);
extern s32 bossGetStageNum(void);
extern s32 getMissiontimer(void);
extern s32 g_gevrStereo;
extern s32 g_MpTime;
extern s32 get_ammo_type_for_weapon(ITEM_IDS weapon);
extern s32 get_curplay_killcount(void);
extern int gevrPauseObjective(int index, char *text, unsigned size);
extern s32 checkGamePaused(void);
extern const char *netCoopStageName(uint8_t level_id);   /* net_match.c: the missions' names */
extern const char *netStageName(int idx);                /* and the multiplayer maps' */
extern int netStageIndexOf(uint8_t level_id);
extern DIFFICULTY lvlGetSelectedDifficulty(void);

/* the previous sample's, for the watch's taps */
static f32 s_lastHealth = -1.0f, s_lastArmor = -1.0f;
static int s_lastDead;
static int s_lastKills = -1;
static int s_lastStage = -1;
static uint16_t s_hits, s_killEvents, s_deathEvents;

static uint8_t unit255(f32 v)
{
    if (v <= 0.0f)
        return 0;
    if (v >= 1.0f)
        return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

/* the game's text to plain ASCII: line breaks become spaces, the rest drops */
static void asciiCopy(char *out, int size, const char *in)
{
    int n = 0;

    for (; in && *in && n + 1 < size; in++)
    {
        unsigned char c = (unsigned char)*in;

        if (c == '\n')
            c = ' ';
        if (c >= 32 && c < 127)
            out[n++] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = 0;
}

/* one hand as the ammo counter shows it; returns 1 when the hand holds something */
static int gatherHand(GevrCompanionState *s, int index, GUNHAND hand, GUNHAND other)
{
    ITEM_IDS item = getCurrentPlayerWeaponId(hand);
    s32 type;

    s->magazine[index] = -1;
    s->spare[index] = -1;
    s->magSize[index] = 0;
    if (item == ITEM_UNARMED)
        return 0;
    asciiCopy(s->weapon[index], GEVR_COMP_NAME, (const char *)get_ptr_short_watch_text_for_item(item));
    type = get_ammo_type_for_weapon(item);
    if (type == 0 || bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_HIDE_AMMO_DISPLAY))
        return 1;
    if (bondwalkItemCheckBitflags(item, WEAPONSTATBITFLAG_NO_CLIP_RELOADS))
    {
        s32 total = g_CurrentPlayer->ammoheldarr[type] + g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;

        if (getCurrentPlayerWeaponId(other) == item)
            total += g_CurrentPlayer->hands[other].weapon_ammo_in_magazine;
        s->spare[index] = (int16_t)(total > 32767 ? 32767 : total);
    }
    else
    {
        s->magazine[index] = (int16_t)g_CurrentPlayer->hands[hand].weapon_ammo_in_magazine;
        s->magSize[index] = get_ptr_item_statistics(item)->MagSize;
        s->spare[index] = (int16_t)(g_CurrentPlayer->ammoheldarr[type] > 32767 ? 32767 : g_CurrentPlayer->ammoheldarr[type]);
    }
    return 1;
}

static uint16_t hashText(uint16_t h, const char *text)
{
    for (; *text; text++)
        h = (uint16_t)((h ^ (unsigned char)*text) * 0x0101u + 0x3d);
    return h;
}

/* GoldenEye's pause (the watch held up, the pause page) draws no HUD, so the HUD
 * pass's hook (bondview2.c) stops, and a second later the watch heard "menus":
 * standby, and its button that closes the pause greyed out. The level's tick
 * (lv.c lvlManageMpGame) runs paused too; while paused it posts in its place
 * (gevrCompanionFrame keeps to its rate, whoever calls it). */
/* this player's game is paused: GoldenEye's watch held up (its own, or the
 * pause page), the multiplayer menu, the match paused */
static int playerPaused(const struct player *pl)
{
    return pl->watch_animation_state != 0 || pl->mpmenuon || checkGamePaused();
}

/* input.c inputCompanionStart: the watch's press closes the pause. The game
 * locks the controls while its watch is up (bondview2.c), the lock that also
 * keeps the press out of cutscenes, so the press asks this first. */
int gevrCompanionGamePaused(void)
{
    const int slot = netIsActive() ? netGetLocalSlot() : 0;

    if (bossGetStageNum() == LEVELID_TITLE || slot < 0 || slot >= MAX_PLAYER_COUNT || g_playerPointers[slot] == NULL)
        return 0;
    return playerPaused(g_playerPointers[slot]);
}

void gevrCompanionPauseTick(void)
{
    const int slot = netIsActive() ? netGetLocalSlot() : 0;
    struct player *pl;

    if (bossGetStageNum() == LEVELID_TITLE || slot < 0 || slot >= MAX_PLAYER_COUNT)
        return;
    pl = g_playerPointers[slot];
    if (pl == NULL || g_CurrentPlayer != pl)
        return;
    if (!playerPaused(pl))
        return;
    gevrCompanionFrame();
}

int gevrCompanionGather(GevrCompanionState *s, GevrCompanionObjectives *objectives)
{
    const int online = netIsActive();
    const int slot = online ? netGetLocalSlot() : 0;
    const s32 stage = bossGetStageNum();
    struct player *pl;
    int dead, kills;

    if (stage == LEVELID_TITLE || slot < 0 || slot >= MAX_PLAYER_COUNT)
        return 0;
    pl = g_playerPointers[slot];
    if (pl == NULL || g_CurrentPlayer != pl)
        return 0;   /* another view's HUD pass: not ours */
    if (stage != s_lastStage)
    {
        /* a new stage: nothing carries over into the taps */
        s_lastStage = stage;
        s_lastHealth = s_lastArmor = -1.0f;
        s_lastKills = -1;
        s_lastDead = 0;
    }

    if (online && netLocalIsSpectator())
        s->mode = GEVR_COMP_MODE_SPECTATE;
    else if (gevrMpRules())
        s->mode = GEVR_COMP_MODE_MP;
    else if (online && netCoopActive())
        s->mode = GEVR_COMP_MODE_COOP;
    else
        s->mode = GEVR_COMP_MODE_SOLO;
    s->stage = (uint8_t)stage;
    {
        /* the watch's title: the mission's name, else the multiplayer map's */
        const char *name = netCoopStageName((uint8_t)stage);
        if (name == NULL || name[0] == 0 || strcmp(name, "in the menus") == 0)
            name = netStageName(netStageIndexOf((uint8_t)stage));
        asciiCopy(s->stageName, GEVR_COMP_NAME, name != NULL ? name : "");
    }
    s->difficulty = s->mode == GEVR_COMP_MODE_SOLO || s->mode == GEVR_COMP_MODE_COOP
                        ? (uint8_t)lvlGetSelectedDifficulty() : 0xFF;
    if (g_gevrStereo)
        s->flags |= GEVR_COMP_VR;
    if (playerPaused(pl))
        s->flags |= GEVR_COMP_PAUSED;
    if (s->mode == GEVR_COMP_MODE_SPECTATE)
        return 1;   /* a spectator has no arcs or radar of its own (docs/spectator.md) */

    dead = pl->bonddead != 0;
    if (dead)
        s->flags |= GEVR_COMP_DEAD;
    s->health = unit255(pl->bondhealth);
    s->armor = unit255(pl->bondarmour);
    /* a hit: health or armor went down since the last sample (healing and pickups go up) */
    if (!dead && s_lastHealth >= 0.0f && (pl->bondhealth < s_lastHealth - 0.001f || pl->bondarmour < s_lastArmor - 0.001f))
        s_hits++;
    if (dead && !s_lastDead)
        s_deathEvents++;
    s_lastDead = dead;
    s_lastHealth = pl->bondhealth;
    s_lastArmor = pl->bondarmour;

    if (!dead && gatherHand(s, 0, GUNRIGHT, GUNLEFT) && gatherHand(s, 1, GUNLEFT, GUNRIGHT) &&
        getCurrentPlayerWeaponId(GUNLEFT) != ITEM_UNARMED)
        s->flags |= GEVR_COMP_TWO_GUNS;

    if (s->mode == GEVR_COMP_MODE_MP)
    {
        GevrPauseRadarView radar;
        int points, deaths;
        char clock[32];

        gevrPausePlayerStats(slot, &points, &kills, &deaths);
        s->points = (int16_t)points;
        s->kills = (int16_t)kills;
        s->deaths = (int16_t)deaths;
        if (gevrPauseMatchClock(clock, sizeof(clock)) >= 0)
            s->flags |= GEVR_COMP_CLOCK_LEFT;
        {
            extern s32 D_80048394;   /* the round's frames, mpmenu.c's clock */
            s32 frames = g_MpTime > 0 ? g_MpTime - D_80048394 : D_80048394;

            s->clock60 = frames < 0 ? 0 : frames;
        }
        memset(&radar, 0, sizeof(radar));
        gevrPauseLocalRadar(&radar);
        if (radar.visible)
        {
            s->flags |= GEVR_COMP_RADAR;
            for (int i = 0; i < radar.count && i < GEVR_COMP_BLIPS; i++)
            {
                const GevrPauseRadarBlip *b = &radar.blips[i];

                s->blips[i].x = (int8_t)(b->x * 127.0f);
                s->blips[i].y = (int8_t)(b->y * 127.0f);
                s->blips[i].r = b->r;
                s->blips[i].g = b->g;
                s->blips[i].b = b->b;
                s->blips[i].a = b->a;
                s->blipCount++;
            }
        }
    }
    else
    {
        int count = 0;
        uint16_t hash = 0x6745;

        kills = get_curplay_killcount();
        s->kills = (int16_t)kills;
        s->clock60 = getMissiontimer();
        /* the objectives page's list: the ones this difficulty has */
        for (int i = 0; i < GEVR_COMP_OBJECTIVES_MAX; i++)
        {
            char text[128];
            int status = gevrPauseObjective(i, text, sizeof(text));
            GevrCompanionObjective *o;

            if (status < 0)
                continue;
            o = &objectives->items[count];
            asciiCopy(o->text, GEVR_COMP_OBJECTIVE_TEXT, text);
            o->status = (uint8_t)status;
            if (status == OBJECTIVESTATUS_COMPLETE)
                s->objectivesDone |= (uint16_t)(1u << count);
            hash = hashText(hash, o->text);
            hash = (uint16_t)(hash * 31u + o->status);
            count++;
        }
        if (count)
        {
            objectives->count = (uint8_t)count;
            objectives->hash = hash ? hash : 1;
            s->objectiveCount = (uint8_t)count;
            s->objectivesHash = objectives->hash;
        }
    }
    if (s_lastKills >= 0 && kills > s_lastKills)
        s_killEvents = (uint16_t)(s_killEvents + (kills - s_lastKills));
    s_lastKills = kills;
    s->hits = s_hits;
    s->killEvents = s_killEvents;
    s->deathEvents = s_deathEvents;
    return 1;
}
#endif
