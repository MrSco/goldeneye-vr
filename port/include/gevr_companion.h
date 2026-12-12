#ifndef GEVR_COMPANION_H
#define GEVR_COMPANION_H
/*
 * The watch companion (docs/apple-watch.md): what this player's HUD shows,
 * a few times a second, for an Apple Watch.
 *
 * The game reads its own state at the HUD (src/game/gevr_companion_game.c,
 * the local player's HUD pass only) into a GevrCompanionState and posts it
 * here (port/src/gevr_companion.c). From here it goes:
 * - on iPhone and iPad, to the watch app in the same bundle, through
 *   WatchConnectivity (port/ios/ios_watch.mm);
 * - everywhere else (Quest, PC, Apple TV, Vision Pro), over the LAN to an
 *   iPhone running the GoldenEye VR app, which passes it on to the watch.
 *   The game finds the phone by Bonjour (_gevr-watch._udp, one mDNS query in
 *   legacy unicast form: no multicast socket, lock or entitlement on any
 *   platform) and sends it UDP packets; the phone answers with the watch's
 *   heart rate and button presses.
 *
 * The packets are little-endian and packed. The watch app reads the same
 * layout (port/watchos/CompanionPacket.swift); test_companion.py holds both
 * to these offsets. A new field goes at the end of its packet and the
 * readers take what they get; a change to an existing field bumps
 * GEVR_COMPANION_VERSION.
 */
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_COMPANION_MAGIC   0x43574547u   /* "GEWC" in memory order */
#define GEVR_COMPANION_VERSION 1
#define GEVR_COMPANION_SERVICE "_gevr-watch._udp"

enum {
    GEVR_COMP_STATE      = 1,   /* game -> watch: GevrCompanionState */
    GEVR_COMP_OBJECTIVES = 2,   /* game -> watch: GevrCompanionObjectives, when they change */
    GEVR_COMP_FROM_WATCH = 3,   /* watch -> game: GevrCompanionFromWatch, also the relay's hello */
    GEVR_COMP_INVENTORY  = 4,   /* game -> watch: GevrCompanionInventory, when it changes */
    GEVR_COMP_BRIEFING   = 5,   /* game -> watch: GevrCompanionBriefing, a mission's */
    GEVR_COMP_MODEL      = 6,   /* game -> watch: GevrCompanionModel, a part of an item's 3D model, asked for */
    GEVR_COMP_SCORES     = 7,   /* game -> watch: GevrCompanionScores, a match's players, when they change (added 2026-12-08) */
};

/* GevrCompanionState.mode */
enum {
    GEVR_COMP_MODE_IDLE = 0,    /* menus, the title, loading: nothing to show */
    GEVR_COMP_MODE_SOLO = 1,    /* a mission, offline */
    GEVR_COMP_MODE_COOP = 2,    /* a mission, online */
    GEVR_COMP_MODE_MP   = 3,    /* multiplayer, online or split screen */
    GEVR_COMP_MODE_SPECTATE = 4,
};

/* GevrCompanionState.flags */
enum {
    GEVR_COMP_DEAD       = 1 << 0,
    GEVR_COMP_RADAR      = 1 << 1,  /* the radar is there to show (multiplayer, not No radar) */
    GEVR_COMP_CLOCK_LEFT = 1 << 2,  /* clock60 counts down: time left in the match */
    GEVR_COMP_TWO_GUNS   = 1 << 3,  /* the left hand holds a weapon of its own */
    GEVR_COMP_VR         = 1 << 4,  /* played in a headset */
    GEVR_COMP_PAUSED     = 1 << 5,  /* the watch held up or the pause page: the game waits */
};

/* GevrCompanionFromWatch.command */
enum {
    GEVR_COMP_CMD_NONE = 0,
    GEVR_COMP_CMD_WATCH = 1,        /* open (or close) the in-game watch: the Action Button */
    GEVR_COMP_CMD_PAGE  = 2,        /* the game's watch to page arg (WATCH_INDEX_*), while it is up */
    GEVR_COMP_CMD_EQUIP = 3,        /* equip inventory line arg, if it still holds item argItem */
    GEVR_COMP_CMD_ABORT = 4,        /* abort the mission (the watch asked to confirm first) */
    GEVR_COMP_CMD_MODEL = 5,        /* send the 3D model of item argItem (GEVR_COMP_MODEL) */
};

/* GEVR_COMP_CMD_MODEL's argItem past the game's items: the Touch controller
 * pair the game's Controls page draws in a headset (gevr_touch.c). Out of a
 * headset the watch asks for the N64 controller, item ITEM_JOYPAD (0x55),
 * the model GoldenEye's own Controls page draws. */
#define GEVR_COMP_MODEL_TOUCH 0xFE

/* ...and the watch's pause music: GoldenEye's watch theme (M_WATCH), rendered
 * by the game from its ROM (src/game/gevr_watchmusic.c), sent as GEVR_COMP_MODEL
 * parts with this item, up to 255 of them. The watch asks when the state's
 * musicHash is not the one it holds. The data:
 *   "GEWM", u8 format (1), u8 0, u16 0, u32 rate (Hz), u32 intro samples,
 *   u32 loop samples, u32 0; then IMA ADPCM, mono, 4 bits a sample, low
 *   nibble first, from predictor 0 and step index 0: the intro, then the loop
 *   the watch repeats */
#define GEVR_COMP_MODEL_MUSIC 0xFD

/* ...and the watch's sound effects (added 2026-12-09): the sounds GoldenEye's
 * own watch makes (options.c, bondview2.c: a page turned, a line chosen, an
 * option changed, the static, the watch raised and lowered), rendered by the
 * game from its ROM with its own sound player (src/game/gevr_watchmusic.c) and
 * sent as GEVR_COMP_MODEL parts with this item. The watch asks when the
 * state's soundsHash is not the one it holds, or in the menus (no state hash
 * there) when it holds none. The data:
 *   "GEWS", u8 format (1), u8 count, u16 the sounds' hash (soundsHash),
 *   u32 rate (Hz); then count entries of u16 the game's sound (bondconstants.h
 *   *_SFX), u16 0, u32 samples; then each sound's IMA ADPCM in that order, as
 *   the music's (mono, low nibble first, each from predictor 0 and step index
 *   0, an odd count's last byte padded) */
#define GEVR_COMP_MODEL_SOUNDS 0xFC

/* ...and an item's ammo icon: argItem GEVR_COMP_MODEL_AMMO | item, the picture
 * GoldenEye's watch draws between the magazine and reserve counts (gunfire.c
 * gunDrawWatchAmmoDisplay), the HD pack's or XBLA's when one replaces it.
 * Drawn and captured as the game draws it, it comes as a GEVR_COMP_MODEL of
 * one textured rectangle (two triangles, one texture) with that item number;
 * the watch shows the texture. Items are below 0x80 (ITEM_IDS_MAX). */
#define GEVR_COMP_MODEL_AMMO 0x80

/* GEVR_COMP_CMD_MODEL's arg (added 2026-12-08; 0 before, an item): what argItem
 * names. The answer's GevrCompanionModel.reserved says the same, so an older
 * game (which answers every ask as an item, reserved 0) never passes one off
 * as another. Pictures, portraits and fonts are drawn as the game's own
 * screens draw them and captured as the ammo icons are (gfx_pc.cpp keeps their
 * textured rectangles, the texture pack's pictures in place of the N64's). */
enum {
    GEVR_COMP_ASK_ITEM = 0,         /* an item's model, the Touch pair, the music, an ammo icon (above) */
    GEVR_COMP_ASK_PICTURE = 1,      /* one of the game's pictures: GEVR_COMP_PIC_* */
    GEVR_COMP_ASK_FONT = 2,         /* one of its fonts, as a TrueType font: GEVR_COMP_FONT_* */
    GEVR_COMP_ASK_PORTRAIT = 3,     /* a character's multiplayer portrait: argItem mp_chr_setup's row, 0xFF the "?" */
};
#define GEVR_COMP_PIC_CROSSHAIR 0x00    /* the crosshair (gunfire.c), at the size the HUD draws it */
#define GEVR_COMP_PIC_RADAR     0x01    /* the multiplayer radar's disc (radar.c): its alpha is the disc */
#define GEVR_COMP_PIC_ARENA     0x80    /* | LEVELID: the stage's photo as the map grid has it (front.c frontStageSelectPhoto) */
enum {
    GEVR_COMP_FONT_TITLE = 0,       /* Bank Gothic, the folders' and titles' */
    GEVR_COMP_FONT_TEXT = 1,        /* Zurich, the watch's and the briefings' */
};

/* GevrCompanionState.watchPage: GoldenEye's watch pages (options.h WATCH_INDEX_*) */
enum {
    GEVR_COMP_PAGE_STATUS = 0,      /* mission status, abort */
    GEVR_COMP_PAGE_INVENTORY = 1,   /* weapons and gadgets */
    GEVR_COMP_PAGE_CONTROLS = 2,
    GEVR_COMP_PAGE_OPTIONS = 3,
    GEVR_COMP_PAGE_BRIEFING = 4,    /* objectives and briefing */
    GEVR_COMP_PAGE_DOWN = 0xFF,     /* the watch is not up */
};

/* GevrCompanionState.options: the Options page's switches, as the game keeps them */
enum {
    GEVR_COMP_OPT_LOOK_UPRIGHT = 1 << 0,
    GEVR_COMP_OPT_AUTO_AIM     = 1 << 1,
    GEVR_COMP_OPT_AIM_TOGGLE   = 1 << 2,
    GEVR_COMP_OPT_SIGHT        = 1 << 3,
    GEVR_COMP_OPT_LOOK_AHEAD   = 1 << 4,
    GEVR_COMP_OPT_AMMO         = 1 << 5,
    GEVR_COMP_OPT_COMPLETE     = 1 << 6,   /* the mission status page's "complete" */
};

#define GEVR_COMP_BLIPS 8
#define GEVR_COMP_NAME 20
#define GEVR_COMP_PLAYERS 8     /* a match's players (net_protocol.h GEVR_MAX_PLAYERS) */
#define GEVR_COMP_OBJECTIVES_MAX 10
#define GEVR_COMP_OBJECTIVE_TEXT 60
#define GEVR_COMP_INVENTORY_MAX 40
#define GEVR_COMP_BRIEFING_TEXT 7000
#define GEVR_COMP_MODEL_PART 6000      /* bytes of a model in one packet */
#define GEVR_COMP_MODEL_MAX (32 * GEVR_COMP_MODEL_PART)   /* the Touch pair, ~3200 triangles, is the biggest */
#define GEVR_COMP_MUSIC_MAX (255 * GEVR_COMP_MODEL_PART)  /* the watch music (GEVR_COMP_MODEL_MUSIC) */

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;         /* GEVR_COMPANION_MAGIC */
    uint8_t  version;       /* GEVR_COMPANION_VERSION */
    uint8_t  kind;          /* GEVR_COMP_* */
    uint16_t seq;           /* per sender, to drop stale UDP */
} GevrCompanionHeader;      /* 8 bytes */

typedef struct {
    int8_t  x, y;           /* heading-relative, -127..127 is the radar's edge; +y ahead */
    uint8_t r, g, b, a;     /* the game's radar colour */
} GevrCompanionBlip;        /* 6 bytes */

typedef struct {
    GevrCompanionHeader h;
    uint8_t  mode;          /* GEVR_COMP_MODE_* */
    uint8_t  flags;         /* GEVR_COMP_* flags */
    uint8_t  health;        /* 0..255 of the game's 0..1 */
    uint8_t  armor;
    int16_t  magazine[2];   /* right, left hand; -1: no magazine */
    int16_t  spare[2];      /* rounds in the inventory; -1: the weapon takes none */
    char     weapon[2][GEVR_COMP_NAME];  /* ASCII, NUL padded; "" for an empty hand */
    int32_t  clock60;       /* the mission clock or the match clock, in sixtieths */
    int16_t  points, kills, deaths;      /* multiplayer: the pause page's numbers; solo: kills */
    uint16_t hits;          /* counts up once per sample that lost health or armor */
    uint16_t killEvents;    /* counts up with each kill */
    uint16_t deathEvents;   /* counts up with each death */
    uint16_t objectivesHash;/* the current GevrCompanionObjectives' hash, 0: none */
    uint16_t objectivesDone;/* bit i: objective i is complete */
    uint8_t  objectiveCount;
    uint8_t  stage;         /* LEVELID */
    uint8_t  blipCount;     /* blips[0] is this player */
    GevrCompanionBlip blips[GEVR_COMP_BLIPS];
    char     stageName[GEVR_COMP_NAME];  /* "Dam", "Temple": the game's own (net_match.c), ASCII */
    uint8_t  difficulty;    /* a mission's: 0 Agent .. 3 007; 0xFF in multiplayer */
    /* added 2026-12-06, after the first 152 bytes (an older watch reads those
       and stops): the size of each hand's magazine (the weapon's MagSize), for
       the watch's ammo bar; 0 where magazine is -1 */
    int16_t  magSize[2];
    /* added 2026-12-06 (2): GoldenEye's own watch pages on the Apple Watch, the
       game's page while its watch is up (the two follow each other), and the
       Controls and Options pages' values */
    uint8_t  watchPage;     /* GEVR_COMP_PAGE_*: the page while the game's watch is up, else DOWN */
    uint8_t  handItem[2];   /* each hand's ITEM_IDS (0: empty): the inventory's line in hand */
    uint8_t  controlStyle;  /* the controller style (0: 1.1 HONEY .. 7: 2.4 GOODHEAD) */
    uint8_t  options;       /* GEVR_COMP_OPT_* */
    uint8_t  screen;        /* low nibble: the screen (0 full, 1 wide, 2 cinema); high: the ratio (0 normal, 1 16:9) */
    uint8_t  musicVolume;   /* 0..255 */
    uint8_t  fxVolume;
    uint16_t inventoryHash; /* the current GevrCompanionInventory's hash, 0: none */
    uint16_t briefingHash;  /* the current GevrCompanionBriefing's, 0: none */
    char     controlStyleName[GEVR_COMP_NAME];   /* "1.1 HONEY", the game's own */
    /* added 2026-12-06 (3): the watch theme's hash (GEVR_COMP_MODEL_MUSIC), 0:
       no music to give; a game before it ends its state here */
    uint16_t musicHash;
    /* added 2026-12-08: the current GevrCompanionScores' hash, 0: none (a mission) */
    uint16_t scoresHash;
    /* added 2026-12-09: the watch's sound effects' hash (GEVR_COMP_MODEL_SOUNDS),
       0: none to give */
    uint16_t soundsHash;
} GevrCompanionState;

/* the shortest state a reader takes: an older game's, which ends before magSize */
#define GEVR_COMP_STATE_MIN offsetof(GevrCompanionState, magSize)
/* a game before the watch pages: its state ends here */
#define GEVR_COMP_STATE_PAGES offsetof(GevrCompanionState, watchPage)
/* ...and one before the watch music, here */
#define GEVR_COMP_STATE_MUSIC offsetof(GevrCompanionState, musicHash)
/* ...and one before the scoreboard (GevrCompanionScores), here */
#define GEVR_COMP_STATE_SCORES offsetof(GevrCompanionState, scoresHash)
/* ...and one before the sound effects (GEVR_COMP_MODEL_SOUNDS), here */
#define GEVR_COMP_STATE_SOUNDS offsetof(GevrCompanionState, soundsHash)

typedef struct {
    uint8_t status;         /* 0 incomplete, 1 complete, 2 failed (objective_status.c) */
    char    text[GEVR_COMP_OBJECTIVE_TEXT];
} GevrCompanionObjective;

typedef struct {
    GevrCompanionHeader h;
    uint16_t hash;
    uint8_t  count;
    GevrCompanionObjective items[GEVR_COMP_OBJECTIVES_MAX];
} GevrCompanionObjectives;

/* the inventory, as the watch's Weapons page lists it (options.c draw_watch_inventory_page) */
typedef struct {
    uint8_t item;           /* ITEM_IDS: what the line equips (bondinvGetTextbyInvIndex) */
    char    name[GEVR_COMP_NAME];   /* its watch name, ASCII */
} GevrCompanionItem;        /* 21 bytes */

typedef struct {
    GevrCompanionHeader h;
    uint16_t hash;
    uint8_t  count;
    GevrCompanionItem items[GEVR_COMP_INVENTORY_MAX];
} GevrCompanionInventory;

/* GevrCompanionPlayer.flags */
enum {
    GEVR_COMP_PLAYER_SELF = 1 << 0,     /* this game's own player (the watch's) */
    GEVR_COMP_PLAYER_RED  = 1 << 1,     /* a team match's sides (net_core.c NET_TEAM_*) */
    GEVR_COMP_PLAYER_BLUE = 1 << 2,
    GEVR_COMP_PLAYER_DEAD = 1 << 3,     /* down until they respawn */
};

/* one player of a match, as the pause menu's scoreboard has them (mpmenu.c
 * gevrPausePlayerStats) */
typedef struct {
    uint8_t slot;           /* the game's player number */
    uint8_t chr;            /* mp_chr_setup's row (front.c player_char): GEVR_COMP_ASK_PORTRAIT's argItem; 0xFF none */
    uint8_t flags;          /* GEVR_COMP_PLAYER_* */
    uint8_t reserved;
    int16_t points, kills, deaths;
    char    name[GEVR_COMP_NAME];   /* the lobby's name, "Player 2" offline; ASCII */
} GevrCompanionPlayer;      /* 30 bytes */

/* a match's players, best first (points, then fewer deaths) */
typedef struct {
    GevrCompanionHeader h;
    uint16_t hash;
    uint8_t  count;
    GevrCompanionPlayer players[GEVR_COMP_PLAYERS];
} GevrCompanionScores;

/* the mission's briefing, as the watch's last page has it: NUL-separated
 * strings, the mission's title, then each section's name and text
 * (background, M, Q, Moneypenny); ASCII with its line breaks. Sent only up
 * to the text's end (offsetof(text) + size). */
typedef struct {
    GevrCompanionHeader h;
    uint16_t hash;
    uint16_t size;          /* bytes of text */
    char     text[GEVR_COMP_BRIEFING_TEXT];
} GevrCompanionBriefing;

/*
 * An item's 3D model, as GoldenEye draws it on its watch's inventory page
 * (gevr_companion_game.c gevrCompanionModelDraw, fast3d's capture in
 * gfx_pc.cpp): in parts of up to GEVR_COMP_MODEL_PART bytes, each sent up to
 * data + size; the watch puts the parts of one hash together. The model:
 *   u8 version (1), u8 item, u8 textures, u8 groups
 *   f32 centre[3], f32 radius     the positions below are centre + q / 32767 * radius
 *   textures: u8 w, u8 h, u8 flags, u8 0, then w*h u16 texels, rows top down;
 *     flags 1/2 clamp s/t, 4/8 mirror s/t, 16: RGBA4444 (else RGBA5551)
 *   groups: u8 texture (0xFF none), u8 0, u16 vertices (three a triangle), then
 *     each vertex s16 x, y, z, s16 u, v (texels / 512 of the texture), u8 r, g, b, a
 *     (the game's shade, its lighting in it)
 * y is up; the game's watch spins it about y.
 */
typedef struct {
    GevrCompanionHeader h;
    uint8_t  item;
    uint8_t  part;          /* 0 .. parts - 1 */
    uint8_t  parts;
    uint8_t  reserved;
    uint16_t hash;          /* the whole model's: parts of one model have the same */
    uint16_t size;          /* bytes of data in this part */
    uint8_t  data[GEVR_COMP_MODEL_PART];
} GevrCompanionModel;

typedef struct {
    GevrCompanionHeader h;
    uint8_t  heartRate;     /* beats a minute, 0: not measured */
    uint8_t  commandSeq;    /* counts up per press: a resent packet runs it once */
    uint8_t  command;       /* GEVR_COMP_CMD_* */
    uint8_t  arg;           /* the command's: a page, an inventory line (0 before 2026-12-06) */
    uint8_t  argItem;       /* GEVR_COMP_CMD_EQUIP: the line's item on the watch, GEVR_COMP_CMD_MODEL the item (added 2026-12-06) */
} GevrCompanionFromWatch;
#pragma pack(pop)

/* the shortest answer a reader takes: an older watch's, which ends before argItem */
#define GEVR_COMP_FROM_WATCH_MIN offsetof(GevrCompanionFromWatch, argItem)

/* the game, at the local player's HUD: fills the state and the packets beside
 * it (their hashes in the state say whether there are any), returns 0 when
 * there is nothing to post this frame (src/game/gevr_companion_game.c) */
int gevrCompanionGather(GevrCompanionState *state, GevrCompanionObjectives *objectives,
                        GevrCompanionInventory *inventory, GevrCompanionBriefing *briefing,
                        GevrCompanionScores *scores);

/* the HUD's hook: at most ten posts a second, nothing at all with the watch off */
void gevrCompanionFrame(void);
/* the title's menus, each frame (gevr_companion_game.c gevrCompanionMenuDraw):
 * a model captured there is sent, as the HUD's hook sends one; musicHash (the
 * game's gevrWatchMusicHash, 0 while unknown) goes in the menus' idle state,
 * so the watch asks for the theme there, not only in a level */
void gevrCompanionMenuFrame(uint16_t musicHash);
/* once a second from the menus (idle), so the watch knows the game is there */
void gevrCompanionIdle(void);
/* the newest heart rate from the watch, 0: none in the last 10 s */
int gevrCompanionHeartRate(void);
/* a press of the watch's Action Button not yet acted on: returns it once */
int gevrCompanionTakeCommand(void);
/* the watch's newest page, equip or abort not yet acted on: returns it once
 * (GEVR_COMP_CMD_*, 0: none) with its arguments */
int gevrCompanionTakeGameCommand(int *arg, int *argItem);
/* an item's 3D model for the watch (GEVR_COMP_MODEL, the layout above): split
 * into parts and sent, to the platform's watch or the LAN's */
void gevrCompanionPostModel(int item, const void *data, int size);
/* A font's metrics as the game's text has them (textrelated.c textRender):
 * for chars 0x21..0x7E, each glyph's width (the pen's step before kerning),
 * its top below the line's top, its height and kerning class; the kerning
 * (font->kerning, prev * 13 + cur, taken off the step, as is text_spacing,
 * and one is given back); the space's step and the line's height. The game
 * gives them as it draws the font for the watch (gevr_companion_game.c); the
 * capture's glyph pictures come with gfx_watch_model_take, and the two make
 * the TrueType font the watch gets (gevr_companion.c). */
typedef struct {
    int16_t kerning[13 * 13];
    uint8_t width[94], top[94], height[94], kerningClass[94];
    int16_t spacing;        /* text_spacing */
    uint8_t space;          /* the space's step, 5 */
    uint8_t lineHeight;     /* '[': its top and height */
} GevrCompanionFontMetrics;
void gevrCompanionFontMetrics(int font, const GevrCompanionFontMetrics *m);
/* the watch music (GEVR_COMP_MODEL_MUSIC): sent the same way, up to
 * GEVR_COMP_MUSIC_MAX bytes; data must stay as it is (gevr_watchmusic.c keeps it) */
void gevrCompanionPostMusic(const void *data, int size);
/* the game's watch music (src/game/gevr_watchmusic.c): asked for, rendered a
 * little at a time from the companion's gather, its hash for the state */
void gevrWatchMusicWant(void);
void gevrWatchMusicTick(void);
uint16_t gevrWatchMusicHash(void);
/* ...and the watch's sound effects (GEVR_COMP_MODEL_SOUNDS): asked for, rendered
 * in a tick or two (gevrWatchMusicTick runs them) and sent; their hash */
void gevrWatchSoundsWant(void);
uint16_t gevrWatchSoundsHash(void);
/* for the settings line: "Watch: iPhone at 192.168.1.20", "Looking for a phone", "" */
const char *gevrCompanionStatus(void);

/* the platform's way to the watch: 1 when it took the packet. iOS has it
 * (port/ios/ios_watch.mm); elsewhere a weak stand-in says no, and the LAN
 * relay is used. */
int gevrCompanionPlatformPost(const void *packet, int size);
/* the platform passes what the watch sent (ios_watch.mm), as the relay would */
void gevrCompanionFromWatch(const void *packet, int size);
/* the same, from a relay whose watch may follow another game (the iPhone app
 * relaying for a LAN game): with forThisGame 0 a press is only counted as
 * seen, never run here; the heart rate is taken either way */
void gevrCompanionFromWatchFor(const void *packet, int size, int forThisGame);

/* The iPhone app's watch has two sources (ios_watch.mm): the phone's own game
 * and a game on the LAN through the relay. It follows one: the phone's own
 * game while that is in a level, else the LAN game while it talks (its menus
 * say so once a second too), else the phone's own. Without this, the phone's
 * menus' once-a-second standby cut into a Quest's states, and two games in
 * levels took turns on the watch. Ages in seconds since each source last said
 * so; negative: never. */
enum { GEVR_COMP_SOURCE_PHONE = 0, GEVR_COMP_SOURCE_LAN = 1 };
#define GEVR_COMP_SOURCE_HOLD 2.0   /* seconds a source keeps the watch after its last word */
static inline int gevrCompanionPickSource(double phonePlayingAge, double lanAge)
{
    if (phonePlayingAge >= 0 && phonePlayingAge < GEVR_COMP_SOURCE_HOLD)
        return GEVR_COMP_SOURCE_PHONE;
    if (lanAge >= 0 && lanAge < GEVR_COMP_SOURCE_HOLD)
        return GEVR_COMP_SOURCE_LAN;
    return GEVR_COMP_SOURCE_PHONE;
}

#ifdef __cplusplus
}
#endif
#endif
