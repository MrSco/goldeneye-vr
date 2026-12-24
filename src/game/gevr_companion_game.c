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
#include "options.h"
#include "bondinv.h"
#include "language.h"
#include "system.h"
#include <stdlib.h>
#include <math.h>
#include "dyn.h"
#include "lv.h"
#include "model.h"
#include "image.h"
#include "matrixmath.h"
#include "objecthandler.h"
#include "hudaspect.h"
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
extern bool netSlotOccupied(int slot);
extern bool netSlotIsSpectator(int slot);
extern const char *netGetSlotName(int slot);
extern int netGetActiveSlotTeam(int slot);   /* net_rules.h: 0 red, 1 blue, 2 none */
extern s32 get_points_for_mp_player(s32 player);
extern s32 player_char[];                    /* front.c: each player's mp_chr_setup row */
extern u32 watch_screen_index;                 /* options.c: the watch's page, this player's while drawn */
extern u16 game_control_styles[];              /* options.c: each style's name, then its buttons */
extern u16 *bondinvGetNameByIndex(s32 index);
extern u8 *get_ptr_text_for_watch_breifing_page(WATCH_BRIEFING_PAGE page);   /* objective_status.c */
extern int bondinvGetCurEquippedItem(void);
extern void gevrWatchGoToPage(s32 page);       /* options.c */
extern s32 gevrWatchEquipLine(s32 line, s32 item);
extern void gevrWatchAbortMission(void);
extern u16 sndGetSfxSlotFirstNaturalVolume(void);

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

/* ---- GoldenEye's watch pages (docs/apple-watch.md) ---- */

/* the volumes' 0..32767 as 0..255 */
static uint8_t volume255(u32 v)
{
    return (uint8_t)(v >= 32767 ? 255 : (v * 255u + 16383u) / 32767u);
}

/* the Controls and Options pages' values, and the page the watch is on */
static void gatherPages(GevrCompanionState *s, const struct player *pl)
{
    const int mission = s->mode == GEVR_COMP_MODE_SOLO || s->mode == GEVR_COMP_MODE_COOP;
    s32 style = cur_player_get_control_type();

    s->watchPage = mission && pl->watch_animation_state != 0 && watch_screen_index <= WATCH_INDEX_MISSION_BRIEFING
                       ? (uint8_t)watch_screen_index : GEVR_COMP_PAGE_DOWN;
    if (style < 0 || style > 7)
        style = 0;
    s->controlStyle = (uint8_t)style;
    asciiCopy(s->controlStyleName, GEVR_COMP_NAME, (const char *)langGet(game_control_styles[style * 10]));
    if (get_cur_player_look_vertical_inverted())
        s->options |= GEVR_COMP_OPT_LOOK_UPRIGHT;
    if (cur_player_get_autoaim())
        s->options |= GEVR_COMP_OPT_AUTO_AIM;
    if (cur_player_get_aim_control())
        s->options |= GEVR_COMP_OPT_AIM_TOGGLE;
    if (cur_player_get_sight_onscreen_control())
        s->options |= GEVR_COMP_OPT_SIGHT;
    if (cur_player_get_lookahead())
        s->options |= GEVR_COMP_OPT_LOOK_AHEAD;
    if (cur_player_get_ammo_onscreen_setting())
        s->options |= GEVR_COMP_OPT_AMMO;
    if (mission && objectiveIsAllComplete())
        s->options |= GEVR_COMP_OPT_COMPLETE;
    s->screen = (uint8_t)((cur_player_get_screen_setting() & 0x0F) | (get_screen_ratio() & 0x0F) << 4);
    s->musicVolume = volume255(get_mTrack2Vol());
    s->fxVolume = volume255(sndGetSfxSlotFirstNaturalVolume());
}

/* the inventory, line by line as the watch's page lists it */
static void gatherInventory(GevrCompanionState *s, GevrCompanionInventory *inv)
{
    const s32 count = bondinvCountTotalItemsInInv();
    uint16_t hash = 0x4e56;

    for (s32 i = 0; i < count && inv->count < GEVR_COMP_INVENTORY_MAX; i++)
    {
        GevrCompanionItem *it = &inv->items[inv->count++];
        const s32 item = bondinvGetTextbyInvIndex(i);

        it->item = (uint8_t)(item < 0 || item > 255 ? 0 : item);
        asciiCopy(it->name, GEVR_COMP_NAME, (const char *)bondinvGetNameByIndex(i));
        hash = hashText(hash, it->name);
        hash = (uint16_t)(hash * 31u + it->item);
    }
    inv->hash = hash ? hash : 1;
    s->inventoryHash = inv->hash;
}

/* a match's players as the pause menu's scoreboard counts them (mpmenu.c
 * gevrPausePlayerStats, offline too): online the session's, less its
 * spectators; GoldenEye's own split screen its players. Best first. */
static void gatherScores(GevrCompanionState *s, GevrCompanionScores *sc, int online, int self)
{
    const s32 players = online ? GEVR_COMP_PLAYERS : getPlayerCount();
    uint16_t hash = 0x5343;

    for (s32 i = 0; i < players && i < MAX_PLAYER_COUNT && sc->count < GEVR_COMP_PLAYERS; i++)
    {
        GevrCompanionPlayer *p;
        int kills = 0, deaths = 0;

        if (online ? !netSlotOccupied(i) || netSlotIsSpectator(i) : g_playerPointers[i] == NULL)
            continue;
        p = &sc->players[sc->count++];
        for (s32 j = 0; j < MAX_PLAYER_COUNT; j++)
        {
            if (j != i)
                kills += g_playerPlayerData[i].kill_counts[j];
            deaths += g_playerPlayerData[j].kill_counts[i];
        }
        p->slot = (uint8_t)i;
        p->chr = player_char[i] >= 0 && player_char[i] < 0xFF ? (uint8_t)player_char[i] : 0xFF;
        p->points = (int16_t)get_points_for_mp_player(i);
        p->kills = (int16_t)kills;
        p->deaths = (int16_t)deaths;
        if (i == self)
            p->flags |= GEVR_COMP_PLAYER_SELF;
        if (online && netGetActiveSlotTeam(i) == 0)
            p->flags |= GEVR_COMP_PLAYER_RED;
        else if (online && netGetActiveSlotTeam(i) == 1)
            p->flags |= GEVR_COMP_PLAYER_BLUE;
        if (g_playerPointers[i] != NULL && g_playerPointers[i]->bonddead)
            p->flags |= GEVR_COMP_PLAYER_DEAD;
        if (online && netGetSlotName(i) != NULL && netGetSlotName(i)[0] != 0)
            asciiCopy(p->name, GEVR_COMP_NAME, netGetSlotName(i));
        else
            snprintf(p->name, GEVR_COMP_NAME, "Player %d", (int) i + 1);
    }
    for (s32 i = 1; i < sc->count; i++)
    {
        for (s32 j = i; j > 0; j--)
        {
            GevrCompanionPlayer *a = &sc->players[j - 1], *b = &sc->players[j], t;

            if (b->points < a->points || (b->points == a->points && b->deaths >= a->deaths))
                break;
            t = *a;
            *a = *b;
            *b = t;
        }
    }
    for (s32 i = 0; i < sc->count; i++)
    {
        const GevrCompanionPlayer *p = &sc->players[i];

        hash = hashText(hash, p->name);
        hash = (uint16_t)(hash * 31u + p->slot);
        hash = (uint16_t)(hash * 31u + p->chr);
        hash = (uint16_t)(hash * 31u + p->flags);
        hash = (uint16_t)(hash * 31u + (uint16_t)p->points);
        hash = (uint16_t)(hash * 31u + (uint16_t)p->kills);
        hash = (uint16_t)(hash * 31u + (uint16_t)p->deaths);
    }
    sc->hash = hash ? hash : 1;
    s->scoresHash = sc->hash;
}

/* the briefing: read once a stage, the same bytes after that */
static char s_brief[GEVR_COMP_BRIEFING_TEXT];
static int s_briefSize = -1;
static uint16_t s_briefHash;

/* one string into the briefing, NUL-terminated: ASCII with its line breaks */
static void briefAdd(const char *in)
{
    int start = s_briefSize;

    for (; in && *in && s_briefSize + 1 < GEVR_COMP_BRIEFING_TEXT; in++)
    {
        unsigned char c = (unsigned char)*in;

        if (c == '\n' || (c >= 32 && c < 127))
            s_brief[s_briefSize++] = (char)c;
    }
    while (s_briefSize > start && (s_brief[s_briefSize - 1] == ' ' || s_brief[s_briefSize - 1] == '\n'))
        s_briefSize--;
    if (s_briefSize < GEVR_COMP_BRIEFING_TEXT)
        s_brief[s_briefSize++] = 0;
}

static void gatherBriefing(GevrCompanionState *s, GevrCompanionBriefing *b)
{
    if (s_briefSize < 0)
    {
        static const struct { u16 name; WATCH_BRIEFING_PAGE page; } sections[] = {
            { 0xac38, BRIEFING_OVERVIEW },    /* the names the briefing page gives them */
            { 0xac39, BRIEFING_M },
            { 0xac3a, BRIEFING_Q },
            { 0xac3b, BRIEFING_MONEYPENNY },
        };

        s_briefSize = 0;
        briefAdd((const char *)get_ptr_text_for_watch_breifing_page(BRIEFING_TITLE));
        for (unsigned i = 0; i < sizeof(sections) / sizeof(sections[0]); i++)
        {
            briefAdd((const char *)langGet(sections[i].name));
            briefAdd((const char *)get_ptr_text_for_watch_breifing_page(sections[i].page));
        }
        s_briefHash = hashText(0x4252, s_brief);
        for (int i = 0; i < s_briefSize; i++)
            s_briefHash = (uint16_t)(s_briefHash * 31u + (unsigned char)s_brief[i]);
        if (!s_briefHash)
            s_briefHash = 1;
    }
    memcpy(b->text, s_brief, (size_t)s_briefSize);
    b->size = (uint16_t)s_briefSize;
    b->hash = s_briefHash;
    s->briefingHash = s_briefHash;
}

static s32 s_modelWant = -1;   /* the item whose model the watch asked for, -1: none */

/* an ask for an item's ammo icon (GEVR_COMP_MODEL_AMMO | item) */
static int companionAmmoAsk(int item)
{
    const int weapon = item & ~GEVR_COMP_MODEL_AMMO;
    return (item & GEVR_COMP_MODEL_AMMO) && item < GEVR_COMP_MODEL_SOUNDS && weapon > ITEM_UNARMED
        && weapon < ITEM_IDS_MAX;
}

/* an ask for one of the game's pictures, a portrait or a font (gevr_companion.h
 * GEVR_COMP_ASK_*): kind and id as they came */
static int companionOtherAsk(int kind, int id)
{
    extern const s32 gevrMpCharRows;

    switch (kind)
    {
        case GEVR_COMP_ASK_PICTURE:
            return id == GEVR_COMP_PIC_CROSSHAIR || id == GEVR_COMP_PIC_RADAR || (id & GEVR_COMP_PIC_ARENA);
        case GEVR_COMP_ASK_PORTRAIT:
            return id == 0xFF || id < gevrMpCharRows;
        case GEVR_COMP_ASK_FONT:
            return id == GEVR_COMP_FONT_TITLE || id == GEVR_COMP_FONT_TEXT;
        default:
            return 0;
    }
}

/* the watch's page, equip and abort, for this player (the HUD's or the pause's
 * tick, gevrCompanionGather): the page only while the game's watch is up, the
 * abort only in a mission */
static void runCommands(const GevrCompanionState *s, const struct player *pl)
{
    const int mission = s->mode == GEVR_COMP_MODE_SOLO || s->mode == GEVR_COMP_MODE_COOP;
    int arg = 0, item = 0;
    const int command = gevrCompanionTakeGameCommand(&arg, &item);

    switch (command)
    {
        case GEVR_COMP_CMD_PAGE:
            /* the game's log on every platform, as the Action Button's press (input.c) */
            sysLogPrintf(LOG_NOTE, "watch: page %d from the Apple Watch (%s)", arg,
                         mission && pl->watch_animation_state != 0 ? "turned" : "the game's watch is down");
            if (mission && pl->watch_animation_state != 0)
                gevrWatchGoToPage(arg);
            break;
        case GEVR_COMP_CMD_EQUIP:
            if (!pl->bonddead && s->mode != GEVR_COMP_MODE_SPECTATE)
                sysLogPrintf(LOG_NOTE, "watch: equip line %d (item %d) from the Apple Watch: %s", arg, item,
                             gevrWatchEquipLine(arg, item) ? "equipped" : "the line holds another item now");
            break;
        case GEVR_COMP_CMD_MODEL:
            /* drawn and captured at the next HUD or watch draw (gevrCompanionModelDraw) */
            if (arg != GEVR_COMP_ASK_ITEM)
            {
                if (companionOtherAsk(arg, item))
                    s_modelWant = (arg << 8) | item;   /* a picture, a portrait or a font */
            }
            else if ((item > ITEM_UNARMED && item < ITEM_IDS_MAX) || item == GEVR_COMP_MODEL_TOUCH || companionAmmoAsk(item))
                s_modelWant = item;
            else if (item == GEVR_COMP_MODEL_MUSIC)
                gevrWatchMusicWant();   /* the watch theme: rendered, then sent (gevr_watchmusic.c) */
            else if (item == GEVR_COMP_MODEL_SOUNDS)
                gevrWatchSoundsWant();  /* the watch's sound effects, the same way */
            break;
        case GEVR_COMP_CMD_ABORT:
            if (mission)
            {
                sysLogPrintf(LOG_NOTE, "watch: the Apple Watch aborted the mission");
                gevrWatchAbortMission();
            }
            break;
        default:
            break;
    }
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

int gevrCompanionGather(GevrCompanionState *s, GevrCompanionObjectives *objectives,
                        GevrCompanionInventory *inventory, GevrCompanionBriefing *briefing,
                        GevrCompanionScores *scores)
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
        s_briefSize = -1;   /* the new mission's briefing */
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
    runCommands(s, pl);
    gatherPages(s, pl);
    s->musicHash = gevrWatchMusicHash();
    s->soundsHash = gevrWatchSoundsHash();
    if (s->mode == GEVR_COMP_MODE_SOLO || s->mode == GEVR_COMP_MODE_COOP)
        gatherBriefing(s, briefing);
    else
        gatherScores(s, scores, online, slot);   /* a match's, a spectator's too */
    if (s->mode == GEVR_COMP_MODE_SPECTATE)
        return 1;   /* a spectator has no arcs or radar of its own (docs/spectator.md) */
    gatherInventory(s, inventory);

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
    if (!dead)
    {
        s->handItem[0] = (uint8_t)getCurrentPlayerWeaponId(GUNRIGHT);
        s->handItem[1] = (uint8_t)getCurrentPlayerWeaponId(GUNLEFT);
    }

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
        /* online, the session's view; GoldenEye's own split screen (offline), player 1's
         * (owner 2026-12-07: the watch had no radar there; test_companion_split.py) */
        if (online)
            gevrPauseLocalRadar(&radar);
        else
            gevrPlayerRadar(slot, 0, &radar);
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

/* ---- the watch's 3D items ----
 *
 * The Apple Watch asks for an item's model (GEVR_COMP_CMD_MODEL) and gets it
 * as GoldenEye's watch draws it on its inventory page: the model drawn here,
 * between fast3d's capture tags, is recorded rather than drawn (gfx_pc.cpp
 * gevr_capture_begin), and gevr_companion.c sends what was recorded. The model
 * is loaded into a buffer of its own, as the stereo weapon panel's is
 * (bondview2.c gevrWeaponPanelModel), so the gun in the hand and the panel's
 * never change; GoldenEye X's models the same way. It turns as the watch turns
 * it (the item's own angles); the projection is none, so the positions are the
 * model's in that frame, y up.
 */
extern int VrWatchCompanion;
extern int VrGexGuns;
extern GunModelFileRecord gitem_structs[];
extern ModelFileHeader *g_gevrItemModelOverride;     /* gunfire.c */
extern Gfx *sub_GAME_7F0A6EE8(Gfx *DL);              /* options.c: the watch item's RDP setup */
extern f32 get_xrotation_solo_watch_menu_for_item(ITEM_IDS item);
extern f32 get_yrotation_solo_watch_menu_for_item(ITEM_IDS item);
extern s32 gevrGexPanelPrepare(s32 item, ModelFileHeader *hdr);
extern void gevrGexPanelDone(s32 loaded);
extern Gfx *gevrTouchPairRender(Gfx *gdl, Mtxf *basemtx, s32 alpha);   /* gevr_touch.c */
extern coord3d g_ControllerPos;                                    /* options.c */
extern void matrix_4x4_7F058C64(void);
extern void matrix_4x4_7F058C88(void);

#define COMP_MODEL_SIZE 0x40000
#define COMP_MODEL_BUF  0x70000
static u8 *s_modelBuf;
static struct texpool s_modelPool;
static ModelFileHeader s_modelHeader;
static s32 s_modelItem = -1, s_modelStage = -1, s_modelGex = -1, s_modelOk;
static s32 s_modelSerial;
static u32 s_modelPasses, s_modelDrawnAt;   /* passes here: g_GlobalTimer stops while paused */

static ModelFileHeader *companionItemModel(s32 item)
{
    ModelFileHeader *tmpl;
    char *name;
    s32 gex;

    if (item == s_modelItem && s_modelStage == bossGetStageNum() && s_modelGex == VrGexGuns)
        return s_modelOk ? &s_modelHeader : NULL;
    s_modelItem = item;
    s_modelStage = bossGetStageNum();
    s_modelGex = VrGexGuns;
    s_modelOk = FALSE;
    tmpl = gitem_structs[item].item_header;
    name = (char *) gitem_structs[item].item_file_name;
    if (tmpl == NULL || name == NULL)
        return NULL;
    if (s_modelBuf == NULL && (s_modelBuf = malloc(COMP_MODEL_BUF)) == NULL)
        return NULL;
    s_modelHeader = *tmpl;
    gex = gevrGexPanelPrepare(item, &s_modelHeader);
    texInitPool(&s_modelPool, s_modelBuf + COMP_MODEL_SIZE, COMP_MODEL_BUF - COMP_MODEL_SIZE);
    load_object_fill_header(&s_modelHeader, (u8 *) name, s_modelBuf, COMP_MODEL_SIZE, &s_modelPool);
    if (gex)
        gevrGexPanelDone(s_modelHeader.RootNode != NULL);
    modelCalculateRwDataLen(&s_modelHeader);
    if (s_modelHeader.RootNode == NULL)
    {
        sysLogPrintf(LOG_ERROR, "watch model: item %d (%s) did not load", item, name);
        return NULL;
    }
    s_modelOk = TRUE;
    return &s_modelHeader;
}

/* the Controls page's controller as the game's page shows it (options.c
 * draw_watch_controller), unturned: its view, with no projection */
static void companionControllerView(Mtxf *out)
{
    Mtxf tilt, at, view;

    matrix_4x4_set_rotation_around_x(-0.78539819f, &tilt);
    matrix_4x4_set_identity_and_position(&g_ControllerPos, &at);
    matrix_4x4_multiply(&at, &tilt, out);
    matrix_4x4_set_lookat_target(&view, -5.0f, 2000.0f, -168.0f, -5.0f, 0.0f, -168.0f, 0.0f, 0.0f, -1.0f);
    matrix_4x4_multiply_in_place(&view, out);
}

/* the N64 controller from our own copy (companionItemModel): its parts where
 * GoldenEye's watch puts them (gunfire.c watchRenderController's first pass,
 * which draws the copy in the hand), the stick and buttons at rest */
static Gfx *companionJoypadDraw(Gfx *gdl, ModelFileHeader *hdr, Mtxf *base)
{
    ModelRenderData renderdata = {0};
    Model inst;
    u32 rwdata[128];
    Mtxf *matrices, part;
    s32 i;

    modelCalculateRwDataLen(hdr);
    if ((u32) hdr->numRecords > ARRAYCOUNT(rwdata) || hdr->numMatrices < 13)
    {
        sysLogPrintf(LOG_ERROR, "watch model: the controller has %d records, %d matrices", (s32) hdr->numRecords,
                     (s32) hdr->numMatrices);
        return gdl;
    }
    matrices = dynAllocate(hdr->numMatrices * (s32) sizeof(Mtxf));
    for (i = 0; i < hdr->numMatrices; i++)
        matrix_4x4_copy(base, &matrices[i]);
    modelInit(&inst, hdr, rwdata);
    inst.render_pos = (RenderPosView *) matrices;
    for (i = 1; i < 13; i++)
    {
        if (hdr->Switches[i] == NULL)
            continue;
        matrix_4x4_set_identity_and_position((coord3d *) hdr->Switches[i]->Data, &part);
        matrix_4x4_multiply(base, &part, &matrices[i]);
    }
    modelUpdateNodeRelations(&inst);
    renderdata.zbufferenabled = TRUE;
    renderdata.flags = 3;
    renderdata.PropType = PROP_TYPE_OBJ;
    renderdata.gdl = gdl;
    subdraw(&renderdata, &inst);
    gdl = renderdata.gdl;
    matrix_4x4_7F058C64();
    for (i = 0; i < hdr->numMatrices; i++)
    {
        matrix_4x4_copy(&matrices[i], &part);
        matrix_4x4_f32_to_s32(part.m, (s32 (*)[4]) &matrices[i]);
    }
    matrix_4x4_7F058C88();
    return gdl;
}

/* an item's ammo icon for the watch (GEVR_COMP_MODEL_AMMO): drawn as GoldenEye's
 * watch draws it by the ammo counts (gunfire.c gunDrawWatchAmmoDisplay), so the
 * capture takes the picture the player sees, the HD pack's or XBLA's in place of
 * the N64's; fast3d keeps this capture's textured rectangle (gfx_pc.cpp) */
extern AmmoStats ammo_related[];
extern struct sImageTableEntry *texGetAmmoIcon(u32 address);
extern Gfx *set_rgba_redirect_generate_microcode(Gfx *gdl, struct sImageTableEntry *tconfig, f32 x, f32 y, f32 arg4,
                                                 s32 arg5, f32 arg6, s32 arg7);

static Gfx *companionAmmoIconDraw(Gfx *gdl, s32 ask)
{
    const s32 weapon = ask & ~GEVR_COMP_MODEL_AMMO;
    const s32 ammotype = get_ammo_type_for_weapon((ITEM_IDS) weapon);
    struct sImageTableEntry *icon = ammotype != 0 ? texGetAmmoIcon(ammo_related[ammotype].IconImage) : NULL;

    if (icon == NULL)
    {
        sysLogPrintf(LOG_NOTE, "watch model: item %d has no ammo icon", (int) weapon);
        return gdl;
    }
    sysLogPrintf(LOG_NOTE, "watch model: item %d's ammo icon (ammo %d) drawn for the Apple Watch", (int) weapon,
                 (int) ammotype);
    s_modelSerial = (s_modelSerial + 1) & 0xFF;
    gDPNoOpTag(gdl++, 0x57430000u | ((u32) s_modelSerial << 8) | (u32) ask);   /* gfx_pc.cpp: record, don't draw */
    gdl = set_rgba_redirect_generate_microcode(gdl, icon, 160.0f, 120.0f, 0.0f, 0, 0.0f, 1);
    gDPNoOpTag(gdl++, 0x57440000u);
    return gdl;
}

/* ---- the game's pictures, portraits and fonts for the watch (gevr_companion.h
 * GEVR_COMP_ASK_*): each drawn as the game's own screens draw it, between
 * capture tags of their own (gfx_pc.cpp: 0x5745 a picture, 0x5746 a font,
 * 0x5747 a portrait; 0x5748 marks a font's next glyph), so the capture takes
 * the picture the player sees: the N64's, the HD pack's or XBLA's ---- */
#include "image_bank.h"
#include "textrelated.h"
#include "front.h"
#include "../../assets/oddtextures.h"
#include "othermodemicrocode.h"
extern void draw_textured_rectangle(Gfx **gdlptr, f32 *position, f32 *size, s32 width, s32 height, s32 flipXY,
                                    s32 flipX, s32 flipY);
extern struct mp_stage_setup multi_stage_setups[];
extern struct MP_selectable_chars mp_chr_setup[];
extern s32 text_spacing, text_orientation;
extern f32 text_scale;

/* the stage's photo as the map grid shows it (front.c frontStageSelectTexture:
 * frontStageSelectPhoto's table, every mission level's picture), loaded into
 * entry; 0: none */
static s32 companionArenaPhoto(s32 stage, struct sImageTableEntry *entry)
{
    const s32 image = stage != LEVELID_NONE ? frontStageSelectPhoto(stage) : -1;

    if (image < 0 || image >= gevrTextureCount())
        return 0;
    entry->index = (uintptr_t) image;
    entry->width = 68;
    entry->height = 44;
    entry->level = 0;
    entry->format = G_IM_FMT_I;
    entry->depth = G_IM_SIZ_8b;
    entry->flagsS = G_TX_CLAMP;
    entry->flagsT = G_TX_CLAMP;
    entry->pad = 0;
    texLoad(&entry->index, NULL);
    return entry->index >= NUM_TEXTURES;
}

/* one picture over the screen box l, t, w, h as the screens draw theirs: the texel, opaque white light */
static Gfx *companionImage(Gfx *gdl, struct sImageTableEntry *image, f32 l, f32 t, f32 w, f32 h)
{
    f32 xy[2], half[2];

    half[0] = w * 0.5f;
    half[1] = h * 0.5f;
    xy[0] = l + half[0];
    xy[1] = t + half[1];
    texSelect(&gdl, image, 4, 0, 0);
    gDPSetEnvColor(gdl++, 0xFF, 0xFF, 0xFF, 0xFF);
    gDPSetCombineLERP(gdl++, TEXEL0, 0, ENVIRONMENT, 0, TEXEL0, 0, ENVIRONMENT, 0, TEXEL0, 0, ENVIRONMENT, 0, TEXEL0, 0,
                      ENVIRONMENT, 0);
    draw_textured_rectangle(&gdl, xy, half, image->width, image->height, 0, 0, 1);
    return gdl;
}

static Gfx *companionPictureDraw(Gfx *gdl, s32 id)
{
    const s32 tag = (s32) (0x57450000u | ((u32) s_modelSerial << 8) | (u32) id);

    if (id & GEVR_COMP_PIC_ARENA)
    {
        static struct sImageTableEntry photo;

        if (!companionArenaPhoto(id & ~GEVR_COMP_PIC_ARENA, &photo))
        {
            sysLogPrintf(LOG_NOTE, "watch picture: stage %d has no arena photo", (int) (id & ~GEVR_COMP_PIC_ARENA));
            return gdl;
        }
        sysLogPrintf(LOG_NOTE, "watch picture: stage %d's arena photo drawn for the Apple Watch",
                     (int) (id & ~GEVR_COMP_PIC_ARENA));
        gDPNoOpTag(gdl++, tag);
        /* the map page's 68 x 44 (front.c: 0x44 by 0x2C) */
        gdl = companionImage(gdl, &photo, 40.0f, 40.0f, 68.0f, 44.0f);
        gDPNoOpTag(gdl++, 0x57440000u);
        return gdl;
    }
    gDPNoOpTag(gdl++, tag);
    if (id == GEVR_COMP_PIC_CROSSHAIR)
    {
        sysLogPrintf(LOG_NOTE, "watch picture: the crosshair drawn for the Apple Watch");
        gdl = companionImage(gdl, crosshairimage, 40.0f, 40.0f, 32.0f, 32.0f);   /* the HUD's 0x20 square */
    }
    else
    {
        /* the radar's disc as radar.c draws it: its palette's alpha cuts it out of the
         * texture, 31 texels across and 30 down, less the first row (Dab's Mod) */
        sysLogPrintf(LOG_NOTE, "watch picture: the radar's disc drawn for the Apple Watch");
        texSelect(&gdl, mpradarimages, 2, 0, 2);
        gdl = microcode_constructor(gdl);
        gDPSetTextureLUT(gdl++, G_TT_RGBA16);
        gDPSetCombineLERP(gdl++, 0, 0, 0, PRIMITIVE, PRIMITIVE, 0, TEXEL0, 0, 0, 0, 0, PRIMITIVE, PRIMITIVE, 0, TEXEL0, 0);
        gDPSetPrimColor(gdl++, 0, 0, 0x00, 0x00, 0x00, 0xA0);
        gSPTextureRectangle(gdl++, 40 << 2, 40 << 2, (40 + 31) << 2, (40 + 30) << 2, G_TX_RENDERTILE, 0x10, 0x30, 0x400,
                            0x400);
    }
    gDPNoOpTag(gdl++, 0x57440000u);
    return gdl;
}

/* chr's portrait (mp_chr_setup's row; 0xFF the "?"), its four parts as the
 * folders draw them (front.c frontFolderPortrait), 48 x 64 */
static Gfx *companionPortraitDraw(Gfx *gdl, s32 chr)
{
    struct sImageTableEntry *simage =
        &mpcharselimages[(chr == 0xFF ? IMG_MPC_RANDOM : mp_chr_setup[chr].select_photo) * 4];
    s32 q;

    sysLogPrintf(LOG_NOTE, "watch picture: character %d's portrait drawn for the Apple Watch", (int) chr);
    gDPNoOpTag(gdl++, 0x57470000u | ((u32) s_modelSerial << 8) | (u32) (chr & 0xFF));
    for (q = 0; q < 4; q++)
        gdl = companionImage(gdl, simage + q, 40.0f + ((q & 1) ? 24.0f : 0.0f), 40.0f + ((q & 2) ? 32.0f : 0.0f), 24.0f,
                             32.0f);
    gDPNoOpTag(gdl++, 0x57440000u);
    return gdl;
}

/* a font: every glyph from '!' to '~', one at a time, each after a tag with its
 * character (the capture keeps its picture under it); then the metrics, taken
 * after the draws (Bean's font repaints as a glyph draws, gevr_bean_font.c) */
static Gfx *companionFontDraw(Gfx *gdl, s32 which)
{
    struct fontchar *chars = which == GEVR_COMP_FONT_TITLE ? ptrFontBankGothicChars : ptrFontZurichBoldChars;
    struct font *font = which == GEVR_COMP_FONT_TITLE ? ptrFontBankGothic : ptrFontZurichBold;
    const s32 savedSpacing = text_spacing, savedOrientation = text_orientation;
    const f32 savedScale = text_scale;
    GevrCompanionFontMetrics m;
    s32 c;

    if (chars == NULL || font == NULL)
        return gdl;
    sysLogPrintf(LOG_NOTE, "watch font: %s drawn for the Apple Watch", which == GEVR_COMP_FONT_TITLE ? "Bank Gothic" : "Zurich");
    text_spacing = 0;
    text_orientation = 0;
    text_scale = 1.0f;
    gDPNoOpTag(gdl++, 0x57460000u | ((u32) s_modelSerial << 8) | (u32) which);
    gdl = microcode_constructor(gdl);
    for (c = 0x21; c <= 0x7E; c++)
    {
        char one[2] = { (char) c, 0 };
        s32 x = 40, y = 40;

        gDPNoOpTag(gdl++, 0x57480000u | (u32) c);
        gdl = textRender(gdl, &x, &y, one, chars, font, 0xFFFFFFFF, viGetX(), viGetY(), 0, 0);
    }
    gDPNoOpTag(gdl++, 0x57440000u);
    text_spacing = savedSpacing;
    text_orientation = savedOrientation;
    text_scale = savedScale;

    memset(&m, 0, sizeof(m));
    for (c = 0; c < 13 * 13; c++)
        m.kerning[c] = (int16_t) font->kerning[c];
    for (c = 0; c < 94; c++)
    {
        m.width[c] = (uint8_t) chars[c].width;
        m.top[c] = (uint8_t) chars[c].baseline;
        m.height[c] = (uint8_t) chars[c].height;
        m.kerningClass[c] = (uint8_t) chars[c].kerningindex;
    }
    m.spacing = 0;
    m.space = 5;
    m.lineHeight = (uint8_t) (chars['[' - 0x21].height + chars['[' - 0x21].baseline);
    gevrCompanionFontMetrics(which, &m);
    return gdl;
}

/* a picture, a portrait or a font, by the ask's kind */
static Gfx *companionOtherDraw(Gfx *gdl, s32 kind, s32 id)
{
    s_modelSerial = (s_modelSerial + 1) & 0xFF;
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
    if (kind == GEVR_COMP_ASK_PICTURE)
        return companionPictureDraw(gdl, id);
    if (kind == GEVR_COMP_ASK_PORTRAIT)
        return companionPortraitDraw(gdl, id);
    return companionFontDraw(gdl, id);
}

/* the HUD's pass (bondview2.c) and GoldenEye's watch (options.c, the game
 * paused with it up): the asked-for model, between the capture tags. One in
 * 20 passes at most (counted here, as the game's timer stops while paused):
 * the frame before still reads the buffer. */
Gfx *gevrCompanionModelDraw(Gfx *gdl)
{
    const s32 item = s_modelWant;
    ModelFileHeader *model;
    Mtx *proj;
    Mtxf rot, cam;

    s_modelPasses++;
    if (VrWatchCompanion)
        gevrWatchMusicTick();   /* the watch theme a little at a time, once asked for */
    if (item < 0 || !VrWatchCompanion)
        return gdl;
    if (s_modelDrawnAt != 0 && s_modelPasses - s_modelDrawnAt < 20)
        return gdl;
    s_modelWant = -1;
    s_modelDrawnAt = s_modelPasses;
    if (item > 0xFF)
        return companionOtherDraw(gdl, item >> 8, item & 0xFF);
    if (companionAmmoAsk(item))
        return companionAmmoIconDraw(gdl, item);
    if (item == GEVR_COMP_MODEL_TOUCH || item == ITEM_JOYPAD)
    {
        /* the Controls page's controllers: the Touch pair in a headset, GoldenEye's own otherwise */
        Mtxf base;

        model = item == ITEM_JOYPAD ? companionItemModel(item) : NULL;
        if (item == ITEM_JOYPAD && model == NULL)
            return gdl;
        sysLogPrintf(LOG_NOTE, "watch model: %s drawn for the Apple Watch",
                     model != NULL ? "the N64 controller" : "the Touch controllers");
        companionControllerView(&base);
        proj = dynAllocateMatrix();
        guMtxIdent(proj);
        s_modelSerial = (s_modelSerial + 1) & 0xFF;
        gDPNoOpTag(gdl++, 0x57430000u | ((u32) s_modelSerial << 8) | (u32) item);
        PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
        gSPMatrix(gdl++, osVirtualToPhysical(proj), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
        gdl = sub_GAME_7F0A6EE8(gdl);
        gdl = model != NULL ? companionJoypadDraw(gdl, model, &base) : gevrTouchPairRender(gdl, &base, 0xff);
        gDPNoOpTag(gdl++, 0x57440000u);
        return gdl;
    }
    model = companionItemModel(item);
    if (model == NULL)
        return gdl;
    sysLogPrintf(LOG_NOTE, "watch model: item %d drawn for the Apple Watch", item);
    proj = dynAllocateMatrix();
    guMtxIdent(proj);
    /* the item's angles on the watch's inventory page (draw_watch_inventory_page) */
    matrix_4x4_set_rotation_around_y((get_yrotation_solo_watch_menu_for_item(item) * M_TAU_F) / 360.0f, &rot);
    matrix_4x4_set_rotation_around_z(M_TAU_F - ((get_xrotation_solo_watch_menu_for_item(item) * M_TAU_F) / 360.0f), &cam);
    matrix_4x4_multiply_in_place(&cam, &rot);

    s_modelSerial = (s_modelSerial + 1) & 0xFF;
    gDPNoOpTag(gdl++, 0x57430000u | ((u32) s_modelSerial << 8) | (u32) item);   /* gfx_pc.cpp: record, don't draw */
    PORT_HUD_ASPECT(gdl, GE_HUD_ASPECT_NONE);
    gSPMatrix(gdl++, osVirtualToPhysical(proj), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gdl = sub_GAME_7F0A6EE8(gdl);
    g_gevrItemModelOverride = model;
    /* the in-hand colours, as the weapon panel's (bondview2.c), not the watch's green: the Apple Watch tints */
    gdl = set_enviro_fog_for_items_in_solo_watch_menu(gdl, item, &rot, 0xFF, 0x64DC6428);
    g_gevrItemModelOverride = NULL;
    gDPNoOpTag(gdl++, 0x57440000u);   /* the end: fast3d puts its state back */
    return gdl;
}

/* The title's menus (lv.c, after the menu's draw): no HUD and no gather run
 * there (the companion's thread says "menus" by itself), so a watch's ask for
 * a model is taken and drawn here. The watch's demo asks for its guns this way
 * with only the game open (owner 2026-12-06: the demo's KF7, sniper rifle and
 * PP7 drew nothing until a level was played). Items and the N64 controller
 * only: the Touch pair is a headset's, in a level. */
Gfx *gevrCompanionMenuDraw(Gfx *gdl)
{
    int arg = 0, item = 0;

    if (!VrWatchCompanion)
        return gdl;
    gevrCompanionMenuFrame(gevrWatchMusicHash());   /* the frame before's capture, sent; the theme's hash for the idle state */
    if (gevrCompanionTakeGameCommand(&arg, &item) == GEVR_COMP_CMD_MODEL)
    {
        if (arg != GEVR_COMP_ASK_ITEM)
        {
            if (companionOtherAsk(arg, item))
                s_modelWant = (arg << 8) | item;   /* the font and pictures: the watch's settings and demo */
        }
        else if ((item > ITEM_UNARMED && item < ITEM_IDS_MAX) || companionAmmoAsk(item))
            s_modelWant = item;   /* the demo's guns and their ammo icons */
        else if (item == GEVR_COMP_MODEL_MUSIC)
            gevrWatchMusicWant();
        else if (item == GEVR_COMP_MODEL_SOUNDS)
            gevrWatchSoundsWant();   /* the watch's sound effects: its pages turn in the menus too (the demo) */
        else
            sysLogPrintf(LOG_NOTE, "watch model: item %d is a level's, not the menus'", item);
    }
    return gevrCompanionModelDraw(gdl);
}
#endif
