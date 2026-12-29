/*
 * The Multiplayer folder (docs/in-game-launcher.md, step 5), every platform's,
 * its pages written on the folder's paper as the game's own are (front.c
 * frontFolderOptionsDraw).
 *
 * The first page is GE32's three: Coop Campaign, Online Multiplayer, Local
 * Multiplayer.
 * - Coop Campaign: on this screen (couch co-op: front.c's join page, then the
 *   party's mission select) or online (hosted as Online's Host does, co-op;
 *   the open games, a code, voice). A headset's is online.
 * - Online Multiplayer: the launcher's Online pages as the game's own: Quick
 *   Play, Host, the open games, a lobby's code, the games on the network and
 *   a server's address (not on the web: a browser reaches neither), the
 *   player's name and voice.
 * - Local Multiplayer: front.c's join page, versus on this screen (a flat
 *   game with two devices).
 * - Names: the player's, and on a flat game players 2 to 4's on this screen
 *   (the guests' VrGuestName, which the launcher's table typed).
 * - Hosting (GE32's host page): an online co-op host's, before the missions:
 *   the lobby's code (A or a click copies it), the players, voice, Stop
 *   hosting (B too: the Coop Campaign page again, asked first with anyone in);
 *   START goes on to the party's mission select (front.c).
 * - Face (GE32's FACE, HEAD and OUTFIT pages): an outfit and a head over the
 *   player's character, each from a page of portraits (gevr_look.c), and that
 *   character (MpChr); on a flat game players 2 to 4's too (Guest2Chr..., the
 *   launcher's guest table's), saved for when they join.
 * - Favorites: the maps and weapon sets Shuffle and Playlist play when this player
 *   hosts (MpFavStages, MpFavSets; the launcher's Favorites page), from Host a Game.
 * - Practice (GE32's): a deathmatch against up to seven bots on this machine,
 *   the scenario, map, bots, their skill, weapons, length and music, and its Cheats
 *   page (DK Mode, Paintball, Turbo mode, No radar); START plays
 *   (net_core.c netPracticeHost, straight into the match).
 * It drives the one online engine (port/include/gevr_online.h); a match it
 * joins or hosts loads as the launcher's START booted one.
 *
 * Up and down move between the rows, left and right step a value, A chooses
 * (a row that types: the system keyboard, Return to finish), B is PREVIOUS.
 * The pointer (the headset's laser, the mouse, a tap) points at a row and
 * chooses it, or a tab.
 */
#include <ultra64.h>
#include <stdio.h>
#include <string.h>
#include <joy.h>
#include "front.h"
#include "gevr_online.h"
#include "gevr_look.h"
#include "gevr_photo.h"
#include "gevr_mpmusic.h"
#include "gevr_resume.h"
#include "gevr_settings.h"
#include "net_match.h"
#include "net_game.h"
#include "net_rules.h"

#ifdef GEVR_HEADLESS
/* The dedicated server has no online engine (port/vr is left out; server_host.c's
 * gevrOnlineAvailable is 0): the folder never opens. */
s32 gevrOnlineFolderIsOpen(void) { return 0; }
s32 gevrOnlineFolderPoints(void) { return 0; }
void gevrOnlineFolderOpen(void) { }
/* the Cheat Options page's Multiplayer lists (front.c): none on a server */
s32 gevrOnlineCheatCount(s32 practice) { (void)practice; return 0; }
const char *gevrOnlineCheatLabel(s32 practice, s32 i) { (void)practice; (void)i; return ""; }
s32 gevrOnlineCheatOn(s32 practice, s32 i) { (void)practice; (void)i; return 0; }
void gevrOnlineCheatToggle(s32 practice, s32 i) { (void)practice; (void)i; }
void gevrMpFolderOpen(void) { }
void gevrMpFolderOpenCoop(void) { }
void gevrMpFolderOpenLocal(void) { }
s32 gevrMpFolderFirstPage(void) { return 0; }
s32 gevrMpFolderLevelsUp(void) { return 0; }
void gevrMpFolderOpenHosting(void) { }
s32 gevrMpFolderTakeHosting(void) { return 0; }
void gevrOnlineFolderClose(void) { }
s32 gevrOnlineFolderTick(void) { return GEVR_MPFOLDER_OUT; }
Gfx *gevrOnlineFolderDraw(Gfx *DL) { return DL; }
/* the file select's line under the folders (vr_menus.cpp): no title on a server */
const char *gevrTitleInfoLine(void) { return NULL; }
/* the file select's Options dot (vr_menus.cpp): a server never updates itself */
int gevrUpdateWaiting(void) { return 0; }
/* the solo briefing's unranked question (vr_menus.cpp): a server plays no solo missions */
int gevrUnrankedAsk(void) { return 0; }
int gevrUnrankedGo(void) { return 0; }
#else

extern void mpwatchPlayBeep(void);
extern void vrSettingsSave(void);
extern void vr_log(const char *fmt, ...);
extern void vrSyncGuestSeatConfigs(void);
extern void inputCopyText(const char *text);
extern const char *netGetLobbyCode(void);
extern const char *netGetSlotName(int slot);
extern int netGetLivePlayerCount(void);
extern int netGetHostSlot(void);
extern int netPracticeStep(int field, int dir);   /* net_core.c: the Practice page's choices */
extern int netPracticeValue(int field);
extern int netPracticeCheat(int bit);
extern void netPracticeToggleCheat(int bit);
extern int netPracticeWatching(void);   /* Watch bots / Watch gun game */
extern int netBotFacesSaved(void);      /* net_core.c: Bot Looks, the saved faces on every bot */
extern const char *netBotsFaceName(void);
extern int netBotsFaceStep(int dir);
extern const char *netPracticeScenarioName(void);
extern int gevrHouseLevelAvailable(void);   /* a room scan: Horde's Your House (gevr_house_level.h) */
extern int gevrHouseWarnAsk(void);          /* vr_menus.cpp: the safety notice, the first time; 1 raised */
extern int VrHordeStage, VrHordeStartWave, VrHordeHouse, VrHouseWarned;
extern int VrPracticeMode;   /* Practice's Mode: NET_MODE_DEATHMATCH or NET_MODE_HORDE (solo Horde) */
extern void inputStartTextInput(const char *text);
extern void inputStopTextInput(void);
extern s32 inputTextPadDone(void);
extern s32 inputTextClick(void);
extern s32 inputMenuClickHeld(void);
extern s32 inputTextHandler(char *out, const u32 outSize, s32 *curCol, s32 oskCharsOnly);
extern char VrPlayerName[16];
extern char VrGuestName[3][16];   /* players 2 to 4 on this screen; empty: "<VrPlayerName> (n)" */
extern int VrMpMode, VrMpVisibility, VrMpLobby, VrMpVrOnly, VrMpHandReloadOnly, VrMpAllowSpectators, VrMpServerFilter;
extern int VrMpHideFlat, VrMpHideButton;   /* Open Games' and LAN Games' filters */
extern int VrMpFaces;                      /* the host's Faces rule: players' photo faces in the room (J4) */
extern int VrMpDropWeapon;                 /* the host's Drop Weapon rule: Co-op & Horde (default on, #409) */
extern int netIsActive(void);
extern int netIsHost(void);
extern void gevrNativePauseOpenPanel(void);   /* input.c: the settings panel */
extern int VrCampaign;
extern char VrCampaignMod[];
extern int VrMpOutfit[4], VrMpHead[4];   /* the look over each seat's character (gevr_look.c) */
extern int VrMpHands[4];                 /* ... and its first-person sleeves (#405) */
extern int VrMpChr, VrGuestChr[3];       /* each seat's character: this player's, players 2 to 4's */
extern int VrOthersFaces;                /* other players' photos drawn (step 6c) */
extern unsigned long long VrMpFavStages; /* the favorite maps, a bit per stage (net_match.c's list) */
extern unsigned VrMpFavSets;             /* the favorite weapon sets, a bit each */

/* ONLINE_PICK is Multiplayer's first page (GE32's three: Coop Campaign, Online
 * Multiplayer, Local Multiplayer); ONLINE_COOP the co-op campaign's, on this
 * screen (couch) or online */
enum { ONLINE_MAIN, ONLINE_HOST, ONLINE_LIST, ONLINE_CODE, ONLINE_VOICE, ONLINE_LAN, ONLINE_ADDRESS,
       ONLINE_PICK, ONLINE_COOP, ONLINE_NAMES, ONLINE_HOSTING, ONLINE_PLAYERS, ONLINE_PRACTICE,
       ONLINE_FACE, ONLINE_HEADS, ONLINE_OUTFITS, ONLINE_PHOTO, ONLINE_FAVORITES, ONLINE_FACES, ONLINE_WEAPONS,
       ONLINE_BOTS, ONLINE_EDITBOT, ONLINE_CHOICES, ONLINE_LEVELS, ONLINE_JOINAS, ONLINE_JOINING,
       ONLINE_CHARS, ONLINE_BOTLOOK, ONLINE_STOPASK, ONLINE_KICKASK, ONLINE_SHEETS };
enum { TYPE_NONE, TYPE_CODE, TYPE_NAME, TYPE_ADDRESS, TYPE_GUEST, TYPE_FACE };
#define ONLINE_ROWS 24
#define ONLINE_ADDRESS_MAX 128   /* a server's address, 127 characters (the launcher's Custom server box) */
#define ONLINE_PAGE 16   /* a list's items a page (Open Games, LAN Games, Favorites): the rest behind More */

typedef struct OnlineRow {
    char label[48];
    char value[48];
    u8 dim;
    u8 more;
    s32 id;   /* the row's ROW_*, a game's index, a setting's id */
} OnlineRow;

/* the rows' ids */
enum {
    ROW_QUICKPLAY = 1000, ROW_HOST, ROW_LIST, ROW_CODE, ROW_NAME, ROW_VOICE, ROW_CANCEL,
    ROW_MODE, ROW_WHO, ROW_LOBBY, ROW_VRONLY, ROW_HANDONLY, ROW_SPECTATORS,
    ROW_SERVERS, ROW_REFRESH, ROW_CODEVALUE, ROW_JOIN, ROW_WATCH,
    ROW_LAN, ROW_ADDRESS, ROW_ADDRVALUE, ROW_ADDRJOIN, ROW_ADDRWATCH,
    ROW_PICK_COOP, ROW_PICK_ONLINE, ROW_PICK_LOCAL, ROW_COOP_HERE, ROW_COOP_HOST,
    ROW_PICK_NAMES, ROW_GUEST, ROW_GUEST_LAST = ROW_GUEST + 2,   /* + players 2 to 4's VrGuestName */
    ROW_TYPEHINT,   /* "Type, Enter" under the box typed into (GE32's) */
    ROW_HOST_CODE, ROW_HOST_SETTINGS, ROW_HOST_MISSIONS, ROW_HOST_STOP, ROW_PICK_PRACTICE,
    ROW_PRACTICE_CHEATS, ROW_PICK_FACE, ROW_FACE_SEAT, ROW_FACE_HEAD, ROW_FACE_OUTFIT,
    ROW_FACE_FRONT, ROW_FACE_SIDE, ROW_FACE_REMOVE, ROW_FACE_OTHERS, ROW_PHOTO_KEEP, ROW_PHOTO_CANCEL,
    ROW_PHOTO_MARK, ROW_PHOTO_SIZE, ROW_PHOTO_TURN, ROW_PHOTO_MIRROR, ROW_PHOTO_CHOOSE,
    ROW_HIDEFLAT, ROW_HIDEBUTTON, ROW_FACE_CHR, ROW_MORE, ROW_FAVORITES, ROW_FACES, ROW_DROP_WEAPON,
    ROW_CUSTOM_GUNS, ROW_HOST_CHEATS, ROW_BOT_LOOKS, ROW_HOST_START, ROW_PRACTICE_GUNS,
    ROW_FACE_FACE, ROW_FACES_NEW, ROW_FACES_NAME, ROW_FACES_DELETE, ROW_FACES_NONE,
    ROW_FACES_ITEM, ROW_FACES_ITEM_LAST = ROW_FACES_ITEM + GEVR_FACES - 1,   /* + a saved face's place */
    ROW_BOT_FACE,   /* BOTS' All looks: every bot in a saved face */
    ROW_BOT_ALLPERS, ROW_EDIT_LOOK, ROW_EDIT_PERS,   /* BOTS' All personalities; EDIT BOT's two */
    ROW_PRACTICE_MODE, ROW_HORDE_LEVEL, ROW_HORDE_WAVE, ROW_HORDE_HOUSE,   /* Practice's Mode; solo Horde's rows */
    ROW_JOINAS_PLAY, ROW_JOINAS_WATCH,   /* a listed game chosen: play in it or watch it (ONLINE_JOINAS) */
    ROW_JOINSTATUS,   /* the join page's lines: what, how it goes, how long (they do nothing) */
    ROW_FACE_HANDS,   /* FACE's Hands (#405) */
    ROW_STOPASK_STOP, ROW_STOPASK_KEEP,   /* Stop Hosting? (ONLINE_STOPASK): stop, or keep hosting */
    ROW_KICKASK_KICK, ROW_KICKASK_KEEP,   /* Kick? (ONLINE_KICKASK) */
    ROW_PLAYER,       /* + what a line of a player's page does (front.h GEVR_PLAYER_*) */
    ROW_PLAYER_LAST = ROW_PLAYER + GEVR_PLAYER_KICK,
    ROW_PARTY = 1400,    /* + a player's slot in Hosting's table */
    ROW_PRACTICE = 1500, /* + a CFG_* choice (net_game.h) on the Practice page */
    ROW_HOSTOPT = 1600,  /* + a CFG_* choice on the Host Options page (net_core.c netHostStep) */
    ROW_HOSTOPT_END = 1700,
    ROW_BOT = 1800,      /* + a bot's number - 1 on the BOTS page */
    ROW_SETTING = 2000,  /* + a settings table row (Voice) */
    ROW_LANGAME = 3000,  /* + a LAN game's index */
    ROW_RECENT = 4000,   /* + a recent server's index */
    ROW_FAV = 5000,      /* + a Favorites item: the maps', then the weapon sets' */
    ROW_CHOICE = 6000    /* + a list page's item (onlineListOpen) */
};

static s32 s_open;
static s32 s_sheet;
static s32 s_cursor[ONLINE_SHEETS];
static s32 s_typing;
static s32 s_typingLen;
static char s_code[16];
static s32 s_codeLen;
static char s_name[16];             /* the name typed: Your Name, or a guest's (TYPE_GUEST), or a face's (TYPE_FACE) */
static s32 s_faceTyped = -1;        /* the face being renamed (TYPE_FACE) */
static s32 s_faceDeleteArm;         /* Faces' Delete face chosen once: the next A deletes */
static s32 s_guest;                 /* the guest typed for, VrGuestName's index */
static s32 s_typedHeld;             /* a box just closed: A, START and B wait to be let go (Return is A too) */
static s32 s_hosting;               /* the Hosting page is up: the session keeps the folder open */
static s32 s_hostedCoop;            /* co-op hosted from the folder: the party's first file select goes to Hosting */
static s32 s_copiedFrames;          /* "copied" beside the code, a moment */
static s32 s_partyWho;              /* the player whose page is up (ONLINE_PLAYERS), */
static u32 s_partyOccupant;         /* and that it is them (netSlotOccupant) */
static s32 s_partyRow;              /* what Hosting's cursor is on, its ROW_* (0 the START tab), */
static s32 s_partyCursor = -1;      /* at that row then: players come and go in its table */
static s32 s_readRows;              /* the page's first lines that are only read: the cursor stops below them */
static char s_address[ONLINE_ADDRESS_MAX];
static s32 s_addressLen;
static s32 s_pointerRow = -1;
static s32 s_modeKept = -1;         /* Host a Game's own Mode, while Coop Campaign's Host Online shows the page on Co-op */
static s32 s_back[ONLINE_SHEETS];   /* the sheet PREVIOUS goes back to */
static s32 s_joinFrom = -1;   /* the page a join began on (ONLINE_JOINING goes back to it) */
static s32 s_page[ONLINE_SHEETS];   /* a list's page (More) */
static s32 s_pages[ONLINE_SHEETS];  /* its pages, as onlineRows last made them */
static s32 s_pageTop[ONLINE_SHEETS];/* the row of its page's first item */
static s32 s_handoff;               /* the tick's answer for front.c: GEVR_MPFOLDER_* */
static s32 s_faceSeat;              /* whose look the FACE page shows: 0 this player, 1 to 3 players 2 to 4 */
static s32 s_photoPick;             /* the picker is open for a photo: GEVR_PHOTO_FRONT + 1 or GEVR_PHOTO_SIDE + 1 */
static s32 s_photoPickSeat;         /* whose photo the picker is for: the FACE seat when it opened */
static s32 s_photoHalf;             /* the line-up's photo: GEVR_PHOTO_FRONT or GEVR_PHOTO_SIDE */
static char s_photoNote[64];        /* what came of a pick, on FACE's info line */
static s32 s_markNext = -1;         /* Mark points: the point the next click places, -1 not marking */
static GevrPhotoFit s_markBefore;   /* the fit before it, back if B stops it */
static s32 s_photoStepHeld;         /* the d-pad held left or right on Size or Turn: frames, for its repeat */
static char s_hostNote[64];         /* what came of a Host Options row (Bot Looks), on its info line */
static s32 s_editBot;               /* the bot EDIT BOT is for: its number - 1 */
/* A bot's Look page (owner, 2026-12-10: a bot's Look "a portrait grid like Character",
 * saved faces included), and All looks' (s_lookFor -1). Each portrait's look (a bot's:
 * netBotLook's 0, 100 + a character, 1 + a saved face; All looks': -2 Mixed, -1 their own
 * characters, a saved face), its picture, the one it has */
#define ONLINE_LOOKS_MAX (2 + 64 + GEVR_FACES)
static s32 s_lookFor;
static s32 s_lookCount;
static s32 s_lookVals[ONLINE_LOOKS_MAX];
static s16 s_lookPics[ONLINE_LOOKS_MAX];
static s32 s_lookChosen;
/* The list pages and the level grid (owner 2026-12-06: "see them all at once and choose"):
 * the row that opened one, and the list's values in its order */
#define ONLINE_CHOICES_MAX 64
static s32 s_listRow;
static s32 s_listCount;
static s32 s_listVals[ONLINE_CHOICES_MAX];
/* or any other row of more than two values (owner, 2026-12-10: "any option with more then two
 * options should have a screen to see all the choices"): its values as the row reads them,
 * stepped through once (onlineListStepped), or a settings table row's (s_listSetting) */
static s32 s_listStepped;
static s32 s_listDirect;            /* or its values from their own table (All personalities): s_listVals */
static s32 s_listStartAt;           /* a stepped list: the place of the one it had (its first is the row's first) */
static s32 s_listSetting = -1;
static s32 s_listProbing;           /* a row read off: onlineStep saves nothing meanwhile */
static char s_listNames[ONLINE_CHOICES_MAX][40];
static char s_listLabel[32];
static s32 s_levelRow;              /* the Level row the grid is for */
static s32 s_levelsArmed;           /* the A that opened the grid let go: a press from here chooses */
static s32 s_levelsLeaving;         /* chosen or backed out: back once the button is let go */
#define ONLINE_LEVEL_TILES 66       /* the stages (net_match.c's 64 at most) and Your House */
#define ONLINE_LEVEL_HOUSE -2       /* the Your House tile's level: a name card (frontStageSelectPhoto) */

static const char *const s_modeNames[3] = { "Deathmatch", "Co-op", "Horde" };   /* NET_MODE_* */
static const char *const s_whoNames[3] = { "Public", "Private", "Friends" };   /* VrMpVisibility */
static const char *const s_serverNames[3] = { "All games", "Dedicated", "Player-hosted" };
/* Practice's Cheats, GE32's order */
static const struct { const char *label; s32 bit; } s_cheats[4] = {
    { "DK Mode", NET_FUN_DK }, { "Paintball", NET_FUN_PAINTBALL },
    { "Turbo Mode", NET_PRACTICE_TURBO }, { "No Radar", NET_FUN_NO_RADAR },
};

/* Host Options' Cheats (the match's rules, MpFunFlags): GE32's, then ours */
static const struct { const char *label; s32 bit; } s_hostCheats[5] = {
    { "DK Mode", NET_FUN_DK }, { "Paintball", NET_FUN_PAINTBALL }, { "No Radar", NET_FUN_NO_RADAR },
    { "Line Mode", NET_FUN_LINE }, { "No Teleport", NET_FUN_NO_TELEPORT },
};
extern int VrMpFunFlags;

/* the two lists as rows of GoldenEye's Cheat Options page (front.c gevrCheatRowsBuild),
 * the one cheat page: Practice's, or Host Options' */
s32 gevrOnlineCheatCount(s32 practice) { return practice ? 4 : 5; }
const char *gevrOnlineCheatLabel(s32 practice, s32 i) { return practice ? s_cheats[i].label : s_hostCheats[i].label; }
s32 gevrOnlineCheatOn(s32 practice, s32 i)
{
    return practice ? netPracticeCheat(s_cheats[i].bit) != 0 : (VrMpFunFlags & s_hostCheats[i].bit) != 0;
}
void gevrOnlineCheatToggle(s32 practice, s32 i)
{
    if (practice) netPracticeToggleCheat(s_cheats[i].bit);
    else VrMpFunFlags = (VrMpFunFlags ^ s_hostCheats[i].bit) & NET_FUN_MASK;
    vr_log("%s: %s %s", practice ? "practice" : "host", gevrOnlineCheatLabel(practice, i),
           gevrOnlineCheatOn(practice, i) ? "On" : "Off");
}

static s32 onlineHackCampaign(void) { return VrCampaign != 0 || VrCampaignMod[0]; }   /* a ROM hack's campaign: co-op only */
/* Practice plays solo Horde (owner 2026-12-07: Horde a mode inside Multiplayer, not a
 * separate row): GoldenEye's maps only, as online Horde */
static s32 onlinePracticeHorde(void) { return VrPracticeMode == NET_MODE_HORDE && !onlineHackCampaign(); }

s32 gevrOnlineFolderIsOpen(void) { return s_open; }
/* a page whose crosshair the stick moves (front.c frontFolderTabsEnd): the photo's page moves the picture with it */
s32 gevrOnlineFolderPoints(void) { return s_open && s_sheet != ONLINE_PHOTO; }
static void onlineOpenSheet(s32 sheet);

/* a second join, or a watch, while one is under way: a beep, the first one stands */
static void onlineJoinBusy(const char *what)
{
    mpwatchPlayBeep();
    vr_log("online: %s ignored: a join is under way (B cancels it)", what);
}

static s32 onlineSeatChr(s32 seat);   /* the seat's character, under its look (below) */
static s32 onlineRows(s32 sheet, OnlineRow *rows, const char **start, char *info, s32 infosize);
static s32 onlineStep(const OnlineRow *r, s32 dir);
static void onlineBotLookOpen(s32 bot);

/* this build plays two on one screen (the join page, front.c): a flat game's */
static s32 onlineHasLocal(void)
{
#ifdef GEVR_FLAT
    return 1;
#else
    return 0;
#endif
}

/* devices that could play here now (the keyboard counts); a headset has one */
static s32 onlineLocalDevices(void)
{
#ifdef GEVR_FLAT
    extern s32 inputJoinDeviceCount(void);

    return inputJoinDeviceCount();
#else
    return 1;
#endif
}

extern s32 gevrVrScreenPointer(f32 *u, f32 *v);

static void onlineFolderOpenAt(s32 sheet, const char *why)
{
    s32 i;

    s_open = 1;
    s_sheet = sheet;
    s_typing = TYPE_NONE;
    s_pointerRow = -1;
    s_handoff = GEVR_MPFOLDER_STAY;
    s_hosting = 0;
    for (i = 0; i < ONLINE_SHEETS; i++) s_back[i] = ONLINE_PICK;
    s_back[ONLINE_PICK] = -1;
    s_cursor[sheet] = 0;
    frontPanelPadReset(0);
    frontPointerHold(0);
    if (onlineHackCampaign()) VrMpMode = NET_MODE_COOP;
    vr_log("%s: folder open", why);
}

/* Multiplayer's first page: Coop Campaign, Online Multiplayer, Local Multiplayer */
void gevrMpFolderOpen(void) { onlineFolderOpenAt(ONLINE_PICK, "multiplayer"); }
/* Multiplayer's first page on Local Multiplayer (back from versus's join page) */
void gevrMpFolderOpenLocal(void)
{
    onlineFolderOpenAt(ONLINE_PICK, "multiplayer");
    s_cursor[ONLINE_PICK] = 2;
}
/* the Level grid up (front.c: the folder's paper as GoldenEye's Select Level screen, menu 12) */
s32 gevrMpFolderLevelsUp(void) { return s_open && s_sheet == ONLINE_LEVELS; }
/* Multiplayer's first page up (front.c: Bond's photo on the folder beside it) */
s32 gevrMpFolderFirstPage(void) { return s_open && s_sheet == ONLINE_PICK; }
/* the Coop Campaign page, on the row the co-op left was begun by: On This Screen, or Host Online
 * (a headset's first row: its co-op is online) */
static void onlineCoopOpenAt(s32 hosted, const char *why)
{
    onlineFolderOpenAt(ONLINE_COOP, why);
    s_cursor[ONLINE_COOP] = hosted && onlineHasLocal() ? 1 : 0;
}
/* the Coop Campaign page (back from couch co-op's join page) */
void gevrMpFolderOpenCoop(void) { onlineCoopOpenAt(0, "coop"); }
/* Online Multiplayer (a match left, an invite, a link); Practice for a practice left, Coop
 * Campaign for a co-op party left (it opened on Online Multiplayer: starting couch co-op
 * again was two pages away, and its join page seemed gone, #443) */
void gevrOnlineFolderOpen(void)
{
    static s32 s_resumeTaken;

    if (!s_resumeTaken && gevrResumeIs(GEVR_RESUME_ONLINE) && strcmp(gevrResumeArg(), "practice") == 0)
    {
        s_resumeTaken = 1;
        onlineFolderOpenAt(ONLINE_PRACTICE, "practice");
        s_back[ONLINE_PRACTICE] = ONLINE_MAIN;   /* Practice is Online's row */
        return;
    }
    if (!s_resumeTaken && gevrResumeIs(GEVR_RESUME_ONLINE) && strncmp(gevrResumeArg(), "coop", 4) == 0)
    {
        s_resumeTaken = 1;
        onlineCoopOpenAt(strcmp(gevrResumeArg(), "coop-here") != 0, "coop: left");
        return;
    }
    s_resumeTaken = 1;
    onlineFolderOpenAt(ONLINE_MAIN, "online");
}
/*
 * GE32's BOTS page (and its EDIT BOT): each bot's look and personality, All looks
 * and All personalities. Host Options open it (its Bot Looks row) as Practice
 * does (A on its Bots row); PREVIOUS goes back there. 1: it is open.
 */
s32 gevrOnlineOpenBotEditor(void)
{
    if (!s_open) onlineFolderOpenAt(ONLINE_BOTS, "bots");
    else onlineOpenSheet(ONLINE_BOTS);
    vr_log("bots: editor open, %d bots", (int)netBotEditorCount(s_back[ONLINE_BOTS] == ONLINE_PRACTICE));
    return s_open && s_sheet == ONLINE_BOTS;
}

/* hosting online co-op (front.c: after the host's folder, back from its mission select) */
void gevrMpFolderOpenHosting(void)
{
    onlineFolderOpenAt(ONLINE_HOSTING, "coop: hosting");
    s_hosting = 1;
    s_back[ONLINE_HOSTING] = -1;   /* PREVIOUS: the folders (onlineBack) */
}

s32 gevrMpFolderTakeHosting(void)
{
    const s32 was = s_hostedCoop;

    s_hostedCoop = 0;
    return was;
}

/* the players in the hosted game from other machines (this screen's own guests are not) */
static s32 onlineOthersJoined(void)
{
    extern int gevrNetSlotIsLocalHuman(int slot);
    s32 n = 0;
    s32 i;

    for (i = 0; i < 8; i++)
    {
        if (netGetSlotName(i) != NULL && !gevrNetSlotIsLocalHuman(i)) n++;
    }
    return n;
}

/*
 * Hosting's Back, and its Stop Hosting (owner 2026-12-20): the hosting stops and the Coop
 * Campaign page it was hosted from is up again, hosting again from there as before. With
 * anyone joined it asks first (ONLINE_STOPASK: Stop Hosting or Keep Hosting, B keeps).
 * The party ends from the menus (front.c gevrCoopPartyEnd): the others' goodbye, no restart
 * (Stop Hosting was Leave match's restart to the folder, v0.6.4), and Back went to the
 * folders still hosting, where a folder chosen was this page again.
 */
static void onlineStopHosting(s32 ask)
{
    const s32 others = onlineOthersJoined();

    if (ask && others > 0)
    {
        onlineOpenSheet(ONLINE_STOPASK);
        s_cursor[ONLINE_STOPASK] = 1;   /* on Keep Hosting: a second B or A by chance stops nothing */
        vr_log("coop: stop hosting? %d joined", (int)others);
        return;
    }
    vr_log("coop: stop hosting (%d joined)", (int)others);
    gevrCoopPartyEnd();
    gamemode = GAMEMODE_MULTI;   /* the Multiplayer folder's, as the mode select opened it */
    onlineCoopOpenAt(1, "coop");
}

/* the box typed into */
static char *onlineTypingBuf(void)
{
    return s_typing == TYPE_CODE ? s_code : s_typing == TYPE_ADDRESS ? s_address : s_name;
}

/* the name typed, without spaces at its ends */
static const char *onlineTrimName(void)
{
    s32 n = (s32)strlen(s_name);

    while (n > 0 && s_name[n - 1] == ' ') s_name[--n] = '\0';
    return s_name + strspn(s_name, " ");
}

static void onlineStopTyping(void)
{
    if (s_typing == TYPE_NONE) return;
    inputStopTextInput();
    if (s_typing == TYPE_NAME)
    {
        const char *name = onlineTrimName();

        if (name[0] != '\0')
        {
            snprintf(VrPlayerName, sizeof(VrPlayerName), "%s", name);
            vrSettingsSave();
            vrSyncGuestSeatConfigs();   /* a guest without a name follows it: "<name> (2)" */
            vr_log("names: you are \"%s\"", VrPlayerName);
        }
    }
    if (s_typing == TYPE_FACE)
    {
        /* empty changes nothing: a face always has a name (an empty one is a free place) */
        gevrFaceRename(s_faceTyped, onlineTrimName());
        vr_log("face: face %d is \"%s\"", s_faceTyped, gevrFaceName(s_faceTyped));
    }
    if (s_typing == TYPE_GUEST)
    {
        /* empty is allowed: the guest is "<Your Name> (n)" again */
        snprintf(VrGuestName[s_guest], sizeof(VrGuestName[s_guest]), "%s", onlineTrimName());
        vrSettingsSave();
        vrSyncGuestSeatConfigs();
        vr_log("names: player %d is \"%s\"", s_guest + 2, VrGuestName[s_guest]);
    }
    s_typing = TYPE_NONE;
    s_typedHeld = 1;   /* the Return (the keyboard's A) or B that ended it chooses nothing more */
}

/* Host Online left without hosting (B, an invite taken): Host a Game's own mode, as it was */
static void onlineModeBack(void)
{
    if (s_modeKept >= 0 && VrMpMode == NET_MODE_COOP && VrMpMode != s_modeKept)
    {
        VrMpMode = s_modeKept;
        vrSettingsSave();
    }
    s_modeKept = -1;
}

void gevrOnlineFolderClose(void)
{
    if (!s_open) return;
    onlineModeBack();
    onlineStopTyping();
    s_open = 0;
    s_hosting = 0;
    s_photoPickSeat = -1;   /* FACE left: a picker's late answer is no one's */
    if (s_sheet == ONLINE_PHOTO)
    {
        /* a line-up left as it was */
        gevrPhotoLineupClose();
        s_markNext = -1;
        s_sheet = ONLINE_FACE;
    }
    vr_log("online: folder closed");
}

static void add(OnlineRow *rows, s32 *n, s32 id, const char *label, const char *value, s32 dim, s32 more)
{
    OnlineRow *r;

    if (*n >= ONLINE_ROWS) return;
    r = &rows[(*n)++];
    r->id = id;
    snprintf(r->label, sizeof(r->label), "%s", label);
    snprintf(r->value, sizeof(r->value), "%s", value != NULL ? value : "");
    r->dim = (u8)(dim != 0);
    r->more = (u8)(more != 0);
}

/* a list of total items on the sheet: the page shown, its items first to *end (the page
 * kept in range as the list changes); its first item's row is *n's */
static s32 onlinePage(s32 sheet, s32 total, s32 n, s32 *end)
{
    const s32 pages = total > ONLINE_PAGE ? (total + ONLINE_PAGE - 1) / ONLINE_PAGE : 1;
    s32 page = s_page[sheet];

    if (page >= pages) page = pages - 1;
    if (page < 0) page = 0;
    s_page[sheet] = page;
    s_pages[sheet] = pages;
    s_pageTop[sheet] = n;
    *end = (page + 1) * ONLINE_PAGE < total ? (page + 1) * ONLINE_PAGE : total;
    return page * ONLINE_PAGE;
}

/* why a listed game is to watch only (GevrOnlineGame.watchOnly) */
static const char *onlineWatchOnlyWhy(s32 why)
{
    return why == GEVR_WATCH_ONLY_HAND_RELOAD ? "Hand reload only" : "VR players only";
}

/* "More" after a list's page when there are more (the HEAD and OUTFIT pages' More): the next page */
static void onlineMoreRow(OnlineRow *rows, s32 *n, s32 sheet)
{
    char text[16];

    if (s_pages[sheet] < 2) return;
    snprintf(text, sizeof(text), "%d/%d", (int)s_page[sheet] + 1, (int)s_pages[sheet]);
    add(rows, n, ROW_MORE, "More", text, 0, 0);
}

/*
 * The list pages (owner 2026-12-06: "a list to choose from instead of having to cycle
 * through each one"): A on Mode, Scenario, Weapons or Music opens its every choice, the
 * current one marked; A sets it (net_core.c netPracticeSet / netHostSet, the steps' rules)
 * and goes back. Left and right still step the row.
 */
static s32 onlineListField(s32 row)
{
    if (row >= ROW_PRACTICE && row < ROW_HOSTOPT) return row - ROW_PRACTICE;
    if (row >= ROW_HOSTOPT && row < ROW_HOSTOPT_END) return row - ROW_HOSTOPT;
    return -1;
}

/* whether A on the row opens a list page */
static s32 onlineListHas(s32 row)
{
    const s32 field = onlineListField(row);

    return row == ROW_MODE || row == ROW_PRACTICE_MODE || field == CFG_SCENARIO || field == CFG_MUSIC || field == CFG_WEAPON_SET;
}

static const char *onlineListTitle(void)
{
    const s32 field = onlineListField(s_listRow);

    if (s_listStepped || s_listDirect || s_listSetting >= 0) return s_listLabel;
    return s_listRow == ROW_MODE || s_listRow == ROW_PRACTICE_MODE ? "Mode" : field == CFG_SCENARIO ? "Scenario" : field == CFG_MUSIC ? "Music" : "Weapons";
}

static const char *onlineListName(s32 v)
{
    const s32 field = onlineListField(s_listRow);

    if (s_listStepped || s_listDirect || s_listSetting >= 0) return v >= 0 && v < s_listCount ? s_listNames[v] : "";
    if (s_listRow == ROW_MODE || s_listRow == ROW_PRACTICE_MODE) return s_modeNames[v >= 0 && v < 3 ? v : 0];
    if (s_listRow == ROW_PRACTICE + CFG_SCENARIO) return netPracticeScenarioPosName(v);
    if (field == CFG_SCENARIO) return netScenarioName(v);
    if (field == CFG_MUSIC) return gevrMpMusicName(v);
    return netWeaponSetName(v);
}

static s32 onlineListCurrent(void)
{
    const s32 field = onlineListField(s_listRow);

    if (s_listStepped || s_listDirect) return s_listStartAt;   /* read off from the one it had; the one it is on */
    if (s_listSetting >= 0) return gevrSettingIndex(s_listSetting);
    if (s_listRow == ROW_MODE) return VrMpMode;
    if (s_listRow == ROW_PRACTICE_MODE) return onlinePracticeHorde() ? NET_MODE_HORDE : NET_MODE_DEATHMATCH;
    if (s_listRow == ROW_PRACTICE + CFG_SCENARIO) return netPracticeScenarioPos();
    if (s_listRow >= ROW_PRACTICE && s_listRow < ROW_HOSTOPT) return netPracticeValue(field);
    return netHostValue(field);
}

/* the list's first page as its rows read (test_folder_choices: what a player sees) */
static void onlineListLogRows(void)
{
    OnlineRow rows[ONLINE_ROWS];
    const char *start = NULL;
    char info[96];
    char line[512];
    const s32 n = onlineRows(ONLINE_CHOICES, rows, &start, info, sizeof(info));
    s32 len = 0;
    s32 i;

    line[0] = '\0';
    for (i = 0; i < n && len < (s32)sizeof(line) - 1; i++)
    {
        if (rows[i].id < ROW_CHOICE) continue;
        len += snprintf(line + len, sizeof(line) - len, "%s%s%s", len > 0 ? ", " : "", rows[i].label,
                        rows[i].value[0] ? " (current)" : "");
    }
    vr_log("folder: list shows %s", line);
}

static void onlineListOpen(s32 row)
{
    const s32 field = onlineListField(row);
    const s32 count = row == ROW_MODE ? 3 : field == CFG_SCENARIO ? netScenarioCount()
                    : field == CFG_MUSIC ? NET_MUSIC_CHOICES : netWeaponSetCount();
    s32 now;
    s32 i;

    s_listRow = row;
    s_listStepped = 0;
    s_listDirect = 0;
    s_listSetting = -1;
    if (row == ROW_PRACTICE + CFG_SCENARIO) s_listCount = netPracticeScenarioChoices(s_listVals, ONLINE_CHOICES_MAX);
    else if (row == ROW_PRACTICE_MODE)
    {
        /* Practice: against bots, or Horde's waves alone (no Co-op: that is Coop Campaign's) */
        s_listVals[0] = NET_MODE_DEATHMATCH;
        s_listVals[1] = NET_MODE_HORDE;
        s_listCount = 2;
    }
    else
    {
        s_listCount = count < ONLINE_CHOICES_MAX ? count : ONLINE_CHOICES_MAX;
        for (i = 0; i < s_listCount; i++) s_listVals[i] = i;
    }
    onlineOpenSheet(ONLINE_CHOICES);
    /* on the current one, its page shown */
    now = onlineListCurrent();
    for (i = 0; i < s_listCount; i++)
    {
        if (s_listVals[i] != now) continue;
        s_page[ONLINE_CHOICES] = i / ONLINE_PAGE;
        s_cursor[ONLINE_CHOICES] = i % ONLINE_PAGE;
        break;
    }
    vr_log("folder: %s list, %d choices", onlineListTitle(), (int)s_listCount);
    onlineListLogRows();
}

/* the value the row reads on sheet now (its value, else its label: Player 1's seat), stepped
 * by dir first when dir is not 0; whether the row is there and took the step */
static s32 onlineListStepRow(s32 sheet, s32 id, s32 dir, char *value, s32 size)
{
    OnlineRow rows[ONLINE_ROWS];
    const char *start = NULL;
    char info[96];
    const s32 n = onlineRows(sheet, rows, &start, info, sizeof(info));
    s32 i;

    for (i = 0; i < n && rows[i].id != id; i++)
        ;
    if (i == n || rows[i].dim) return 0;
    if (dir != 0 && !onlineStep(&rows[i], dir)) return 0;
    if (value != NULL)
    {
        if (dir != 0) return onlineListStepRow(sheet, id, 0, value, size);
        snprintf(value, size, "%s", rows[i].value[0] ? rows[i].value : rows[i].label);
    }
    return 1;
}

/* a stepped row's place in its own order now (the value its step cycles; Who Can Join's in
 * its cycle's order), so the list reads from the row's first; -1 when the row has none */
static s32 onlineListKey(s32 id)
{
    extern int VrMpBotPers[7];

    if (id >= ROW_PRACTICE && id < ROW_HOSTOPT) return netPracticeValue(id - ROW_PRACTICE);
    if (id >= ROW_HOSTOPT && id < ROW_HOSTOPT_END) return netHostValue(id - ROW_HOSTOPT);
    switch (id)
    {
        case ROW_WHO: return VrMpVisibility == 0 ? 0 : VrMpVisibility == 2 ? 1 : 2;   /* Public, Friends, Private */
        case ROW_SERVERS: return VrMpServerFilter;
        case ROW_FACE_SEAT: return s_faceSeat;
        case ROW_FACE_HANDS: return VrMpHands[onlineHasLocal() ? s_faceSeat : 0];
        case ROW_HORDE_WAVE: return VrHordeStartWave;
        case ROW_EDIT_PERS: return s_editBot >= 0 && s_editBot < 7 ? VrMpBotPers[s_editBot] : -1;   /* 0: as All */
    }
    return -1;
}

/*
 * The rows whose A stepped through more than two values, which open the list instead (the
 * owner's class rule, 2026-12-10): those that only step one setting through its values.
 * Each other kind keeps its A: a toggle steps (two values), a row with its own page opens
 * it (Mode, Scenario, Weapons and Music's lists, the Level grid, the portrait pages, Bots,
 * a bot's Look's and All looks' portraits; All personalities' list, from its own table: a
 * step sets every bot, so reading the values off would lose each bot's own), and these step
 * on: the line-up's Size and Turn (amounts).
 */
static s32 onlineListSteps(s32 id)
{
    if (id >= ROW_SETTING && id < ROW_LANGAME) return 0;   /* the settings table's: by its positions (below) */
    if (id >= ROW_HOSTOPT && id < ROW_HOSTOPT_END) return 1;      /* Host Options' fields (netHostStep) */
    if (id >= ROW_PRACTICE && id < ROW_HOSTOPT) return 1;   /* Practice's (netPracticeStep) */
    return id == ROW_WHO || id == ROW_SERVERS || id == ROW_FACE_SEAT || id == ROW_HORDE_WAVE || id == ROW_EDIT_PERS
           || id == ROW_FACE_HANDS;
}

/* A on a row: its every value on a list page when it has more than two; whether it opened */
static s32 onlineListOpenRow(const OnlineRow *r)
{
    const s32 setting = r->id >= ROW_SETTING && r->id < ROW_LANGAME ? r->id - ROW_SETTING : -1;
    s32 keys[ONLINE_CHOICES_MAX];
    s32 count = 0, first = 0, direct = 0, current = 0;
    s32 i;

    if (r->dim) return 0;
    if (setting >= 0)
    {
        GevrSettingInfo si;

        if (!gevrSettingInfo(setting, &si) || si.kind != GEVR_SET_CHOICE) return 0;   /* a toggle, a slider */
        count = gevrSettingPositions(setting);
        if (count <= 2) return 0;
        if (count > ONLINE_CHOICES_MAX) count = ONLINE_CHOICES_MAX;
        for (i = 0; i < count; i++) gevrSettingText(setting, i, s_listNames[i], sizeof(s_listNames[i]));
    }
    else if (r->id == ROW_BOT_ALLPERS)
    {
        /* All personalities (owner, 2026-12-10: "cycling through them without knowing what the
         * choices are sucks"): the personalities' own table, never stepped through (a step sets
         * every bot, each one's own lost). Mixed first, and on it, while bots have their own:
         * picked, or backed out of, nothing changes. A personality picked: every bot's */
        extern int VrMpBotPersonality;

        direct = 1;
        if (netBotsPersonalityMixed(netBotEditorCount(s_back[ONLINE_BOTS] == ONLINE_PRACTICE)))
        {
            snprintf(s_listNames[count], sizeof(s_listNames[count]), "%s", "Mixed");
            keys[count++] = -2;
        }
        else current = VrMpBotPersonality >= 0 && VrMpBotPersonality < NET_PERS_COUNT ? VrMpBotPersonality : 0;
        for (i = 0; i < NET_PERS_COUNT; i++)
        {
            snprintf(s_listNames[count], sizeof(s_listNames[count]), "%s", netBotPersonalityName(i));
            keys[count++] = i;
        }
    }
    else
    {
        /* read off the row: stepped on until it reads as it began, its value too where the row has
         * one (a bot's As all reads as the personality all have) (each step by its own rules,
         * nothing saved meanwhile), so the list is the row's own values in its own order */
        s32 steps = 0, back = 0;

        if (!onlineListSteps(r->id) || !onlineListStepRow(s_sheet, r->id, 0, s_listNames[0], sizeof(s_listNames[0])))
            return 0;
        keys[0] = onlineListKey(r->id);
        s_listProbing = 1;
        for (count = 1; count < ONLINE_CHOICES_MAX; count++)
        {
            if (!onlineListStepRow(s_sheet, r->id, 1, s_listNames[count], sizeof(s_listNames[count]))) break;
            keys[count] = onlineListKey(r->id);
            steps++;
            if (strcmp(s_listNames[count], s_listNames[0]) == 0 && keys[count] == keys[0])
            {
                back = 1;
                break;
            }
        }
        if (!back)
        {
            /* a step refused on the way (the rules), or more values than a list holds: back to
             * the one it had, as many steps as it went */
            for (i = 0; i < steps; i++) onlineListStepRow(s_sheet, r->id, -1, NULL, 0);
        }
        s_listProbing = 0;
        if (count <= 2 || count >= ONLINE_CHOICES_MAX) return 0;
        /* read from the row's first (its least value), as the other lists are, not from the one it had */
        for (i = 1; i < count; i++)
        {
            if (keys[i] >= 0 && keys[i] < keys[first]) first = i;
        }
        if (keys[first] < 0) first = 0;
        if (r->id == ROW_EDIT_PERS)
        {
            /* the bot's As all reads as the personality all have (its row's text): so named here */
            for (i = 0; i < count; i++)
            {
                if (keys[i] == 0)
                {
                    char all[40];

                    snprintf(all, sizeof(all), "As all (%s)", s_listNames[i]);
                    memcpy(s_listNames[i], all, sizeof(all));
                }
            }
        }
        if (first > 0)
        {
            char names[ONLINE_CHOICES_MAX][40];

            memcpy(names, s_listNames, sizeof(names));
            for (i = 0; i < count; i++) memcpy(s_listNames[i], names[(first + i) % count], sizeof(s_listNames[i]));
        }
    }
    s_listRow = r->id;
    s_listStepped = setting < 0 && !direct;
    s_listDirect = direct;
    s_listSetting = setting;
    s_listCount = count;
    s_listStartAt = direct ? current : setting < 0 ? (count - first) % count : 0;
    for (i = 0; i < count; i++)
        s_listVals[i] = direct ? keys[i] : setting < 0 ? (first + i) % count : i;   /* a stepped one's: steps on */
    snprintf(s_listLabel, sizeof(s_listLabel), "%s", r->label);
    i = (s32)strlen(s_listLabel);
    if (i > 0 && s_listLabel[i - 1] == ':') s_listLabel[i - 1] = '\0';   /* the row's label, its colon off */
    onlineOpenSheet(ONLINE_CHOICES);
    i = onlineListCurrent();
    if (i < 0 || i >= count) i = 0;
    s_page[ONLINE_CHOICES] = i / ONLINE_PAGE;
    s_cursor[ONLINE_CHOICES] = i % ONLINE_PAGE;
    vr_log("folder: %s list, %d choices from %s, on %s", s_listLabel, (int)count, s_listNames[0], s_listNames[i]);
    onlineListLogRows();
    return 1;
}

static void onlineListPick(s32 i)
{
    const s32 field = onlineListField(s_listRow);
    const s32 v = i >= 0 && i < s_listCount ? s_listVals[i] : -1;
    const char *name = onlineListName(s_listStepped || s_listDirect ? i : v);   /* a stepped list's v: steps on */
    s32 took;

    if (i < 0 || i >= s_listCount || (v < 0 && !s_listDirect)) return;
    if (s_listSetting >= 0)
    {
        gevrSettingSet(s_listSetting, v);   /* applied and saved by the table's rules */
        took = 1;
    }
    else if (s_listDirect)
    {
        took = v < 0 || netBotsPersonalitySet(v);   /* Mixed: as they are */
        if (v >= 0 && took) vr_log("bots: all personalities %s", netBotsPersonalityName());
    }
    else if (s_listStepped)
    {
        /* as many steps on from the one it had: the row's own rules on the way */
        s32 k;

        for (k = 0, took = 1; k < v && took; k++) took = onlineListStepRow(s_back[ONLINE_CHOICES], s_listRow, 1, NULL, 0);
    }
    else if (s_listRow == ROW_MODE)
    {
        took = !onlineHackCampaign();
        if (took) VrMpMode = v;
    }
    else if (s_listRow == ROW_PRACTICE_MODE)
    {
        took = v == NET_MODE_DEATHMATCH || !onlineHackCampaign();
        if (took) VrPracticeMode = v;
    }
    else if (s_listRow >= ROW_PRACTICE && s_listRow < ROW_HOSTOPT) took = netPracticeSet(field, v);
    else took = netHostSet(field, v);
    if (!took)
    {
        mpwatchPlayBeep();   /* the rules refuse it (a team scenario's size): the list stays */
        vr_log("folder: %s %s refused", onlineListTitle(), name);
        return;
    }
    vrSettingsSave();
    vr_log("folder: %s is %s", onlineListTitle(), name);
    s_sheet = s_back[ONLINE_CHOICES];
    s_pointerRow = -1;
}

/*
 * The Level grid (owner 2026-12-06: "the grid of all the screenshots of the levels"):
 * A on a Level row opens the in-match MAP picker's photo grid (front.c frontStageSelect*)
 * over the screen. Horde's Level has its maps and, with a room scan, Your House: its
 * safety notice the first time (vr_menus.cpp gevrHouseWarnAsk), a map turns it off. The
 * house's Theme row picks the map its guards and doors come from, the house kept.
 */
static s32 onlineLevelHorde(void) { return s_levelRow == ROW_HORDE_LEVEL || s_levelRow == ROW_HOSTOPT + CFG_HORDE_STAGE; }
static s32 onlineHordeHouseOn(void) { return VrHordeHouse && VrHouseWarned && gevrHouseLevelAvailable(); }

static s32 onlineLevelTiles(FrontStageTile *tiles)
{
    const s32 horde = onlineLevelHorde();
    const s32 house = s_levelRow == ROW_HORDE_LEVEL && gevrHouseLevelAvailable();
    const s32 count = horde ? netHordeStageCount() : netStageCount();
    const s32 mine = s_levelRow == ROW_PRACTICE + CFG_STAGE ? netPracticeValue(CFG_STAGE)
                   : horde ? netHostValue(CFG_HORDE_STAGE) : netHostValue(CFG_STAGE);
    const s32 inHouse = house && onlineHordeHouseOn();
    s32 n = 0;
    s32 i;

    if (house)
    {
        /* first: the reason to come here */
        tiles[n].level = ONLINE_LEVEL_HOUSE;
        tiles[n].name = "Your House";
        tiles[n].eligible = 1;
        tiles[n].full = 0;
        tiles[n].mine = inHouse;
        tiles[n].votes = 0;
        tiles[n].index = -1;
        n++;
    }
    for (i = 0; i < count && n < ONLINE_LEVEL_TILES; i++)
    {
        const NetMatchStage *stage = netStage(i);

        /* only the maps the campaign's cartridge has the setup for (net_match.c netStagePlayable) */
        if (!(horde ? netHordeStageEligible(i) : netStageEligible(i))) continue;
        tiles[n].level = (s32)netStageLevelId(stage->level_id);
        tiles[n].name = stage->name;
        tiles[n].eligible = 1;
        tiles[n].full = netStageIsFull(stage->level_id) != 0;
        tiles[n].mine = !inHouse && i == mine;
        tiles[n].votes = 0;
        tiles[n].index = (s16)i;
        n++;
    }
    return n;
}

static void onlineLevelsOpen(s32 row)
{
    FrontStageTile tiles[ONLINE_LEVEL_TILES];
    s32 n;
    s32 cursor = 0;
    s32 i;

    s_levelRow = row;
    n = onlineLevelTiles(tiles);
    for (i = 0; i < n; i++)
    {
        if (tiles[i].mine) cursor = i;
    }
    onlineOpenSheet(ONLINE_LEVELS);
    frontStageSelectBegin(0, tiles, n, cursor);
    s_levelsArmed = 0;
    s_levelsLeaving = 0;
    vr_log("folder: level grid, %d tiles%s", (int)n, n > 0 && tiles[0].level == ONLINE_LEVEL_HOUSE ? ", Your House" : "");
}

static void onlineLevelPick(s32 tile)
{
    FrontStageTile tiles[ONLINE_LEVEL_TILES];
    const s32 n = onlineLevelTiles(tiles);
    const s32 house = n > 0 && tiles[0].level == ONLINE_LEVEL_HOUSE;
    const s32 idx = tile >= 0 && tile < n ? tiles[tile].index : -1;
    s32 took;

    if (tile < 0 || tile >= n) return;
    if (house && tile == 0)
    {
        /* the safety notice first, the first time: its I understand turns the house on */
        if (!VrHouseWarned && gevrHouseWarnAsk())
        {
            vr_log("folder: level Your House, the safety notice asked");
            return;
        }
        VrHordeHouse = 1;
        vrSettingsSave();
        vr_log("folder: level Your House");
        return;
    }
    if (s_levelRow == ROW_PRACTICE + CFG_STAGE) took = netPracticeSet(CFG_STAGE, idx);
    else took = netHostSet(onlineLevelHorde() ? CFG_HORDE_STAGE : CFG_STAGE, idx);
    if (!took)
    {
        mpwatchPlayBeep();
        return;
    }
    if (s_levelRow == ROW_HORDE_LEVEL) VrHordeHouse = 0;   /* a map: the house off (the Theme row keeps it) */
    vrSettingsSave();
    vr_log("folder: level %s", netStageName(idx));
}

static s32 onlineLevelsTick(void)
{
    const u16 opener = A_BUTTON | B_BUTTON | Z_TRIG | START_BUTTON;
    FrontStageTile tiles[ONLINE_LEVEL_TILES];
    s32 n;
    s32 r;

    /* the A that opened it is no choice; a choice or B shows until the button is let go
     * (mpmenu.c gevrStageSelTick's reasons) */
    if (!s_levelsArmed)
    {
        if (joyGetButtons(PLAYER_1, opener)) return 0;
        s_levelsArmed = 1;
    }
    if (s_levelsLeaving)
    {
        if (joyGetButtons(PLAYER_1, opener)) return 0;
        s_levelsLeaving = 0;
        s_sheet = s_back[ONLINE_LEVELS];
        s_pointerRow = -1;
        return 0;
    }
    n = onlineLevelTiles(tiles);
    r = frontStageSelectTick(0, tiles, n);
    if (r > 0)
    {
        onlineLevelPick(frontStageSelectShown(0));
        s_levelsLeaving = 1;
    }
    else if (r < 0)
    {
        mpwatchPlayBeep();
        s_levelsLeaving = 1;
    }
    return 0;
}

static Gfx *onlineLevelsDraw(Gfx *DL)
{
    extern s16 viGetX(void);
    extern s16 viGetY(void);
    FrontStageTile tiles[ONLINE_LEVEL_TILES];
    const s32 n = onlineLevelTiles(tiles);

    frontStageSelectOnFolder();   /* GoldenEye's Select Level screen on the folder's paper, as menu 12 */
    return frontStageSelectDraw(DL, 0, tiles, n, onlineLevelHorde() ? "Horde Level" : "Select Level", "PICK",
                                0, 0, viGetX(), viGetY());
}

/* whether A on the row opens the Level grid */
static s32 onlineLevelHas(s32 row)
{
    return row == ROW_PRACTICE + CFG_STAGE || row == ROW_HOSTOPT + CFG_STAGE || row == ROW_HOSTOPT + CFG_HORDE_STAGE
        || row == ROW_HORDE_LEVEL;
}

/* the Favorites page's items: the maps (the bits MpFavStages has), then the weapon sets */
static s32 onlineFavStages(void) { return netStageCount() < 64 ? netStageCount() : 64; }
static s32 onlineFavCount(void) { return onlineFavStages() + (netWeaponSetCount() < 32 ? netWeaponSetCount() : 32); }
static s32 onlineFavIsOn(s32 i)
{
    const s32 stages = onlineFavStages();

    return i < stages ? (s32)((VrMpFavStages >> i) & 1ull) : (s32)((VrMpFavSets >> (i - stages)) & 1u);
}
static const char *onlineFavName(s32 i)
{
    const s32 stages = onlineFavStages();

    return i < stages ? netStageName(i) : netWeaponSetName(i - stages);
}

/* Open Games' and LAN Games' filters, the launcher's two boxes: games with flat players
 * left out (a VR player's choice), games where someone reloads with the button left out */
static void onlineFilterRows(OnlineRow *rows, s32 *n)
{
    if (gevrOnlineLocalPlaysVr()) add(rows, n, ROW_HIDEFLAT, "Hide Flat Players:", VrMpHideFlat ? "On" : "Off", 0, 0);
    add(rows, n, ROW_HIDEBUTTON, "Hide Button Reload:", VrMpHideButton ? "On" : "Off", 0, 0);
}

/* the sheet's rows now; the START tab's word in *start (NULL: none), the info line in info */
/* the first page's Face value: what the seat's look changes ("Custom": nothing yet) */
static const char *onlineFaceSummary(s32 seat, char *out, s32 size)
{
    const s32 outfit = VrMpOutfit[seat];
    const s32 head = gevrLookBodyTakesHead(onlineSeatChr(seat), outfit) ? VrMpHead[seat] : 0;

    if (outfit > 0 && head > 0) snprintf(out, size, "%s, %s", gevrLookHeadName(head), gevrLookOutfitName(outfit));
    else if (outfit > 0) snprintf(out, size, "%s", gevrLookOutfitName(outfit));
    else snprintf(out, size, "%s", gevrLookHeadName(head));
    return out;
}

/* a look's choice stepped: the seat's head or outfit, saved (an online session sends it: net_core.c netSyncLocalLooks) */
static void onlineFaceSet(s32 sheet, s32 value)
{
    const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

    if (sheet == ONLINE_HEADS) VrMpHead[seat] = value;
    else VrMpOutfit[seat] = value;
    gevrFaceLookChanged(seat);   /* the face worn keeps it */
    vr_log("face: player %d's %s is %s", seat + 1, sheet == ONLINE_HEADS ? "head" : "outfit",
           sheet == ONLINE_HEADS ? gevrLookHeadName(value) : gevrLookOutfitName(value));
    vrSettingsSave();
}

/* the seat's character chosen (FACE's Character row stepped, or its page of portraits):
 * saved, the look's face told, a guest's seat config handed on for their join */
static void onlineFaceChr(s32 chr)
{
    const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

    if (seat == 0) VrMpChr = chr;
    else VrGuestChr[seat - 1] = chr;
    gevrFaceLookChanged(seat);
    vrSettingsSave();
    vrSyncGuestSeatConfigs();   /* a guest's seat takes it when they join */
    vr_log("face: player %d's character is %s", seat + 1, netCharacterName(chr));
}

/* FACE's and the line-up's hint lines: every word they say is here, one function a sheet, so
 * the hint for the input in use (keys, pad, touch, VR) can switch them over in one place.
 * What happened (the picker open, a note) comes first, then the row's own, then the controls.
 * GE32's pages have no hint; ours keep it, beside the figure (owner, 2026-12-04) */
static const char *onlineFaceHint(s32 row)
{
    const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

    if (s_photoPick) return "Choose a picture in the window that opened.";
    if (s_photoNote[0]) return s_photoNote;
    if (row == ROW_FACE_CHR) return "The character the head and outfit go over.";
    if (row == ROW_FACE_HANDS) return "Your sleeves. Auto: your outfit's, else the mission's.";
    /* the body the look resolves to (Custom: the character's own) has its head built in */
    if (!gevrLookBodyTakesHead(onlineSeatChr(seat), VrMpOutfit[seat]))
        return VrMpOutfit[seat] ? "This outfit has its own head." : "This character has its own head.";
    return "A: choose.  L, R or drag: turn.";
}

/* the saved faces' page */
static const char *onlineFacesHint(s32 row)
{
    if (s_typing == TYPE_FACE) return "The face's name.";
    if (s_faceDeleteArm) return "A again deletes it and its photos.  B: keep it.";
    if (row == ROW_FACES_NEW)
        return gevrFaceCount() >= GEVR_FACES ? "All 10 are used: delete a face first." : "A new face from your look, worn now.";
    if (row == ROW_FACES_NONE) return "The character's own face, no photos.";
    if (row >= ROW_FACES_ITEM && row <= ROW_FACES_ITEM_LAST) return "A: wear it (its look too).";
    return "A: choose.";
}

static const char *onlinePhotoHint(void)
{
    if (s_photoPick) return "Choose a picture in the window that opened.";
    if (s_photoNote[0]) return s_photoNote;
    if (s_markNext >= 0) return "Click it, or stick and A.  B: stop.";
    return "Stick or drag: move.  L, R: size.";
}

/* A listed game's row value, GE32's "Ops CTF Streets 0/16" past the name: the mode in a few
 * letters, the map, the count (an older host's row: the map and the set, as before) */
static void onlineGameValue(char *out, s32 size, const GevrOnlineGame *g)
{
    const char *watch = g->watchOnly ? "Watch, " : "";

    if (g->map[0])
        snprintf(out, size, "%s%s%s%s %d/%d", watch, g->mode, g->mode[0] ? " " : "", g->map, g->players, g->maxPlayers);
    else
        snprintf(out, size, "%s%d/%d %s", watch, g->players, g->maxPlayers, g->where);
}

/* a listed game in a line: "CTF, Streets, Custom. 3 of 8 players" */
static void onlineGameWhat(char *out, s32 size, const GevrOnlineGame *g)
{
    if (g->map[0])
        snprintf(out, size, "%s%s%s%s%s. %d of %d players%s%s", g->mode, g->mode[0] ? ", " : "", g->map, g->weapons[0] ? ", " : "",
                 g->weapons, g->players, g->maxPlayers, g->dedicated ? ", a server" : "", g->otherCampaign >= 0 ? ", another campaign" : "");
    else snprintf(out, size, "%s. %d of %d players", g->where, g->players, g->maxPlayers);
}

/* the listed game row id is for (Open Games', LAN Games'), whether there is one */
static s32 onlineRowGame(s32 id, GevrOnlineGame *g)
{
    if (s_sheet == ONLINE_LIST) return id >= 0 && id < ROW_QUICKPLAY && gevrOnlineGameGet(id, g);
    return s_sheet == ONLINE_LAN && id >= ROW_LANGAME && gevrOnlineLanGet(id - ROW_LANGAME, g);
}

/* Open Games and LAN Games: the games in columns (front.c frontFolderTableDraw), the one the
 * cursor is on in full at the foot */
static Gfx *onlineGamesDraw(Gfx *DL, const char *title, const OnlineRow *rows, const FrontOptionRow *shown, s32 count, s32 cursor,
                            const char *info)
{
    static GevrOnlineGame games[ONLINE_ROWS];
    static char players[ONLINE_ROWS][8];
    static char pings[ONLINE_ROWS][8];
    static const FrontTableHead head = { { "Game", "Mode", "Map", "State", "Players", "Ping" }, 6, 4, 2 };
    FrontTableRow cells[ONLINE_ROWS];
    s32 pinned = count;
    s32 i;

    memset(cells, 0, sizeof(cells));
    for (i = 0; i < count; i++)
    {
        GevrOnlineGame *g = &games[i];

        if (!onlineRowGame(rows[i].id, g)) continue;
        if (i < pinned) pinned = i;
        snprintf(players[i], sizeof(players[i]), "%d/%d", g->players, g->maxPlayers);
        cells[i].cell[0] = g->name[0] ? g->name : "?";
        cells[i].cell[1] = g->mode;
        cells[i].cell[2] = g->map[0] ? g->map : g->where;   /* an older host's: "Dam - Slappers Only" */
        cells[i].cell[3] = g->status;
        cells[i].cell[4] = players[i];
        if (g->ping >= -1)
        {
            /* as Dab's Mod's list: "--" not known; an estimate says so at the foot (Dab's "~" took a map's room) */
            if (g->ping >= 0) snprintf(pings[i], sizeof(pings[i]), "%d", g->ping > 999 ? 999 : g->ping);
            else snprintf(pings[i], sizeof(pings[i]), "--");
            cells[i].cell[5] = pings[i];   /* none has one: no such column */
        }
        if (i == cursor)
        {
            /* in full: the columns cut a long one */
            char above[128];
            char ping[32] = "";

            if (g->ping >= 0) snprintf(ping, sizeof(ping), ". Ping %s%d ms", g->pingAbout ? "about " : "", g->ping);
            snprintf(above, sizeof(above), "%s, %s%s", cells[i].cell[0], cells[i].cell[2], ping);
            frontFolderInfoAbove(above);
        }
    }
    return frontFolderTableDraw(DL, title, &head, shown, cells, count, pinned, cursor, NULL, 0, info);
}

/* A listed game chosen (A or a click) asks Play or Watch (owner, 2026-12-08, a PC joining a
 * Horde round: "It should let me join as a spectator or as a player"; the click had joined
 * it, and Watch was only Enter on the info line). The game is kept by its code (a LAN game
 * by its name) and found again in the list, which refreshes under the page. */
static char s_joinAsCode[16];
static char s_joinAsName[48];
static s32 s_joinAsLan;

static s32 onlineJoinAsFind(GevrOnlineGame *g)
{
    const s32 count = s_joinAsLan ? gevrOnlineLanCount() : gevrOnlineGameCount();
    s32 i;

    for (i = 0; i < count; i++)
    {
        if (!(s_joinAsLan ? gevrOnlineLanGet(i, g) : gevrOnlineGameGet(i, g))) continue;
        if (s_joinAsCode[0] ? strcmp(g->code, s_joinAsCode) == 0 : strcmp(g->name, s_joinAsName) == 0) return i;
    }
    return -1;
}

static void onlineJoinAsOpen(const GevrOnlineGame *g, s32 lan)
{
    snprintf(s_joinAsCode, sizeof(s_joinAsCode), "%s", g->code);
    snprintf(s_joinAsName, sizeof(s_joinAsName), "%s", g->name);
    s_joinAsLan = lan;
    onlineOpenSheet(ONLINE_JOINAS);
    vr_log("online: play or watch %s", g->code[0] ? g->code : g->name);
}

static s32 onlineRows(s32 sheet, OnlineRow *rows, const char **start, char *info, s32 infosize)
{
    const s32 joining = gevrOnlineJoining();
    const char *msg = gevrOnlineMessage();
    char text[48];
    s32 n = 0;
    s32 i;

    *start = NULL;
    info[0] = '\0';
    s_readRows = 0;
    switch (sheet)
    {
        case ONLINE_PICK:
            /* GE32's three, big and numbered beside Bond's photo (front.c frontFolderFirstPageDraw);
             * Online holds Practice, the names and the face (they need no network) */
            add(rows, &n, ROW_PICK_COOP, "Coop Campaign", NULL, !gevrOnlineAvailable() && !onlineHasLocal(), 1);
            add(rows, &n, ROW_PICK_ONLINE, "Online Multiplayer", NULL, 0, 1);
            add(rows, &n, ROW_PICK_LOCAL, "Local Multiplayer", NULL, !onlineHasLocal() || onlineLocalDevices() < 2, 0);
            /* the info line: the row under the cursor's (gevrOnlineFolderDraw) */
            break;
        case ONLINE_COOP:
        {
            /* Each row goes where it says (owner 2026-12-24). It had a Play: row that A stepped between
             * This Screen and Online, the other rows changing with it, and its own copy of the host's
             * options: nobody found the way on (#443). Host Online is Host Options, on Co-op */
            const s32 offline = !gevrOnlineAvailable();

            if (onlineHasLocal()) add(rows, &n, ROW_COOP_HERE, "On This Screen", NULL, 0, 1);
            add(rows, &n, ROW_COOP_HOST, "Host Online", NULL, offline || joining, 1);
            add(rows, &n, ROW_LIST, "Open Games", NULL, offline || joining, 1);
            add(rows, &n, ROW_CODE, "Join with a Code", NULL, offline || joining, 1);
            snprintf(text, sizeof(text), "%s%s", s_typing == TYPE_NAME ? s_name : VrPlayerName, s_typing == TYPE_NAME ? "_" : "");
            add(rows, &n, ROW_NAME, "Your Name:", text, joining, 0);
            if (joining) add(rows, &n, ROW_CANCEL, "Cancel", NULL, 0, 0);
            /* no tab: START is A here, on the row; the info line is the row's (gevrOnlineFolderDraw) */
            snprintf(info, infosize, "%s", msg);
            break;
        }
        case ONLINE_HOSTING:
        {
            /* the co-op party's lobby, as a match's (gevr_lobby.inc.h): its lines, then who is here
             * in the same table (onlinePartyDraw) */
            const char *code = netGetLobbyCode();
            const s32 known = code != NULL && code[0];

            add(rows, &n, ROW_HOST_MISSIONS, "Choose the Mission", NULL, 0, 1);
            /* no code: the lobby service is not reached (a game on the network still finds it) */
            add(rows, &n, ROW_HOST_CODE, "Invite:", !known ? "None" : s_copiedFrames > 0 ? "Link copied" : code, !known, 0);
            add(rows, &n, ROW_VOICE, "Voice", NULL, 0, 1);
            add(rows, &n, ROW_HOST_SETTINGS, "Settings and Friends", NULL, 0, 1);
            /* live: the room's rules */
            add(rows, &n, ROW_FACES, "Faces:", gevrNetConfigGet(CFG_FACES) ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_DROP_WEAPON, "Drop Weapon:", gevrNetConfigGet(CFG_DROP_WEAPON) ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_HOST_STOP, "Stop Hosting", NULL, 0, 0);
            for (i = 0; i < 8; i++)
            {
                const char *name = netGetSlotName(i);

                if (name != NULL) add(rows, &n, ROW_PARTY + i, name, i == netGetHostSlot() ? "Host" : "", 0, 1);
            }
            *start = "START";
            snprintf(info, infosize, "%s   %d of 4 players", gevrHint("{START}: Choose the mission"), netGetLivePlayerCount());
            break;
        }
        case ONLINE_PLAYERS:
        {
            /* one of them, as a match's lobby has a player's page */
            GevrPlayerLine lines[GEVR_PLAYER_LINES];
            const s32 count = gevrLobbyPlayerLines(s_partyWho, 1, 1, lines, &s_readRows);

            for (i = 0; i < count; i++)
                add(rows, &n, ROW_PLAYER + lines[i].does, lines[i].label, lines[i].value, !lines[i].usable, lines[i].does == GEVR_PLAYER_KICK);
            *start = "START";
            snprintf(info, infosize, "%s", gevrHint("{B}: Back"));
            break;
        }
        case ONLINE_KICKASK:
            add(rows, &n, ROW_KICKASK_KICK, "Kick", NULL, 0, 0);
            add(rows, &n, ROW_KICKASK_KEEP, "Keep Playing", NULL, 0, 0);
            snprintf(info, infosize, "%s", gevrHint("{A}: Choose   {B}: Back"));
            break;
        case ONLINE_PRACTICE:
        {
            /* GE32's order; the values the match would play (net_core.c netPracticeConfig) */
            const s32 scenario = netPracticeValue(CFG_SCENARIO);
            const s32 bots = netPracticeValue(CFG_BOT_COUNT);

            add(rows, &n, ROW_PRACTICE_MODE, "Mode:", s_modeNames[onlinePracticeHorde() ? NET_MODE_HORDE : NET_MODE_DEATHMATCH],
                onlineHackCampaign(), 0);
            if (onlinePracticeHorde())
            {
                /* solo Horde (net_core.c netHordeSoloHost): the map (the grid), the first wave, the house */
                const s32 house = onlineHordeHouseOn();

                add(rows, &n, ROW_HORDE_LEVEL, "Level:", house ? "Your House" : netStageName(netHostValue(CFG_HORDE_STAGE)), 0, 0);
                if (house)
                {
                    snprintf(text, sizeof(text), "%s", netStageName(netHostValue(CFG_HORDE_STAGE)));
                    add(rows, &n, ROW_HOSTOPT + CFG_HORDE_STAGE, "Theme:", text, 0, 0);   /* the house's guards and doors */
                }
                snprintf(text, sizeof(text), "%d", (int)(VrHordeStartWave < 1 ? 1 : VrHordeStartWave));
                add(rows, &n, ROW_HORDE_WAVE, "Start Wave:", text, 0, 0);
                if (gevrHouseLevelAvailable()) add(rows, &n, ROW_HORDE_HOUSE, "Your House:", house ? "On" : "Off", 0, 0);
                *start = "START";
                snprintf(info, infosize, "%s", msg[0] ? msg
                         : house ? gevrHint("Your house: clear the space. {START} plays.")
                                 : gevrHint("Waves of guards, on this screen. {START} plays."));
                break;
            }
            add(rows, &n, ROW_PRACTICE + CFG_SCENARIO, "Scenario:", netPracticeScenarioName(), 0, 0);
            add(rows, &n, ROW_PRACTICE + CFG_STAGE, "Level:", netStageName(netPracticeValue(CFG_STAGE)), 0, 0);
            /* 2v2 .. 4v4 cap them; Capture the flag and Search and destroy split the bots and the player */
            snprintf(text, sizeof(text), "%d%s", (int)bots, netScenarioFixedTeams(scenario) ? " (the teams' size)" : "");
            add(rows, &n, ROW_PRACTICE + CFG_BOT_COUNT, "Bots:", text, 0, 0);
            add(rows, &n, ROW_PRACTICE + CFG_BOT_DIFFICULTY, "Bot Skill:", netBotDifficultyName(netPracticeValue(CFG_BOT_DIFFICULTY)), 0, 0);
            /* dimmed where netPracticeStep refuses them, as Host Options: a scenario's own weapons, YOLT's length */
            add(rows, &n, ROW_PRACTICE + CFG_WEAPON_SET, "Weapons:", scenario == NET_SCENARIO_GUN_GAME ? "The ladder"
                : scenario == NET_SCENARIO_ODDJOB_HATS ? "Oddjob's hats"
                : netWeaponSetName(netPracticeValue(CFG_WEAPON_SET)), netScenarioWeaponSet(scenario) >= 0, 0);
            if (netScenarioWeaponSet(scenario) < 0 && netPracticeValue(CFG_WEAPON_SET) == NET_WEAPON_SET_CUSTOM)
                add(rows, &n, ROW_PRACTICE_GUNS, "Custom Weapons", NULL, 0, 1);   /* the host's four (J5), shared */
            add(rows, &n, ROW_PRACTICE + CFG_GAME_LENGTH, "Length:", netGameLengthName(netPracticeValue(CFG_GAME_LENGTH)),
                scenario == SCENARIO_YOLT, 0);
            add(rows, &n, ROW_PRACTICE + CFG_MUSIC, "Music:", gevrMpMusicName(netPracticeValue(CFG_MUSIC)), 0, 0);
            {
                s32 on = 0;

                for (i = 0; i < 4; i++) on += netPracticeCheat(s_cheats[i].bit) != 0;
                snprintf(text, sizeof(text), on ? "%d on" : "Off", (int)on);
                add(rows, &n, ROW_PRACTICE_CHEATS, "Cheats:", text, 0, 1);
            }
            *start = "START";
            snprintf(info, infosize, "%s", msg[0] ? msg : netPracticeWatching() ? gevrHint("The bots play; you watch. {START} plays.")
                                                                             : gevrHint("Against bots, on this screen. {START} plays."));
            break;
        }
        case ONLINE_CHOICES:
        {
            /* a row's every choice at once (onlineListOpen); the one it has marked */
            const s32 now = onlineListCurrent();
            s32 end;

            for (i = onlinePage(sheet, s_listCount, n, &end); i < end && n < ONLINE_ROWS - 1; i++)
            {
                /* a list read off its row, from its own table or a settings row's is named in its
                 * own order: entry i, the current one's place (its values are steps, or codes) */
                const s32 key = s_listStepped || s_listDirect || s_listSetting >= 0 ? i : s_listVals[i];

                add(rows, &n, ROW_CHOICE + i, onlineListName(key), key == now ? "Current" : "", 0, 0);
            }
            onlineMoreRow(rows, &n, sheet);
            snprintf(info, infosize, "%s", gevrHint("{A}: Choose  {B}: Back"));
            break;
        }
        case ONLINE_FAVORITES:
        {
            /* the launcher's Favorites page: each map, then each weapon set, marked; A marks it */
            s32 end;

            for (i = onlinePage(sheet, onlineFavCount(), n, &end); i < end && n < ONLINE_ROWS - 1; i++)
                add(rows, &n, ROW_FAV + i, onlineFavName(i), onlineFavIsOn(i) ? "Yes" : "No", 0, 0);
            onlineMoreRow(rows, &n, sheet);
            snprintf(info, infosize, "Shuffle and Playlist play your favorites when you host.");
            break;
        }
        case ONLINE_BOTS:
        {
            /* GE32's BOTS: "Bot N: look, personality", then the rows for every bot */
            const s32 bots = netBotEditorCount(s_back[ONLINE_BOTS] == ONLINE_PRACTICE);
            char label[16];

            for (i = 0; i < bots; i++)
            {
                snprintf(text, sizeof(text), "%s, %s", netBotLookName(i), netBotPersonalityOf(i));
                snprintf(label, sizeof(label), "Bot %d:", (int)(i + 1));
                add(rows, &n, ROW_BOT + i, label, text, 0, 1);
            }
            if (netBotFacesSaved() > 0) add(rows, &n, ROW_BOT_FACE, "All looks:", netBotsFaceName(), 0, 0);
            add(rows, &n, ROW_BOT_ALLPERS, "All personalities:", netBotsPersonalityName(), 0, 0);
            snprintf(info, infosize, "A edits a bot. The match takes them.");
            break;
        }
        case ONLINE_EDITBOT:
            add(rows, &n, ROW_EDIT_LOOK, "Look:", netBotLookName(s_editBot), 0, 0);
            add(rows, &n, ROW_EDIT_PERS, "Personality:", netBotPersonalityOf(s_editBot), 0, 0);
            snprintf(info, infosize, "Bot %d. Left and right change it.", (int)(s_editBot + 1));
            break;
        case ONLINE_FACE:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            /* the body the look resolves to (Custom: the character's own) has its head built in */
            const s32 ownHead = !gevrLookBodyTakesHead(onlineSeatChr(seat), VrMpOutfit[seat]);

            if (onlineHasLocal())
            {
                snprintf(text, sizeof(text), "%d  %s", seat + 1, seat == 0 ? (VrPlayerName[0] ? VrPlayerName : "Player")
                                                     : VrGuestName[seat - 1][0] ? VrGuestName[seat - 1] : "");
                add(rows, &n, ROW_FACE_SEAT, "Player:", text, 0, 0);
            }
            add(rows, &n, ROW_FACE_HEAD, "Head:", ownHead ? "Outfit's own" : gevrLookHeadName(VrMpHead[seat]), ownHead, 1);
            add(rows, &n, ROW_FACE_OUTFIT, "Outfit:", gevrLookOutfitName(VrMpOutfit[seat]), 0, 1);
            /* GE32's: a photo set opens its line-up (to move, size, turn it), else the picker */
            add(rows, &n, ROW_FACE_FRONT, "Front photo:", gevrPhotoHas(seat, GEVR_PHOTO_FRONT) ? "Line up" : "Choose", ownHead, 1);
            add(rows, &n, ROW_FACE_SIDE, "Side photo:", gevrPhotoHas(seat, GEVR_PHOTO_SIDE) ? "Line up" : "Choose", ownHead, 1);
            /* last, the rows above keep their places */
            add(rows, &n, ROW_FACE_OTHERS, "Others' faces:", VrOthersFaces ? "Show" : "Hide", 0, 0);
            /* the character the look goes over (the launcher's guest table had players 2 to 4's) */
            add(rows, &n, ROW_FACE_CHR, "Character:", netCharacterName(onlineSeatChr(seat)), 0, 0);
            /* the saved face worn (its photos, its look): left, right step them, A opens Faces */
            add(rows, &n, ROW_FACE_FACE, "Face:", gevrFaceOfSeat(seat) >= 0 ? gevrFaceName(gevrFaceOfSeat(seat)) : "None", 0, 1);
            /* the first-person sleeves (#405): Auto, or one of the game's own; last, the rows above keep their places */
            add(rows, &n, ROW_FACE_HANDS, "Hands:", gevrLookHandsName(VrMpHands[seat]), 0, 0);
            snprintf(info, infosize, "%s", onlineFaceHint(s_cursor[ONLINE_FACE] < n ? rows[s_cursor[ONLINE_FACE]].id : -1));
            break;
        }
        case ONLINE_FACES:
        {
            /* the saved faces (owner, 2026-12-05; GE32 keeps one, "My face"): a new one, the
             * worn one's name, photos and deletion, then each to wear */
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            const s32 worn = gevrFaceOfSeat(seat);
            const s32 used = gevrFaceCount();

            snprintf(text, sizeof(text), "%d of %d", used, GEVR_FACES);
            add(rows, &n, ROW_FACES_NEW, "New face", text, used >= GEVR_FACES, 0);
            if (worn >= 0)
            {
                snprintf(text, sizeof(text), "%s%s", s_typing == TYPE_FACE ? s_name : gevrFaceName(worn),
                         s_typing == TYPE_FACE ? "_" : "");
                add(rows, &n, ROW_FACES_NAME, "Name:", text, 0, 0);
                if (gevrPhotoHas(seat, GEVR_PHOTO_FRONT) || gevrPhotoHas(seat, GEVR_PHOTO_SIDE))
                    add(rows, &n, ROW_FACE_REMOVE, "Remove photos", "", 0, 0);
                add(rows, &n, ROW_FACES_DELETE, "Delete face", s_faceDeleteArm ? "A again" : "", 0, 0);
            }
            add(rows, &n, ROW_FACES_NONE, "No face", worn < 0 ? "Wearing" : "", 0, 0);
            for (i = 0; i < GEVR_FACES; i++)
            {
                if (gevrFaceUsed(i)) add(rows, &n, ROW_FACES_ITEM + i, gevrFaceName(i), i == worn ? "Wearing" : "", 0, 0);
            }
            snprintf(info, infosize, "%s", onlineFacesHint(s_cursor[ONLINE_FACES] < n ? rows[s_cursor[ONLINE_FACES]].id : -1));
            break;
        }
        case ONLINE_PHOTO:
            /* GE32's LINE UP FRONT / SIDE page */
            add(rows, &n, ROW_PHOTO_MARK, "Mark points", "", s_markNext >= 0, 0);
            snprintf(text, sizeof(text), "< %d >", (int)gevrPhotoLineupSize());
            add(rows, &n, ROW_PHOTO_SIZE, "Size:", text, s_markNext >= 0, 0);
            snprintf(text, sizeof(text), "< %d >", (int)gevrPhotoLineupTurn());
            add(rows, &n, ROW_PHOTO_TURN, "Turn:", text, s_markNext >= 0, 0);
            if (s_photoHalf == GEVR_PHOTO_SIDE)
                add(rows, &n, ROW_PHOTO_MIRROR, "Mirror:", gevrPhotoLineupMirror() ? "On" : "Off", s_markNext >= 0, 0);
            add(rows, &n, ROW_PHOTO_CHOOSE, "Photo:", "Choose", s_markNext >= 0, 0);
            add(rows, &n, ROW_PHOTO_KEEP, "Done", "", s_markNext >= 0, 0);
            snprintf(info, infosize, "%s", onlinePhotoHint());
            break;
        case ONLINE_NAMES:
            snprintf(text, sizeof(text), "%s%s", s_typing == TYPE_NAME ? s_name : VrPlayerName, s_typing == TYPE_NAME ? "_" : "");
            add(rows, &n, ROW_NAME, "Your Name:", text, 0, 0);
            if (onlineHasLocal())
            {
                for (i = 0; i < 3; i++)
                {
                    char label[16];

                    snprintf(label, sizeof(label), "Player %d:", i + 2);
                    if (s_typing == TYPE_GUEST && s_guest == i) snprintf(text, sizeof(text), "%s_", s_name);
                    else if (VrGuestName[i][0]) snprintf(text, sizeof(text), "%s", VrGuestName[i]);
                    else snprintf(text, sizeof(text), "%s (%d)", VrPlayerName[0] ? VrPlayerName : "Player", i + 2);   /* net_core's own */
                    add(rows, &n, ROW_GUEST + i, label, text, 0, 0);
                }
            }
            snprintf(info, infosize, "%s", onlineHasLocal() ? "Players 2 to 4 here join with START."
                                                             : "The name others see online.");
            break;
        case ONLINE_MAIN:
        {
            /* GE32's Online page: the online rows, then Practice, Name and Face; no network
             * here dims the online rows only */
            const s32 off = joining || !gevrOnlineAvailable();

            add(rows, &n, ROW_QUICKPLAY, "Quick Play", NULL, off, 0);
            add(rows, &n, ROW_HOST, "Host a Game", NULL, off, 1);
            add(rows, &n, ROW_LIST, "Open Games", NULL, off, 1);
            add(rows, &n, ROW_CODE, "Join with a Code", NULL, off, 1);
            add(rows, &n, ROW_PICK_PRACTICE, "Practice", NULL, 0, 1);
            snprintf(text, sizeof(text), "%s%s", s_typing == TYPE_NAME ? s_name : VrPlayerName[0] ? VrPlayerName : "Player",
                     s_typing == TYPE_NAME ? "_" : "");
            /* a flat game's Name opens the names page (players 2 to 4's too); a headset types it here */
            if (onlineHasLocal()) add(rows, &n, ROW_PICK_NAMES, "Name:", text, 0, 1);
            else add(rows, &n, ROW_NAME, "Name:", text, joining, 0);
            add(rows, &n, ROW_PICK_FACE, "Face:", onlineFaceSummary(0, text, sizeof(text)), 0, 1);
#ifndef GEVR_WEB
            add(rows, &n, ROW_LAN, "LAN Games", NULL, off, 1);
            add(rows, &n, ROW_ADDRESS, "Join by Address", NULL, off, 1);
#endif
            add(rows, &n, ROW_VOICE, "Voice", NULL, 0, 1);
            if (joining) add(rows, &n, ROW_CANCEL, "Cancel", NULL, 0, 0);
            snprintf(info, infosize, "%s", msg[0] ? msg : gevrOnlineAvailable() ? "Play online, or host a game for others."
                                                                                : "Offline: Practice, your name and face.");
            break;
        }
        case ONLINE_HOST:
        {
            /* Host Options (GE32's HOST OPTIONS, drawn as Practice's page): the match, then the
             * room's rules, then Start Hosting; the pause window's rows change them once hosted */
            const s32 dm = VrMpMode == NET_MODE_DEATHMATCH && !onlineHackCampaign();

            add(rows, &n, ROW_MODE, "Mode:", s_modeNames[VrMpMode >= 0 && VrMpMode < 3 ? VrMpMode : 0], onlineHackCampaign(), 0);
            if (dm)
            {
                const s32 scenario = netHostValue(CFG_SCENARIO);
                const s32 bots = netHostValue(CFG_BOT_COUNT);
                const s32 own = netScenarioWeaponSet(scenario) >= 0;

                add(rows, &n, ROW_HOSTOPT + CFG_SCENARIO, "Scenario:", netScenarioName(scenario), 0, 0);
                add(rows, &n, ROW_HOSTOPT + CFG_STAGE, "Level:", netStageName(netHostValue(CFG_STAGE)), 0, 0);
                add(rows, &n, ROW_HOSTOPT + CFG_GAME_LENGTH, "Game Length:", netGameLengthName(netHostValue(CFG_GAME_LENGTH)),
                    scenario == SCENARIO_YOLT, 0);
                add(rows, &n, ROW_HOSTOPT + CFG_WEAPON_SET, "Weapons:", scenario == NET_SCENARIO_GUN_GAME ? "The ladder"
                    : scenario == NET_SCENARIO_ODDJOB_HATS ? "Oddjob's hats"
                    : netWeaponSetName(netHostValue(CFG_WEAPON_SET)), own, 0);
                if (!own && netHostValue(CFG_WEAPON_SET) == NET_WEAPON_SET_CUSTOM)
                    add(rows, &n, ROW_CUSTOM_GUNS, "Custom Weapons", NULL, 0, 1);
                add(rows, &n, ROW_HOSTOPT + CFG_MUSIC, "Music:", gevrMpMusicName(netHostValue(CFG_MUSIC)), 0, 0);
                {
                    s32 on = 0;

                    for (i = 0; i < 5; i++) on += (VrMpFunFlags & s_hostCheats[i].bit) != 0;
                    snprintf(text, sizeof(text), on ? "%d on" : "Off", (int)on);
                    add(rows, &n, ROW_HOST_CHEATS, "Cheats:", text, 0, 1);
                }
                /* 2v2 .. 4v4 have their own size; Capture the flag's and Search and destroy's sides split this count */
                snprintf(text, sizeof(text), "%d%s", (int)netHostValue(CFG_MAX_PLAYERS), netScenarioFixedTeams(scenario) ? " (the teams' size)" : "");
                add(rows, &n, ROW_HOSTOPT + CFG_MAX_PLAYERS, "Players:", text, netScenarioFixedTeams(scenario), 0);
                if (bots >= 2) snprintf(text, sizeof(text), "%d", (int)bots - 1);
                add(rows, &n, ROW_HOSTOPT + CFG_BOT_COUNT, "Bots:", bots == 0 ? "Off" : bots == 1 ? "Fill empty slots" : text, 0, 0);
                add(rows, &n, ROW_HOSTOPT + CFG_BOT_DIFFICULTY, "Bot Skill:", netBotDifficultyName(netHostValue(CFG_BOT_DIFFICULTY)), bots == 0, 0);
                add(rows, &n, ROW_BOT_LOOKS, "Bot Looks", NULL, bots == 0, 1);
            }
            else if (VrMpMode == NET_MODE_HORDE)
            {
                /* the grid's Your House too (the room scan's), and then the house's theme */
                add(rows, &n, ROW_HORDE_LEVEL, "Level:", onlineHordeHouseOn() ? "Your House" : netStageName(netHostValue(CFG_HORDE_STAGE)), 0, 0);
                if (onlineHordeHouseOn())
                    add(rows, &n, ROW_HOSTOPT + CFG_HORDE_STAGE, "Theme:", netStageName(netHostValue(CFG_HORDE_STAGE)), 0, 0);
            }
            add(rows, &n, ROW_FACES, "Faces:", VrMpFaces ? "On" : "Off", 0, 0);
            if (!dm) add(rows, &n, ROW_DROP_WEAPON, "Drop Weapon:", VrMpDropWeapon ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_WHO, "Who Can Join:", s_whoNames[VrMpVisibility >= 0 && VrMpVisibility < 3 ? VrMpVisibility : 0], 0, 0);
            if (dm) add(rows, &n, ROW_LOBBY, "Lobby First:", VrMpLobby ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_VRONLY, "VR Players Only:", VrMpVrOnly ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_HANDONLY, "Hand Reload Only:", VrMpHandReloadOnly ? "On" : "Off", 0, 0);
            add(rows, &n, ROW_SPECTATORS, "Spectators:", VrMpAllowSpectators ? "Allowed" : "None", 0, 0);
            if (dm) add(rows, &n, ROW_FAVORITES, "Favorites", NULL, 0, 1);
            add(rows, &n, ROW_HOST_START, "Start Hosting", NULL, joining, 0);
            *start = "HOST";
            snprintf(info, infosize, "%s", msg[0] ? msg
                     : VrMpMode == NET_MODE_COOP  ? "The missions together; the host picks them."
                     : VrMpMode == NET_MODE_HORDE ? "Waves of guards, up to 4 players."
                     : s_hostNote[0]         ? s_hostNote
                     : VrMpLobby             ? "Your match; START hosts it, the lobby first."
                                             : "Your match; START hosts it, into the warmup.");
            break;
        }
        case ONLINE_WEAPONS:
        {
            /* the Custom set's four guns (GE32's WEAPONS page, HostCustomW1..4): the host's,
             * saved (MpCustom1..4), sent in the match config */
            for (i = 0; i < 4; i++)
            {
                char label[16];
                const s32 idx = netHostValue(CFG_CUSTOM0 + i);

                snprintf(label, sizeof(label), "Weapon %d:", (int)i + 1);
                add(rows, &n, ROW_HOSTOPT + CFG_CUSTOM0 + i, label, idx >= 0 ? netItem(idx)->name : "", 0, 0);
            }
            snprintf(info, infosize, "The Custom set: the four guns on the map's pads.");
            break;
        }
        case ONLINE_LIST:
        {
            const s32 games = gevrOnlineGameCount();
            s32 end;

            add(rows, &n, ROW_SERVERS, "Servers:",
                s_serverNames[VrMpServerFilter >= 0 && VrMpServerFilter < 3 ? VrMpServerFilter : 0], 0, 0);
            onlineFilterRows(rows, &n);
            for (i = onlinePage(sheet, games, n, &end); i < end && n < ONLINE_ROWS - 2; i++)
            {
                GevrOnlineGame g;
                char value[48];

                if (!gevrOnlineGameGet(i, &g)) continue;
                onlineGameValue(value, sizeof(value), &g);
                add(rows, &n, i, g.name, value, !g.canJoin && !g.canWatch, 0);
            }
            onlineMoreRow(rows, &n, sheet);
            add(rows, &n, ROW_REFRESH, "Refresh", NULL, 0, 0);
            /* no tab: A on a game asks Play or Watch (ONLINE_JOINAS), so a WATCH tab beside it only
             * puzzled (owner, 2026-12-10: "not sure why the top right tab says WATCH when joining
             * a game... doesn't it ask after you select the match how you want to join?") */
            if (msg[0]) snprintf(info, infosize, "%s", msg);
            else if (gevrOnlineListLoading()) snprintf(info, infosize, "Looking for games...");
            else if (games == 0) snprintf(info, infosize, "No open games. Host one, or Quick Play.");
            else snprintf(info, infosize, "%s", gevrHint("{A}: Play or watch"));
            break;
        }
        case ONLINE_CODE:
            snprintf(text, sizeof(text), "%s%s", s_code, s_typing == TYPE_CODE ? "_" : "");
            add(rows, &n, ROW_CODEVALUE, "Code:", text[0] ? text : "(choose to type)", joining, 0);
            add(rows, &n, ROW_JOIN, "Join", NULL, joining || s_code[0] == '\0', 0);
            add(rows, &n, ROW_WATCH, "Watch", NULL, joining || s_code[0] == '\0', 0);
            if (joining) add(rows, &n, ROW_CANCEL, "Cancel", NULL, 0, 0);
            snprintf(info, infosize, "%s", msg[0] ? msg : "The code the host's pause menu shows.");
            break;
        case ONLINE_JOINING:
        {
            /* a join under way has the folder (onlineJoinPage): what, how it goes, the time,
             * Cancel. Owner 2026-12-09: "it just loads in the background without the user
             * knowing and it looks like the game is hanging or ignoring the inputs" */
            static const char *const dots[4] = { "", ".", "..", "..." };
            char name[48];
            char how[64];
            char secs[16];
            const char *status = "";
            s32 watch = 0;
            const s32 took = gevrOnlineJoinWhat(name, sizeof(name), &watch, &status);
            size_t len;

            snprintf(how, sizeof(how), "%s", status);
            len = strlen(how);
            while (len > 0 && how[len - 1] == '.') how[--len] = '\0';   /* its dots go: the page's tick */
            snprintf(how + len, sizeof(how) - len, "%s", dots[took % 4]);
            snprintf(secs, sizeof(secs), "%d s", (int)took);
            add(rows, &n, ROW_JOINSTATUS, watch ? "Watching:" : "Game:", name[0] ? name : "an open game", 0, 0);
            add(rows, &n, ROW_JOINSTATUS, how, NULL, 0, 0);
            add(rows, &n, ROW_JOINSTATUS, "Time:", secs, 0, 0);
            add(rows, &n, ROW_CANCEL, "Cancel", NULL, 0, 0);
            snprintf(info, infosize, "%s", gevrHint("{B}: Cancel the join"));
            break;
        }
        case ONLINE_JOINAS:
        {
            GevrOnlineGame g;
            const s32 at = onlineJoinAsFind(&g);

            add(rows, &n, ROW_JOINAS_PLAY, "Play", NULL, joining || at < 0 || !g.canJoin, 0);
            add(rows, &n, ROW_JOINAS_WATCH, "Watch", NULL, joining || at < 0 || !g.canWatch, 0);
            if (msg[0]) snprintf(info, infosize, "%s", msg);
            else if (at < 0) snprintf(info, infosize, "%s", "That game has gone.");
            else if (!g.canJoin) snprintf(info, infosize, "%s", "No place to play in it now. Watch: see it all.");
            else snprintf(info, infosize, "%s", "Play: join in. Watch: see it all, play later.");
            break;
        }
        case ONLINE_STOPASK:
        {
            /* Hosting's Back or Stop Hosting with players in: asked, as Play or Watch asks.
             * Those in play on without this host, one of them hosting (net_core.c netHostLost,
             * as Leave match leaves a game) */
            const s32 others = onlineOthersJoined();

            add(rows, &n, ROW_STOPASK_STOP, "Stop Hosting", NULL, 0, 0);
            add(rows, &n, ROW_STOPASK_KEEP, "Keep Hosting", NULL, 0, 0);
            if (others > 0)
                snprintf(info, infosize, "%d player%s joined: they go on without you.", (int)others, others == 1 ? " has" : "s have");
            else snprintf(info, infosize, "%s", "Everyone has left: Stop Hosting ends the game.");
            break;
        }
        case ONLINE_LAN:
        {
            const s32 games = gevrOnlineLanCount();
            s32 end;

            onlineFilterRows(rows, &n);
            for (i = onlinePage(sheet, games, n, &end); i < end && n < ONLINE_ROWS - 1; i++)
            {
                GevrOnlineGame g;
                char value[48];

                if (!gevrOnlineLanGet(i, &g)) continue;
                onlineGameValue(value, sizeof(value), &g);
                add(rows, &n, ROW_LANGAME + i, g.name, value, !g.canJoin && !g.canWatch, 0);
            }
            onlineMoreRow(rows, &n, sheet);   /* no WATCH tab: A asks (ONLINE_LIST's) */
            if (msg[0]) snprintf(info, infosize, "%s", msg);
            else if (games == 0) snprintf(info, infosize, "Looking for games on your network...");
            else snprintf(info, infosize, "%s", gevrHint("{A}: Play or watch"));
            break;
        }
        case ONLINE_ADDRESS:
        {
            const s32 recent = gevrOnlineRecentCount();

            {
                /* a long one by its end, where the typing is */
                const size_t len = strlen(s_address);

                snprintf(text, sizeof(text), "%s%s%s", len > 40 ? "..." : "", len > 40 ? s_address + len - 40 : s_address,
                         s_typing == TYPE_ADDRESS ? "_" : "");
            }
            add(rows, &n, ROW_ADDRVALUE, "Address:", text[0] ? text : "(choose to type)", joining, 0);
            add(rows, &n, ROW_ADDRJOIN, "Join", NULL, joining || s_address[0] == '\0', 0);
            add(rows, &n, ROW_ADDRWATCH, "Watch", NULL, joining || s_address[0] == '\0', 0);
            if (joining) add(rows, &n, ROW_CANCEL, "Cancel", NULL, 0, 0);
            for (i = 0; i < recent && n < ONLINE_ROWS; i++)
            {
                char server[ONLINE_ADDRESS_MAX];

                if (gevrOnlineRecentGet(i, server, sizeof(server)))
                    add(rows, &n, ROW_RECENT + i, server, i == 0 ? "Recent" : "", joining, 0);
            }
            if (recent > 0) *start = "FORGET";
            snprintf(info, infosize, "%s", msg[0] ? msg : "A server's name or IP address (:port optional).");
            break;
        }
        case ONLINE_VOICE:
        {
            s32 ids[16];
            s32 count = gevrSettingSectionRows(GEVR_LSEC_MP_AUDIO, GEVR_SET_LAUNCHER, (int *)ids, 16);

            for (i = 0; i < count; i++)
            {
                GevrSettingInfo si;
                char value[48];

                if (!gevrSettingInfo(ids[i], &si)) continue;
                gevrSettingText(ids[i], -1, value, sizeof(value));
                snprintf(text, sizeof(text), "%s:", si.label);
                add(rows, &n, ROW_SETTING + ids[i], text, value, gevrSettingBlocked(ids[i]) != NULL, 0);
            }
            snprintf(info, infosize, "Your mic and the voices you hear.");
            break;
        }
    }
    if (s_typing != TYPE_NONE && n < ONLINE_ROWS)
    {
        /* GE32's: a dim "Type, Enter" under the box typed into (the pointer's rows
         * after it move down one while it shows; nothing chooses there then) */
        const s32 id = s_typing == TYPE_NAME  ? ROW_NAME
                     : s_typing == TYPE_GUEST ? ROW_GUEST + s_guest
                     : s_typing == TYPE_FACE  ? ROW_FACES_NAME
                     : s_typing == TYPE_CODE  ? ROW_CODEVALUE
                                              : ROW_ADDRVALUE;

        for (i = 0; i < n; i++)
        {
            if (rows[i].id == id)
            {
                memmove(&rows[i + 2], &rows[i + 1], (size_t)(n - i - 1) * sizeof(rows[0]));
                n++;
                rows[i + 1].id = ROW_TYPEHINT;
                snprintf(rows[i + 1].label, sizeof(rows[i + 1].label), "Type, Enter");
                rows[i + 1].value[0] = '\0';
                rows[i + 1].dim = 1;
                rows[i + 1].more = 0;
                break;
            }
        }
    }
    return n;
}

/* Hosting's cursor on the row it was on, wherever that is now */
static s32 onlinePartyCursor(const OnlineRow *rows, s32 count, s32 cursor)
{
    s32 i;

    if (s_sheet != ONLINE_HOSTING || cursor != s_partyCursor) return cursor;   /* another page, or it was opened anew */
    if (s_partyRow == 0) return count;
    for (i = 0; i < count; i++)
    {
        if (rows[i].id == s_partyRow) return i;
    }
    return cursor;
}

/* off a player's page: kicked, or gone */
static void onlinePartyBack(void)
{
    s_sheet = ONLINE_HOSTING;
    s_pointerRow = -1;
    frontPointerHold(0);
}

static s32 onlineCycle(s32 v, s32 dir, s32 count)
{
    v += dir;
    if (v < 0) v = count - 1;
    if (v >= count) v = 0;
    return v;
}

/* left or right on a value row; whether it changed */
static s32 onlineStep(const OnlineRow *r, s32 dir)
{
    if (r->dim) return 0;
    if (r->id >= ROW_CHOICE) return 0;   /* a list page's item: A chooses it */
    switch (r->id)
    {
        case ROW_HORDE_LEVEL:
            /* the next map (Your House is the grid's, or Your House's row) */
            if (!netHostStep(CFG_HORDE_STAGE, dir)) return 0;
            VrHordeHouse = 0;
            vr_log("horde: level %s", netStageName(netHostValue(CFG_HORDE_STAGE)));
            break;
        case ROW_HORDE_WAVE:
            VrHordeStartWave = onlineCycle((VrHordeStartWave < 1 ? 1 : VrHordeStartWave) - 1, dir, NET_HORDE_MAX_START_WAVE) + 1;
            vr_log("horde: start wave %d", VrHordeStartWave);
            break;
        case ROW_HORDE_HOUSE:
            if (!onlineHordeHouseOn() && !VrHouseWarned)
            {
                /* the safety notice: its I understand turns it on */
                if (gevrHouseWarnAsk()) vr_log("horde: your house, the safety notice asked");
                return 1;
            }
            VrHordeHouse = !onlineHordeHouseOn();
            vr_log("horde: your house %s", VrHordeHouse ? "on" : "off");
            break;
        case ROW_PRACTICE_MODE:
            if (onlineHackCampaign()) return 0;
            VrPracticeMode = onlinePracticeHorde() ? NET_MODE_DEATHMATCH : NET_MODE_HORDE;
            vr_log("practice: mode %s", s_modeNames[VrPracticeMode]);
            break;
        case ROW_MODE:
            VrMpMode = VrMpMode == NET_MODE_DEATHMATCH ? (dir > 0 ? NET_MODE_COOP : NET_MODE_HORDE)
                     : VrMpMode == NET_MODE_COOP       ? (dir > 0 ? NET_MODE_HORDE : NET_MODE_DEATHMATCH)
                                                   : (dir > 0 ? NET_MODE_DEATHMATCH : NET_MODE_COOP);
            break;
        case ROW_WHO:
            /* Public, Friends, Private: VrMpVisibility 0, 2, 1 */
            VrMpVisibility = VrMpVisibility == 0 ? (dir > 0 ? 2 : 1) : VrMpVisibility == 2 ? (dir > 0 ? 1 : 0) : (dir > 0 ? 0 : 2);
            break;
        case ROW_LOBBY: VrMpLobby = !VrMpLobby; break;
        case ROW_VRONLY: VrMpVrOnly = !VrMpVrOnly; break;
        case ROW_PHOTO_SIZE:
            gevrPhotoLineupZoom(dir > 0 ? GEVR_PHOTO_SIZE_STEP : 1.0f / GEVR_PHOTO_SIZE_STEP);
            return 1;
        case ROW_PHOTO_TURN:
            gevrPhotoLineupTurnBy((f32)(dir > 0 ? GEVR_PHOTO_TURN_STEP : -GEVR_PHOTO_TURN_STEP));
            return 1;
        case ROW_PHOTO_MIRROR:
            gevrPhotoLineupSetMirror(!gevrPhotoLineupMirror());
            vr_log("face: the side photo's mirror %s", gevrPhotoLineupMirror() ? "on" : "off");
            return 1;
        case ROW_FACE_OTHERS:
            VrOthersFaces = !VrOthersFaces;
            vr_log("face: others' faces %s", VrOthersFaces ? "shown" : "hidden");
            break;
        case ROW_FACE_HANDS:
        {
            /* sent online with the look (net_core.c netSyncLocalLooks), kept on the face worn */
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            VrMpHands[seat] = onlineCycle(VrMpHands[seat], dir, GEVR_HANDS_COUNT);
            gevrFaceLookChanged(seat);
            if (!s_listProbing) vr_log("face: player %d's hands are %s", seat + 1, gevrLookHandsName(VrMpHands[seat]));
            break;
        }
        case ROW_HANDONLY: VrMpHandReloadOnly = !VrMpHandReloadOnly; break;
        case ROW_HIDEFLAT:
            VrMpHideFlat = !VrMpHideFlat;
            vr_log("online: hide games with flat players %s", VrMpHideFlat ? "on" : "off");
            vrSettingsSave();
            if (s_sheet == ONLINE_LIST) gevrOnlineListRefresh();   /* the lobby service leaves them out: asked again */
            return 1;
        case ROW_HIDEBUTTON:
            VrMpHideButton = !VrMpHideButton;   /* the lists filter as they are (vr_menus.cpp gevrReloadListed) */
            vr_log("online: hide games with button reload %s", VrMpHideButton ? "on" : "off");
            break;
        case ROW_SPECTATORS: VrMpAllowSpectators = !VrMpAllowSpectators; break;
        case ROW_FACES:
            /* hosting: the room's rule at once (net_core.c saves it); else the next game's */
            if (netIsActive() && netIsHost()) gevrNetConfigSet(CFG_FACES, !gevrNetConfigGet(CFG_FACES));
            else VrMpFaces = !VrMpFaces;
            vr_log("host: faces %s", VrMpFaces ? "on" : "off");
            break;
        case ROW_DROP_WEAPON:
            if (netIsActive() && netIsHost()) gevrNetConfigSet(CFG_DROP_WEAPON, !gevrNetConfigGet(CFG_DROP_WEAPON));
            else VrMpDropWeapon = !VrMpDropWeapon;
            vr_log("host: drop weapon %s", VrMpDropWeapon ? "on" : "off");
            break;
        case ROW_SERVERS:
            VrMpServerFilter = onlineCycle(VrMpServerFilter >= 0 && VrMpServerFilter < 3 ? VrMpServerFilter : 0, dir, 3);
            break;
        case ROW_FACE_SEAT:
            s_faceSeat = onlineCycle(s_faceSeat, dir, 4);
            return 1;
        case ROW_BOT_FACE:
            if (!netBotsFaceStep(dir)) return 0;
            vr_log("bots: all looks %s", netBotsFaceName());
            break;
        case ROW_BOT_ALLPERS:
            if (!netBotsPersonalityStep(dir)) return 0;
            vr_log("bots: all personalities %s", netBotsPersonalityName());
            break;
        case ROW_EDIT_LOOK:
            if (!netBotLookStep(s_editBot, dir)) return 0;
            vr_log("bots: bot %d look %s", (int)(s_editBot + 1), netBotLookName(s_editBot));
            break;
        case ROW_EDIT_PERS:
            if (!netBotPersonalityStep(s_editBot, dir)) return 0;
            vr_log("bots: bot %d personality %s", (int)(s_editBot + 1), netBotPersonalityOf(s_editBot));
            break;
        case ROW_FACE_FACE:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            s32 face = gevrFaceOfSeat(seat);
            s32 k;

            for (k = 0; k <= GEVR_FACES; k++)
            {
                face += dir;
                if (face >= GEVR_FACES) face = -1;
                if (face < -1) face = GEVR_FACES - 1;
                if (face < 0 || gevrFaceUsed(face)) break;
            }
            gevrFaceChoose(seat, face);
            vrSyncGuestSeatConfigs();   /* a guest's seat takes the face's character */
            vr_log("face: player %d wears %s", seat + 1, face >= 0 ? gevrFaceName(face) : "no face");
            return 1;
        }
        case ROW_FACE_CHR:
            onlineFaceChr(onlineCycle(onlineSeatChr(onlineHasLocal() ? s_faceSeat : 0), dir, netCharacterCount()));
            return 1;
        case ROW_FACE_HEAD:
        case ROW_FACE_OUTFIT:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            const s32 heads = r->id == ROW_FACE_HEAD;

            onlineFaceSet(heads ? ONLINE_HEADS : ONLINE_OUTFITS,
                          onlineCycle(heads ? VrMpHead[seat] : VrMpOutfit[seat], dir,
                                      1 + (heads ? gevrLookHeadCount() : gevrLookOutfitCount())));
            return 1;
        }
        default:
            if (r->id >= ROW_BOT && r->id < ROW_BOT + 7)
            {
                return 0;   /* A opens its EDIT BOT */
            }
            if (r->id >= ROW_FAV)
            {
                const s32 item = r->id - ROW_FAV;
                const s32 stages = onlineFavStages();

                if (item < stages) VrMpFavStages ^= 1ull << item;
                else VrMpFavSets ^= 1u << (item - stages);
                vr_log("favorites: %s %s %s", item < stages ? "map" : "weapon set", onlineFavName(item),
                       onlineFavIsOn(item) ? "on" : "off");
                break;
            }
            if (r->id >= ROW_HOSTOPT && r->id < ROW_HOSTOPT_END)
            {
                if (!netHostStep(r->id - ROW_HOSTOPT, dir)) return 0;
                vr_log("host: %s %s", r->label, "stepped");
                break;
            }
            if (r->id >= ROW_PRACTICE && r->id < ROW_SETTING)
            {
                if (!netPracticeStep(r->id - ROW_PRACTICE, dir)) return 0;
                break;
            }
            if (r->id >= ROW_SETTING && r->id < ROW_LANGAME)
            {
                gevrSettingStep(r->id - ROW_SETTING, dir);
                return 1;
            }
            return 0;
    }
    if (!s_listProbing) vrSettingsSave();
    return 1;
}

static void onlineOpenSheet(s32 sheet)
{
    if (sheet != s_sheet) s_back[sheet] = s_sheet;   /* PREVIOUS comes back here (Coop's Open Games: to Coop) */
    s_hostNote[0] = '\0';
    s_sheet = sheet;
    s_cursor[sheet] = 0;
    s_page[sheet] = 0;
    s_pointerRow = -1;
    frontPointerHold(0);
    if (sheet == ONLINE_LIST) gevrOnlineListRefresh();
    if (sheet == ONLINE_ADDRESS && s_address[0] == '\0' && gevrOnlineRecentGet(0, s_address, sizeof(s_address)))
        s_addressLen = (s32)strlen(s_address);   /* the last server joined, to join again */
}

static void onlineBeginTyping(s32 what)
{
    s_typing = what;
    if (what == TYPE_NAME || what == TYPE_GUEST)
    {
        snprintf(s_name, sizeof(s_name), "%s", what == TYPE_NAME ? VrPlayerName : VrGuestName[s_guest]);
        s_typingLen = (s32)strlen(s_name);
    }
    else if (what == TYPE_FACE)
    {
        s_faceTyped = gevrFaceOfSeat(onlineHasLocal() ? s_faceSeat : 0);
        snprintf(s_name, sizeof(s_name), "%s", gevrFaceName(s_faceTyped));
        s_typingLen = (s32)strlen(s_name);
    }
    else
    {
        s_typingLen = what == TYPE_ADDRESS ? s_addressLen : s_codeLen;
    }
    inputStartTextInput(onlineTypingBuf());
    inputTextPadDone();   /* the pads' B and the mouse as they are now: a press from here counts */
    inputTextClick();
}

/* the platform's picker for a seat's half (FACE's row with none set, the line-up's Photo:
 * Choose); the tick polls it (onlinePhotoPoll) */
static void onlinePhotoPick(s32 seat, s32 half)
{
    s_photoNote[0] = '\0';
    s_photoPickSeat = seat;
    if (gevrPhotoPickOpen()) s_photoPick = half + 1;
    else snprintf(s_photoNote, sizeof(s_photoNote), "No picture picker here.");
}
static void onlineStart(const OnlineRow *rows, s32 count, s32 cursor);   /* the START tab (below) */

/* A on a row (or a click on it) */
static void onlineChoose(const OnlineRow *r)
{
    if (r->dim)
    {
        mpwatchPlayBeep();
        return;
    }
    frontPanelChosenSound();
    if (r->id != ROW_FACES_DELETE) s_faceDeleteArm = 0;
    switch (r->id)
    {
        case ROW_PICK_COOP: onlineOpenSheet(ONLINE_COOP); break;
        case ROW_FACE_FACE: onlineOpenSheet(ONLINE_FACES); break;
        case ROW_FACES_NEW:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            if (gevrFaceNew(seat) >= 0)
            {
                vr_log("face: player %d made a new face, \"%s\"", seat + 1, gevrFaceName(gevrFaceOfSeat(seat)));
                s_sheet = ONLINE_FACE;   /* its photos next */
            }
            break;
        }
        case ROW_FACES_NAME: onlineBeginTyping(TYPE_FACE); break;
        case ROW_FACES_DELETE:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            const s32 face = gevrFaceOfSeat(seat);

            if (!s_faceDeleteArm)
            {
                s_faceDeleteArm = 1;   /* asked once: the next A deletes */
                vr_log("face: delete face %d? A again", face);
                break;
            }
            s_faceDeleteArm = 0;
            vr_log("face: player %d deleted face %d, \"%s\"", seat + 1, face, gevrFaceName(face));
            gevrFaceDelete(face);
            s_cursor[s_sheet] = 0;
            break;
        }
        case ROW_PICK_NAMES: onlineOpenSheet(ONLINE_NAMES); break;
        case ROW_PICK_PRACTICE: onlineOpenSheet(ONLINE_PRACTICE); break;
        case ROW_PICK_FACE: onlineOpenSheet(ONLINE_FACE); break;
        case ROW_FACE_SEAT:
            if (!onlineListOpenRow(r)) s_faceSeat = onlineCycle(s_faceSeat, 1, 4);
            break;
        case ROW_FACE_HANDS:
            if (!onlineListOpenRow(r)) onlineStep(r, 1);   /* every sleeve at once */
            break;
        case ROW_FACE_CHR:
        {
            /* every character at once, as Head and Outfit have theirs (owner, 2026-12-10: "the
             * character select list should go to a screen like head and outfit does so you can
             * see all and pick not cycle through list"); left and right still step the row */
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            frontFolderPortraitsLoad();
            onlineOpenSheet(ONLINE_CHARS);
            s_cursor[s_sheet] = onlineSeatChr(seat);
            vr_log("face: character page, %d characters", netCharacterCount());
            break;
        }
        case ROW_EDIT_LOOK: onlineBotLookOpen(s_editBot); break;   /* left and right still step it */
        case ROW_BOT_FACE: onlineBotLookOpen(-1); break;                /* and these */
        case ROW_FACE_HEAD:
        case ROW_FACE_OUTFIT:
        {
            /* the page of portraits, on the one chosen */
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            frontFolderPortraitsLoad();
            onlineOpenSheet(r->id == ROW_FACE_HEAD ? ONLINE_HEADS : ONLINE_OUTFITS);
            s_cursor[s_sheet] = r->id == ROW_FACE_HEAD ? VrMpHead[seat] : VrMpOutfit[seat];
            break;
        }
        case ROW_FACE_FRONT:
        case ROW_FACE_SIDE:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
            const s32 half = r->id == ROW_FACE_FRONT ? GEVR_PHOTO_FRONT : GEVR_PHOTO_SIDE;

            s_photoNote[0] = '\0';
            if (gevrFaceOfSeat(seat) < 0 && gevrFaceCount() >= GEVR_FACES)
            {
                /* a photo makes a face: no place for one */
                snprintf(s_photoNote, sizeof(s_photoNote), "All 10 faces are used: delete one in Face.");
                break;
            }
            if (gevrPhotoHas(seat, half))
            {
                /* Line up: the photo as it was lined up, to change it */
                s_photoHalf = half;
                if (gevrPhotoLineupOpenKept(seat, half))
                {
                    vr_log("face: lining up the %s photo again", half == GEVR_PHOTO_SIDE ? "side" : "front");
                    s_markNext = -1;
                    onlineOpenSheet(ONLINE_PHOTO);
                }
                break;
            }
            onlinePhotoPick(seat, half);
            break;
        }
        case ROW_PHOTO_MARK:
            /* GE32's: the whole picture in the box, then a click on each point in turn */
            gevrPhotoLineupGetFit(&s_markBefore);
            gevrPhotoLineupWhole();
            s_markNext = 0;
            frontPhotoLineupMarkStart();
            vr_log("face: marking the %s photo's points", s_photoHalf == GEVR_PHOTO_SIDE ? "side" : "front");
            break;
        case ROW_PHOTO_SIZE:
        case ROW_PHOTO_TURN:
        case ROW_PHOTO_MIRROR:
            onlineStep(r, 1);
            break;
        case ROW_PHOTO_CHOOSE:
            onlinePhotoPick(onlineHasLocal() ? s_faceSeat : 0, s_photoHalf);
            break;
        case ROW_FACE_REMOVE:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            gevrPhotoSet(seat, GEVR_PHOTO_FRONT, NULL, 0);
            gevrPhotoSet(seat, GEVR_PHOTO_SIDE, NULL, 0);
            vr_log("face: player %d's photos removed", seat + 1);
            s_cursor[s_sheet] = 0;
            break;
        }
        case ROW_PHOTO_KEEP:
        {
            const s32 seat = onlineHasLocal() ? s_faceSeat : 0;

            if (gevrPhotoLineupKeep(seat, s_photoHalf))
            {
                vr_log("face: player %d's %s photo kept", seat + 1, s_photoHalf == GEVR_PHOTO_SIDE ? "side" : "front");
                /* a photo is the Custom head's: the look wears it */
                if (VrMpHead[seat] != 0 && gevrLookBodyTakesHead(onlineSeatChr(seat), VrMpOutfit[seat])) onlineFaceSet(ONLINE_HEADS, 0);
            }
            else snprintf(s_photoNote, sizeof(s_photoNote), "Could not save the photo.");
            gevrPhotoLineupClose();
            frontLookPreviewHold(0, 0.0f);
            s_sheet = ONLINE_FACE;
            break;
        }
        case ROW_PHOTO_CANCEL:
            gevrPhotoLineupClose();
            frontLookPreviewHold(0, 0.0f);
            s_sheet = ONLINE_FACE;
            break;
        /* GoldenEye's Cheat Options page, the one cheat page (front.c gevrCheatRowsBuild) */
        case ROW_PRACTICE_CHEATS: gevrCheatsOpenFor(GEVR_CHEATS_PRACTICE); break;
        case ROW_PRACTICE + CFG_BOT_COUNT:
            /* A on Practice's Bots: GE32's BOTS page (left and right still count them) */
            onlineOpenSheet(ONLINE_BOTS);
            vr_log("bots: editor open, %d bots", (int)netBotEditorCount(s_back[ONLINE_BOTS] == ONLINE_PRACTICE));
            break;
        case ROW_HOST_CHEATS: gevrCheatsOpenFor(GEVR_CHEATS_HOST); break;
        case ROW_CUSTOM_GUNS:
        case ROW_PRACTICE_GUNS: onlineOpenSheet(ONLINE_WEAPONS); break;
        case ROW_BOT_LOOKS:
            gevrOnlineOpenBotEditor();
            break;
        case ROW_HOST_START: onlineStart(NULL, 0, 0); break;
        case ROW_HOST_CODE:
        {
            char link[96];

            gevrInviteLink(netGetLobbyCode(), link, sizeof(link));   /* the link, as v0.5.34's Copy Invite Link */
            inputCopyText(link);
            s_copiedFrames = 150;
            vr_log("coop: invite link %s copied", link);
            break;
        }
        case ROW_HOST_SETTINGS: gevrNativePauseOpenPanel(); break;
        case ROW_COOP_HERE:
            /* couch co-op: the join page (front.c), then the party's mission select */
            vr_log("coop: this screen");
            gevrOnlineFolderClose();
            s_handoff = GEVR_MPFOLDER_COUCH;
            break;
        case ROW_COOP_HOST:
            s_modeKept = VrMpMode;
            VrMpMode = NET_MODE_COOP;
            onlineOpenSheet(ONLINE_HOST);
            break;
        case ROW_HOST_MISSIONS:
            vr_log("coop: to the missions");
            gevrOnlineFolderClose();
            s_handoff = GEVR_MPFOLDER_MISSIONS;
            break;
        case ROW_HOST_STOP: onlineStopHosting(1); break;
        case ROW_STOPASK_STOP: onlineStopHosting(0); break;
        case ROW_STOPASK_KEEP:
            vr_log("coop: kept hosting");
            s_sheet = ONLINE_HOSTING;
            s_pointerRow = -1;
            break;
        case ROW_PLAYER + GEVR_PLAYER_FRIEND: gevrFriendAsk(s_partyWho); break;
        case ROW_PLAYER + GEVR_PLAYER_KICK:
            onlineOpenSheet(ONLINE_KICKASK);
            s_cursor[ONLINE_KICKASK] = 1;   /* on Keep Playing */
            break;
        case ROW_KICKASK_KICK:
            vr_log("coop: player %d kicked", (int)s_partyWho);
            netHostKickPlayer(s_partyWho);
            onlinePartyBack();
            break;
        case ROW_KICKASK_KEEP: onlineBack(); break;
        case ROW_JOINSTATUS: onlineJoinBusy("A on the join page"); break;
        case ROW_GUEST:
        case ROW_GUEST + 1:
        case ROW_GUEST_LAST:
            s_guest = r->id - ROW_GUEST;
            onlineBeginTyping(TYPE_GUEST);
            break;
        case ROW_PICK_ONLINE:
            onlineOpenSheet(ONLINE_MAIN);
            vr_log("online: folder open");   /* Online's pages, as a restart or an invite opens them */
            break;
        case ROW_PICK_LOCAL:
            /* the join page (front.c): who plays on this screen */
            vr_log("multiplayer: local");
            gevrOnlineFolderClose();
            s_handoff = GEVR_MPFOLDER_LOCAL;
            break;
        case ROW_QUICKPLAY: gevrOnlineQuickPlay(); break;
        case ROW_HOST: s_modeKept = -1; onlineOpenSheet(ONLINE_HOST); break;
        case ROW_FAVORITES: onlineOpenSheet(ONLINE_FAVORITES); break;
        case ROW_LIST: onlineOpenSheet(ONLINE_LIST); break;
        case ROW_CODE: onlineOpenSheet(ONLINE_CODE); break;
        case ROW_VOICE: onlineOpenSheet(ONLINE_VOICE); break;
        case ROW_NAME: onlineBeginTyping(TYPE_NAME); break;
        case ROW_CODEVALUE: onlineBeginTyping(TYPE_CODE); break;
        case ROW_LAN: onlineOpenSheet(ONLINE_LAN); break;
        case ROW_ADDRESS: onlineOpenSheet(ONLINE_ADDRESS); break;
        case ROW_ADDRVALUE: onlineBeginTyping(TYPE_ADDRESS); break;
        case ROW_ADDRJOIN:
        case ROW_ADDRWATCH:
            gevrOnlineJoinAddress(s_address, r->id == ROW_ADDRWATCH);
            break;
        case ROW_CANCEL: gevrOnlineCancel(); break;
        case ROW_REFRESH: gevrOnlineListRefresh(); break;
        case ROW_MORE:
            /* the next page, the first after the last; the cursor on its first item */
            s_page[s_sheet] = (s_page[s_sheet] + 1) % (s_pages[s_sheet] > 1 ? s_pages[s_sheet] : 1);
            s_cursor[s_sheet] = s_pageTop[s_sheet];
            s_pointerRow = -1;
            vr_log("online: page %d of %d", (int)s_page[s_sheet] + 1, (int)s_pages[s_sheet]);
            break;
        case ROW_JOINAS_PLAY:
        case ROW_JOINAS_WATCH:
        {
            GevrOnlineGame g;
            const s32 at = onlineJoinAsFind(&g);
            const s32 watch = r->id == ROW_JOINAS_WATCH;

            if (gevrOnlineJoining()) onlineJoinBusy(watch ? "watch" : "join");
            else if (at < 0 || !(watch ? g.canWatch : g.canJoin)) mpwatchPlayBeep();
            else
            {
                s_sheet = s_back[ONLINE_JOINAS];   /* the list says how the join goes, B cancels it there */
                if (s_joinAsLan) gevrOnlineLanJoin(at, watch);
                else gevrOnlineJoinGame(at, watch);
            }
            break;
        }
        case ROW_JOIN:
        case ROW_WATCH:
            gevrOnlineJoinCode(s_code, r->id == ROW_WATCH);
            break;
        default:
            if (r->id >= ROW_CHOICE)
            {
                onlineListPick(r->id - ROW_CHOICE);
            }
            else if (onlineListHas(r->id))
            {
                onlineListOpen(r->id);   /* every choice at once */
            }
            else if (onlineLevelHas(r->id))
            {
                onlineLevelsOpen(r->id);   /* the photo grid */
            }
            else if (r->id >= ROW_PARTY && r->id < ROW_PARTY + 8)
            {
                s_partyWho = r->id - ROW_PARTY;
                s_partyOccupant = netSlotOccupant(s_partyWho);
                onlineOpenSheet(ONLINE_PLAYERS);
            }
            else if (r->id >= ROW_BOT && r->id < ROW_BOT + 7)
            {
                s_editBot = r->id - ROW_BOT;
                onlineOpenSheet(ONLINE_EDITBOT);
                vr_log("bots: edit bot %d", (int)(s_editBot + 1));
            }
            else if (r->id >= 0 && r->id < ROW_QUICKPLAY)
            {
                GevrOnlineGame g;

                if (gevrOnlineJoining()) onlineJoinBusy("join");   /* one join at a time */
                else if (!gevrOnlineGameGet(r->id, &g)) mpwatchPlayBeep();
                else if (g.watchOnly && g.canWatch) gevrOnlineJoinGame(r->id, 1);   /* VR players only: watched */
                else if (g.canWatch) onlineJoinAsOpen(&g, 0);   /* Play or Watch; Play dimmed in a full game */
                else if (g.canJoin) gevrOnlineJoinGame(r->id, 0);
                else mpwatchPlayBeep();
            }
            else if (r->id >= ROW_FAV)
            {
                onlineStep(r, 1);   /* a favorite marked or not */
            }
            else if (r->id >= ROW_RECENT)
            {
                char server[ONLINE_ADDRESS_MAX];

                if (gevrOnlineRecentGet(r->id - ROW_RECENT, server, sizeof(server)))
                {
                    snprintf(s_address, sizeof(s_address), "%s", server);
                    s_addressLen = (s32)strlen(s_address);
                    gevrOnlineJoinAddress(s_address, 0);
                }
            }
            else if (r->id >= ROW_LANGAME)
            {
                GevrOnlineGame g;

                if (gevrOnlineJoining()) onlineJoinBusy("join");
                else if (!gevrOnlineLanGet(r->id - ROW_LANGAME, &g)) mpwatchPlayBeep();
                else if (g.watchOnly && g.canWatch) gevrOnlineLanJoin(r->id - ROW_LANGAME, 1);
                else if (g.canWatch) onlineJoinAsOpen(&g, 1);
                else if (g.canJoin) gevrOnlineLanJoin(r->id - ROW_LANGAME, 0);
                else mpwatchPlayBeep();
            }
            else if (r->id == ROW_FACES_NONE || (r->id >= ROW_FACES_ITEM && r->id <= ROW_FACES_ITEM_LAST))
            {
                /* a saved face worn (its look on the seat too), or none: back on FACE */
                const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
                const s32 face = r->id == ROW_FACES_NONE ? -1 : r->id - ROW_FACES_ITEM;

                gevrFaceChoose(seat, face);
                vrSyncGuestSeatConfigs();   /* a guest's seat takes the face's character */
                vr_log("face: player %d wears %s", seat + 1, face >= 0 ? gevrFaceName(face) : "no face");
                s_sheet = ONLINE_FACE;
            }
            else if (!onlineListOpenRow(r))
            {
                onlineStep(r, 1);   /* A on a value of two steps it, as the original folder's A */
            }
            break;
    }
}

/* the START tab: the sheet's own action (Host, Play; Forget the recent server the cursor is on) */
static void onlineStart(const OnlineRow *rows, s32 count, s32 cursor)
{
    if (s_sheet == ONLINE_HOSTING || s_sheet == ONLINE_PLAYERS)
    {
        /* the party's mission select (front.c): the host drives it, the others follow */
        frontPanelChosenSound();
        vr_log("coop: to the missions");
        gevrOnlineFolderClose();
        s_handoff = GEVR_MPFOLDER_MISSIONS;
        return;
    }
    if (s_sheet == ONLINE_PRACTICE && onlinePracticeHorde() && !gevrOnlineJoining())
    {
        /* solo Horde, on this machine: into the run's setup break (vr_menus.cpp gevrOnlineHordeSolo) */
        frontPanelChosenSound();
        vr_log("horde: solo start%s", onlineHordeHouseOn() ? " in your house" : "");
        if (!gevrOnlineHordeSolo()) mpwatchPlayBeep();
        return;
    }
    if (s_sheet == ONLINE_PRACTICE && !gevrOnlineJoining())
    {
        /* hosted on this machine, into the match (the folder closes on the session) */
        frontPanelChosenSound();
        vr_log("practice: start");
        if (!gevrOnlinePractice()) mpwatchPlayBeep();
        return;
    }
    if (s_sheet == ONLINE_HOST && !gevrOnlineJoining())
    {
        s_modeKept = -1;
        frontPanelChosenSound();
        vr_log("online: host (mode %d)", VrMpMode);
        s_hostedCoop = VrMpMode == NET_MODE_COOP;
        gevrOnlineHost();
        return;
    }
    if (s_sheet == ONLINE_ADDRESS && cursor < count && rows[cursor].id >= ROW_RECENT)
    {
        frontPanelChosenSound();
        gevrOnlineRecentForget(rows[cursor].id - ROW_RECENT);
        return;
    }
    mpwatchPlayBeep();
}

/* B or PREVIOUS: a join under way cancelled first, then back to the sheet this one
 * came from, out of the folder (-1) from Multiplayer's first page */
/* the picker answered: the picture to the line-up page, or why not on FACE's info line */
static void onlinePhotoPoll(void)
{
    char path[512];
    const s32 r = gevrPhotoPickPoll(path, sizeof(path));

    if (r == 0) return;
    s_photoHalf = s_photoPick - 1;
    s_photoPick = 0;
    if (r == -2)
    {
        vr_log("face: the picker could not open");
        snprintf(s_photoNote, sizeof(s_photoNote), "Click the page, then choose again.");
        return;
    }
    if (r < 0)
    {
        vr_log("face: no picture chosen");
        return;
    }
    /* a picker can answer late (the web reads the file after it is chosen): by then the
     * player may have left FACE (or the line-up it was opened from) or turned to another
     * seat, whose photo Keep would replace */
    if (!s_open || (s_sheet != ONLINE_FACE && s_sheet != ONLINE_PHOTO) || (onlineHasLocal() ? s_faceSeat : 0) != s_photoPickSeat)
    {
        vr_log("face: the picture came after its FACE page was left; not used");
        return;
    }
    gevrPhotoLineupFor(s_photoPickSeat, s_photoHalf);
    if (!gevrPhotoLineupOpen(path))
    {
        snprintf(s_photoNote, sizeof(s_photoNote), "That is not a picture this reads (JPEG, PNG).");
        return;
    }
    vr_log("face: lining up the %s photo", s_photoHalf == GEVR_PHOTO_SIDE ? "side" : "front");
    if (s_sheet != ONLINE_PHOTO) onlineOpenSheet(ONLINE_PHOTO);
    /* a new picture: its points marked at once (GE32's) */
    gevrPhotoLineupGetFit(&s_markBefore);
    gevrPhotoLineupWhole();
    s_markNext = 0;
    frontPhotoLineupMarkStart();
}

static s32 onlineBack(void)
{
    mpwatchPlayBeep();
    if (s_sheet == ONLINE_PHOTO && s_markNext >= 0)
    {
        /* marking stopped: the fit as it was */
        gevrPhotoLineupSetFit(&s_markBefore);
        s_markNext = -1;
        vr_log("face: marking stopped");
        return 0;
    }
    if (s_sheet == ONLINE_PHOTO)
    {
        /* left unchanged (Done keeps it) */
        gevrPhotoLineupClose();
        frontLookPreviewHold(0, 0.0f);
        s_photoPickSeat = -1;
    }
    if (s_sheet == ONLINE_FACE) s_photoPickSeat = -1;   /* FACE left: as the folder's close */
    if (s_sheet == ONLINE_FACES && s_faceDeleteArm)
    {
        s_faceDeleteArm = 0;   /* B after Delete face: kept */
        return 0;
    }
    if (s_sheet == ONLINE_HOST) onlineModeBack();
    if (gevrOnlineJoining() && (s_sheet == ONLINE_MAIN || s_sheet == ONLINE_COOP || s_sheet == ONLINE_JOINING)) gevrOnlineCancel();
    else if (s_back[s_sheet] >= 0) s_sheet = s_back[s_sheet];
    else if (s_sheet == ONLINE_HOSTING)
    {
        /* the hosting stops, back on the Coop Campaign page it began on (asked first with
         * anyone in). Not the folders: a folder chosen there was this page again, a loop */
        onlineStopHosting(1);
        return 0;
    }
    else
    {
        gevrOnlineFolderClose();
        return -1;
    }
    frontPointerHold(0);
    s_pointerRow = -1;
    return 0;
}

/* the row being typed into, on the sheet's rows (-1: none shown) */
static s32 onlineTypingRow(const OnlineRow *rows, s32 count)
{
    const s32 id = s_typing == TYPE_NAME  ? ROW_NAME
                 : s_typing == TYPE_GUEST ? ROW_GUEST + s_guest
                 : s_typing == TYPE_FACE  ? ROW_FACES_NAME
                 : s_typing == TYPE_CODE  ? ROW_CODEVALUE
                                          : ROW_ADDRVALUE;
    s32 i;

    for (i = 0; i < count; i++)
    {
        if (rows[i].id == id) return i;
    }
    return -1;
}

static s32 onlineFolderTick(void);

/* Every frame while the folder is open (front.c interface_menu0E_mpoptions):
 * GEVR_MPFOLDER_STAY, _OUT (PREVIOUS out of Multiplayer), _MATCH (into a match),
 * _LOCAL or _COUCH (the join page, for versus or co-op on this screen) */
/*
 * The HEAD and OUTFIT pages: a portrait each, the first the player's own
 * (Custom: GoldenEye's "?" until a photo); left and right move along, up and down a row, "More" (or
 * moving past the page) the next page; A or a click wears it.
 */
#define ONLINE_GRID_COLS 8
#define ONLINE_GRID_PAGE 24
/* the seat's character (VrMpChr, players 2 to 4's VrGuestChr) */
static s32 onlineSeatChr(s32 seat)
{
    const s32 chr = seat == 0 ? VrMpChr : VrGuestChr[seat - 1];

    return chr >= 0 && chr < netCharacterCount() ? chr : 0;
}

/*
 * A bot's Look page, or All looks' (bot -1), built from what the row steps through (As All
 * looks, the characters, the saved faces; All looks': their own characters, the saved
 * faces), not by stepping it: nothing changes until a portrait is picked, and B leaves it
 * as it was. A saved face shows its character's portrait. All looks' (owner, 2026-12-10:
 * "cycling through them without knowing what the choices are sucks") is every bot's, so
 * while bots have looks of their own its first is Mixed, the one it is on: picked, nothing
 * changes.
 */
static void onlineBotLookOpen(s32 bot)
{
    extern int VrMpBotFace;
    const s32 chars = netCharacterCount() < 64 ? netCharacterCount() : 64;
    s32 n = 0;
    s32 now;
    s32 f;
    s32 chr;
    s32 outfit;
    s32 head;

    s_lookFor = bot;
    if (bot >= 0)
    {
        now = netBotLook(bot);
        s_lookVals[n] = 0;   /* as All looks */
        s_lookPics[n++] = -1;
        for (f = 0; f < chars; f++)
        {
            s_lookVals[n] = 100 + f;
            s_lookPics[n++] = (s16)f;
        }
    }
    else
    {
        now = netBotsLookMixed(netBotEditorCount(s_back[ONLINE_BOTS] == ONLINE_PRACTICE)) ? -2
            : netBotFaceUsable(VrMpBotFace - 1) ? VrMpBotFace - 1 : -1;
        if (now == -2)
        {
            s_lookVals[n] = -2;   /* Mixed */
            s_lookPics[n++] = -1;
        }
        s_lookVals[n] = -1;   /* their own characters */
        s_lookPics[n++] = -1;
    }
    for (f = 0; f < GEVR_FACES; f++)
    {
        if (!netBotFaceUsable(f)) continue;
        s_lookVals[n] = bot >= 0 ? 1 + f : f;
        s_lookPics[n++] = (s16)(gevrFaceLook(f, &chr, &outfit, &head) && chr >= 0 && chr < chars ? chr : -1);
    }
    s_lookCount = n;
    s_lookChosen = 0;
    for (f = 0; f < n; f++)
    {
        if (s_lookVals[f] == now) s_lookChosen = f;
    }
    frontFolderPortraitsLoad();
    onlineOpenSheet(ONLINE_BOTLOOK);
    s_cursor[ONLINE_BOTLOOK] = s_lookChosen;
    if (bot >= 0) vr_log("bots: bot %d's look page, %d looks", (int)(bot + 1), (int)n);
    else vr_log("bots: all looks page, %d looks, on %s", (int)n, now == -2 ? "Mixed" : netBotsFaceName());
}

/* a portrait's name on the Look page */
static const char *onlineBotLookName(s32 i)
{
    static char name[48];
    const s32 v = i >= 0 && i < s_lookCount ? s_lookVals[i] : 0;
    const s32 face = s_lookFor >= 0 ? (v >= 1 && v < 100 ? v - 1 : -1) : v;

    if (s_lookFor >= 0 && v >= 100) return netCharacterName(v - 100);
    if (s_lookFor >= 0 && v == 0) return "As All looks";
    if (s_lookFor < 0 && v == -2) return "Mixed: each bot its own";
    if (s_lookFor < 0 && v == -1) return "Their own characters";
    snprintf(name, sizeof(name), "%s (saved face)", face >= 0 ? gevrFaceName(face) : "");
    return name;
}

/* picked: the bot takes it, or every bot (Mixed: nothing changes); saved */
static void onlineBotLookPick(s32 i)
{
    const s32 v = i >= 0 && i < s_lookCount ? s_lookVals[i] : -3;

    if (s_lookFor >= 0)
    {
        if (netBotLookSet(s_lookFor, v)) vr_log("bots: bot %d look %s", (int)(s_lookFor + 1), netBotLookName(s_lookFor));
    }
    else if (v == -2) vr_log("bots: all looks left mixed");
    else if (v >= -1 && netHostSetBotsFace(v)) vr_log("bots: all looks %s", netBotsFaceName());
    vrSettingsSave();
}

/* the portrait pages: Head and Outfit (their first, the player's Custom one), Character, the bots' Look */
static s32 onlineGridCount(void)
{
    if (s_sheet == ONLINE_CHARS) return netCharacterCount() < 64 ? netCharacterCount() : 64;
    if (s_sheet == ONLINE_BOTLOOK) return s_lookCount;
    return 1 + (s_sheet == ONLINE_HEADS ? gevrLookHeadCount() : gevrLookOutfitCount());
}

static s32 onlineGridTick(void)
{
    const s32 count = onlineGridCount();
    s32 cursor = s_cursor[s_sheet];
    s32 result = 0;
    s32 dx = 0;
    s32 dy = 0;
    s32 id;
    s32 click;

    if (cursor < 0 || cursor >= count) cursor = 0;
    if (frontPanelPointer(0, &id, &click))
    {
        if (id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + count && id - FRONT_HIT_ROW != cursor)
        {
            cursor = id - FRONT_HIT_ROW;
            mpwatchPlayBeep();
        }
        if (click)
        {
            if (id == FRONT_HIT_BACK) result = -1;
            else if (id == FRONT_HIT_DOWN)
            {
                cursor = (cursor / ONLINE_GRID_PAGE + 1) * ONLINE_GRID_PAGE;
                if (cursor >= count) cursor = 0;
                mpwatchPlayBeep();
            }
            else if (id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + count) result = 1;
        }
    }
    else result = frontPanelPad(0, &dx, &dy);
    if (dy == 0) dy = frontPanelWheel(0);   /* the wheel: a row of portraits up or down */
    if (dx != 0)
    {
        cursor = onlineCycle(cursor, dx, count);
        mpwatchPlayBeep();
    }
    if (dy != 0)
    {
        cursor += dy * ONLINE_GRID_COLS;
        if (cursor < 0) cursor = count - 1;
        if (cursor >= count) cursor = dy > 0 ? 0 : count - 1;
        mpwatchPlayBeep();
    }
    s_cursor[s_sheet] = cursor;
    if (result < 0) return onlineBack();
    if (result > 0)
    {
        frontPanelChosenSound();
        if (s_sheet == ONLINE_CHARS) onlineFaceChr(cursor);
        else if (s_sheet == ONLINE_BOTLOOK) onlineBotLookPick(cursor);
        else onlineFaceSet(s_sheet, cursor);
        return onlineBack();
    }
    return 0;
}

static Gfx *onlineGridDraw(Gfx *DL)
{
    s16 chrs[1 + 64];
    const s32 count = onlineGridCount();
    const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
    const s32 heads = s_sheet == ONLINE_HEADS;
    const s32 cursor = s_cursor[s_sheet];
    char label[48];
    s32 i;

    if (s_sheet == ONLINE_CHARS)
    {
        /* netCharacterName's order is mp_chr_setup's: entry i is character i's portrait */
        for (i = 0; i < count; i++) chrs[i] = (s16)i;
        return frontFolderGridDraw(DL, "Character", chrs, count, cursor, onlineSeatChr(seat), netCharacterName(cursor));
    }
    if (s_sheet == ONLINE_BOTLOOK)
    {
        if (s_lookFor >= 0) snprintf(label, sizeof(label), "Bot %d's Look", (int)(s_lookFor + 1));
        return frontFolderGridDraw(DL, s_lookFor >= 0 ? label : "All looks", s_lookPics, count, cursor, s_lookChosen,
                                   onlineBotLookName(cursor));
    }
    snprintf(label, sizeof(label), "%s", heads ? gevrLookHeadName(cursor) : gevrLookOutfitName(cursor));
    /* the first, the player's Custom one: GoldenEye's "?" until a photo is theirs (6b) */
    chrs[0] = (s16)(heads ? -2 - seat : -1);   /* the Head grid's: the seat's front photo, when set */
    for (i = 1; i < count && i < (s32)(sizeof(chrs) / sizeof(chrs[0])); i++)
        chrs[i] = (s16)(heads ? gevrLookHeadPhoto(i) : gevrLookOutfitPhoto(i));
    return frontFolderGridDraw(DL, heads ? "Head" : "Outfit", chrs, count, cursor,
                               heads ? VrMpHead[seat] : VrMpOutfit[seat],
                               label);
}

s32 gevrOnlineFolderTick(void)
{
    s32 r = onlineFolderTick();

    if (!s_open && s_handoff != GEVR_MPFOLDER_STAY)
    {
        r = s_handoff;
        s_handoff = GEVR_MPFOLDER_STAY;
    }
    return r;
}

/* A join under way has the folder: its own page, from whichever page began it (a list, a
 * code, an address, Quick Play, an invite), until it reaches the match (the folder closes) or
 * ends (back to that page, which shows the join's last word) */
static void onlineJoinPage(void)
{
    const s32 joining = gevrOnlineJoining();

    if (joining && s_sheet != ONLINE_JOINING && s_typing == TYPE_NONE)
    {
        s_joinFrom = s_sheet;
        s_sheet = ONLINE_JOINING;
        s_cursor[ONLINE_JOINING] = 0;   /* not on Cancel: A pressed again (it seemed to do nothing) keeps the join */
        s_pointerRow = -1;
        vr_log("online: join page up (from page %d)", (int)s_joinFrom);
    }
    else if (!joining && s_sheet == ONLINE_JOINING)
    {
        s_sheet = s_joinFrom >= 0 && s_joinFrom != ONLINE_JOINING ? s_joinFrom : ONLINE_MAIN;
        s_pointerRow = -1;
        vr_log("online: join page down: %s", gevrOnlineMessage()[0] ? gevrOnlineMessage() : "the join ended");
    }
}

/* the page's rows as front.h's number: a listed game by its name, a player's row as theirs (the
 * lines that only say how a join goes change by themselves) */
static u32 onlineRowsKey(const OnlineRow *rows, s32 count)
{
    u32 key = frontRowsKey(0, s_sheet, NULL);
    s32 i;

    for (i = 0; i < count; i++)
    {
        const s32 who = rows[i].id - ROW_PARTY;
        const s32 game = (rows[i].id >= 0 && rows[i].id < ROW_QUICKPLAY) || (rows[i].id >= ROW_LANGAME && rows[i].id < ROW_RECENT);

        key = frontRowsKey(key, rows[i].id, game ? rows[i].label : NULL);
        if (who >= 0 && who < 8) key = frontRowsKey(key, (s32)netSlotOccupant(who), NULL);
    }
    return key;
}

static s32 onlineFolderTick(void)
{
    OnlineRow rows[ONLINE_ROWS];
    const char *start;
    char info[96];
    s32 count;
    s32 total;
    s32 cursor;
    s32 result;
    s32 dx;
    s32 dy;
    s32 id;
    s32 click;
    s32 stepped = 0;   /* a click on a value's arrows (FRONT_HIT_STEP) */
    s32 scrollBy;      /* the wheel or a scroll arrow's click: the list's rows (front.c frontFolderScrollBy) */
    s32 lit;

    if (!s_open) return -1;
    if (s_copiedFrames > 0) s_copiedFrames--;
    if (gevrOnlineInSession() && !s_hosting)
    {
        /* hosting or joined: the lobby, the match or the party's menus take over */
        gevrOnlineFolderClose();
        return 1;
    }
    {
        s32 show = gevrOnlineTakeShow();

        if (show != 0) onlineModeBack(), s_sheet = ONLINE_MAIN;   /* a join an invite or a link began: the join page says how it goes */
    }
    onlineJoinPage();
    if (s_sheet == ONLINE_LIST) gevrOnlineListTick();
    /* the player whose page it is left (another may be in their place) */
    if ((s_sheet == ONLINE_PLAYERS || s_sheet == ONLINE_KICKASK) && (netSlotOccupant(s_partyWho) != s_partyOccupant
                                                                      || (s_sheet == ONLINE_KICKASK && !netHostCanKickPlayer(s_partyWho))))
        onlinePartyBack();
    if (s_typing != TYPE_NONE)
    {
        char *buf = onlineTypingBuf();
        const u32 size = s_typing == TYPE_CODE ? 13 : s_typing == TYPE_ADDRESS ? sizeof(s_address) : sizeof(s_name);
        /* an address takes ':' '[' ']' '-' too: any printable character */
        s32 r = inputTextHandler(buf, size, &s_typingLen, s_typing != TYPE_ADDRESS);

        if (s_typing == TYPE_CODE)
        {
            char *c;

            for (c = s_code; *c; c++)
            {
                if (*c >= 'a' && *c <= 'z') *c -= 'a' - 'A';
            }
            s_codeLen = s_typingLen;
        }
        if (s_typing == TYPE_ADDRESS) s_addressLen = s_typingLen;
        /* a pad's B or Back ends the typing (what is typed stays): an SDL pad's buttons
         * reach nothing else while a box takes text, and a headset or a pad alone has
         * no Escape. The mouse's click is read the same way (the menu pointer's is A) */
        const s32 padDone = inputTextPadDone();
        const s32 mouseClick = inputTextClick();

        if (r == 0 && (padDone || joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))) r = -1;   /* a headset's B */
        if (r == 0 && frontPanelPointer(0, &id, &click) && (click || mouseClick))
        {
            /* the pointer: on the row typed into, the keyboard up again; PREVIOUS ends
             * the typing and goes back; anywhere else ends it */
            count = onlineRows(s_sheet, rows, &start, info, sizeof(info));
            if (id >= 0 && id == FRONT_HIT_ROW + onlineTypingRow(rows, count))
            {
                inputStartTextInput(onlineTypingBuf());
                return 0;
            }
            onlineStopTyping();
            return id == FRONT_HIT_BACK ? onlineBack() : 0;
        }
        if (r != 0)
        {
            const s32 was = s_typing;

            onlineStopTyping();
            /* Return on the code or the address: Join */
            if (r > 0 && was == TYPE_CODE && s_code[0]) gevrOnlineJoinCode(s_code, 0);
            if (r > 0 && was == TYPE_ADDRESS && s_address[0]) gevrOnlineJoinAddress(s_address, 0);
        }
        return 0;
    }

    if (s_typedHeld)
    {
        /* the key that ended the typing, still down: not a choice on the row (Return
         * would open the box again) */
        if (joyGetButtons(PLAYER_1, A_BUTTON | START_BUTTON | B_BUTTON | Z_TRIG)) return 0;
        s_typedHeld = 0;
    }
    if (s_photoPick) onlinePhotoPoll();
    if (s_sheet == ONLINE_HEADS || s_sheet == ONLINE_OUTFITS || s_sheet == ONLINE_CHARS || s_sheet == ONLINE_BOTLOOK)
        return onlineGridTick();
    if (s_sheet == ONLINE_LEVELS) return onlineLevelsTick();
    count = onlineRows(s_sheet, rows, &start, info, sizeof(info));
    total = count + (start != NULL);
    cursor = onlinePartyCursor(rows, count, s_cursor[s_sheet]);
    if (cursor >= total) cursor = total - 1;
    if (cursor < s_readRows) cursor = s_readRows;
    lit = cursor;

    result = 0;
    dx = 0;
    dy = 0;
    scrollBy = frontPanelWheel(0);
    const s32 pointing = frontPanelPointer(0, &id, &click);
    const s32 still = frontPointerStill(0);   /* after it: a call takes the pointer's "moved" */
    if (pointing)
    {
        if (id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + s_readRows) id = -1;   /* a line that is only read */
        if (still && !(click && inputMenuClickHeld()) && ((id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + count) || (id >= FRONT_HIT_STEP && id < FRONT_HIT_STEP + 2 * count)))
            id = FRONT_HIT_ROW + (cursor < count ? cursor : 0);
        /* the pointer: over a row it moves the band there, a click chooses */
        if (id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + count && id - FRONT_HIT_ROW != cursor)
        {
            cursor = id - FRONT_HIT_ROW;
            if (cursor != s_pointerRow) mpwatchPlayBeep();
            s_pointerRow = cursor;
        }
        if (id >= FRONT_HIT_STEP && id < FRONT_HIT_STEP + 2 * count)
        {
            /* a "< 88 >" value's arrows: its row, and a click steps it */
            cursor = (id - FRONT_HIT_STEP) / 2;
            s_pointerRow = cursor;
            if (click)
            {
                dx = (id - FRONT_HIT_STEP) & 1 ? 1 : -1;
                stepped = 1;
                click = 0;
            }
        }
        if (click)
        {
            if (id == FRONT_HIT_BACK) result = -1;
            else if (id == FRONT_HIT_UP || id == FRONT_HIT_DOWN) scrollBy = id == FRONT_HIT_UP ? -1 : 1;
            else if (id == FRONT_HIT_OK && start != NULL)
            {
                /* the tab: the sheet's action, on the row the band is on (Watch that game) */
                s_cursor[s_sheet] = cursor;
                onlineStart(rows, count, cursor);
                return 0;
            }
            else if (id >= FRONT_HIT_ROW && id < FRONT_HIT_ROW + count) result = 1;
        }
    }
    else
    {
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON) && start != NULL)
        {
            s_cursor[s_sheet] = cursor;
            onlineStart(rows, count, cursor);
            return 0;
        }
        result = frontPanelPad(0, &dx, &dy);
    }
    if (result >= 0 && frontRowsMoved(0, onlineRowsKey(rows, count)))
    {
        /* a game or a player came or went since the page was drawn */
        cursor = lit;
        result = dx = 0;
    }
    if (s_sheet == ONLINE_FACE) frontLookPreviewInput();   /* L, R or a drag turn the figure */
    if (s_sheet == ONLINE_PHOTO)
    {
        const u16 dpad = L_JPAD | R_JPAD | U_JPAD | D_JPAD | L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS;
        f32 u;
        f32 v;

        if (frontPhotoLineupInput(s_markNext >= 0, &u, &v) && s_markNext >= 0)
        {
            /* a point placed where the box was clicked: on the picture */
            f32 pu;
            f32 pv;

            gevrPhotoLineupCutToPicture(u, v, &pu, &pv);
            frontPanelChosenSound();
            if (gevrPhotoLineupMark(s_markNext, pu, pv) || s_markNext + 1 >= gevrPhotoMarkCount(s_photoHalf))
            {
                s_markNext = -1;
                vr_log("face: the %s photo's points marked", s_photoHalf == GEVR_PHOTO_SIDE ? "side" : "front");
            }
            else s_markNext++;
        }
        if (s_markNext >= 0)
        {
            /* marking: A and the stick are the cross's; B stops it */
            if (result > 0) result = 0;
            dx = 0;
            dy = 0;
        }
        else if (!joyGetButtons(PLAYER_1, dpad) && !stepped)
        {
            /* the stick moves the picture, not the rows (the d-pad steps them) */
            dx = 0;
            dy = 0;
        }
        else if (cursor < count && (rows[cursor].id == ROW_PHOTO_SIZE || rows[cursor].id == ROW_PHOTO_TURN)
                 && joyGetButtons(PLAYER_1, L_JPAD | R_JPAD | L_CBUTTONS | R_CBUTTONS))
        {
            /* held left or right on Size or Turn: on after a moment, as a held stick steps rows */
            if (++s_photoStepHeld > 18 && (s_photoStepHeld - 18) % 3 == 0)
                dx = joyGetButtons(PLAYER_1, R_JPAD | R_CBUTTONS) ? 1 : -1;
        }
        if (!joyGetButtons(PLAYER_1, L_JPAD | R_JPAD | L_CBUTTONS | R_CBUTTONS)) s_photoStepHeld = 0;
    }
    if (result < 0) return onlineBack();
    if (scrollBy != 0)
    {
        /* the list scrolls (owner, 2026-12-10: "the mouse wheel should let you scroll the list
         * too"), the cursor kept on a row in view */
        const s32 was = cursor;

        cursor = frontFolderScrollBy(scrollBy, cursor, count);
        if (cursor != was) mpwatchPlayBeep();
        s_pointerRow = -1;
    }
    if (dy != 0 && total > 0)
    {
        cursor = onlineCycle(cursor, dy, total);
        if (cursor < s_readRows) cursor = dy < 0 ? total - 1 : s_readRows;
        mpwatchPlayBeep();
    }
    if (dx != 0 && cursor < count)
    {
        if (onlineStep(&rows[cursor], dx)) mpwatchPlayBeep();
    }
    s_cursor[s_sheet] = cursor;
    if (s_sheet == ONLINE_HOSTING)
    {
        s_partyCursor = cursor;
        s_partyRow = cursor < count ? rows[cursor].id : 0;
    }
    if (result > 0)
    {
        if (cursor >= count) onlineStart(rows, count, cursor);
        else onlineChoose(&rows[cursor]);
    }
    return 0;
}

/* FACE's figure: right of its rows (which stop at 0xFC: the values fit before it), to the
 * paper's edge, the bottom 170 lines of the screen; its scale is the box's height. Head to
 * hips it is some 112 lines wide, so it covers neither the values nor the tabs */
#define FACE_ROWS_RIGHT 0xFC
#define LOOK_BOX_LEFT   0xFE
#define LOOK_BOX_RIGHT  0x172
#define LOOK_BOX_HEIGHT 0xAA
/* the line-up's: the photo's box beside the rows, the figure's beside it */
#define PHOTO_BOX_LEFT   0xA8
#define PHOTO_BOX_TOP    0x76
#define PHOTO_BOX_SIZE   0x78
#define PHOTO_VIEW_LEFT  0x124
#define PHOTO_VIEW_TOP   0x6E
#define PHOTO_VIEW_BOTTOM 0xF6
#define PHOTO_VIEW_RIGHT 0x17A
#define PHOTO_HOLD_FRONT 20.0f    /* degrees from facing the player (GE32's faces them; the owner's a little off) */
#define PHOTO_HOLD_SIDE  90.0f    /* in profile, facing left as the side photo does */

/* Hosting: the co-op party's lobby, the players in the lobby's table */
static Gfx *onlinePartyDraw(Gfx *DL, const char *title, const OnlineRow *rows, const FrontOptionRow *shown, s32 count, s32 cursor,
                            const char *start, const char *status, const char *info)
{
    static char pings[8][12];
    FrontTableRow cells[ONLINE_ROWS];
    s32 pinned = count;
    s32 i;

    memset(cells, 0, sizeof(cells));
    for (i = 0; i < count; i++)
    {
        const s32 who = rows[i].id - ROW_PARTY;

        if (who < 0 || who >= 8) continue;
        if (i < pinned) pinned = i;
        gevrLobbyPlayerCells(who, &cells[i], pings[who], sizeof(pings[who]));
    }
    frontFolderInfoAbove(status);
    return frontFolderTableDraw(DL, title, &g_LobbyTableHead, shown, cells, count, pinned, cursor, start, 0, info);
}

/* its lit line's hint */
static const char *onlinePartyHint(const OnlineRow *r)
{
    if (r == NULL) return "{B}: Stop hosting";
    if (r->id >= ROW_PARTY && r->id < ROW_PARTY + 8)
    {
        const char *say = gevrLobbyPlayerHint(r->id - ROW_PARTY, 1, 1);

        return say != NULL ? say : "{A}: Open   {B}: Stop hosting";
    }
    switch (r->id)
    {
        case ROW_HOST_CODE: return r->dim ? "No code: only your network finds this game" : "{A}: Copy a link that joins this game";
        case ROW_FACES: return "Players' photo faces, for everyone in your game.";
        case ROW_DROP_WEAPON: return "Drop your held weapon with its loaded ammo for teammates.";
        case ROW_HOST_STOP: return "{A}: Choose   {B}: Stop hosting";
        default: return "{A}: Open   {B}: Stop hosting";
    }
}

Gfx *gevrOnlineFolderDraw(Gfx *DL)
{
    static const char *const titles[ONLINE_SHEETS] = { "Online Multiplayer", "Host Options", "Open Games", "Join with a Code", "Voice",
                                                       "LAN Games", "Join by Address", NULL, "Coop Campaign", "Names",
                                                       "Lobby", NULL, "Practice", "Face", "Head", "Outfit",
                                                       NULL, "Favorites", "Faces", "Weapons", "Bots", "Edit Bot",
                                                       NULL, NULL, "Play or Watch", "Joining", "Character", "Look",
                                                       "Stop Hosting?", NULL };   /* CHOICES has its row's, a player's page their name */
    char heading[48];
    char status[96];
    OnlineRow rows[ONLINE_ROWS];
    FrontOptionRow shown[ONLINE_ROWS];
    const char *start;
    char info[96];
    s32 count;
    s32 cursor = s_cursor[s_sheet];
    s32 i;

    if (s_open) onlineJoinPage();   /* a join begun since the tick (an invite's) */
    if (s_sheet == ONLINE_HEADS || s_sheet == ONLINE_OUTFITS || s_sheet == ONLINE_CHARS || s_sheet == ONLINE_BOTLOOK)
        return onlineGridDraw(DL);
    if (s_sheet == ONLINE_LEVELS) return onlineLevelsDraw(DL);
    if (s_sheet == ONLINE_FACE)
    {
        /* the look on the page's right, beside its rows, head to hips and cut at the
         * screen's foot (GE32's) */
        extern s16 viGetY(void);
        const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
        s32 body;
        s32 head;

        gevrLookModels(onlineSeatChr(seat), VrMpOutfit[seat], VrMpHead[seat], &body, &head);
        /* the Custom head wears the seat's photos (gevr_photohead.c); it turns when asked */
        frontLookPreviewPhotos(gevrLookPhotoShows(onlineSeatChr(seat), VrMpOutfit[seat], VrMpHead[seat]) ? seat : -1);
        frontLookPreviewHold(0, 0.0f);
        DL = frontLookPreviewDraw(DL, body, head, LOOK_BOX_LEFT, viGetY() - LOOK_BOX_HEIGHT, LOOK_BOX_RIGHT, viGetY());
        frontFolderInfoBefore(LOOK_BOX_LEFT - 6);   /* the info line on the left, clear of it */
        frontFolderRowsBefore(FACE_ROWS_RIGHT);     /* and the rows: nothing under the figure */
        frontFolderUnnumbered();                    /* GE32's FACE rows have no numbers */
    }
    else if (s_sheet == ONLINE_PHOTO)
    {
        /* GE32's line-up: the rows, the photo's box, and the figure wearing it as it is lined
         * up, held still: the front a little turned (its cheeks read too), the side in profile
         * as the box has it, facing left */
        const s32 seat = onlineHasLocal() ? s_faceSeat : 0;
        s32 body;
        s32 head;

        DL = frontPhotoLineupDraw(DL, PHOTO_BOX_LEFT, PHOTO_BOX_TOP, PHOTO_BOX_LEFT + PHOTO_BOX_SIZE,
                                  PHOTO_BOX_TOP + PHOTO_BOX_SIZE, s_photoHalf, s_markNext);
        gevrLookModels(onlineSeatChr(seat), VrMpOutfit[seat], 0, &body, &head);   /* the photo is the Custom head's */
        frontLookPreviewPhotos(gevrPhotoLineupLive());
        frontLookPreviewHold(1, s_photoHalf == GEVR_PHOTO_SIDE ? PHOTO_HOLD_SIDE : PHOTO_HOLD_FRONT);
        DL = frontLookPreviewDraw(DL, body, head, PHOTO_VIEW_LEFT, PHOTO_VIEW_TOP, PHOTO_VIEW_RIGHT, PHOTO_VIEW_BOTTOM);
        frontFolderInfoBefore(PHOTO_BOX_LEFT - 6);
        frontFolderRowsBefore(PHOTO_BOX_LEFT - 4);
        frontFolderUnnumbered();
    }
    else frontLookPreviewFree();
    count = onlineRows(s_sheet, rows, &start, info, sizeof(info));
    frontRowsDrawn(0, onlineRowsKey(rows, count));
    cursor = onlinePartyCursor(rows, count, cursor);
    snprintf(status, sizeof(status), "%s", info);   /* Hosting's; its foot is the lit line's (below) */
    for (i = 0; i < count; i++)
    {
        shown[i].label = rows[i].label;
        shown[i].value = rows[i].value;
        shown[i].dim = rows[i].dim;
        shown[i].more = rows[i].more;
    }
    if (s_sheet == ONLINE_LIST && cursor < count && rows[cursor].id >= 0 && rows[cursor].id < ROW_QUICKPLAY)
    {
        /* a game under the cursor: what it is, on the info line */
        GevrOnlineGame g;

        if (gevrOnlineGameGet(rows[cursor].id, &g))
        {
            if (g.otherCampaign >= 0)
                snprintf(info, sizeof(info), "%s", !g.canSwitch ? "Another campaign's: add its ROM in Options > Mods"
                                                   : g.canWatch ? "Another campaign's: Play or Watch restarts into it"
                                                                : "Another campaign's: A restarts into it and joins");
            else if (g.watchOnly) snprintf(info, sizeof(info), "%s. %s", onlineWatchOnlyWhy(g.watchOnly), gevrHint("{A}: Watch"));
            else snprintf(info, sizeof(info), "%s%s%s%s%s  %s", g.weapons, g.weapons[0] ? ". " : "",
                          g.dedicated ? "Server. " : "", g.note, g.note[0] ? "." : "", gevrHint("{A}: Play or watch"));
        }
    }
    if (s_sheet == ONLINE_JOINAS)
    {
        /* what was chosen, under its name */
        GevrOnlineGame g;

        if (onlineJoinAsFind(&g) >= 0)
        {
            char what[96];

            onlineGameWhat(what, sizeof(what), &g);
            frontFolderInfoAbove(what);
        }
    }
    if (cursor < count && rows[cursor].id == ROW_MORE) snprintf(info, sizeof(info), "%s", gevrHint("{A}: the next page."));
    if (s_sheet == ONLINE_FAVORITES && cursor < count && rows[cursor].id >= ROW_FAV)
        snprintf(info, sizeof(info), "%s", rows[cursor].id - ROW_FAV < onlineFavStages()
                                           ? gevrHint("A map for Shuffle and Playlist. {A}: favorite or not.")
                                           : gevrHint("A weapon set for Shuffle and Playlist. {A}: favorite or not."));
    if (cursor < count && rows[cursor].id == ROW_FACES && !gevrOnlineMessage()[0])
        snprintf(info, sizeof(info), "%s", "Players' photo faces, for everyone in your game.");
    if (cursor < count && rows[cursor].id == ROW_DROP_WEAPON && !gevrOnlineMessage()[0])
        snprintf(info, sizeof(info), "%s", "Drop your held weapon with its loaded ammo for teammates.");
    if (s_sheet == ONLINE_HOST && cursor < count && rows[cursor].id == ROW_FAVORITES && !gevrOnlineMessage()[0])
        snprintf(info, sizeof(info), "The maps and weapon sets Shuffle and Playlist play.");
    if ((s_sheet == ONLINE_LIST || s_sheet == ONLINE_LAN) && cursor < count
        && (rows[cursor].id == ROW_HIDEFLAT || rows[cursor].id == ROW_HIDEBUTTON))
        snprintf(info, sizeof(info), "%s", rows[cursor].id == ROW_HIDEFLAT ? "Only games where everyone plays in VR."
                                                                          : "Only games where everyone reloads by hand.");
    if (s_sheet == ONLINE_LAN && cursor < count && rows[cursor].id >= ROW_LANGAME)
    {
        GevrOnlineGame g;

        if (gevrOnlineLanGet(rows[cursor].id - ROW_LANGAME, &g) && g.watchOnly)
            snprintf(info, sizeof(info), "%s. %s", onlineWatchOnlyWhy(g.watchOnly), gevrHint("{A}: Watch"));
        else if (gevrOnlineLanGet(rows[cursor].id - ROW_LANGAME, &g) && (g.note[0] || g.weapons[0]))
            snprintf(info, sizeof(info), "%s%s%s%s  %s", g.weapons, g.weapons[0] && g.note[0] ? ". " : "",
                     g.note[0] == ',' ? g.note + 2 : g.note, g.weapons[0] || g.note[0] ? "." : "", gevrHint("{A}: Play or watch"));
    }
    if (s_sheet == ONLINE_PICK && cursor < count)
    {
        /* Multiplayer's first page: what the row under the cursor is */
        const s32 id = rows[cursor].id;

        snprintf(info, sizeof(info), "%s",
                 id == ROW_PICK_COOP   ? "The missions, together: on this screen or online."
                 : id == ROW_PICK_ONLINE ? "Play over the internet; Practice, your name and face."
                 : !onlineHasLocal()     ? "Local Multiplayer needs a flat screen."
                 : rows[cursor].dim      ? "Local Multiplayer needs a second controller."
                                         : "Against each other, on this screen.");
    }
    if (s_sheet == ONLINE_COOP && cursor < count && !s_typing && (!gevrOnlineMessage()[0] || rows[cursor].id == ROW_COOP_HERE))
    {
        const s32 id = rows[cursor].id;

        snprintf(info, sizeof(info), "%s",
                 id == ROW_COOP_HERE   ? "Split screen: choose who plays, then the mission."
                 : id == ROW_NAME      ? "Your name, as others see it."
                 : !gevrOnlineAvailable() ? "This campaign has no online play."
                 : id == ROW_COOP_HOST ? "Others join you; you choose the missions."
                 : id == ROW_LIST      ? "Join a game someone else is hosting."
                 : id == ROW_CODE      ? "Join a friend's game by its code."
                                       : "");
    }
    if (s_sheet == ONLINE_MAIN && cursor < count && !gevrOnlineMessage()[0] && !s_typing)
    {
        /* Online's offline rows (the first page had them): what each is */
        const s32 id = rows[cursor].id;

        if (id == ROW_PICK_NAMES || id == ROW_NAME)
            snprintf(info, sizeof(info), "%s", onlineHasLocal() ? "Your name, and players 2 to 4's on this screen."
                                                                : "Your name, as others see it.");
        else if (id == ROW_PICK_PRACTICE) snprintf(info, sizeof(info), "Against bots, on this screen.");
        else if (id == ROW_PICK_FACE) snprintf(info, sizeof(info), "An outfit and a head over your character.");
    }
    if (s_sheet == ONLINE_HOSTING) snprintf(info, sizeof(info), "%s", gevrHint(onlinePartyHint(cursor < count ? &rows[cursor] : NULL)));
    if (s_sheet == ONLINE_PLAYERS || s_sheet == ONLINE_KICKASK)
    {
        const char *name = netGetSlotName(s_partyWho);

        snprintf(heading, sizeof(heading), s_sheet == ONLINE_KICKASK ? "Kick %s?" : "%s", name != NULL ? name : "Player");
        if (s_sheet == ONLINE_PLAYERS)
        {
            if (cursor < count && rows[cursor].id > ROW_PLAYER)
            {
                GevrPlayerLine lines[GEVR_PLAYER_LINES];
                s32 first;
                const s32 has = gevrLobbyPlayerLines(s_partyWho, 1, 1, lines, &first);

                /* one that does nothing now says why, as in a match's lobby */
                snprintf(info, sizeof(info), "%s", gevrHint(cursor < has && lines[cursor].hint != NULL ? lines[cursor].hint : "{A}: Choose   {B}: Back"));
            }
            frontFolderUnnumbered();
        }
    }
    {
        /* what the line says, once a change (a test reads the keys it names: test_folder_hints.py) */
        static char s_infoLogged[96];

        if (strcmp(s_infoLogged, info) != 0)
        {
            snprintf(s_infoLogged, sizeof(s_infoLogged), "%s", info);
            vr_log("folder: info \"%s\"", info);
        }
    }
    {
        /* and the page's rows, once a change: each "label value", a dimmed one's "(dim)" (tests
         * read a row's value and whether it takes a press: test_scenario_rows.py) */
        static char s_rowsLogged[768];
        static s32 s_rowsSheet = -1;
        char line[768];
        s32 len = 0;

        line[0] = '\0';
        for (i = 0; i < count && len < (s32)sizeof(line) - 1; i++)
            len += snprintf(line + len, sizeof(line) - len, "%s%s%s%s%s", i > 0 ? "; " : "", rows[i].label,
                            rows[i].value[0] ? " " : "", rows[i].value, rows[i].dim ? " (dim)" : "");
        if (s_rowsSheet != s_sheet || strcmp(s_rowsLogged, line) != 0)
        {
            s_rowsSheet = s_sheet;
            snprintf(s_rowsLogged, sizeof(s_rowsLogged), "%s", line);
            vr_log("folder: rows on page %d: %s", (int)s_sheet, line);
        }
    }
    {
        /* and the tab's word (test_mpfolder_restored 2d: Open Games has none) */
        static s32 s_tabSheet = -1;
        static const char *s_tabLogged;

        if (s_tabSheet != s_sheet || s_tabLogged != start)
        {
            s_tabSheet = s_sheet;
            s_tabLogged = start;
            vr_log("folder: tab %s on page %d", start != NULL ? start : "none", (int)s_sheet);
        }
    }
    if (s_sheet == ONLINE_PHOTO)
    {
        /* GE32's heading: LINE UP FRONT, or the point to click next */
        const char *name = gevrPhotoMarkName(s_photoHalf, s_markNext);

        if (s_markNext >= 0) snprintf(heading, sizeof(heading), "Click %s", name);
        else snprintf(heading, sizeof(heading), "Line up %s", s_photoHalf == GEVR_PHOTO_SIDE ? "side" : "front");
        return frontFolderOptionsDraw(DL, heading, shown, count, cursor, start, 0, info);
    }
    /* the first page is the folder's own (Multiplayer's): GE32's three big rows beside
     * Bond's photo, as the mode select's; a sub-page has its title */
    if (s_sheet == ONLINE_PICK)
    {
        static s32 s_pickLogged;

        if (s_pickLogged != count) vr_log("folder: first page, %d rows", (int)count);   /* test_mp_first_page.py */
        s_pickLogged = count;
        return frontFolderFirstPageDraw(DL, shown, count, cursor, info);
    }
    if (s_sheet == ONLINE_LIST || s_sheet == ONLINE_LAN) return onlineGamesDraw(DL, titles[s_sheet], rows, shown, count, cursor, info);
    if (s_sheet == ONLINE_HOSTING) return onlinePartyDraw(DL, titles[s_sheet], rows, shown, count, cursor, start, status, info);
    if (s_sheet == ONLINE_PLAYERS || s_sheet == ONLINE_KICKASK) return frontFolderOptionsDraw(DL, heading, shown, count, cursor, start, 0, info);
    /* Play or Watch: the game's name, as the list had it */
    return frontFolderOptionsDraw(DL, s_sheet == ONLINE_CHOICES ? onlineListTitle()
                                      : s_sheet == ONLINE_JOINAS && s_joinAsName[0] ? s_joinAsName : titles[s_sheet], shown, count, cursor, start,
                                  s_sheet == ONLINE_HOST && gevrOnlineJoining(), info);
}
#endif
