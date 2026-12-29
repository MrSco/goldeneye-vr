#ifdef GEVR
#include "gevr_control.h"
#include "system.h"
#include "gevr_romlayout.h"
#endif
#include <os_extension.h>
#include <assets/oddtextures.h>
#include "assets/image_externs.h"
#include <ultra64.h>
#include <bondgame.h>
#include <bondconstants.h>
#include <boss.h>
#include <fr.h>
#include "language.h"
#include <joy.h>
#include <music.h>
#include <random.h>
#include <snd.h>
#include <macro.h>  
#include "bondview.h"
#include "chr.h"
#include "chr_b.h"
#include "chraction.h"
#include "cheat.h"
#include "chrobjdata.h"
#include "file2.h"
#include "front.h"
#include "file.h" /* fileGetSaveForFoldernum returns a pointer; without the prototype it was truncated */
#include "image_bank.h"
#include "lv.h"
#include "initanitable.h"
#include "mp_weapon.h"
#include "math_floor.h"
#include "objective_status.h"
#include "gevr_footsteps.h"
#include "player.h"
#include "spectrum.h"
#include "textrelated.h"
#include "blood_animation.h"
#include "game/othermodemicrocode.h"
#include "game/bondwalk2.h"
#include "options.h"
#include "gevr_look.h"
#include "gevr_photo.h"
#include "gevr_photohead.h"

#ifdef GEVR
#include "gevr_menusound.h"   /* the Menu sounds setting over this file's sndPlaySfx */
/* The front end's music and effects: the player's Music and Sound effects
 * (gevr_settings.c, MusicVolume and SfxVolume in the ini). The N64 game ran
 * its menus at full volume and applied the save's volumes only in a level,
 * so the Music setting did nothing in the intro, the folders or the menus. */
extern float VrSfxVolume;
#define GEVR_MENU_MUSIC_VOL get_mTrack2Vol()
#define GEVR_MENU_SFX_VOL ((u16)(VrSfxVolume * 32767.0f))
#else
#define GEVR_MENU_MUSIC_VOL VOLUME_MAX
#define GEVR_MENU_SFX_VOL 0x7fff
#endif
#include "game/file2.h"
#include "objecthandler.h"
#ifdef GEVR
#include "hudaspect.h"   /* Screen shape 16:9: the front end pillarboxed (gepc-ref D335) */
#endif
#include "dyn.h"
#include "viewport.h"
#include "assets/obseg/text/LtitleE.h"
#include "matrixmath.h"
#include "bg.h"
#include "chrai.h"
#include "title.h"
#include <assets/font_dl.h>
#include "image.h"
#include "ob.h"
#include "gbi_extension.h"
#include "model.h"
#ifdef GEVR
#include "net_coop.h"   /* co-op (#94): the party's menus, the host driving */
#include "gevr_resume.h"   /* Restart Game: back to Options */
#endif


/**
 * Each character showing in the display cast screen lasts 3 seconds with a half second cross-fade
 * and the camera velocity is tuned per refresh rate so its decay per second is the
 * same on PAL (0.95 ^ (60/50) = 0.9403). 
 */
#ifdef REFRESH_PAL
#define CAST_INTRO_LEN          (50 * 3)
#define CAST_INTRO_FADE         (50 / 2)
#define CAST_DAMP               0.940299988f
#define CAST_DAMP_COMP          0.0597000122f
#else
#define CAST_INTRO_LEN          (60 * 3)
#define CAST_INTRO_FADE         (60 / 2)
#define CAST_DAMP               0.94999999f
#define CAST_DAMP_COMP          0.050000012f
#endif
#define CAST_INTRO_FADEOUT      (CAST_INTRO_LEN - CAST_INTRO_FADE + 1)
#define CAST_INTRO_LEN_F        ((f32)CAST_INTRO_LEN)
#define CAST_INTRO_FADE_F       ((f32)CAST_INTRO_FADE)

struct BriefingDataSomething
{
    u16 textid;
    u16 enabled_difficulty;
};

struct BriefingData
{
    u16 brief[4];
    struct BriefingDataSomething objective[OBJECTIVES_MAX];
};

// bss
//CODE.bss:800695A0
f32 cast_camera_dist;
//CODE.bss:800695A4
f32 cast_camera_dist_start;
//CODE.bss:800695A8
f32 cast_camera_dist_end;
//CODE.bss:800695AC
f32 cast_camera_angle;
//CODE.bss:800695B0
f32 cast_camera_angle_start;
//CODE.bss:800695B4
f32 cast_camera_angle_end;
//CODE.bss:800695B8
f32 cast_camera_height;
//CODE.bss:800695BC
f32 cast_camera_height_start;
//CODE.bss:800695C0
f32 cast_camera_height_end;
//CODE.bss:800695C4
f32 flt_CODE_bss_800695C4; // unused
//CODE.bss:800695C8
struct coord3d cast_target_smoothed;
//CODE.bss:800695D4
f32 flt_CODE_bss_800695D4; // unused
//CODE.bss:800695D8
struct coord3d cast_target_accumulator;

//CODE.bss:800695E4
bool cast_camera_reset;

//CODE.bss:800695E8
struct coord3d cast_rootpos_smoothed;

//CODE.bss:800695F4
f32 flt_CODE_bss_800695F4;
//CODE.bss:800695F8
struct coord3d cast_rootvel_smoothed;
//CODE.bss:80069604
f32 flt_CODE_bss_80069604;

//CODE.bss:80069608
struct coord3d cast_rootvel_accumulator;


//CODE.bss:80069614
f32 ninLogoRotRate;

/**
 * Address 80069618
 * EU .bss 80068558
*/
f32 ninLogoScale;

//CODE.bss:8006961C
f32 flt_CODE_bss_8006961C;
//CODE.bss:80069620
coord3d folderpositions_camspace[MAX_FOLDER_COUNT];

//CODE.bss:80069650
u8 cheat_available[CHEAT_MAX];

//CODE.bss:800696A0
u8 g_CheatActivated[CHEAT_MAX];

#ifdef GEVR
/* whose cheats the Cheat Options page shows (gevrCheatRowsBuild) */
static s32 gevrCheatsFor;
/* the mode select's Achievements row taken this frame (interface_menu06_modesel) */
static s32 gevrAchPageWanted;
#include "gevr_achievements.h"   /* its count, and the page (init_menu_achievements) */
#endif

/* the mode select's rows: GEVR has four (Achievements the fourth), 0x1C apart
 * where GoldenEye's three were 0x20, so the fourth fits the page; a row is
 * picked from 9 above its text (243 and 275 in GoldenEye's) */
#ifdef GEVR
#define MODE_ROW_Y(n) (0xD8 + (n) * 0x1C)
#else
#define MODE_ROW_Y(n) (0xDC + (n) * 0x20)
#endif
#define MODE_ROW_AT(n) ((f32) (MODESEL_ROW(n) - 9))

#ifdef VERSION_EU

/**
 * EU .bss 80068630
*/
s32 mp_char_cur_select_player[MAX_PLAYER_COUNT];

/**
 * EU .bss 80068680
*/
s32 mp_char_prev_select_player[MAX_PLAYER_COUNT];

/**
 * EU .bss 80068650
*/
s32 array_favweapon[MAX_PLAYER_COUNT][GUNHANDS];

#else

/**
 * Address 800696F0
*/
s32 array_favweapon[MAX_PLAYER_COUNT][GUNHANDS];

/**
 * Address 80069710
*/
s32 mp_char_cur_select_player[MAX_PLAYER_COUNT];

/**
 * Address 80069720
*/
s32 mp_char_prev_select_player[MAX_PLAYER_COUNT];

#endif


/**
 * Address 80069730
 * EU .bss 80068690
*/
s32 mp_char_select_scroll_offset[MAX_PLAYER_COUNT];

//CODE.bss:80069740
bool player_has_selected_char[MAX_PLAYER_COUNT];

//CODE.bss:80069750
s32 size_mp_select_image_player[MAX_PLAYER_COUNT];
//CODE.bss:80069760
s32 dword_CODE_bss_80069760[MAX_PLAYER_COUNT];
//CODE.bss:80069770
char* g_textPtrTAB1;
//CODE.bss:80069774
char* g_textPtrTAB2;
//CODE.bss:80069778
char* g_textPtrTAB3;
//CODE.bss:8006977C
s32 current_mp_stage_highlighted;
//CODE.bss:80069780
s32 dword_CODE_bss_80069780;
//CODE.bss:80069784
s32 mission_difficulty_highlighted;
//CODE.bss:80069788
s32 teamsize;
//CODE.bss:8006978C
struct BriefingData *ptrbriefingdata;
//CODE.bss:80069790
s32 g_NewCheatUnlocked;
//CODE.bss:80069794
s32 highlight_enemy_reaction;
//CODE.bss:80069798
s32 highlight_enemy_health;
//CODE.bss:8006979C
s32 highlight_enemy_damage;
//CODE.bss:800697A0
s32 highlight_enemy_accuracy;

//CODE.bss:800697A4
s32 dword_CODE_bss_800697A4;

//CODE.bss:800697A8
s32 player_handicap[MAX_PLAYER_COUNT];

//CODE.bss:800697B8
s32 controlstyle_player[MAX_PLAYER_COUNT];

//CODE.bss:800697C8
s32 highlight_players;
//CODE.bss:800697CC
s32 highlight_scenario;
//CODE.bss:800697D0
s32 highlight_gameselect;
//CODE.bss:800697D4
s32 highlight_gamelength;
//CODE.bss:800697D8
s32 highlight_character;
//CODE.bss:800697DC
s32 highlight_weaponselect;
//CODE.bss:800697E0
s32 highlight_health;
//CODE.bss:800697E4
s32 highlight_controlstyle;
//CODE.bss:800697E8
s32 highlight_aimadjustment;
//CODE.bss:800697EC                     .align 4

/**
 * Address 0x800697F0
 * EU .bss 0x80058730
*/
u32 arrayUnlockedCheats[CHEAT_INVALID];


MENU current_menu = MENU_INVALID;
MENU menu_update = MENU_INVALID;
MENU maybe_prev_menu = MENU_INVALID;

s32 g_MenuTimer = 0;

s32 tab_start_selected = FALSE;
s32 tab_next_selected = FALSE;
s32 tab_prev_selected = FALSE;

s32 tab_start_highlight = FALSE;
s32 tab_next_highlight = FALSE;
s32 tab_prev_highlight = FALSE;

s32 selected_folder_num = FOLDER1;
s32 selected_folder_num_copy = FOLDER1;

GAMEMODE gamemode = GAMEMODE_INTRO;
s32 selected_stage = LEVELID_NONE;
s32 briefingpage = BRIEFING_INVALID;
DIFFICULTY selected_difficulty = DIFFICULTY_MULTI;

s32 g_AppendCheatSinglePlayer = FALSE;
s32 g_AppendCheatMultiPlayer = FALSE;

f32 cursor_h_pos = 220.0;
f32 cursor_v_pos = 165.0;
#ifdef GEVR
static void frontPointerToFrame(s32 slot, f32 u, f32 v, f32 *x, f32 *y);   /* below: a pointer's point of the frame */
extern void mpwatchPlayBeep(void);
extern s32 netIsActive(void);   /* the game's bool */
#endif

s32 final_menu_briefing_page = BRIEFING_M;
s32 current_menu_briefing_page = BRIEFING_TITLE;

s32 folder_selection_screen_option_icon = 0;
s32 folder_selected_for_deletion = FOLDER_INVALID;
s32 folder_selected_for_deletion_choice = FOLDER2;

s32 mission_failed_or_aborted = FALSE;
s32 g_isBondKIA = FALSE;

s32 is_first_time_on_legal_screen = TRUE;
s32 is_first_time_on_main_menu = TRUE;

s32 prev_keypresses = FALSE;
s32 ge_logo_bool = FALSE;

s32 maybe_is_in_menu = TRUE;
s32 screen_size = SCREEN_SIZE_320x240;

s32 spectrum_related_flag = 0;
s32 is_emulating_spectrum = FALSE;

s32 is_cheat_menu_available = FALSE;

u8 * ptr_logo_and_walletbond_DL = NULL;
/*
 * PORT: the wallet-Bond model shares ptr_logo_and_walletbond_DL with the
 * folder screen's display lists and the briefing text, which start right
 * after it. The cartridge gave the model 0xA000 bytes; the host layout is
 * bigger (38016 bytes before the display lists are rewritten with room for
 * their texture loads), so the region is doubled and the neighbours move.
 */
#define WALLETBOND_MODEL_BYTES (4096 * 20)

uintptr_t ptr_menu_videobuffer = 0; /* an address; as s32 it lost its top half */
struct Model *logoinst = NULL;
struct Model * walletinst[] = { NULL, NULL, NULL, NULL};

Lights1 gelogolight = gdSPDefLights1(
    0x96, 0x96, 0x96,
    0xFF, 0xFF, 0xFF,
    77, 77, 46
);

Lights1 ninlogolight = gdSPDefLights1(
    0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00,
    0, 0, 0
);


f32 slider_007_mode_reaction = 0.0f;
f32 slider_007_mode_health = 1.0f;
f32 slider_007_mode_damage = 1.0f;
f32 slider_007_mode_accuracy = 1.0f;

/* 0x8002A9B0 */ rgba_u8 textglowR = { 160, 0, 0, 0 };
/* 0x8002A9B4 */ rgba_u8 textglowG = { 150, 0, 0, 0 };
/* 0x8002A9B8 */ rgba_u8 textglowB = { 40, 0, 0, 0 };
/* 0x8002A9BC */ rgba_u8 textglowA = { 140, 0, 0, 0 };

struct coord3d legalpage_pos = {0.0f, 0.0f, 0.0f};

struct legal_screen_text legalpage_text_array[] = {
    {220,  30, CENTER_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_07_TWY), 0}, //"TWYCROSS BOARD OF GAME CLASSIFICATION\n"
    { 34,  83, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_08_CERT), 0}, //"This is to certify\n"
    {226,  84, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_09_NINRARE), 0}, //"(c) 1997 Nintendo/Rare\n"
    {226,  97, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_10_DANJAQ), 0}, //"(c) 1962, 1995 Danjaq, LLC. &\n"
    {226, 110, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_11_UAC), 0}, //"U.A.C. All Rights Reserved\n"
    {226, 122, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_12_EON), 0}, //"(c) 1997 Eon Productions\n"
    {227, 134, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_13_MACB), 0}, //"Ltd. & Mac B. Inc.\n"
    {219, 211, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_14_PERSONS), 0}, //"Suitable only for 1-4 persons\n"
    { 60, 169, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_15_PRESIDENT), 0}, //"PRESIDENT\n"
    { 60, 201, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_16_VICE), 0}, //"VICE\n"
    { 99, 266, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_17_NORMAN), 0}, //"James Bond theme by Monty Norman.\n"
    { 80, 280, LEFT_ALIGN, CENTER_ALIGN, getStringID(LTITLE, TITLE_STR_18_EMI), 0}  //"Used by permission of EMI Unart Catalog Inc.\n"
};

/* 0x8002AABC */ ModelRenderData legalscreen_MRD = {NULL,
                                    TRUE,
                                    0x00000003,
                                    NULL,

                                    NULL,
                                    0,
                                    0,
                                    0,

                                    0,
                                    0,
                                    0,
                                    0,

                                    0,
                                    {0, 0, 0, 0},
                                    {0, 0, 0, 0},
                                    CULLMODE_BOTH};


struct coord3d nintendologo_pos = {0};

ModelRenderData       nintendologo_MRD = {NULL,
                                    TRUE,
                                    0x00000003,
                                    NULL,

                                    NULL,
                                    0,
                                    0,
                                    0,

                                    0,
                                    0,
                                    0,
                                    0,

                                    0,
                                    {0, 0, 0, 0},
                                    {0, 0, 0, 0},
                                    CULLMODE_BOTH};


struct coord3d goldeneyelogo_pos = { 0 };

ModelRenderData       goldeneyelogo_MRD = {NULL,
                                    TRUE,
                                    0x00000003,
                                    NULL,

                                    NULL,
                                    0,
                                    0,
                                    0,

                                    0,
                                    0,
                                    0,
                                    0,

                                    0,
                                    {0, 0, 0, 0},
                                    {0, 0, 0, 0},
                                    CULLMODE_BOTH};


struct coord3d folderpositions[] = {
    {-900.0f, 800.0f, 0.0f},
    {1800.0f, 800.0f, 0.0f},
    {-1800.0f, -200.0f, 0.0f},
    {900.0f, -200.0f, 0.0f}
};

struct rectbbox folder_option_COPY_bound = { 0 };
struct rectbbox folder_option_ERASE_bound = { 0 };
#ifdef GEVR
/*
 * Options (docs/in-game-launcher.md): every setting, in the in-game panel
 * (port/vr/vr_pause_menu.cpp), from the file select's top right, chosen as
 * COPY and ERASE are: the cursor on it and A, Z or START (the mouse, a tap,
 * the laser and the stick move the cursor).
 */
#define GEVR_OPTIONS_X 0x15e
#define GEVR_OPTIONS_Y 0x16
static struct rectbbox gevr_folder_option_OPTIONS_bound = { 0 };
extern void gevrNativePauseOpenPanel(void);   /* port/src/input.c */
extern int gevrNativePauseOpen(void);         /* port/src/input.c: the in-game panel is up */
extern int gevrUpdateWaiting(void);           /* port/vr/vr_menus.cpp: an update waits (Options' dot) */
static s32 gevrOnOptions(void)
{
    return folder_selection_screen_option_icon == 0
        && gevr_folder_option_OPTIONS_bound.left <= cursor_h_pos && cursor_h_pos <= gevr_folder_option_OPTIONS_bound.right
        && gevr_folder_option_OPTIONS_bound.up <= cursor_v_pos && cursor_v_pos <= gevr_folder_option_OPTIONS_bound.down;
}
#endif

struct mission_folder_setup mission_folder_setup_entries[48];

#ifdef GEVR
/*
 * PORT test hook: files/gevr_level.txt holding "<level> [difficulty]" jumps
 * from the front end (mode select onward, so a save file is loaded) to that
 * mission's briefing, as picking its folder and difficulty would; START
 * (gevr_input.txt 1000) then starts it. <level> is a LEVELID number or a mission name
 * (dam facility runway surface bunker silo frigate surface2 bunker2 statue
 * archives streets depot train jungle control caverns cradle aztec egypt, or
 * cuba: the ending, which starts at once, as after a completed Cradle);
 * difficulty 0 agent, 1 secret agent, 2 00 agent (default 0). Unlocks are
 * not checked. The file is deleted once read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <strings.h>
static void gevrLevelJumpProbe(void)
{
    static const struct { const char *name; s32 id; } names[] = {
        { "dam", LEVELID_DAM }, { "facility", LEVELID_FACILITY }, { "runway", LEVELID_RUNWAY },
        { "surface", LEVELID_SURFACE }, { "bunker", LEVELID_BUNKER1 }, { "silo", LEVELID_SILO },
        { "frigate", LEVELID_FRIGATE }, { "surface2", LEVELID_SURFACE2 }, { "bunker2", LEVELID_BUNKER2 },
        { "statue", LEVELID_STATUE }, { "archives", LEVELID_ARCHIVES }, { "streets", LEVELID_STREETS },
        { "depot", LEVELID_DEPOT }, { "train", LEVELID_TRAIN }, { "jungle", LEVELID_JUNGLE },
        { "control", LEVELID_CONTROL }, { "caverns", LEVELID_CAVERNS }, { "cradle", LEVELID_CRADLE },
        { "aztec", LEVELID_AZTEC }, { "egypt", LEVELID_EGYPT },
    };
    static u32 tick;
#ifdef GEVR_PC
    const char *path = "gevr_level.txt";   /* the PC game runs in its own folder, as gevr_cheat.txt */
#else
    const char *path = "/sdcard/Android/data/com.gevr.port/files/gevr_level.txt";
#endif
    char word[32] = {0};
    s32 level = LEVELID_NONE, diff = DIFFICULTY_AGENT, entry, i, cuba = 0;
    FILE *fp;

    if ((++tick % 30) != 0)
    {
        return;
    }
    fp = gevrControlOpen(path, "r");
    if (fp == NULL)
    {
        return;
    }
    if (current_menu < MENU_MODE_SELECT || current_menu > MENU_BRIEFING)
    {
        fclose(fp);     /* keep it until a save file is chosen */
        return;
    }
    if (fscanf(fp, "%31s %d", word, &diff) >= 1)
    {
        if (word[0] >= '0' && word[0] <= '9')
        {
            level = atoi(word);
        }
        for (i = 0; i < (s32) ARRAYCOUNT(names); i++)
        {
            if (strcasecmp(word, names[i].name) == 0)
            {
                level = names[i].id;
            }
        }
    }
    fclose(fp);
    unlink(path);

    /* "cuba": the ending (issue #51, the credits), run as a completed Cradle runs it */
    if (strcasecmp(word, "cuba") == 0 || level == LEVELID_CUBA)
    {
        cuba = 1;
        level = LEVELID_CRADLE;
    }
    if (diff < DIFFICULTY_AGENT || diff > DIFFICULTY_007)
    {
        diff = DIFFICULTY_AGENT;
    }
    for (entry = 0; mission_folder_setup_entries[entry].folder_text_preset; entry++)
    {
        if (mission_folder_setup_entries[entry].stage_id == level && level >= 0)
        {
            break;
        }
    }
    if (!mission_folder_setup_entries[entry].folder_text_preset)
    {
        sysLogPrintf(LOG_WARNING, "levelhook: no mission for '%s'", word);
        return;
    }

    sysLogPrintf(LOG_NOTE, "levelhook: %s (level %d), difficulty %d", word, level, diff);
    gamemode = GAMEMODE_SOLO;
    briefingpage = entry;
    selected_stage = level;
    selected_difficulty = diff;
    mission_difficulty_highlighted = diff;
    if (cuba)
    {
        frontChangeMenu(MENU_RUN_STAGE, TRUE);   /* as the Cradle briefing does after a win */
        selected_stage = LEVELID_CUBA;
        return;
    }
    frontChangeMenu(MENU_BRIEFING, FALSE);
}
#endif

struct mission_folder_setup mission_folder_setup_entries[48] = {
  /* string_ptr  folder_text_preset                                                         icon_text_preset                                            stage_id           unknown type             mission_num briefing_name_ptr */
    {"1",        getStringID(LTITLE, TITLE_STR_120_ARK)            /* Arkangelsk */,        0,                                                          LEVELID_NONE,           0, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_121_DAM)            /* Dam */,               0,                                                          LEVELID_DAM,            0, MISSION_PART,             0, "UbriefdamZ"},
    {"ii",       getStringID(LTITLE, TITLE_STR_122_FAC)            /* Facility */,          0,                                                          LEVELID_FACILITY,       0, MISSION_PART,             1, "UbriefarkZ"},
    {"iii",      getStringID(LTITLE, TITLE_STR_123_RUN)            /* Runway */,            0,                                                          LEVELID_RUNWAY,         0, MISSION_PART,             2, "UbriefrunZ"},
    {"2",        getStringID(LTITLE, TITLE_STR_124_SEV)            /* Severnaya */,         0,                                                          LEVELID_NONE,           0, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_125_SURF)           /* Surface */,           0,                                                          LEVELID_SURFACE,        0, MISSION_PART,             3, "UbriefsevxZ"},
    {"ii",       getStringID(LTITLE, TITLE_STR_126_BUNK)           /* Bunker */,            0,                                                          LEVELID_BUNKER1,        0, MISSION_PART,             4, "UbriefsevbunkerZ"},
    {"3",        getStringID(LTITLE, TITLE_STR_127_KIRG)           /* Kirghizstan */,       0,                                                          LEVELID_NONE,           1, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_128_SILO4)          /* Launch Silo #4 */,    getStringID(LTITLE, TITLE_STR_129_SILO)     /* Silo */,     LEVELID_SILO,           1, MISSION_PART,             5, "UbriefsiloZ"},
    {"4",        getStringID(LTITLE, TITLE_STR_130_MONTE)          /* Monte Carlo */,       0,                                                          LEVELID_NONE,           1, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_131_FRIG)           /* Frigate */,           0,                                                          LEVELID_FRIGATE,        1, MISSION_PART,             6, "UbriefdestZ"},
    {"5",        getStringID(LTITLE, TITLE_STR_124_SEV)            /* Severnaya */,         0,                                                          LEVELID_NONE,           1, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_125_SURF)           /* Surface */,           0,                                                          LEVELID_SURFACE2,       1, MISSION_PART,             7, "UbriefsevxbZ"},
    {"ii",       getStringID(LTITLE, TITLE_STR_126_BUNK)           /* Bunker */,            0,                                                          LEVELID_BUNKER2,        1, MISSION_PART,             8, "UbriefsevbZ"},
    {"6",        getStringID(LTITLE, TITLE_STR_132_STPETER)        /* St. Petersburg */,    0,                                                          LEVELID_NONE,           2, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_133_STATPARK)       /* Statue Park */,       getStringID(LTITLE, TITLE_STR_134_STAT)     /* Statue */,   LEVELID_STATUE,         2, MISSION_PART,             9, "UbriefstatueZ"},
    {"ii",       getStringID(LTITLE, TITLE_STR_135_MILARCH)        /* Military Archives */, getStringID(LTITLE, TITLE_STR_136_ARCH)     /* Archives */, LEVELID_ARCHIVES,       2, MISSION_PART,            10, "UbriefarchZ"},
    {"iii",      getStringID(LTITLE, TITLE_STR_137_STREETS)        /* Streets */,           0,                                                          LEVELID_STREETS,        2, MISSION_PART,            11, "UbriefpeteZ"},
    {"iv",       getStringID(LTITLE, TITLE_STR_138_DEPOT)          /* Depot */,             0,                                                          LEVELID_DEPOT,          2, MISSION_PART,            12, "UbriefdepoZ"},
    {"v",        getStringID(LTITLE, TITLE_STR_139_TRAIN)          /* Train */,             0,                                                          LEVELID_TRAIN,          2, MISSION_PART,            13, "UbrieftraZ"},
    {"7",        getStringID(LTITLE, TITLE_STR_140_CUBA)           /* Cuba */,              0,                                                          LEVELID_NONE,           3, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_141_JUN)            /* Jungle */,            0,                                                          LEVELID_JUNGLE,         3, MISSION_PART,            14, "UbriefjunZ"},
    {"ii",       getStringID(LTITLE, TITLE_STR_142_CONCENTER)      /* Control Center */,    getStringID(LTITLE, TITLE_STR_143_CON)      /* Control */,  LEVELID_CONTROL,        3, MISSION_PART,            15, "UbriefcontrolZ"},
    {"iii",      getStringID(LTITLE, TITLE_STR_144_WATERCAV)       /* Water Caverns */,     getStringID(LTITLE, TITLE_STR_145_CAV)      /* Caverns */,  LEVELID_CAVERNS,        3, MISSION_PART,            16, "UbriefcaveZ"},
    {"iv",       getStringID(LTITLE, TITLE_STR_146_ANTENNA)        /* Antenna Cradle */,    getStringID(LTITLE, TITLE_STR_147_CRADLE)   /* Cradle */,   LEVELID_CRADLE,         3, MISSION_PART,            17, "UbriefcradZ"},
    {"8",        getStringID(LTITLE, TITLE_STR_148_TEOTIHUACA)     /* Teotihuaca'n */,      0,                                                          LEVELID_NONE,           4, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_149_AZTECCOMPLEX)   /* Aztec Complex */,     getStringID(LTITLE, TITLE_STR_150_AZTEC)    /* Aztec */,    LEVELID_AZTEC,          4, MISSION_PART,            18, "UbriefaztZ"},
    {"9",        getStringID(LTITLE, TITLE_STR_151_ELSAGHIRA)      /* el-Saghira */,        0,                                                          LEVELID_NONE,           4, MISSION_HEADER,          -1, 0},
    {"i",        getStringID(LTITLE, TITLE_STR_152_EGYPTIANTEMPLE) /* Egyptian Temple */,   getStringID(LTITLE, TITLE_STR_153_EGYPTIAN) /* Egyptian */, LEVELID_EGYPT,          4, MISSION_PART,            19, "UbriefcrypZ"},
    {NULL,       0,                                                                         0,                                                          LEVELID_NONE,          -1, MISSION_PART,            -1, 0}
};

struct FolderSelectColour unknown_folderselect_constructor = { 0x14, 0x14, 0x14 };
struct FolderSelectColour unknown_folderselect_constructor_0 = { 0x32, 0x32, 0x32 };


ModelRenderData     unknown_folderselect = {NULL,
                                            TRUE,
                                            0x00000003,
                                            NULL,

                                            NULL,
                                            0,
                                            0,
                                            0,

                                            0,
                                            0,
                                            0,
                                            0,

                                            0,
                                            {0, 0, 0, 0},
                                            {0, 0, 0, 0},
                                            CULLMODE_BOTH};

ModelRenderData       D_8002AF84           = {NULL,
                                              TRUE,
                                              0x00000003,
                                              NULL,

                                              NULL,
                                              0,
                                              0,
                                              0,

                                              0,
                                              0,
                                              0,
                                              0,

                                              0,
                                              {0, 0, 0, 0},
                                              {0, 0, 0, 0},
                                              CULLMODE_BOTH};


f32 D_8002AFC4 = 0;
f32 D_8002AFC8 = 190.0;
f32 D_8002AFCC = -3300.0;
s32 cursor_xpos_table_mission_select[] = {73, 142, 212, 282, 352};

#if defined(VERSION_EU)
s32 cursor_ypos_table_mission_select[] = {62, 130, 201, 270};
#else
s32 cursor_ypos_table_mission_select[] = {62, 131, 201, 270};
#endif

struct MP_game_length_settings multi_game_lengths[] = {
    {getStringID(LTITLE, TITLE_STR_45_UNLIMITED), 0, 0, 0},                    /* unlimited */
    {getStringID(LTITLE, TITLE_STR_46_5MIN), 0, MINS_TO_TIMER60(5), 0},   /* 5 minutes */
    {getStringID(LTITLE, TITLE_STR_47_10MIN), 0, MINS_TO_TIMER60(10), 0},  /* 10 minutes */
    {getStringID(LTITLE, TITLE_STR_48_20MIN), 0, MINS_TO_TIMER60(20), 0},  /* 20 minutes */
    {getStringID(LTITLE, TITLE_STR_49_5PT), 0, 0, 5},                    /* first to 5 points */
    {getStringID(LTITLE, TITLE_STR_50_10PT), 0, 0, 10},                   /* first to 10 points */
    {getStringID(LTITLE, TITLE_STR_51_20PT), 0, 0, 20},                   /* first to 20 points */
    {getStringID(LTITLE, TITLE_STR_52_LASTALIVE), 0, 0, 0}                     /* last person alive wins */
};

struct mp_stage_playercount mp_player_counts[] = {
    {getStringID(LTITLE, TITLE_STR_53_NORMAL), 2, 4}, //"Normal"
    {getStringID(LTITLE, TITLE_STR_54_YOLT), 2, 4}, //"You Only Live Twice"
    {getStringID(LTITLE, TITLE_STR_55_FLAGTAG), 2, 4}, //"The Living Daylights [Flag Tag]"
    {getStringID(LTITLE, TITLE_STR_56_GG), 2, 4}, //"The Man With the Golden Gun"
    {getStringID(LTITLE, TITLE_STR_57_LTK), 2, 4}, //"License to Kill"
    {getStringID(LTITLE, TITLE_STR_58_2V2), 4, 4}, //"Team: 2 vs 2"
    {getStringID(LTITLE, TITLE_STR_59_3V1), 4, 4}, //"Team: 3 vs 1"
    {getStringID(LTITLE, TITLE_STR_60_2V1), 3, 3}  //"Team: 2 vs 1"
};

struct mp_stage_setup multi_stage_setups[] = {
    /* unlocked by default */
    {getStringID(LTITLE, TITLE_STR_154_RANDOM), getStringID(LTITLE, TITLE_STR_155_RANDOM2), IMG_MP_RANDOM, LEVELID_NONE, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_156_TEMPLE), getStringID(LTITLE, TITLE_STR_157_TEMPLE2), IMG_MP_TEMPLE, LEVELID_TEMPLE, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_158_COMPLEX), getStringID(LTITLE, TITLE_STR_159_COMPLEX2), IMG_MP_COMPLEX, LEVELID_COMPLEX, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_162_CAVES), getStringID(LTITLE, TITLE_STR_163_CAVES2), IMG_MP_CAVES, LEVELID_CAVES, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_160_LIBRARY), getStringID(LTITLE, TITLE_STR_161_LIBRARY2), IMG_MP_BASEMENT, LEVELID_LIBRARY, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_269_BASEMENT), getStringID(LTITLE, TITLE_STR_270_BASEMENT2), IMG_MP_BASEMENT, LEVELID_BASEMENT, -1, 1, 4},
    {getStringID(LTITLE, TITLE_STR_271_STACK), getStringID(LTITLE, TITLE_STR_272_STACK2), IMG_MP_BASEMENT, LEVELID_STACK, -1, 1, 4},
    /* unlocked on level progression */
    {getStringID(LTITLE, TITLE_STR_164_FACMP), getStringID(LTITLE, TITLE_STR_165_FACMP22), IMG_MP_FACILITY, LEVELID_FACILITY, SP_LEVEL_FACILITY, 1, 4},
    {getStringID(LTITLE, TITLE_STR_166_SEVERNAYABUNKER), getStringID(LTITLE, TITLE_STR_167_BUNKER), IMG_MP_BUNKER2, LEVELID_BUNKER2, SP_LEVEL_BUNKER2, 1, 3},
    {getStringID(LTITLE, TITLE_STR_168_MILITARYARCHIVES), getStringID(LTITLE, TITLE_STR_169_ARCHIVES), IMG_MP_ARCHIVES, LEVELID_ARCHIVES, SP_LEVEL_ARCHIVES, 1, 3},
    {getStringID(LTITLE, TITLE_STR_170_WATERCAVERNS), getStringID(LTITLE, TITLE_STR_171_CAVERNS), IMG_MP_CAVERNS, LEVELID_CAVERNS, SP_LEVEL_CAVERNS, 1, 3},
    {getStringID(LTITLE, TITLE_STR_172_EGYPTIANTEMPLEMP), getStringID(LTITLE, TITLE_STR_173_EGYPTIANMP), IMG_MP_EGYPT, LEVELID_EGYPT, SP_LEVEL_EGYPT, 1, 2}
  //{getStringID(LTITLE, TITLE_STR_174_CITADEL), getStringID(LTITLE, TITLE_STR_175_CITADEL2), IMG_MP_RANDOM, LEVELID_CITADEL, -1, 1, 4}, //Citadel (old format setup)
  //{getStringID(LTITLE, TITLE_STR_176_DEST), getStringID(LTITLE, TITLE_STR_177_DEST2), IMG_MP_FRIGATE, LEVELID_FRIGATE, SP_LEVEL_FRIGATE, 1, 4}, //dest (has xbla setup)
  //{getStringID(LTITLE, TITLE_STR_178_STAT), getStringID(LTITLE, TITLE_STR_179_STAT2), IMG_MP_STATUE, LEVELID_STATUE, SP_LEVEL_STATUE, 1, 2}, //stat (works)
  //{getStringID(LTITLE, TITLE_STR_180_CRAD), getStringID(LTITLE, TITLE_STR_181_CRADLE2), IMG_MP_CRADLE, LEVELID_CRADLE, SP_LEVEL_CRADLE, 1, 2}, //crad (works)
  //{getStringID(LTITLE, TITLE_STR_182_AZT), getStringID(LTITLE, TITLE_STR_183_AZT2), IMG_MP_AZTEC, LEVELID_AZTEC, SP_LEVEL_AZTEC, 1, 4}, //azt (needs setup)
  //{getStringID(LTITLE, TITLE_STR_123_RUN), getStringID(LTITLE, TITLE_STR_123_RUN), IMG_MP_RUNWAY, LEVELID_RUNWAY, SP_LEVEL_RUN, 1, 4}, //runway (xbla setup)
  //{getStringID(LTITLE, TITLE_STR_121_DAM), getStringID(LTITLE, TITLE_STR_121_DAM), IMG_MP_DAM, LEVELID_DAM, SP_LEVEL_DAM, 1, 4}, //dam (xbla setup)
  //{getStringID(LTITLE, TITLE_STR_138_DEPOT), getStringID(LTITLE, TITLE_STR_138_DEPOT), IMG_MP_DEPOT, LEVELID_DEPOT, SP_LEVEL_DEPOT, 1, 4}, //depot (xbla setup)
};

s32 num_chars_selectable_mp = 8;

#ifdef BUGFIX_R0
struct MP_selectable_chars mp_chr_setup[] = {
    {getStringID(LTITLE, TITLE_STR_184_BOND), MALE,   IMG_MPC_BROSNAN, BODY_Brosnan_Tuxedo,                   HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_191_NATALYA), FEMALE, IMG_MPC_NATALYA, BODY_Natalya_Skirt,            HEAD_Male_Brosnan_Tuxedo, 0.96609998},
    {getStringID(LTITLE, TITLE_STR_188_TREVELYAN), MALE,   IMG_MPC_TREVELYAN, BODY_Trevelyan_Janus,          HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_190_XENIA), FEMALE, IMG_MPC_XENIA, BODY_Xenia,                    HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_187_OURUMOV), MALE,   IMG_MPC_OURUMOV, BODY_Ourumov,                  HEAD_Male_Brosnan_Tuxedo, 1.0778},
    {getStringID(LTITLE, TITLE_STR_186_BORIS), MALE,   IMG_MPC_BORIS, BODY_Boris,                    HEAD_Male_Brosnan_Tuxedo, 0.9702},
    {getStringID(LTITLE, TITLE_STR_189_VALENTIN), MALE,   IMG_MPC_VALENTIN, BODY_Valentin_,                HEAD_Male_Brosnan_Tuxedo, 0.93239999},
    {getStringID(LTITLE, TITLE_STR_185_MISHKIN), MALE,   IMG_MPC_MISHKIN, BODY_Siberian_Guard_1_Mishkin, HEAD_Male_Mishkin, 1.0},
    {getStringID(LTITLE, TITLE_STR_194_MAYDAY), FEMALE, IMG_MPC_MAYDAY, BODY_Mayday,                   HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_193_JAWS), MALE,   IMG_MPC_JAWS, BODY_Jaws,                     HEAD_Male_Brosnan_Tuxedo, 1.199},
    {getStringID(LTITLE, TITLE_STR_195_ODDJOB), MALE,   IMG_MPC_ODDJOB, BODY_Oddjob,                   HEAD_Male_Brosnan_Tuxedo,0.78780001},
    {getStringID(LTITLE, TITLE_STR_192_BARONSAMEDI), MALE,   IMG_MPC_BARON, BODY_Baron_Samedi,             HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_253_RUSSIANSOLDIER), MALE,   IMG_MPC_RANDOM, BODY_Russian_Soldier,          HEAD_Male_Mark, 1.0},
    {getStringID(LTITLE, TITLE_STR_252_RUSSIANINFANTRY), MALE,   IMG_MPC_RANDOM, BODY_Russian_Infantry,         HEAD_Male_Karl, 1.0},
    {getStringID(LTITLE, TITLE_STR_263_SCIENTIST), MALE,   IMG_MPC_RANDOM, BODY_Scientist_1_Male,         HEAD_Male_Dave_Dr_Doak, 1.0},
    {getStringID(LTITLE, TITLE_STR_263_SCIENTIST), FEMALE, IMG_MPC_RANDOM, BODY_Scientist_2_Female,       HEAD_Female_Sally, 1.0},
    {getStringID(LTITLE, TITLE_STR_256_RUSSIANCOMMANDANT), MALE,   IMG_MPC_RANDOM, BODY_Russian_Commandant,       HEAD_Male_Martin, 1.0},
    {getStringID(LTITLE, TITLE_STR_254_JANUSMARINE), MALE,   IMG_MPC_RANDOM, BODY_Janus_Marine,             HEAD_Male_Steve_Ellis, 1.0},
    {getStringID(LTITLE, TITLE_STR_257_NAVALOFFICER), MALE,   IMG_MPC_RANDOM, BODY_Naval_Officer,            HEAD_Male_Duncan, 1.0},
    {getStringID(LTITLE, TITLE_STR_262_HELICOPTERPILOT), MALE,   IMG_MPC_RANDOM, BODY_Helicopter_Pilot,         HEAD_Male_Pete, 1.0},
    {getStringID(LTITLE, TITLE_STR_251_STPETERSBURGGUARD), MALE,   IMG_MPC_RANDOM, BODY_St_Petersburg_Guard,      HEAD_Male_Ken, 1.0},
    {getStringID(LTITLE, TITLE_STR_264_CIVILIAN), FEMALE, IMG_MPC_RANDOM, BODY_Civilian_1_Female,        HEAD_Female_Marion_Rosika, 1.0},
    {getStringID(LTITLE, TITLE_STR_264_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_2,               HEAD_Male_Graeme, 1.0},
    {getStringID(LTITLE, TITLE_STR_264_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_3,               HEAD_Male_Grant, 1.0},
    {getStringID(LTITLE, TITLE_STR_264_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_4,               HEAD_Male_Dwayne, 1.0},
    {getStringID(LTITLE, TITLE_STR_258_SIBERIANGUARD), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Guard_1_Mishkin, HEAD_Male_Lee, 1.0},
    {getStringID(LTITLE, TITLE_STR_259_ARCTICCOMMANDO), MALE,   IMG_MPC_RANDOM, BODY_Arctic_Commando,          HEAD_Male_Chris, 1.0},
    {getStringID(LTITLE, TITLE_STR_258_SIBERIANGUARD), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Guard_2,         HEAD_Male_Scott, 1.0},
    {getStringID(LTITLE, TITLE_STR_260_SIBERIANSPECIALFORCES), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Special_Forces,  HEAD_Male_Alan, 1.0},
    {getStringID(LTITLE, TITLE_STR_250_JUNGLECOMMANDO), MALE,   IMG_MPC_RANDOM, BODY_Jungle_Commando,          HEAD_Male_Joel, 1.0},
    {getStringID(LTITLE, TITLE_STR_255_JANUSSPECIALFORCES), MALE,   IMG_MPC_RANDOM, BODY_Janus_Special_Forces,     HEAD_Male_B, 1.0},
    {getStringID(LTITLE, TITLE_STR_261_MOOKRAKERELITE), MALE,   IMG_MPC_RANDOM, BODY_Moonraker_Elite_1_Male,   HEAD_Male_Neil, 1.0},
    {getStringID(LTITLE, TITLE_STR_261_MOOKRAKERELITE), FEMALE, IMG_MPC_RANDOM, BODY_Moonraker_Elite_2_Female, HEAD_Female_Vivien, 1.0},
    {getStringID(LTITLE, TITLE_STR_196_ROSIKA), FEMALE, IMG_MPC_RANDOM, BODY_Rosika,                   HEAD_Female_Marion_Rosika, 0.88529998},
    {getStringID(LTITLE, TITLE_STR_197_KARL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Karl, 1.0446},
    {getStringID(LTITLE, TITLE_STR_198_MARTIN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Martin, 1.0446},
    {getStringID(LTITLE, TITLE_STR_199_MARK), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Mark, 1.0446},
    {getStringID(LTITLE, TITLE_STR_200_DAVE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Dave_Dr_Doak, 1.0446},
    {getStringID(LTITLE, TITLE_STR_201_DUNCAN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Duncan, 1.0446},
    {getStringID(LTITLE, TITLE_STR_202_B), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_B, 1.0446},
    {getStringID(LTITLE, TITLE_STR_203_STEVEE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Steve_Ellis, 1.0446},
    {getStringID(LTITLE, TITLE_STR_204_GRANT), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Grant, 1.0446},
    {getStringID(LTITLE, TITLE_STR_205_GRAEME), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Graeme, 1.0446},
    {getStringID(LTITLE, TITLE_STR_206_KEN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Ken, 1.0446},
    {getStringID(LTITLE, TITLE_STR_207_ALAN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Alan, 1.0446},
    {getStringID(LTITLE, TITLE_STR_208_PETE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Pete, 1.0446},
    {getStringID(LTITLE, TITLE_STR_209_SHAUN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Shaun, 1.0446},
    {getStringID(LTITLE, TITLE_STR_210_DWAYNE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Dwayne, 1.0446},
    {getStringID(LTITLE, TITLE_STR_211_DES), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Des, 1.0446},
    {getStringID(LTITLE, TITLE_STR_212_CHRIS), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Chris, 1.0446},
    {getStringID(LTITLE, TITLE_STR_213_LEE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Lee, 1.0446},
    {getStringID(LTITLE, TITLE_STR_214_NEIL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Neil, 1.0446},
    {getStringID(LTITLE, TITLE_STR_215_JIM), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Jim, 1.0446},
    {getStringID(LTITLE, TITLE_STR_216_ROBIN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Robin, 1.0446},
    {getStringID(LTITLE, TITLE_STR_217_STEVEH), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Steve_H, 1.0446},
    {getStringID(LTITLE, TITLE_STR_218_TERRORIST), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Terrorist, 1.0446},
    {getStringID(LTITLE, TITLE_STR_219_BIKER), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Biker, 1.0446},
    {getStringID(LTITLE, TITLE_STR_220_JOEL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Joel, 1.0446},
    {getStringID(LTITLE, TITLE_STR_221_SCOTT), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Scott, 1.0446},
    {getStringID(LTITLE, TITLE_STR_222_JOE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Joe, 1.0446},
    {getStringID(LTITLE, TITLE_STR_223_SALLY), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Sally, 1.0446},
    {getStringID(LTITLE, TITLE_STR_224_MARION), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Marion_Rosika, 1.0446},
    {getStringID(LTITLE, TITLE_STR_225_MANDY), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Mandy, 1.0446},
    {getStringID(LTITLE, TITLE_STR_226_VIVIEN), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Vivien, 1.0446}
};
#else
struct MP_selectable_chars mp_chr_setup[] = {
    {getStringID(LTITLE, TITLE_STR_184_BOND), MALE,   IMG_MPC_BROSNAN, BODY_Brosnan_Tuxedo,                   HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_191_NATALYA), FEMALE, IMG_MPC_NATALYA, BODY_Natalya_Skirt,            HEAD_Male_Brosnan_Tuxedo, 0.96609998},
    {getStringID(LTITLE, TITLE_STR_188_TREVELYAN), MALE,   IMG_MPC_TREVELYAN, BODY_Trevelyan_Janus,          HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_190_XENIA), FEMALE, IMG_MPC_XENIA, BODY_Xenia,                    HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_187_OURUMOV), MALE,   IMG_MPC_OURUMOV, BODY_Ourumov,                  HEAD_Male_Brosnan_Tuxedo, 1.0778},
    {getStringID(LTITLE, TITLE_STR_186_BORIS), MALE,   IMG_MPC_BORIS, BODY_Boris,                    HEAD_Male_Brosnan_Tuxedo, 0.9702},
    {getStringID(LTITLE, TITLE_STR_189_VALENTIN), MALE,   IMG_MPC_VALENTIN, BODY_Valentin_,                HEAD_Male_Brosnan_Tuxedo, 0.93239999},
    {getStringID(LTITLE, TITLE_STR_185_MISHKIN), MALE,   IMG_MPC_MISHKIN, BODY_Siberian_Guard_1_Mishkin, HEAD_Male_Mishkin, 1.0},
    {getStringID(LTITLE, TITLE_STR_194_MAYDAY), FEMALE, IMG_MPC_MAYDAY, BODY_Mayday,                   HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_193_JAWS), MALE,   IMG_MPC_JAWS, BODY_Jaws,                     HEAD_Male_Brosnan_Tuxedo, 1.199},
    {getStringID(LTITLE, TITLE_STR_195_ODDJOB), MALE,   IMG_MPC_ODDJOB, BODY_Oddjob,                   HEAD_Male_Brosnan_Tuxedo,0.78780001},
    {getStringID(LTITLE, TITLE_STR_192_BARONSAMEDI), MALE,   IMG_MPC_BARON, BODY_Baron_Samedi,             HEAD_Male_Brosnan_Tuxedo, 1.0},
    {getStringID(LTITLE, TITLE_STR_287_RUSSIANSOLDIER), MALE,   IMG_MPC_RANDOM, BODY_Russian_Soldier,          HEAD_Male_Mark, 1.0},
    {getStringID(LTITLE, TITLE_STR_288_RUSSIANINFANTRY), MALE,   IMG_MPC_RANDOM, BODY_Russian_Infantry,         HEAD_Male_Karl, 1.0},
    {getStringID(LTITLE, TITLE_STR_289_SCIENTIST), MALE,   IMG_MPC_RANDOM, BODY_Scientist_1_Male,         HEAD_Male_Dave_Dr_Doak, 1.0},
    {getStringID(LTITLE, TITLE_STR_289_SCIENTIST), FEMALE, IMG_MPC_RANDOM, BODY_Scientist_2_Female,       HEAD_Female_Sally, 1.0},
    {getStringID(LTITLE, TITLE_STR_290_RUSSIANCOMMANDANT), MALE,   IMG_MPC_RANDOM, BODY_Russian_Commandant,       HEAD_Male_Martin, 1.0},
    {getStringID(LTITLE, TITLE_STR_291_JANUSMARINE), MALE,   IMG_MPC_RANDOM, BODY_Janus_Marine,             HEAD_Male_Steve_Ellis, 1.0},
    {getStringID(LTITLE, TITLE_STR_292_NAVALOFFICER), MALE,   IMG_MPC_RANDOM, BODY_Naval_Officer,            HEAD_Male_Duncan, 1.0},
    {getStringID(LTITLE, TITLE_STR_293_HELICOPTERPILOT), MALE,   IMG_MPC_RANDOM, BODY_Helicopter_Pilot,         HEAD_Male_Pete, 1.0},
    {getStringID(LTITLE, TITLE_STR_294_STPETERSBURGARD), MALE,   IMG_MPC_RANDOM, BODY_St_Petersburg_Guard,      HEAD_Male_Ken, 1.0},
    {getStringID(LTITLE, TITLE_STR_295_CIVILIAN), FEMALE, IMG_MPC_RANDOM, BODY_Civilian_1_Female,        HEAD_Female_Marion_Rosika, 1.0},
    {getStringID(LTITLE, TITLE_STR_295_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_2,               HEAD_Male_Graeme, 1.0},
    {getStringID(LTITLE, TITLE_STR_295_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_3,               HEAD_Male_Grant, 1.0},
    {getStringID(LTITLE, TITLE_STR_295_CIVILIAN), MALE,   IMG_MPC_RANDOM, BODY_Civilian_4,               HEAD_Male_Dwayne, 1.0},
    {getStringID(LTITLE, TITLE_STR_296_SIBERIANGUARD), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Guard_1_Mishkin, HEAD_Male_Lee, 1.0},
    {getStringID(LTITLE, TITLE_STR_297_ARCTICCOMMANDO), MALE,   IMG_MPC_RANDOM, BODY_Arctic_Commando,          HEAD_Male_Chris, 1.0},
    {getStringID(LTITLE, TITLE_STR_296_SIBERIANGUARD), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Guard_2,         HEAD_Male_Scott, 1.0},
    {getStringID(LTITLE, TITLE_STR_298_SIBERIANSPECIALFORCES), MALE,   IMG_MPC_RANDOM, BODY_Siberian_Special_Forces,  HEAD_Male_Alan, 1.0},
    {getStringID(LTITLE, TITLE_STR_299_JUNGLECOMMANDO), MALE,   IMG_MPC_RANDOM, BODY_Jungle_Commando,          HEAD_Male_Joel, 1.0},
    {getStringID(LTITLE, TITLE_STR_300_JANUSSPECIALFORCES), MALE,   IMG_MPC_RANDOM, BODY_Janus_Special_Forces,     HEAD_Male_B, 1.0},
    {getStringID(LTITLE, TITLE_STR_301_MOONRAKERELITE), MALE,   IMG_MPC_RANDOM, BODY_Moonraker_Elite_1_Male,   HEAD_Male_Neil, 1.0},
    {getStringID(LTITLE, TITLE_STR_301_MOONRAKERELITE), FEMALE, IMG_MPC_RANDOM, BODY_Moonraker_Elite_2_Female, HEAD_Female_Vivien, 1.0},
    {getStringID(LTITLE, TITLE_STR_196_ROSIKA), FEMALE, IMG_MPC_RANDOM, BODY_Rosika,                   HEAD_Female_Marion_Rosika, 0.88529998},
    {getStringID(LTITLE, TITLE_STR_197_KARL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Karl, 1.0446},
    {getStringID(LTITLE, TITLE_STR_198_MARTIN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Martin, 1.0446},
    {getStringID(LTITLE, TITLE_STR_199_MARK), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Mark, 1.0446},
    {getStringID(LTITLE, TITLE_STR_200_DAVE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Dave_Dr_Doak, 1.0446},
    {getStringID(LTITLE, TITLE_STR_201_DUNCAN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Duncan, 1.0446},
    {getStringID(LTITLE, TITLE_STR_202_B), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_B, 1.0446},
    {getStringID(LTITLE, TITLE_STR_203_STEVEE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Steve_Ellis, 1.0446},
    {getStringID(LTITLE, TITLE_STR_204_GRANT), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Grant, 1.0446},
    {getStringID(LTITLE, TITLE_STR_205_GRAEME), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Graeme, 1.0446},
    {getStringID(LTITLE, TITLE_STR_206_KEN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Ken, 1.0446},
    {getStringID(LTITLE, TITLE_STR_207_ALAN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Alan, 1.0446},
    {getStringID(LTITLE, TITLE_STR_208_PETE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Pete, 1.0446},
    {getStringID(LTITLE, TITLE_STR_209_SHAUN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Shaun, 1.0446},
    {getStringID(LTITLE, TITLE_STR_210_DWAYNE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Dwayne, 1.0446},
    {getStringID(LTITLE, TITLE_STR_211_DES), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Des, 1.0446},
    {getStringID(LTITLE, TITLE_STR_212_CHRIS), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Chris, 1.0446},
    {getStringID(LTITLE, TITLE_STR_213_LEE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Lee, 1.0446},
    {getStringID(LTITLE, TITLE_STR_214_NEIL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Neil, 1.0446},
    {getStringID(LTITLE, TITLE_STR_215_JIM), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Jim, 1.0446},
    {getStringID(LTITLE, TITLE_STR_216_ROBIN), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Robin, 1.0446},
    {getStringID(LTITLE, TITLE_STR_217_STEVEH), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Steve_H, 1.0446},
    {getStringID(LTITLE, TITLE_STR_218_TERRORIST), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Terrorist, 1.0446},
    {getStringID(LTITLE, TITLE_STR_219_BIKER), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Biker, 1.0446},
    {getStringID(LTITLE, TITLE_STR_220_JOEL), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Joel, 1.0446},
    {getStringID(LTITLE, TITLE_STR_221_SCOTT), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Scott, 1.0446},
    {getStringID(LTITLE, TITLE_STR_222_JOE), MALE,   IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Male_Joe, 1.0446},
    {getStringID(LTITLE, TITLE_STR_223_SALLY), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Sally, 1.0446},
    {getStringID(LTITLE, TITLE_STR_224_MARION), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Marion_Rosika, 1.0446},
    {getStringID(LTITLE, TITLE_STR_225_MANDY), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Mandy, 1.0446},
    {getStringID(LTITLE, TITLE_STR_226_VIVIEN), FEMALE, IMG_MPC_RANDOM, BODY_Brosnan_Tuxedo,                   HEAD_Female_Vivien, 1.0446}
};
#endif

#ifdef GEVR
/* The rows a hack campaign's own table fills (gevr_romcampaign.c installMpChars). */
const s32 gevrMpCharRows = sizeof(mp_chr_setup) / sizeof(mp_chr_setup[0]);
#endif


struct MP_handicap_menu MP_handicap_table[] = {
    {getStringID(LTITLE, TITLE_STR_61_HERO), 0, 10.0},       // "Health -10\n(Hero)"
    {getStringID(LTITLE, TITLE_STR_62_VET4), 0, 2.8560996},  // "Health -4\n(Veteran)"
    {getStringID(LTITLE, TITLE_STR_63_VET3), 0, 2.1969998},  // "Health -3\n(Veteran)"
    {getStringID(LTITLE, TITLE_STR_64_VET2), 0, 1.6899998},  // "Health -2\n(Veteran)"
    {getStringID(LTITLE, TITLE_STR_65_VET1), 0, 1.3},        // "Health -1\n(Veteran)"
    {getStringID(LTITLE, TITLE_STR_66_HEALTH_NORMAL), 0, 1.0},        // "Health +0\n(Normal)"
    {getStringID(LTITLE, TITLE_STR_67_NOVICE1), 0, 0.76923078}, // "Health +1\n(Novice)"
    {getStringID(LTITLE, TITLE_STR_68_NOVICE2), 0, 0.59171599}, // "Health +2\n(Novice)"
    {getStringID(LTITLE, TITLE_STR_69_NOVICE3), 0, 0.45516616}, // "Health +3\n(Novice)"
    {getStringID(LTITLE, TITLE_STR_70_NOVICE4), 0, 0.35012782}, // "Health +4\n(Novice)"
    {getStringID(LTITLE, TITLE_STR_71_ROOKIE), 0, 0.1}         // "Health +10\n(Rookie)"
};

struct MP_controller_configuration_menu MP_controller_configuration_table[] = {
    {getStringID(LTITLE, TITLE_STR_277_11HONEY), 0, 1}, //1.1 Honey*
    {getStringID(LTITLE, TITLE_STR_278_12SOLITAIRE), 1, 1}, //1.2 Solitaire*
    {getStringID(LTITLE, TITLE_STR_279_13KISSY), 2, 1}, //1.3 Kissy*
    {getStringID(LTITLE, TITLE_STR_280_14GOODNIGHT), 3, 1}, //1.4 Goodnight*
    {getStringID(LTITLE, TITLE_STR_281_21PLENTY), 4, 2}, //2.1 Plenty*
    {getStringID(LTITLE, TITLE_STR_282_22GALORE), 5, 2}, //2.2 Galore*
    {getStringID(LTITLE, TITLE_STR_283_23DOMINO), 6, 2}, //2.3 Domino*
    {getStringID(LTITLE, TITLE_STR_284_24GOODHEAD), 7, 2}  //2.4 Goodhead*
};

struct MP_sight_aim_settings mp_sight_adjust_table[] = {
    {getStringID(LTITLE, TITLE_STR_72_SOFFAOFF), 0, 0}, // "Sight OFF, Auto Aim OFF"
    {getStringID(LTITLE, TITLE_STR_73_SONAOFF), 1, 0}, // "Sight ON, Auto Aim OFF"
    {getStringID(LTITLE, TITLE_STR_74_SOFFAON), 0, 1}, // "Sight OFF, Auto Aim ON"
    {getStringID(LTITLE, TITLE_STR_75_SONAON), 1, 1}  // "Sight ON, Auto Aim ON"
};

s32 selected_num_players = 0;
#ifdef GEVR
s32 player_char[MAX_PLAYER_COUNT] = { [0 ... MAX_PLAYER_COUNT - 1] = -1 };
#else
s32 player_char[MAX_PLAYER_COUNT] = { -1, -1, -1, -1 };
#endif
s32 MP_stage_selected = MP_STAGE_TEMPLE;
s32 game_length = LEN_10MIN; //10minutes
s32 aim_sight_adjustment = 3; //"Sight ON, Auto Aim ON"
s32 scenario = SCENARIO_NORMAL;

s32 unlock_stage_select = TRUE;
s32 unlock_game_length = TRUE;
s32 unlock_chars = TRUE;
s32 unlock_weapon_select = TRUE;
s32 unlock_handicap = TRUE;
s32 unlock_control_style = TRUE;
s32 unlock_aim_sight = TRUE;

u32 D_8002B560 = 0;

s16 solo_target_time_array[20][3] = {
    {0, 160, 0}, // Dam
    {0, 0, 125}, // Facility
    {300, 0, 0}, // Runway
    {0, 210, 0}, // Surface 1
    {0, 0, 240}, // Bunker 1
    {180, 0, 0}, // Silo
    {0, 270, 0}, // Frigate
    {0, 0, 255}, // Surface 2
    {90, 0, 0},  // Bunker 2
    {0, 195, 0}, // Statue
    {0, 0, 80},  // Archives
    {105, 0, 0}, // Streets
    {0, 100, 0}, // Depot
    {0, 0, 325}, // Train
    {225, 0, 0}, // Jungle
    {0, 600, 0}, // Control
    {0, 0, 570}, // Caverns
    {135, 0, 0}, // Cradle
    {0, 540, 0}, // Aztec
    {0, 0, 360}  // Egyptian
};

s32 totalunlockedcheats = 0;
s32 cheathighlighted = 0; // 0x8002B5E0


u32 MP_menu_selected_option = 0;
s32 intro_character_index = 0;
u32 randomly_selected_intro_animation = ANIM_idle;
u32 intro_animation_count = 0;
struct Model *cast_model = NULL;
struct Model *cast_model_weapon = NULL;
u32 full_actor_intro = 0;

struct intro_char intro_char_table[] = {
    {BODY_Brosnan_Tuxedo,             HEAD_Male_Brosnan_Tuxedo, getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_228_THEACTORS),             getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Special_Operations_Uniform, HEAD_Male_Brosnan_Boiler, getStringID(LTITLE, TITLE_STR_229_STARRING),      getStringID(LTITLE, TITLE_STR_232_007),                   getStringID(LTITLE, TITLE_STR_233_JAMESBOND),        0, 0},
    {BODY_Natalya_Skirt,              HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_229_STARRING),      getStringID(LTITLE, TITLE_STR_234_NATALYASIMONOVA),       getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {BODY_Trevelyan_006,              HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_229_STARRING),      getStringID(LTITLE, TITLE_STR_235_006),                   getStringID(LTITLE, TITLE_STR_236_ALECTREVELYAN),    0, 0},
    {BODY_Xenia,                      HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_230_ALSOFEATURING), getStringID(LTITLE, TITLE_STR_237_JANUSOPPERATIVE),       getStringID(LTITLE, TITLE_STR_238_XENIAONPTOPP),     0, 0},
    {BODY_Ourumov,                    HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_230_ALSOFEATURING), getStringID(LTITLE, TITLE_STR_239_GENERAL),               getStringID(LTITLE, TITLE_STR_240_ARKADYOURUMOV),    0, 0},
    {BODY_Boris,                      HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_230_ALSOFEATURING), getStringID(LTITLE, TITLE_STR_241_BORISGRISHENKO),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {BODY_Valentin_,                  HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_230_ALSOFEATURING), getStringID(LTITLE, TITLE_STR_242_EXKGBAGENT),            getStringID(LTITLE, TITLE_STR_243_VELENTINZUKOVSKY), 0, 0},
    {BODY_Siberian_Guard_1_Mishkin,   HEAD_Male_Mishkin,        getStringID(LTITLE, TITLE_STR_230_ALSOFEATURING), getStringID(LTITLE, TITLE_STR_244_DEFENSEMINISTER),       getStringID(LTITLE, TITLE_STR_245_DIMITRIMISHKIN),   0, 0},
    {BODY_Russian_Soldier,            HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_253_RUSSIANSOLDIER),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Russian_Infantry,           HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_252_RUSSIANINFANTRY),       getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Scientist_1_Male,           HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_263_SCIENTIST),             getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Scientist_2_Female,         HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_263_SCIENTIST),             getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Russian_Commandant,         HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_256_RUSSIANCOMMANDANT),     getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Janus_Marine,               HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_254_JANUSMARINE),           getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Naval_Officer,              HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_257_NAVALOFFICER),          getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Helicopter_Pilot,           HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_262_HELICOPTERPILOT),       getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_St_Petersburg_Guard,        HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_251_STPETERSBURGGUARD),     getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Civilian_1_Female,          HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_264_CIVILIAN),              getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Civilian_2,                 HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_264_CIVILIAN),              getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Civilian_3,                 HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_264_CIVILIAN),              getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Civilian_4,                 HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_264_CIVILIAN),              getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Siberian_Guard_1_Mishkin,   HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_258_SIBERIANGUARD),         getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Arctic_Commando,            HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_259_ARCTICCOMMANDO),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Siberian_Guard_2,           HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_258_SIBERIANGUARD),         getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Siberian_Special_Forces,    HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_260_SIBERIANSPECIALFORCES), getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Jungle_Commando,            HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_250_JUNGLECOMMANDO),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Janus_Special_Forces,       HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_255_JANUSSPECIALFORCES),    getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Moonraker_Elite_1_Male,     HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_261_MOOKRAKERELITE),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Moonraker_Elite_2_Female,   HEAD_RANDOM,              getStringID(LTITLE, TITLE_STR_227_LF),            getStringID(LTITLE, TITLE_STR_261_MOOKRAKERELITE),        getStringID(LTITLE, TITLE_STR_227_LF),               0, 1},
    {BODY_Mayday,                     HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_231_GUESTSTAR),     getStringID(LTITLE, TITLE_STR_246_MAYDAY),                getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {BODY_Jaws,                       HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_231_GUESTSTAR),     getStringID(LTITLE, TITLE_STR_247_JAWS),                  getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {BODY_Oddjob,                     HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_231_GUESTSTAR),     getStringID(LTITLE, TITLE_STR_248_ODDJOB),                getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {BODY_Baron_Samedi,               HEAD_FIXED,               getStringID(LTITLE, TITLE_STR_231_GUESTSTAR),     getStringID(LTITLE, TITLE_STR_249_BERONSAMEDI),           getStringID(LTITLE, TITLE_STR_227_LF),               0, 0},
    {0xFFFFFFFF,                      0,                        0,                                                0,                                                        0,                                                   0, 0}
};

/* Goldfinger's cast uses its own character indices and captions. */
static const struct intro_char *gevrCastTable(void)
{
    const struct intro_char *campaign = gevrRomCastTable();
    return campaign ? campaign : intro_char_table;
}

struct intro_animation intro_animation_table[] = {
    {ANIM_spotting_bond, 98.0, 1.0, 0},
    {ANIM_fire_standing_draw_one_handed_weapon_fast, 21.0, 1.0, 1},
    {ANIM_fire_standing_draw_one_handed_weapon_slow, 26.0, 1.0, 1},
    {ANIM_fire_step_right_one_handed_weapon, 0.0, 1.0, 1},
    {ANIM_fire_kneel_forward_one_handed_weapon_fast, 0.0, 1.0, 1},
    {ANIM_running_one_handed_weapon, 0.0, 0.91000003, 1},
    {ANIM_draw_one_handed_weapon_and_stand_up, 31.0, 1.0, 1},
    {ANIM_aim_one_handed_weapon_left_right, 0.0, 1.0, 1},
    {ANIM_cock_one_handed_weapon_and_turn_around, 0.0, 1.0, 1},
    {ANIM_cock_one_handed_weapon_turn_around_and_stand_up, 0.0, 1.0, 1},
    {ANIM_draw_one_handed_weapon_and_turn_around, 0.0, 1.0, 1},
    {ANIM_drop_weapon_and_show_fight_stance, 248.0, 1.0, 0},
    {ANIM_laughing_in_disbelief, 150.0, 1.0, 0},
    {ANIM_fire_hip_forward_one_handed_weapon, 0.0, 0.89999998, 1},
    {ANIM_fire_standing_left_one_handed_weapon_fast, 0.0, 0.89999998, 1},
    {ANIM_fire_kneel_left_one_handed_weapon_fast, 0.0, 0.89999998, 1},
    {ANIM_draw_one_handed_weapon_and_look_around, 51.0, 1.0, 1},
    {ANIM_aim_one_handed_weapon_left, 0.0, 0.89999998, 1},
    {ANIM_aim_one_handed_weapon_right, 0.0, 0.89999998, 1},
    {ANIM_conversation, 37.0, 1.0, 2},
    {ANIM_conversation_listener, 300.0, 1.0, 2},
    {ANIM_conversation_cleaned, 120.0, 1.0, 2},
    {0xFFFFFFFF, 0.0, 0.0, 0}
};

struct coord3d zeroCoord = { 0 };

#define INTRO_RANDOM_RIFLE_LEN 6
struct intro_random_rifles
{
    PROP props[INTRO_RANDOM_RIFLE_LEN];
};

struct intro_random_rifles random_rifles_in_intro = {
    PROP_CHRKALASH,
    PROP_CHRM16,
    PROP_CHRFNP90,
    PROP_CHRAUTOSHOT,
    PROP_CHRGRENADELAUNCH,
    PROP_CHRSNIPERRIFLE
};

#define INTRO_RANDOM_PISTO_LEN 10
struct intro_random_pistols
{
    PROP props[INTRO_RANDOM_PISTO_LEN];
};

struct intro_random_pistols random_pistols_in_intro = {
    PROP_CHRWPPK,
    PROP_CHRWPPKSIL,
    PROP_CHRSKORPION,
    PROP_CHRUZI,
    PROP_CHRUZI,
    PROP_CHRTT33,
    PROP_CHRTT33,
    PROP_CHRRUGER,
    PROP_CHRLASER,
    PROP_CHRGOLDEN
};

struct coord3d cast_camera_pos    = { 0.0f, 0.0f, 1.0f }; // campos in constructor_menu18_displaycast is set to this, but is then immediately overwritten, so the values here have no effect.
struct coord3d cast_camera_target = { 0.0f, 0.0f, 0.0f };
struct coord3d cast_camera_up     = { 0.0f, 1.0f, 0.0f }; // Display cast character up vector

ModelRenderData cast_renderdata_default = { NULL,
                                            TRUE,
                                            0x00000003,
                                            NULL,

                                            NULL,
                                            0,
                                            0,
                                            0,

                                            0,
                                            0,
                                            0,
                                            0,

                                            0,
                                           {0, 0, 0, 0},
                                           {0, 0, 0, 0},
                                           CULLMODE_BOTH};


struct coord3d cast_camera_offset = { 0.0f, 40.0f, 25.0f }; // vec in constructor_menu18_displaycast is initialized to this, but then gets overwritten before it's read, so these values don't have any effect.

u32 D_8002BAE8 = 0; // unused
u32 D_8002BAEC = 1; // unused

u16 color_palette_entries_50_percent[] = {1, 0x1F, 0x3C1, 0x3DF, 0x7801, 0x781F, 0x7BC1, 0x7BDF};


// forward declarations

#ifdef GEVR_FLAT
/*
 * Local split screen (flat builds): Multiplayer opens on a join page, where
 * each device presses to play (port/src/input.c inputJoinFrame); the order
 * is the player numbers. Multiplayer is there to choose with two devices
 * that could play (the keyboard counts), and the players are the joined ones
 * until the mode select again.
 */
extern s32 netIsActive(void);   /* the game's bool */
extern s32 inputJoinDeviceCount(void);
extern void inputJoinBegin(void);
extern s32 inputJoinFrame(s32 onPrevTab, s32 onStartTab);
extern s32 inputJoinCount(void);
extern const char *inputJoinName(s32 player);
extern void inputSeatsClear(void);
extern s32 inputSeated(void);
extern void inputJoinSetMinimum(s32 players);
extern s32 inputJoinMinimum(void);
extern void inputCouchCoopAdopt(void);
extern void inputJoinOwnFirst(void);
extern bool netCouchCoopStart(int seats);
extern int netCouchCoopActive(void);
extern void netDisconnect(void);
static s32 gevrJoinOpen = FALSE;
/* couch co-op (2026-11-25): the mode select's Co-op, then the join page for it, then the party's menus */
static s32 gevrJoinCoop = FALSE;
/* Multiplayer's first page is the folder's (gevr_online.c): Coop Campaign, Online, Local */
extern void gevrMpFolderOpenLocal(void);

#endif
/* an online co-op party this screen hosts (not a couch party): its Hosting page (gevr_online.c) */
static s32 gevrCoopHostsOnline(void)
{
#ifdef GEVR_FLAT
    if (netCouchCoopActive()) return FALSE;
#endif
    return gevrCoopSession() && gevrCoopIsHost();
}
#ifdef GEVR_FLAT
/* Out of a couch co-op party's menus (to the folders or the mode select): the party ends here */
static void gevrCouchCoopLeave(void)
{
    extern void bossNetSessionForget(void);

    if (netCouchCoopActive())
    {
        bossNetSessionForget();   /* the menus go on: no title reload for a session that dropped */
        netDisconnect();
        inputSeatsClear();
    }
}
#define GEVR_MP_PADS() (inputSeated() ? inputSeated() : joyGetControllerCount())
/* offline, one device is enough: Multiplayer's Co-op starts alone (Versus asks for two on its join page) */
#define GEVR_MP_SELECTABLE() (netIsActive() ? (joyGetControllerCount() >= 2) : (inputJoinDeviceCount() >= 1))
#else
#define GEVR_MP_PADS() joyGetControllerCount()
/* a headset's Multiplayer is online (the Online folder) */
#define GEVR_MP_SELECTABLE() (joyGetControllerCount() >= 2 || gevrOnlineAvailable())
#endif
#ifdef GEVR
/* A co-op party ended from its menus (front.h): couch co-op's session and seats as its
 * own leave does (gevrCouchCoopLeave); online, the goodbye Leave match gives (vr_menus.cpp
 * gevrOnlinePartyEnd: the others hear it, the lobby service too), without its restart.
 * boss.c forgets the session first: its end is not a dropped one's (a title reload: the
 * legal screen, then the folders) */
void gevrCoopPartyEnd(void)
{
    extern void bossNetSessionForget(void);
    extern void gevrOnlinePartyEnd(void);

#ifdef GEVR_FLAT
    if (netCouchCoopActive())
    {
        gevrCouchCoopLeave();
        sysLogPrintf(LOG_NOTE, "coop: the couch party ended from its menus");
        return;
    }
#endif
    if (!netIsActive()) return;
    bossNetSessionForget();
    gevrOnlinePartyEnd();
    sysLogPrintf(LOG_NOTE, "coop: the party ended from its menus");
}
#endif
#ifdef GEVR
/* The Online folder (gevr_online.c, docs/in-game-launcher.md): Multiplayer's Online */
extern s32 gevrOnlineFolderIsOpen(void);
extern void gevrOnlineFolderOpen(void);
extern void gevrOnlineFolderClose(void);
extern s32 gevrOnlineFolderTick(void);
extern Gfx *gevrOnlineFolderDraw(Gfx *DL);
extern s32 gevrMpFolderLevelsUp(void);    /* the Level grid: menu 12's paper */
extern s32 gevrMpFolderFirstPage(void);   /* Multiplayer's first page: the Bond photo beside it */
extern int gevrOnlineAvailable(void);
extern int gevrOnlineInSession(void);
extern int gevrOnlineShowPending(void);
/* hosted or joined from the folder: its sheet stays up until the lobby, the match or the party's menus take over */
static s32 gevrOnlineEntering = FALSE;
static s32 gevrToOnline = FALSE;   /* to Multiplayer's page, the Online folder open */
static s32 gevrOnlineFolderTickWas;   /* the folder's answer this frame (GEVR_MPFOLDER_*) */
#endif

Gfx* frontAddPreviousTabText(Gfx* DL);
s32 check_if_stage_completed_on_difficulty(int stage, DIFFICULTY difficulty);
s32 get_highest_unlocked_difficulty_for_level(s32 arg0);
Gfx *constructor_menu00_legalscreen(Gfx *DL);
Gfx *constructor_menu01_nintendo(Gfx *DL);
Gfx *constructor_menu02_rareware(Gfx *DL);
Gfx *constructor_menu03_eye(Gfx *DL);
Gfx *constructor_menu04_goldeneyelogo(Gfx *DL);
Gfx *constructor_menu05_fileselect(Gfx *DL);
Gfx *constructor_menu06_modesel(Gfx *DL);
Gfx *constructor_menu07_missionsel(Gfx *DL);
Gfx *constructor_menu08_difficulty(Gfx *DL);
Gfx *constructor_menu09_007options(Gfx *DL);
Gfx *constructor_menu0A_briefing(Gfx *DL);
Gfx *constructor_menu0C_missionfailed(Gfx *DL);
Gfx *constructor_menu0D_missioncomplete(Gfx *DL);
Gfx *constructor_menu0E_mpoptions(Gfx *DL);
Gfx *constructor_menu0F_mpcharsel(Gfx *DL);
Gfx *constructor_menu10_mphandicap(Gfx *DL);
Gfx *constructor_menu11_mpcontrol(Gfx *DL);
Gfx *constructor_menu12_mpstage(Gfx *DL);
Gfx *constructor_menu13_mpscenario(Gfx *DL);
Gfx *constructor_menu14_mpteams(Gfx *DL);
Gfx *constructor_menu15_cheat(Gfx *DL);
Gfx *constructor_menu16_nocontrollers(Gfx *DL);
Gfx *constructor_menu17_switchscreens(Gfx *DL);
Gfx *constructor_menu18_displaycast(Gfx *DL);
Gfx *constructor_menu19_spectrum(Gfx *DL);
void disable_all_switches(Model *arg0);
void set_item_visibility_in_objinstance(Model* objinstance, s32 item, s32 mode);
void set_cursor_to_stage_solo(LEVEL_SOLO_SEQUENCE level);
Gfx *display_aligned_white_text_to_screen(Gfx *dl, s32 arg1, s32 arg2, s32 halign, s32 valign, u8 *arg5, struct fontchar *chars, struct font *font);
void setCursorPOSforMode(int mode);
void set_cursor_pos_difficulty(int difficulty);

// end forward declarations.


Gfx *frontPrintText(Gfx *gdl, s32 *x, s32 *y, s8 *text, struct fontchar *second_font_table, struct font *first_font_table, s32 arg6, s32 view_x, s32 view_y, s32 arg9, s32 arga)
{
    if (j_text_trigger != 0)
    {
        gdl = textRenderOutlined(
            gdl,
            x,
            y,
            text,
            second_font_table,
            first_font_table,
            arg6,
            (textglowR.r << 0x18) | (textglowG.r << 0x10) | (textglowB.r << 8) | textglowA.r,
            view_x,
            view_y,
            arg9,
            arga);
    }
    else
    {
        gdl = textRender(
            gdl,
            x,
            y,
            text,
            second_font_table,
            first_font_table,
            arg6,
            view_x,
            view_y,
            arg9,
            arga);
    }

    return gdl;
}


#ifdef GEVR
static s32 frontCheckIfCheatIsUnlockedInSave(s32 cheat);

/*
 * Issue #54: with the launcher's "Unlock all missions and cheats", the Cheat
 * Options menu lists every cheat it can. Only what the menu shows changes:
 * the save is never touched, and fileGetIsCheatUnlocked still reads it, so a
 * target time beaten still earns and saves its cheat as normal. (gepc-ref's
 * D257 patched the save slots as they were read instead; every file then
 * read as fully completed, and a save written while it was on kept that.)
 */
s32 frontCheckIfCheatIsUnlocked(s32 cheat)
{
    extern int VrUnlockAll;

    /* Mario Characters unlocks some cheats as others are (its jump table at 0x800518A0) */
    cheat = gevrFootstepsCheatUnlockAs(cheat);

    if (VrUnlockAll && cheat >= CHEAT_INVINCIBILITY && cheat <= CHEAT_2X_LASER)
    {
        switch (cheat)
        {
            /* never in the menu: button-code and debug cheats */
            case CHEAT_MAXAMMO:
            case CHEAT_DEBUG_UNK5:
            case CHEAT_DEACTIVATE_INVINCIBILITY:
            case CHEAT_LINEMODE:
            case CHEAT_2X_HEALTH:
            case CHEAT_2X_ARMOR:
            case CHEAT_EXTRA_WEAPONS:
            case CHEAT_10X_HEALTH:
            case CHEAT_BONDPHASE:
            case CHEAT_DEBUG_POS:
                break;

            default:
                return 1;
        }
    }
    return frontCheckIfCheatIsUnlockedInSave(cheat);
}

static s32 frontCheckIfCheatIsUnlockedInSave(s32 cheat)
#else
s32 frontCheckIfCheatIsUnlocked(s32 cheat)
#endif
{
    switch(cheat)
    {
        case CHEAT_EXTRA_MP_CHARS:
        case CHEAT_MAXAMMO:
        case CHEAT_DEBUG_UNK5:
        case CHEAT_DEACTIVATE_INVINCIBILITY:
        case CHEAT_LINEMODE:
        case CHEAT_2X_HEALTH:
        case CHEAT_2X_ARMOR:
        case CHEAT_EXTRA_WEAPONS:
        case CHEAT_10X_HEALTH:
        case CHEAT_BONDPHASE:
        case CHEAT_DEBUG_POS:
        case CHEAT_UNLOCK_PAINTBALL:
        case CHEAT_UNLOCK_INVINCIBLE:
        case CHEAT_UNLOCK_DKMODE:
        case CHEAT_UNLOCK_2XGL:
        case CHEAT_UNLOCK_2XRL:
        case CHEAT_UNLOCK_TURBO:
        case CHEAT_UNLOCK_NORADAR:
        case CHEAT_UNLOCK_TINY:
        case CHEAT_UNLOCK_2XTKNIFE:
        case CHEAT_UNLOCK_FAST:
        case CHEAT_UNLOCK_INVIS:
        case CHEAT_UNLOCK_ENEMYRL:
        case CHEAT_UNLOCK_SLOW:
        case CHEAT_UNLOCK_SILVERPPK:
        case CHEAT_UNLOCK_2XHKNIFE:
        case CHEAT_UNLOCK_INFAMMO:
        case CHEAT_UNLOCK_2XFNP0:
        case CHEAT_UNLOCK_GOLDPPK:
        case CHEAT_UNLOCK_2XLASER:
        case CHEAT_UNLOCK_ALLGUNS:
        case CHEAT_UNLOCK_DAM:
        case CHEAT_UNLOCK_FACILITY:
        case CHEAT_UNLOCK_RUNWAY:
        case CHEAT_UNLOCK_SURFACE:
        case CHEAT_UNLOCK_BUNKER:
        case CHEAT_UNLOCK_SILO:
        case CHEAT_UNLOCK_FRIGATE:
        case CHEAT_UNLOCK_SURFACE2:
        case CHEAT_UNLOCK_BUNKER2:
        case CHEAT_UNLOCK_STATUE:
        case CHEAT_UNLOCK_ARCHIVES:
        case CHEAT_UNLOCK_STREETS:
        case CHEAT_UNLOCK_DEPOT:
        case CHEAT_UNLOCK_TRAIN:
        case CHEAT_UNLOCK_JUNGLE:
        case CHEAT_UNLOCK_CONTROL:
        case CHEAT_UNLOCK_CAVERNS:
        case CHEAT_UNLOCK_CRADLE:
        case CHEAT_UNLOCK_AZTEK:
        case CHEAT_UNLOCK_EGYPT:
            return 0;

        case CHEAT_INVINCIBILITY:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_FACILITY);

        case CHEAT_ALLGUNS:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_EGYPT);

        case CHEAT_NO_RADAR_MP:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_FRIGATE);

        case CHEAT_FAST_ANIMATION:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_STATUE);

        case CHEAT_INVISIBILITY:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_ARCHIVES);

        case CHEAT_INFINITE_AMMO:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_CONTROL);

        case CHEAT_DK_MODE:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_RUNWAY);

        case CHEAT_TINY_BOND:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_SURFACE2);

        case CHEAT_SLOW_ANIMATION:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_DEPOT);

        case CHEAT_PAINTBALL:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_DAM);

        case CHEAT_SILVER_PP7:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_TRAIN);

        case CHEAT_GOLD_PP7:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_CRADLE);

        case CHEAT_ENEMY_ROCKETS:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_STREETS);

        case CHEAT_2X_ROCKET_LAUNCHER:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_BUNKER1);

        case CHEAT_2X_GRENADE_LAUNCHER:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_SURFACE1);

        case CHEAT_2X_RCP90:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_CAVERNS);

        case CHEAT_2X_THROWING_KNIFE:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_BUNKER2);

        case CHEAT_2X_HUNTING_KNIFE:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_JUNGLE);

        case CHEAT_2X_LASER:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_AZTEC);

        case CHEAT_TURBO_MODE:
            return fileGetIsCheatUnlocked( fileGetSaveForFoldernum(selected_folder_num), SP_LEVEL_SILO);

        case CHEAT_MAGNUM:
            return fileIsCradleCompletedForFolder(selected_folder_num);

        case CHEAT_LASER:
            return fileIsAztecCompletedOnSecretOr00ForFolder(selected_folder_num);

        case CHEAT_GOLDEN_GUN:
            return fileIsEgyptCompletedOn00ForFolder(selected_folder_num);

        default:
            do {/* WARNING: Do nothing block with infinite loop */
            } while( 1 );
        }
}


char *frontGetPlayersFavoriteWeaponInHand(int player,int hand) {
    return (char *)get_ptr_long_watch_text_for_item(array_favweapon[player][hand]);
}




#ifdef GEVR
/* the laser pointer (or a flat game's mouse) owns the cursor until the stick moves it,
 * or a page puts it on its first row (frontPointerRelease): then until it moves again */
static s32 s_frontPointing = FALSE;
void frontPointerRelease(void) { s_frontPointing = FALSE; }

/*
 * Where the laser, the mouse or a finger is (gevrVrScreenPointer), and whether it moved (2) since
 * a page last took it. take 0 is a look between the pages' ticks (frontPointerElsewhere, before
 * the pads are read): what moved then is still the page's to know.
 */
static s32 frontScreenPointer(f32 *u, f32 *v, s32 take)
{
    extern s32 gevrVrScreenPointer(f32 *u, f32 *v);
    static s32 s_moved;
    s32 hit = gevrVrScreenPointer(u, v);

    if (hit != 1) s_moved = hit == 2;
    else if (s_moved) hit = 2;
    if (take) s_moved = 0;
    return hit;
}

/*
 * Whether the laser or the mouse, at u, v, takes slot's crosshair now (hit: gevrVrScreenPointer's
 * answer, 2 it moved). After a stick (pushed) has moved it, only once it has gone a little way
 * from where it was then: a hand on the stick never holds its laser still, and the crosshair
 * jumped back to it as the stick was let go.
 */
static s32 frontPointerTakes(s32 slot, s32 pushed, s32 hit, f32 u, f32 v)
{
    static struct { s32 held; f32 u, v; } s_was[MAX_PLAYER_COUNT];

    if (pushed || hit == 0)
    {
        s_was[slot].held = pushed && hit != 0;
        s_was[slot].u = u;
        s_was[slot].v = v;
        return 0;
    }
    if (hit != 2) return 0;
    if (s_was[slot].held)
    {
        const f32 du = u - s_was[slot].u;
        const f32 dv = v - s_was[slot].v;

        if (du * du + dv * dv < 0.03f * 0.03f) return 0;
        s_was[slot].held = 0;
    }
    return 1;
}
#endif

void frontUpdateControlStickPosition(void) {
    s8 stickx = joyGetStickX(PLAYER_1);
    s8 sticky = -joyGetStickY(PLAYER_1);


    if (stickx < -5) {
        stickx = (stickx + 5);
    }
    else  if (stickx >= 6) {
        stickx = (stickx - 5);
    }
    else {
        stickx = 0;
    }

    if (stickx >= 71) {
        stickx = 70;
    }
    else {
        if (stickx < -70) {
            stickx = -70;
        }
    }

    if (sticky < -5) {
        sticky = (sticky + 5);
    }
    else  if (sticky >= 6) {
        sticky = (sticky - 5);
    }
    else {
        sticky = 0;
    }

    if (sticky >= 71) {
        sticky = 70;
    }
    else {
        if (sticky < -70) {
            sticky = -70;
        }
    }

    if (stickx > 0) {
        cursor_h_pos += (f32)(( (f32)stickx * 0.075f + 0.5f) * g_GlobalTimerDelta);
    }
    else if (stickx < 0) {
        cursor_h_pos += (f32)(( (f32)stickx * 0.075f - 0.5f) * g_GlobalTimerDelta);
    }

    if ((getPlayer_c_screenleft() + getPlayer_c_screenwidth() - 20.0f) < cursor_h_pos) {
        cursor_h_pos = (getPlayer_c_screenleft() + getPlayer_c_screenwidth() - 20.0f);
    }
    else {
        if (cursor_h_pos < getPlayer_c_screenleft() + 20.0f) {
            cursor_h_pos = getPlayer_c_screenleft() + 20.0f;
        }
    }

    if (sticky > 0) {
        cursor_v_pos += (f32)(( (f32)sticky * 0.075f + 0.5f) * g_GlobalTimerDelta);
    }
    else if (sticky < 0) {
        cursor_v_pos += (f32)(( (f32)sticky * 0.075f - 0.5f) * g_GlobalTimerDelta);
    }

#ifdef GEVR
    {
        /*
         * Laser pointer: a controller pointed at the virtual screen moves the
         * folder cursor to where it points (port/vr/vr_openxr.cpp
         * gevrVrScreenPointer; the screen shows the whole viGetX x viGetY frame).
         * It takes over when the pointed-at spot moves and hands back to the
         * stick as soon as the stick is pushed; the trigger selects (Z).
         */
        extern void gevrVrScreenPointerOwnCursor(void);
        s32 pointing = s_frontPointing;
        f32 u, v;
        s32 hit = frontScreenPointer(&u, &v, 1);

        gevrVrScreenPointerOwnCursor();   /* the crosshair is the spot: the laser draws none */

        /* co-op (#94): a headset following the host's menus shows the host's cursor */
        if (gevrCoopMenuFollowing())
        {
            hit = 0;
        }

        const s32 takes = frontPointerTakes(0, stickx != 0 || sticky != 0, hit, u, v);
        if (stickx != 0 || sticky != 0 || hit == 0)
        {
            pointing = FALSE;
        }
        else if (takes)
        {
            pointing = TRUE;
        }
        if (pointing)
        {
            /* Screen shape 16:9: the folders are a 4:3 canvas centred on the wide screen */
            frontPointerToFrame(0, u, v, &cursor_h_pos, &cursor_v_pos);
        }
        s_frontPointing = pointing;
    }
#endif

    if ((getPlayer_c_screentop() + getPlayer_c_screenheight() - 20.0f) < cursor_v_pos) {
        cursor_v_pos = (getPlayer_c_screentop() + getPlayer_c_screenheight() - 20.0f);
        return;
    }
    if (cursor_v_pos < (getPlayer_c_screentop() + 20.0f)) {
        cursor_v_pos = (getPlayer_c_screentop() + 20.0f);
    }
}



#ifdef GEVR
/*
 * How wide the crosshair is drawn, of its own width, to come out round: less than all of it on
 * a page that fills a wide screen (a match's, the release's folder), not on one in the
 * middle of it (menu_jump_constructor_handler's boxed pages) or in its own part of it (a
 * split screen's lobby, frontFolderPageBegin).
 */
static int gevrBeanFolderStretched(void);
static f32 frontCrosshairSqueeze(void)
{
    const f32 wide = portNativeAspect() * (f32)viGetY() / (f32)viGetX();
    const s32 boxed = bossGetStageNum() == LEVELID_TITLE && !gevrBeanFolderStretched();

    return boxed || wide <= 1.0f ? 1.0f : 1.0f / wide;
}
#endif

Gfx *frontDrawCursor(Gfx *DL)
{
    f32 xypos[2];
    f32 halfedxy[2];
    sImageTableEntry *image;
    s32 unused;
    s32 option;

    option = folder_selection_screen_option_icon;
    if (option == 0) {
        image = crosshairimage;
    }
    else if (option == 1) {
        image = mainfolderimages + IMG_COPY; //COPY
    }
    else if (option == 2) {
        image = mainfolderimages + IMG_DEL;
    }

    texSelect(&DL, image, 4, 0, 0);

    xypos[0] = floorFloat(cursor_h_pos + 0.5f);
    xypos[1] = floorFloat(cursor_v_pos + 0.5f);

    halfedxy[0] = image->width * 0.5f;
    halfedxy[1] = image->height * 0.5f;
#ifdef GEVR
    halfedxy[0] *= frontCrosshairSqueeze();
#endif

    display_image_at_position(&DL, &xypos, &halfedxy, image->width, image->height, 0, 0, 1, 255, 255, 255, 220, (image->level > 0), 0);

    return DL;
}


#ifdef GEVR
extern int gevrBeanFolderUp(void);   /* gevr_bean_foldermesh.inc.h */
extern const void *gevrBeanButtonTile(const char *button);

/* one of the release's button pictures, w by h canvas pixels */
static Gfx *frontBeanButton(Gfx *DL, const char *button, s32 x, s32 y, s32 w, s32 h)
{
    const void *tile = gevrBeanButtonTile(button);
    if (!tile || w <= 0 || h <= 0)
        return DL;
    gDPPipeSync(DL++);
    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetRenderMode(DL++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(DL++, G_CC_DECALRGBA, G_CC_DECALRGBA);
    gDPSetTexturePersp(DL++, G_TP_NONE);
    gDPSetTextureFilter(DL++, G_TF_BILERP);
    gDPSetTextureLUT(DL++, G_TT_NONE);
    gDPLoadTextureBlock(DL++, tile, G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, 16, 0, G_TX_CLAMP, G_TX_CLAMP, 4, 4, G_TX_NOLOD, G_TX_NOLOD);
    gSPTextureRectangle(DL++, x << 2, y << 2, (x + w) << 2, (y + h) << 2, G_TX_RENDERTILE, 0, 0, (16 << 10) / w, (16 << 10) / h);
    return microcode_constructor(DL);
}
#endif

//********************************************************************************************************
// TABS
//********************************************************************************************************

/* word down a tab of the folder, between its text's top and bottom; lit: on the
 * tab's band (the cursor on it); alpha: 0xFF, or 0x70 for a tab not open now */
static Gfx *frontTabWord(Gfx *DL, char *word, s32 top, s32 bottom, s32 lit, s32 alpha)
{
    s32 v;
    s32 h;

    s32 textWidth;
    s32 textHeight;

    setTextSpacingInverted(TRUE);
    textHeight = 0;
    textWidth = 0;
    //text is sideways so textWidth and textHeight are flipped
    textMeasure(&textWidth, &textHeight, word, ptrFontBankGothicChars, ptrFontBankGothic, 0);
#ifdef GEVR
    if (textWidth == 0)
    {
        /* our own words ("START", "HOST", "WATCH") end in no line break, so they measure no
         * line at all: the word sat a half line right, at the tab's edge, and its band was empty.
         * One line's height, as the game's own "START\n" measures */
        s32 unused = 0;
        textMeasure(&textWidth, &unused, "H\n", ptrFontBankGothicChars, ptrFontBankGothic, 0);
    }
#endif
    h = TABS_RIGHT_EDGE - (textWidth / 2);

    if (lit)
    {
        DL = microcode_constructor_related_to_menus(DL, (h - textWidth) + 1, top, h, bottom, 50);
    }

    setTextOrientation(ROT_90CW);

    v = top + (bottom - top) / 2 - (textHeight / 2);
#ifdef GEVR
    /* Bean's folder: the release's tab words, smaller, START and PREVIOUS
     * under their buttons at the band's top (measured on the release's
     * briefing in Xenia, 2026-12-16) */
    if (gevrBeanFolderUp())
    {
        extern f32 text_bean_size;
        const char *button = top == STARTTAB_TEXT_TOP ? "start" : top == PREVTAB_TEXT_TOP ? "b" : NULL;
        h += 4;
        if (button)
        {
            DL = frontBeanButton(DL, button, 392, top - 2, 15, 15);
            v = top + 17;
            setTextOrientation(ROT_90CW);
        }
        text_bean_size = 0.74f;
        DL = textRender(DL, &v, &h, word, ptrFontBankGothicChars, ptrFontBankGothic, alpha, viGetY(), viGetX(), 0, 0);
        text_bean_size = 1.0f;
        setTextOrientation(ROT_NORMAL);
        setTextSpacingInverted(FALSE);
        return DL;
    }
#endif
    DL = textRender(DL, &v, &h, word, ptrFontBankGothicChars, ptrFontBankGothic, alpha, viGetY(), viGetX(), 0, 0);
    setTextOrientation(ROT_NORMAL);
    setTextSpacingInverted(FALSE);
    return DL;
}

Gfx* frontAddStartTabText(Gfx* DL)
{
    g_textPtrTAB1 = langGet(getStringID(LTITLE, TITLE_STR_04_START));
    return frontTabWord(DL, (char *)g_textPtrTAB1, STARTTAB_TEXT_TOP, STARTTAB_TEXT_BOTTOM, tab_start_highlight, 0xFF);
}


s32 frontCheckCursorOnStartTab(void)
{
    if ((TABS_LEFT_EDGE < cursor_h_pos) && (cursor_v_pos <= STARTTAB_TAB_BOTTOM))
    {
        return TRUE;
    }

    return FALSE;
}


Gfx* frontAddPreviousTabText(Gfx* DL)
{
    g_textPtrTAB3 = langGet(getStringID(LTITLE, TITLE_STR_06_PREVIOUS));
    return frontTabWord(DL, (char *)g_textPtrTAB3, PREVTAB_TEXT_TOP, PREVTAB_TEXT_BOTTOM, tab_prev_highlight != 0, 0xFF);
}


u32 frontCheckCursorOnPreviousTab(void)
{
    if ((TABS_LEFT_EDGE < cursor_h_pos) && (PREVTAB_TAB_TOP < cursor_v_pos))
    {
        return 1;
    }
    else
    {
        return 0;
    }
}

void frontSetCursorPositionToNextTab(void)
{
    cursor_h_pos = NEXTTAB_CURSOR_HPOS;
    cursor_v_pos = NEXTTAB_CURSOR_VPOS;
}


Gfx* frontAddNextTabText(Gfx* DL)
{
    s32 v;
    s32 h;

    s32 textWidth;
    s32 textHeight;

    g_textPtrTAB2 = langGet(getStringID(LTITLE, TITLE_STR_05_NEXT)); //"NEXT\n"
    setTextSpacingInverted(TRUE);
    textHeight = 0;
    textWidth = 0;
    //text is sideways so textWidth and textHeight are flipped
    textMeasure(&textWidth, &textHeight, g_textPtrTAB2, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    v = NEXTTAB_TEXT_TOP;
    h = TABS_RIGHT_EDGE - (textWidth / 2);

    if (tab_next_highlight != 0)
    {
        DL = microcode_constructor_related_to_menus(DL, (h - textWidth) + 1, NEXTTAB_TEXT_TOP, h, NEXTTAB_TEXT_BOTTOM, 50);
    }

    setTextOrientation(ROT_90CW);

    v = NEXTTAB_TEXT_HALF - (textHeight / 2);
#ifdef GEVR
    if (gevrBeanFolderUp())
    {
        extern f32 text_bean_size;
        const f32 shrink = 0.74f;
        v = NEXTTAB_TEXT_HALF - (s32)(textHeight * shrink / 2);
        h += 4;
        text_bean_size = shrink;
        DL = textRender(DL, &v, &h, g_textPtrTAB2, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetY(), viGetX(), 0, 0);
        text_bean_size = 1.0f;
    }
    else
#endif
    DL = textRender(DL, &v, &h, g_textPtrTAB2, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetY(), viGetX(), 0, 0);
    setTextOrientation(ROT_NORMAL);
    setTextSpacingInverted(FALSE);
    return DL;
}


u32 frontCheckCursorOnNextTab(void)
{
    if (((TABS_LEFT_EDGE < cursor_h_pos) && (NEXTTAB_TAB_TOP < cursor_v_pos)) && (cursor_v_pos <= PREVTAB_TAB_TOP))
    {
        return TRUE;
    }

    return FALSE;
}



//********************************************************************************************************
//BEGIN MENU SECTIONS
//********************************************************************************************************

//********************************************************************************************************
//LEGAL SCREEN
//********************************************************************************************************
void init_menu00_legalscreen(void)
{
    s32 padding;
    struct coord3d pos;

    musicTrack1Stop();
    maybe_is_in_menu = TRUE;
    g_MenuTimer = 0;
    pos = legalpage_pos;
    load_object_fill_header(PitemZ_entries[PROP_LEGALPAGE].header, PitemZ_entries[PROP_LEGALPAGE].filename, ptr_logo_and_walletbond_DL, 0x3c000, 0);
    modelCalculateRwDataLen(PitemZ_entries[PROP_LEGALPAGE].header);

    logoinst = modelmgrInstantiateModel(PitemZ_entries[PROP_LEGALPAGE].header);
    #ifdef DEBUG
        assert(logoinst);
    #endif
    modelSetScale(logoinst, 1.0f);
    setsuboffset(logoinst, &pos);
    fileValidateSaves();
}


void update_menu00_legalscreen(void)
{
    is_first_time_on_legal_screen = FALSE;
    clear_model_obj(logoinst);
}


void interface_menu00_legalscreen(void)
{
#ifdef REFRESH_PAL
#define MENU_LEGALSCREEN_MENU_TIMER_MAX (50*4+1)
#else
#define MENU_LEGALSCREEN_MENU_TIMER_MAX (60*4+1)
#endif

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
#if defined(ISGOLDFINGER) || defined(USEEXPANSION)
    if (osGetMemSize != 0x00800000)
    {
        frontChangeMenu(MENU_NO_CONTROLLERS, TRUE); //double up as No expansion pak window
        return;
    }
#endif
    g_MenuTimer += g_ClockTimer;

    if (g_MenuTimer >= MENU_LEGALSCREEN_MENU_TIMER_MAX)
    {
        if ((joyGetControllerCount() < 1) && (is_first_time_on_legal_screen))
        {
            frontChangeMenu(MENU_NO_CONTROLLERS, TRUE);
        }
        else
        {
            frontChangeMenu(MENU_NINTENDO_LOGO, TRUE);
        }
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, ANY_BUTTON) && (!is_first_time_on_legal_screen))
    {
        if (!is_first_time_on_main_menu)
        {
            frontChangeMenu(MENU_FILE_SELECT, TRUE);
        }
        else
        {
            frontChangeMenu(MENU_NINTENDO_LOGO, TRUE);
        }
    }
}


/**
 * Render a string of standard text on the legal screen e.g. "TWYCROSS BOARD OF GAME CLASSIFICATION"
 */
Gfx *display_aligned_white_text_to_screen(Gfx *dl, s32 arg1, s32 arg2, s32 halign, s32 valign, u8 *text, struct fontchar *chars, struct font *font)
{
    s32 sp4C;
    s32 sp48;
    s32 x;
    s32 y;

    sp48 = 0;
    sp4C = 0;

    if (text == NULL)
    {
        /* PORT: langGet() had nothing for this slot; it has already said so. */
        return dl;
    }

    textMeasure(&sp4C, &sp48, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = arg1 - ((s32) (halign * sp48) / 2);
    y = arg2 - ((s32) (valign * sp4C) / 2);

    return textRender(dl, &x, &y, text, chars, font, -1, viGetX(), viGetY(), 0, 0);
}


Gfx *constructor_menu00_legalscreen(Gfx *DL)
{
    struct legal_screen_text *legal_text_end;
    struct ModelRenderData renderdata;
    Mtxf *temp;
    Mtxf lookatmtx;
    s32 i;
    u8 *txt;
    Mtxf tmpmtx;
#ifdef GEVR
    /* gepc-ref D50: the lookat below reads this before the function assigns it
     * (the product is multiplied by 0.0f, so the N64 got away with any readable
     * register). Seed it with the array it is given a few lines later. */
    struct legal_screen_text *legal_text_ptr = legalpage_text_array;
#else
    struct legal_screen_text *legal_text_ptr;
#endif

    renderdata = legalscreen_MRD;
    
    DL = clear_framebuffer_black(DL);
    
    matrix_4x4_set_lookat_target(&lookatmtx, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, legal_text_ptr->v_pos * 0.0f);
    
    renderdata.basemtx = &lookatmtx;
    renderdata.mtxlist = (Mtxf *) dynAllocate(logoinst->obj->numMatrices << 6);
    
    matrix_4x4_copy(&lookatmtx, renderdata.mtxlist);
    
    logoinst->render_pos = (union RenderPosView *) renderdata.mtxlist;
    
    modelUpdateNodeRelations(logoinst);
    
    renderdata.flags = 3;
    renderdata.zbufferenabled = 0;
    renderdata.gdl = DL;
    
    subdraw(&renderdata, logoinst);
    
    DL = renderdata.gdl;
    
    for (i = 0; i < logoinst->obj->numMatrices; i++)
    {
        matrix_4x4_copy((Mtxf *)&((s8 *)logoinst->render_pos)[i * 0x40], &tmpmtx);
        matrix_4x4_f32_to_s32(&tmpmtx, &((Mtxf *) logoinst->render_pos)[i]);
    }
    
    DL = microcode_constructor(DL);
    
    legal_text_ptr = legalpage_text_array;
    /* PORT: the original ended at the next global in .data (legalscreen_MRD), which
       only worked because the N64 link placed it right after the array. */
    legal_text_end = legalpage_text_array + ARRAYCOUNT(legalpage_text_array);
    
    do
    {
        DL = display_aligned_white_text_to_screen(DL, legal_text_ptr->h_pos, legal_text_ptr->v_pos, legal_text_ptr->halign, legal_text_ptr->valign, langGet(legal_text_ptr->txtID), ptrFontZurichBoldChars, ptrFontZurichBold);
        legal_text_ptr++;
    }
    while (legal_text_ptr < legal_text_end);
    
    return DL;
}


void reset_menutimer(void) {
    g_MenuTimer = 0;
}

void dummy7F00AAF8(void) {
    // (function likely stub)
}




//********************************************************************************************************
//SWITCH SCREEN
//********************************************************************************************************
void interface_menu17_switchscreens(void)
{
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    g_MenuTimer++;
    if ((g_MenuTimer >= 4) && (!spectrum_related_flag) && (!is_emulating_spectrum))
    {
        maybe_prev_menu = menu_update;
        menu_update = MENU_INVALID;
    }
}


Gfx * constructor_menu17_switchscreens(Gfx * DL)
{
    return clear_framebuffer_black(DL);
}





//********************************************************************************************************
//NINTENDO LOGO
//********************************************************************************************************
void init_menu01_nintendo(void)
{
    struct coord3d pos;

    g_MenuTimer = 0;
    pos = nintendologo_pos;
    load_object_fill_header(PitemZ_entries[PROP_NINTENDOLOGO].header, PitemZ_entries[PROP_NINTENDOLOGO].filename, ptr_logo_and_walletbond_DL, 0x3c000, 0);
    modelCalculateRwDataLen(PitemZ_entries[PROP_NINTENDOLOGO].header);
    logoinst = modelmgrInstantiateModel(PitemZ_entries[PROP_NINTENDOLOGO].header);
    modelSetScale(logoinst, 1.0f);
    setsuboffset(logoinst, &pos);
    musicTrack1Play(M_INTROSWOOSH);
    maybe_is_in_menu = TRUE;
    ninLogoRotRate = -1.39626348019f;
    ninLogoScale = 0.0183333326131f;
}




void update_menu01_nintendo(void)
{
    clear_model_obj(logoinst);
}




void interface_menu01_nintendo(void)
{
#ifdef REFRESH_PAL
/*~= 8.32 * 50 + 1*/
#define NINTENDO_TIMER_MAX 417
#else
/*~= 8.32 * 60 + 1*/
#define NINTENDO_TIMER_MAX 501
#endif

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    g_MenuTimer += g_ClockTimer;

    if (g_MenuTimer >= NINTENDO_TIMER_MAX)
    {
        frontChangeMenu(MENU_RAREWARE_LOGO, TRUE);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, ANY_BUTTON))
    {
        if (!is_first_time_on_main_menu)
        {
            frontChangeMenu(MENU_FILE_SELECT, TRUE);
        }
        else
        {
            prev_keypresses = TRUE;
            frontChangeMenu(MENU_RAREWARE_LOGO, TRUE);
        }
    }
}


Gfx *constructor_menu01_nintendo(Gfx *DL)
{
    ModelRenderData ninlogo;
    s32 padding;
    s32 ambiantlight;
    Mtxf ninlogoMtxf;
    s32 i;

    ninlogo = nintendologo_MRD;

    DL = clear_framebuffer_black(DL);
#ifdef GEVR
    {
        /* Bean: the release puts a line of its own on this screen in place of the
         * spinning logo (its text is compressed in the release, so it is written
         * here). Two left-aligned lines as the release has them, the block
         * centred: its 16:9 placement runs the first line off a 4:3 screen. */
        extern int gevrBeanIsEnabled(void);
        static u8 question[] = "Do you expect me to remove this Nintendo logo screen?\n";
        static u8 answer[] = "No, Mr. Bond, I expect you to die.\n";

        if (gevrBeanIsEnabled())
        {
            s32 height = 0, width = 0, x;

            textMeasure(&height, &width, question, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            x = (viGetX() - width) / 2;
            if (x < 0)
            {
                x = 0;
            }
            DL = microcode_constructor(DL);
            DL = display_aligned_white_text_to_screen(DL, x, (viGetY() * 40) / 100, LEFT_ALIGN, CENTER_ALIGN,
                question, ptrFontZurichBoldChars, ptrFontZurichBold);
            DL = display_aligned_white_text_to_screen(DL, x, (viGetY() * 50) / 100, LEFT_ALIGN, CENTER_ALIGN,
                answer, ptrFontZurichBoldChars, ptrFontZurichBold);
            return DL;
        }
    }
#endif

    // Lights macro? These need to be on one line.
    gSPNumLights(DL++, 1); \
    gSPLight(DL++, &ninlogolight.l[0], 1); \
    gSPLight(DL++, &ninlogolight, 2);

#if defined(VERSION_EU)
    // 0x100000000 ? 0xFFFECD34 = 0x132CC (78540 decimal)
    ambiantlight = 0xFF - ((s32) ((g_MenuTimer * 0xFF) + 0xFFFECD34) / 83);
#else
    // 0x100000000 ? 0xFFFE8F72 = 0x1708E (94350 decimal)
    ambiantlight = 0xFF - ((s32) ((g_MenuTimer * 0xFF) + 0xFFFE8F72) / 100);
#endif
    if (ambiantlight >= 0x100)
    {
        ambiantlight = 0xff;
    }
    if (ambiantlight < 0)
    {
        ambiantlight = 0;
    }

    ninlogolight.a.l.colc[2] = ambiantlight;
    ninlogolight.a.l.colc[1] = ambiantlight;
    ninlogolight.a.l.colc[0] = ambiantlight;
    ninlogolight.a.l.col[2] = ambiantlight;
    ninlogolight.a.l.col[1] = ambiantlight;
    ninlogolight.a.l.col[0] = ambiantlight;

#if defined(VERSION_EU)
    ninLogoRotRate += 0.0209439527243f;
#else
    ninLogoRotRate += 0.017453292f;
#endif

    // Not sure if this is actually an `if` block, but the sp90 variable
    // needs to be declared here for the stack to match.
    if(1)
    {
        Mtxf tmpMtx;

        matrix_4x4_set_rotation_around_y(ninLogoRotRate, &tmpMtx);
        matrix_scalar_multiply_3(ninLogoScale, (f32*)&tmpMtx);

#if defined(VERSION_EU)
        ninLogoScale *= 1.09647190571f;
#else
        ninLogoScale *= 1.07977f;
#endif
        if (ninLogoScale > 1.1f)
        {
            ninLogoScale = 1.1f;
        }

        matrix_4x4_set_lookat_target(&ninlogoMtxf, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
        matrix_4x4_multiply_in_place(&ninlogoMtxf, &tmpMtx);
        matrix_4x4_copy(&tmpMtx, &ninlogoMtxf);
    }

    ninlogo.basemtx = &ninlogoMtxf;

    ninlogo.mtxlist = dynAllocate(logoinst->obj->numMatrices << 6);

    matrix_4x4_copy(&ninlogoMtxf, ninlogo.mtxlist);

    logoinst->render_pos = (union RenderPosView*)ninlogo.mtxlist;

    modelUpdateNodeRelations(logoinst);

    ninlogo.flags = 3;
    ninlogo.zbufferenabled = FALSE;
    ninlogo.gdl = DL;

    subdraw(&ninlogo, logoinst);

    DL = ninlogo.gdl;

    for (i=0; i<logoinst->obj->numMatrices; i++)
    {
        Mtxf tmpMtxf;
        s32 padding2;

        // hack: source address steps by sizeof(Mtxf), but can't get that to match
        matrix_4x4_copy(&((s8*)logoinst->render_pos)[i*0x40], &tmpMtxf);
        matrix_4x4_f32_to_s32(&tmpMtxf, &((Mtxf*)logoinst->render_pos)[i]);

        if(i);
    }

    return DL;
}












//********************************************************************************************************
//RARE LOGO
//********************************************************************************************************

/*
 * Address: 0x7F008B58
*/
void init_menu02_rarelogo(void)
{
    setupRarewareLogoData(ptr_logo_and_walletbond_DL, 0x78000);
    (sndPlaySfx)(g_musicSfxBufferPtr, RARELOGO_SFX, 0);   /* the intro's: past Menu sounds */
}

void update_menu02_rareware(void) {
    return;
}

void interface_menu02_rareware(void)
{
    viSetUseZBuf(FALSE);
    if (isGunBarrelInMode2())
    {
        frontChangeMenu(MENU_EYE_INTRO, TRUE);
        return;
    }
    if (joyGetButtonsPressedThisFrame(PLAYER_1, ANY_BUTTON))
    {
        if (!is_first_time_on_main_menu)
        {
            frontChangeMenu(MENU_FILE_SELECT, TRUE);
            return;
        }
        prev_keypresses = TRUE;
        frontChangeMenu(MENU_EYE_INTRO, TRUE);
    }
}

Gfx * constructor_menu02_rareware(Gfx * DL) {
    return retrieve_display_rareware_logo(DL);
}











//********************************************************************************************************
//GUNBARREL
//********************************************************************************************************
void init_menu03_gunbarrel(void) {
    initializeGunBarrelIntro(ptr_logo_and_walletbond_DL, 0x78000);
    musicTrack1Play(M_INTRO);
    maybe_is_in_menu = TRUE;
}

/*
 * Address: 0x7F00920C
*/
void update_menu_03_gunbarrel(void) {
    clearChrGunModelInstances();
}

void interface_menu03_eye(void) {
    viSetUseZBuf(FALSE);
    if (isGunBarrelInMode9()) {
        frontChangeMenu(MENU_GOLDENEYE_LOGO, TRUE);
        return;
    }
    if (joyGetButtonsPressedThisFrame(PLAYER_1, ANY_BUTTON)) {
        if (!is_first_time_on_main_menu) {
            frontChangeMenu(MENU_FILE_SELECT, TRUE);
            return;
        }
        prev_keypresses = TRUE;
        frontChangeMenu(MENU_GOLDENEYE_LOGO, TRUE);
    }
}

Gfx * constructor_menu03_eye(Gfx * DL) {
    return renderGunbarrelEyeIntroSequence (DL);
}




//********************************************************************************************************
//GOLDENEYE LOGO
//********************************************************************************************************
void init_menu04_goldeneyelogo(void)
{
    struct coord3d pos;

    g_MenuTimer = 0;
    pos = goldeneyelogo_pos;
    load_object_fill_header(PitemZ_entries[PROP_GOLDENEYELOGO].header, PitemZ_entries[PROP_GOLDENEYELOGO].filename, ptr_logo_and_walletbond_DL, 0x3c000, 0);
    modelCalculateRwDataLen(PitemZ_entries[PROP_GOLDENEYELOGO].header);
    logoinst = modelmgrInstantiateModel(PitemZ_entries[PROP_GOLDENEYELOGO].header);
    #ifdef DEBUG
        assert(logoinst);
    #endif

    modelSetScale(logoinst, 1.0f);
    setsuboffset(logoinst, &pos);
}





void update_menu04_goldeneye(void) {
    is_first_time_on_main_menu = FALSE;
    clear_model_obj(logoinst);
}

void interface_menu04_goldeneyelogo(void)
{
#ifdef REFRESH_PAL
#define GOLDENEYELOGO_TIMER_1 50*3
#define GOLDENEYELOGO_TIMER_2 (50/2)*3
#else
#define GOLDENEYELOGO_TIMER_1 60*3
#define GOLDENEYELOGO_TIMER_2 (60/2)*3
#endif

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
    g_MenuTimer += g_ClockTimer;
    if (((!is_first_time_on_main_menu) || (GOLDENEYELOGO_TIMER_1 < g_MenuTimer)) ||
       ((ge_logo_bool && (GOLDENEYELOGO_TIMER_2 < g_MenuTimer)))) {
        if (g_MenuTimer > GOLDENEYELOGO_TIMER_1) {
            if (prev_keypresses) {
                frontChangeMenu(MENU_FILE_SELECT,TRUE);
            }
            else {
                do_extended_cast_display(FALSE);
                frontChangeMenu(MENU_DISPLAY_CAST,TRUE);
            }
        }
        else {
            if ((joyGetButtonsPressedThisFrame(PLAYER_1,ANY_BUTTON)) || ((is_first_time_on_main_menu && ge_logo_bool))) {
                frontChangeMenu(MENU_FILE_SELECT,TRUE);
            }
        }
    }
    else {
        if (joyGetButtonsPressedThisFrame(PLAYER_1,ANY_BUTTON)) {
            ge_logo_bool = TRUE;
        }
    }
}



Gfx *constructor_menu04_goldeneyelogo(Gfx *DL)
{
    ModelRenderData gelogo;
    s32 padding[2];
    Mtxf logoMatrix;
    s32 i;
    LookAt * logoLookAt;
    Mtxf logoReflectMtx;

    gelogo = goldeneyelogo_MRD;

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);

    logoLookAt = (LookAt *)dynAllocateLights(2);
    guLookAtReflect(&logoReflectMtx, logoLookAt, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);

    // Lights macro? These need to be on one line.
    gSPNumLights(DL++, 1); \
    gSPLight(DL++, &gelogolight.l[0], 1); \
    gSPLight(DL++, &gelogolight, 2);

    // gSPLookAt macro expands to gSPLookAtX + gSPLookAtY
    gSPLookAt(DL++, logoLookAt);

    matrix_4x4_set_lookat_target(&logoMatrix, 0.0f, 0.0f, 3000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    gelogo.basemtx = &logoMatrix;
    gelogo.mtxlist = dynAllocate(logoinst->obj->numMatrices << 6);

    matrix_scalar_multiply(1.2f, logoMatrix.m[0]);
    matrix_4x4_copy(&logoMatrix, gelogo.mtxlist);
    logoinst->render_pos = (union RenderPosView*)gelogo.mtxlist;

    modelUpdateNodeRelations(logoinst);

    gelogo.flags = 3;
    gelogo.zbufferenabled = FALSE;
    gelogo.gdl = DL;

    subdraw(&gelogo, logoinst);

    DL = gelogo.gdl;

    for (i=0; i<logoinst->obj->numMatrices; i++)
    {
        Mtxf tempMtxf;
        s32 padding2;

        // hack: source address steps by sizeof(Mtxf), but can't get that to match
        matrix_4x4_copy(&((s8*)logoinst->render_pos)[i*0x40], &tempMtxf);
        matrix_4x4_f32_to_s32(&tempMtxf, &((Mtxf*)logoinst->render_pos)[i]);

        if(i);
    }

    return DL;
}



void disable_all_switches(Model *arg0)
{
    s32 i;
    ModelNode *mnode;

    for (i = 0; i < arg0->obj->numSwitches; i++)
    {
        mnode = arg0->obj->Switches[i];

        if (mnode != NULL && (mnode->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH)
        {
            union ModelRwData *unmrd;
            struct ModelRwData_SwitchRecord *srecord;

            unmrd = modelGetNodeRwData(arg0, mnode);
            srecord = (struct ModelRwData_SwitchRecord *)unmrd;
            srecord->visible = 0;
        }
    }
}


void set_item_visibility_in_objinstance(Model* objinstance, s32 item, s32 mode)
{
    if (objinstance->obj->Switches[item] != NULL)
    {
        ModelRwData_SwitchRecord *rwdata = &modelGetNodeRwData(objinstance, objinstance->obj->Switches[item])->Switch;

        rwdata->visible = mode;
    }
}


//********************************************************************************************************
//WALLETINIT
//********************************************************************************************************

void select_load_bond_picture(Model *objinstance, u32 bondID)
{
#ifdef ALL_BONDS
    set_item_visibility_in_objinstance(objinstance, SW_BROSNAN, (bondID == BOND_BROSNAN)); //brosnan picture
    set_item_visibility_in_objinstance(objinstance, SW_CONNERY, (bondID == BOND_CONNERY));
    set_item_visibility_in_objinstance(objinstance, SW_DALTON, (bondID == BOND_DALTON));
    set_item_visibility_in_objinstance(objinstance, SW_MOORE, (bondID == BOND_MOORE));
    set_item_visibility_in_objinstance(objinstance, SW_BROSNANCOVER, (bondID == BOND_BROSNAN)); //bigger brosnan picture
    set_item_visibility_in_objinstance(objinstance, SW_CONNERYCOVER, (bondID == BOND_CONNERY));
    set_item_visibility_in_objinstance(objinstance, SW_DALTONCOVER, (bondID == BOND_DALTON));
    set_item_visibility_in_objinstance(objinstance, SW_MOORECOVER, (bondID == BOND_MOORE));
#else
    set_item_visibility_in_objinstance(objinstance,SW_BROSNAN,TRUE); //brosnan picture
    set_item_visibility_in_objinstance(objinstance,SW_CONNERY,FALSE);
    set_item_visibility_in_objinstance(objinstance,SW_DALTON,FALSE);
    set_item_visibility_in_objinstance(objinstance,SW_MOORE,FALSE);
    set_item_visibility_in_objinstance(objinstance,SW_BROSNANCOVER,TRUE); //bigger brosnan picture
    set_item_visibility_in_objinstance(objinstance,SW_CONNERYCOVER,FALSE);
    set_item_visibility_in_objinstance(objinstance,SW_DALTONCOVER,FALSE);
    set_item_visibility_in_objinstance(objinstance,SW_MOORECOVER,FALSE);
#endif
}





/**
 * Address 0x7F00B8AC NTSC
*/
void load_walletbond(void)
{
    ModelNode *mnode;
    s32 i;

    if (walletinst[0] == NULL)
    {
        load_object_fill_header(
            PitemZ_entries[PROP_WALLETBOND].header,
            (s8*)PitemZ_entries[PROP_WALLETBOND].filename,
            (u8*)ptr_logo_and_walletbond_DL,
            WALLETBOND_MODEL_BYTES,
            0);

        modelCalculateRwDataLen(PitemZ_entries[PROP_WALLETBOND].header);

        for (i = FOLDER1; i < MAX_FOLDER_COUNT; i++)
        {
            walletinst[i]  = modelmgrInstantiateModelWithAnim(PitemZ_entries[PROP_WALLETBOND].header);
#ifdef GEVR
            if (walletinst[i] != NULL)
                walletinst[i]->render_pos = NULL;   /* none until interface_menu05 gives it one (#418) */
#endif
            #ifdef DEBUG
            assert(walletinst[i]);
            #endif
            modelSetScale(walletinst[i], 1.0f);
        }

        mnode = PitemZ_entries[PROP_WALLETBOND].header->Switches[GFXHIT0_PICS];

        if (mnode != NULL)
        {
            struct ModelRoData_DisplayList_CollisionRecord *srecord;
            struct ModelNode *b;
            Gfx *arg0;

            b = (struct ModelNode *)mnode;
            srecord = b->Data;

            arg0 = (Gfx *)((u8 *)srecord->BaseAddr + ((u32)(uintptr_t)srecord->Primary & 0xffffff)); /* PORT: was s32 arithmetic */
            bgApplyDynamicCCRMLUT(arg0, NULL, CCRMLUT_WALLETBOND);
        }
    }
}




void frontCleanUpWalletBond(void)
{
    s32 i;
#ifdef GEVR
    extern void gevrBeanRepaintForgetOwner(int owner);

    gevrBeanRepaintForgetOwner(1 /* GEVR_PAINT_FOLDER */);   /* the folder's textures go with it */
#endif

    for (i = FOLDER1; i < MAX_FOLDER_COUNT; i++)
    {
        if (walletinst[i] == NULL) { continue; }

        clear_aircraft_model_obj(walletinst[i]);
        walletinst[i] = NULL;
    }
}



//********************************************************************************************************
//FILE SELECT
//********************************************************************************************************
void init_menu05_fileselect(void)
{
    s32 size = 0x78000 - WALLETBOND_MODEL_BYTES; /* PORT: what is left of the 0x78000 allocation after the model */
    Gfx* DL = (Gfx *)(ptr_logo_and_walletbond_DL + WALLETBOND_MODEL_BYTES); /* PORT: was summed as s32, which cut the pointer in half */
    int i;

    prev_keypresses = FALSE;

#ifdef GEVR
#ifdef GEVR_FLAT
    /* a couch co-op party here ends (its mission select's PREVIOUS ends it first and goes
     * to the Coop Campaign page, gevrCoopPartyEnd: no route brings a live party here) */
    gevrCouchCoopLeave();
#endif
    /* co-op (#94): the party arrives here past the legal screen, which reads the saves. A save that
     * could not be read then (port/src/libultra.c) is tried again, before a folder is chosen */
    extern s32 gevrEepromUnread(void);
    if (gevrCoopSession() || gevrEepromUnread())
    {
        fileValidateSaves();
    }
#endif

    if (selected_folder_num < FOLDER1)
    {
        selected_folder_num = FOLDER1;
    }
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    folder_selected_for_deletion = FOLDER_INVALID;
    folder_selected_for_deletion_choice = FOLDER2;
    sub_GAME_7F008DE4(&DL, &size);
    load_walletbond();
    if (maybe_is_in_menu){
        musicTrack1Play(M_FOLDERS);
        maybe_is_in_menu = FALSE;
    }
    g_MenuTimer = 0;
    for(i=1;i<CHEAT_INVALID;i++){
        g_CheatActivated[i] = FALSE;
    }
    g_AppendCheatSinglePlayer = FALSE;
    g_AppendCheatMultiPlayer = FALSE;
}



void update_menu05_filesel(void)
{
    if ((menu_update == MENU_LEGAL_SCREEN) || (maybe_prev_menu == MENU_LEGAL_SCREEN))
    {
        frontCleanUpWalletBond();
    }
}



s32 get_chapter_briefing_entry(s32 briefing)
{
    s32 i;

    for (i = briefing; i >= 0; i--)
    {
        if (mission_folder_setup_entries[i].type != MISSION_PART)
        {
            return i;
        }
    }

    return -1;
}


void toggle_deletion_menu_for_folder(int index)
{
  struct coord2d local_8;

  transform3Dto2DCoords(&folderpositions_camspace[index],&local_8);
  cursor_h_pos = local_8.x + -1.0f;
  cursor_v_pos = local_8.y + 20.0f;
}


/**
 * Address: 7F00BBCC
 * 
 * Tick function for the file folder select screen. Rebuild's each folder model's render matrix
 * then handles input. Also keeps track of the 30 second idle timeout for going back to the legal screen.
 */
#ifdef GEVR
/*
 * A player's input that the cartridge's idle check below cannot see: the VR
 * controllers' laser, buttons and movement (port/vr), the mouse, the keys and
 * touch (port/src/input.c, flat_touch.cpp's fingers). Each source calls
 * gevrMenuActivity when the player does something; the file select takes it
 * as a press, so a player using the menu by pointer is never sent to the
 * attract loop and only an idle one is, after the cartridge's 30 seconds.
 * The head's pose is not activity: a headset left on a desk drifts, and it
 * must still reach the attract loop. test_menu_music_loop.py.
 */
static volatile s32 s_menuActivity;

void gevrMenuActivity(void)
{
    s_menuActivity = 1;
}

static s32 gevrMenuActivityTake(void)
{
    const s32 seen = s_menuActivity;

    s_menuActivity = 0;
    return seen;
}
#endif

void interface_menu05_fileselect(void)
{
    s32 walletnum;
    s32 foldernum;
    Mtxf lookatmtx;
    Mtxf walletmtx;
    struct coord3d *folderpos;

    /**
     *  Accumulate the menu timer if there's been no button inputs and no more than marginal stick input.
     *  The menu timer is checked at the end of this function to determine if we should switch to the legal screen.
     */
    if (((((joyGetButtonsPressedThisFrame(PLAYER_1, ANY_BUTTON) != 0) || (joyGetStickX(0) < -5)) || (joyGetStickX(0) >= 6)) || (joyGetStickY(0) < -5)) || (joyGetStickY(0) >= 6))
    {
        g_MenuTimer = 0;
    }
    else
    {
        g_MenuTimer += g_ClockTimer;
    }
#ifdef GEVR
    /* the pointer, VR, mouse and touch: as a press. And the file select waits
     * while the in-game panel (its Options) is up over it: the player is in a
     * menu, and the attract loop came up behind the open panel. */
    if (gevrMenuActivityTake() || gevrNativePauseOpen())
    {
        g_MenuTimer = 0;
    }
#endif

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    for (walletnum = 0; walletnum < MAX_FOLDER_COUNT; walletnum++)
    {
        folderpos = &folderpositions[walletnum];

        matrix_4x4_set_lookat_target(&lookatmtx, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
        matrix_4x4_set_identity_and_position(folderpos, &walletmtx);
        matrix_scalar_multiply(0.37f, (f32*)&walletmtx);
        matrix_4x4_multiply_in_place(&lookatmtx, &walletmtx);

        walletinst[walletnum]->render_pos = dynAllocate(walletinst[walletnum]->obj->numMatrices << 6);
        matrix_4x4_copy(&walletmtx, &walletinst[walletnum]->render_pos->pos);

        folderpositions_camspace[walletnum].f[0] = walletinst[walletnum]->render_pos->pos.m[3][0];
        folderpositions_camspace[walletnum].f[1] = walletinst[walletnum]->render_pos->pos.m[3][1];
        folderpositions_camspace[walletnum].f[2] = walletinst[walletnum]->render_pos->pos.m[3][2];

        disable_all_switches(walletinst[walletnum]);

        select_load_bond_picture(walletinst[walletnum], fileGetBondForFolder(walletnum));
        set_item_visibility_in_objinstance(walletinst[walletnum], 0xE, 1);
        set_item_visibility_in_objinstance(walletinst[walletnum], 0xD, 1);
    }

#ifdef GEVR
    /* co-op hosted from the folder: the save is the one chosen on the way to
     * Multiplayer, so the Hosting page, not the folders again (once). After
     * the folders' matrices above: this frame's draw (constructor_menu05)
     * still runs and reads them, and a folder made anew by the stage's load
     * had none (report 26c5e098, #418: a crash in matrix_4x4_copy) */
    if (gevrCoopHostsOnline() && gevrMpFolderTakeHosting())
    {
        gamemode = GAMEMODE_SOLO;
        frontChangeMenu(MENU_MP_OPTIONS, FALSE);
        gevrMpFolderOpenHosting();
        return;
    }
#endif

    if (selected_folder_num >= FOLDER1)
    {
        if (selected_folder_num == RAMROM_FOLDERNUM)
        {
            selected_folder_num = selected_folder_num_copy;
        }

        if ((selected_folder_num < FOLDER1) || (selected_folder_num >= MAX_FOLDER_COUNT))
        {
            selected_folder_num = FOLDER1;
        }

        toggle_deletion_menu_for_folder(selected_folder_num);
        selected_folder_num = -1;
    }

    if (folder_selected_for_deletion >= 0)
    {
        if ((joyGetButtonsPressedThisFrame(PLAYER_1, L_JPAD | L_TRIG | L_CBUTTONS) != 0) && (folder_selected_for_deletion_choice == 0))
        {
            folder_selected_for_deletion_choice = 1;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
        }
        else if ((joyGetButtonsPressedThisFrame(PLAYER_1, R_JPAD | R_TRIG | R_CBUTTONS) != 0) && (folder_selected_for_deletion_choice != 0))
        {
            folder_selected_for_deletion_choice = 0;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
        }
        if ((joyGetStickX(0) < -0x2D) && (folder_selected_for_deletion_choice == 0))
        {
            folder_selected_for_deletion_choice = 1;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
        }
        else if ((joyGetStickX(0) >= 0x2E) && (folder_selected_for_deletion_choice != 0))
        {
            folder_selected_for_deletion_choice = 0;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
        }
        if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG | START_BUTTON) != 0)
        {
            if (folder_selected_for_deletion_choice == 0)
            {
                fileDeleteSaveForFolder(folder_selected_for_deletion);
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GUN_M60AMMGUN_3_SFX, NULL);
            }
            else
            {
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GUN_M60AMMGUN_3_SFX, NULL);
            }
            toggle_deletion_menu_for_folder(folder_selected_for_deletion);
            folder_selected_for_deletion = -1;
        }
        else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON) != 0)
        {
            toggle_deletion_menu_for_folder(folder_selected_for_deletion);
            folder_selected_for_deletion = -1;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, GUN_M60AMMGUN_3_SFX, NULL);
        }
    }
    else
    {
        for (foldernum = FOLDER1; foldernum < MAX_FOLDER_COUNT; foldernum++)
        {
            f32 xmax;
            f32 xmin;
            f32 ymax;
            f32 ymin;

            struct rectbbox folderbbox;

            LEVEL_SOLO_SEQUENCE higheststage;
            DIFFICULTY highestdifficulty;

            modelGetXYExtents(walletinst[foldernum], &xmax, &xmin, &ymax, &ymin);
#ifdef GEVR
            /*
             * gepc-ref D221: projectRectCornersTo2D takes {min, max} pairs. The
             * N64 build happened to lay xmax after xmin (and ymax after ymin) on
             * the stack; the decomp's four separate locals carry no such
             * guarantee, so f[1] read whatever sat next to them and the folder
             * hit band collapsed. Pass real pairs with the same values.
             */
            {
                struct coord2d xminmax;
                struct coord2d yminmax;

                xminmax.f[0] = xmin;
                xminmax.f[1] = xmax;
                yminmax.f[0] = ymin;
                yminmax.f[1] = ymax;
                projectRectCornersTo2D(&folderpositions_camspace[foldernum], &xminmax, &yminmax, &folderbbox.right, &folderbbox.left);
            }
#else
            projectRectCornersTo2D(&folderpositions_camspace[foldernum], &xmin, &ymin, &folderbbox.right, &folderbbox.left);
#endif

            if ((folderbbox.right <= cursor_h_pos)
                && (cursor_h_pos <= folderbbox.left)
                && (folderbbox.down <= cursor_v_pos)
                && (cursor_v_pos <= folderbbox.up))
            {
                fileGetHighestStageDifficultyCompletedForFolder(foldernum, &higheststage, &highestdifficulty);
#ifdef DEBUG
                osSyncPrintf("selected file %d\n", foldernum);
#endif

                if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG | START_BUTTON) != 0)
                {
                    if (folder_selection_screen_option_icon == 0)
                    {
                        selected_folder_num = foldernum;
                        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, PAPER_TURN_SFX, NULL);
                    }
                    else if (folder_selection_screen_option_icon == 1)
                    {
                        fileCopyFolderToFirstFree(foldernum);
                        folder_selection_screen_option_icon = 0;
                        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, COPY_FILE_SFX, NULL);
                    }
                    else if (folder_selection_screen_option_icon == 2)
                    {
                        if ((higheststage >= SP_LEVEL_DAM) && (highestdifficulty >= DIFFICULTY_AGENT))
                        {
                            folder_selected_for_deletion = foldernum;
                            folder_selected_for_deletion_choice = 1;
                        }

                        folder_selection_screen_option_icon = 0;
                        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, OPTION_CLICK2_SFX, NULL);
                    }

                    break;
                }
            }
        }

        if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG | START_BUTTON) != 0)
        {
#ifdef GEVR
            if (gevrOnOptions())
            {
                gevrNativePauseOpenPanel();
                sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_LOCK_SFX, NULL);
            }
            else
#endif
            if ((folder_option_COPY_bound.left <= cursor_h_pos)
                && (cursor_h_pos <= folder_option_COPY_bound.right)
                && (folder_option_COPY_bound.up <= cursor_v_pos)
                && (cursor_v_pos <= folder_option_COPY_bound.down))
            {
                folder_selection_screen_option_icon = 1;
                sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_LOCK_SFX, NULL);
            }
            else if ((folder_option_ERASE_bound.left <= cursor_h_pos)
                && (cursor_h_pos <= folder_option_ERASE_bound.right)
                && (folder_option_ERASE_bound.up <= cursor_v_pos)
                && (cursor_v_pos <= folder_option_ERASE_bound.down))
            {
                folder_selection_screen_option_icon = 2;
                sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_LOCK_SFX, NULL);
            }
            else if (folder_selection_screen_option_icon != 0)
            {
                folder_selection_screen_option_icon = 0;
                sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, GUN_M60AMMGUN_3_SFX, NULL);
            }
        }
        else if ((joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON) != 0)
            && (folder_selection_screen_option_icon != 0))
        {
            folder_selection_screen_option_icon = 0;
            sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, GUN_M60AMMGUN_3_SFX, NULL);
        }

        frontUpdateControlStickPosition();
    }

    if (selected_folder_num >= FOLDER1)
    {
#ifdef GEVR
        /*
         * Co-op (#94): the party plays the solo missions, so the folder leads
         * to mission select, as mode select's "Solo" does; the host drives
         * from there (net_coop_menu.c).
         */
        if (gevrCoopSession())
        {
            gamemode = GAMEMODE_SOLO;
            if (gevrCoopHostsOnline())
            {
                /* an online host: its Hosting page first (the code to share), START the missions */
                frontChangeMenu(MENU_MP_OPTIONS, FALSE);
                gevrMpFolderOpenHosting();
                return;
            }
            frontChangeMenu(MENU_MISSION_SELECT, FALSE);
            set_cursor_to_stage_solo(0);
            return;
        }
#endif
        frontChangeMenu(MENU_MODE_SELECT, FALSE);
        setCursorPOSforMode(0);

        return;
    }

    // Change to the legal screen if 30 seconds of no input have elapsed
    /* GEVR: kept (owner, 2026-12-19): the attract loop is the cartridge's. Its
     * intros play the title's theme (M_INTRO) after the folders' (M_FOLDERS),
     * which a player heard as the menu music not looping, so any input the port
     * has counts as a press above (gevrMenuActivity): only an idle player gets
     * the intros. test_menu_music_loop.py. */
#if defined(VERSION_EU)
    if (g_MenuTimer >= 1501) // PAL (50fps): 30 seconds + 1 frame
#else
    if (g_MenuTimer >= 1801) // NTSC (60fps): 30 seconds + 1 frame
#endif
#ifdef GEVR
    /* not with a co-op party waiting on this player's folder */
    if (!gevrCoopSession())
#endif
    {
        frontChangeMenu(MENU_LEGAL_SCREEN, TRUE);
    }
}


char* get_ptr_difficulty_name(s32 difficulty)
{
    char* text = NULL;
    switch (difficulty)
    {
    case 0:
        text = langGet(getStringID(LTITLE, TITLE_STR_19_AGENT)); //Agent
        break;
    case 1:
        text = langGet(getStringID(LTITLE, TITLE_STR_20_SECRETAGENT)); //Secret Agent
        break;
    case 2:
        text = langGet(getStringID(LTITLE, TITLE_STR_21_00AGENT)); //00 Agent
        break;
    case 3:
        text = langGet(getStringID(LTITLE, TITLE_STR_22_007)); //007
        break;
    }
    return text;
}


/**
 * Address: 7F00C408
 * 
 * Render the file folder select screen. That includes the background texture, four 3D wallet models, the progress text written on them,
 * the crosshair cursor, and the "SELECT FILE", "Copy", and "Erase" text and icons.
 *
 * The declaration of difficultytext (spD0) is likely incorrect, if this function is modified
 * make sure to extend difficultytext to avoid overflow.
 */
Gfx *constructor_menu05_fileselect(Gfx *DL)
{
    s32 foldernum;
    struct FolderSelectColour topcolour;
    struct FolderSelectColour bottomcolour;
    s32 j;
    s32 i;
    u8 *langp;
    s32 chapterindex;                       // index of the chapter (MISSION_HEADER) row in mission_folder_setup_entries
    ModelRenderData renderdata;
    s32 missionindex;                       // index of the mission (MISSION_PART) row in mission_folder_setup_entries
    Mtxf mtx;
    f32 folderx;
    struct point2d textpos;
    struct point2d textsize;
    LEVEL_SOLO_SEQUENCE higheststage;
    DIFFICULTY highestdifficulty;
    struct coord2d folderpos2d;             // folder position projected to screen space

    topcolour = unknown_folderselect_constructor;
    bottomcolour = unknown_folderselect_constructor_0;

    /** 
     * The background image doesn't fully cover the screen so it's necessary to clear the back framebuffer to opaque black.
     * This creates the impression of the folder menu having a black border.
     */ 
    DL = clear_framebuffer_black(DL);

    gDPSetCombineLERP(DL++, TEXEL0, PRIMITIVE, ENV_ALPHA, PRIMITIVE, 0, 0, 0, PRIMITIVE, TEXEL0, PRIMITIVE, ENV_ALPHA, PRIMITIVE, 0, 0, 0, PRIMITIVE);
    gDPSetEnvColor(DL++, 0xFF, 0xFF, 0xFF, 0x14);

    // Render the gun barrel background image.
    DL = titleRenderFolderMenuBackground(DL, (s32) floorFloat(((f32) viGetX() * -80.0f) / 1280.0f), &topcolour, &bottomcolour);

    gSPDisplayList(DL++, &dlBasicGeometry);
    gSPDisplayList(DL++, &dlFastPipelineSetup);

    for (j = 3; j >= 0; j--)
    {
        // struct copy
        renderdata = unknown_folderselect;

        renderdata.flags = 3;
        renderdata.zbufferenabled = FALSE;
        renderdata.gdl = DL;

#ifdef GEVR
        /* no matrices yet (the folders made this frame, the update gone
         * elsewhere): not drawn, rather than read through nothing (#418) */
        if (walletinst[j] == NULL || walletinst[j]->render_pos == NULL)
            continue;
#endif
#ifdef GEVR
        {
            /* the release has no screen of folders: GoldenEye's own here, repainted (Bean) */
            extern void gevrBeanFolderPlain(int on);

            gevrBeanFolderPlain(1);
            subdraw(&renderdata, walletinst[j]);
            gevrBeanFolderPlain(0);
        }
#else
        // Render the folder wall model.
        subdraw(&renderdata, walletinst[j]);
#endif

        DL = renderdata.gdl;

        for (i=0; i < walletinst[j]->obj->numMatrices; i++)
        {
            matrix_4x4_copy((Mtxf*)&((s8*)walletinst[j]->render_pos)[i * sizeof(Mtxf)], &mtx);
            matrix_4x4_f32_to_s32(&mtx, &((Mtxf*)walletinst[j]->render_pos)[i]);

        }
    }

    DL = microcode_constructor(DL);
    setTextSpacingInverted(0);

    for (foldernum = FOLDER1; foldernum < MAX_FOLDER_COUNT; foldernum++)
    {
#ifdef GEVR
        /*
         * gepc-ref D295/M-148: the decomp's sizes are smaller than what is
         * written. difficultytext takes a whole difficulty name plus "\n"
         * ("Secret Agent\n" is 14 bytes with its NUL) and overran into the
         * locals after it. missiontext widened alongside, as the reference does.
         */
        char difficultytext[32]; // spD0 (decomp: [4])
        char missiontext[32];    // spBC (decomp: [18]): "Mission <chapter>.<part>\n"
#else
        char difficultytext[4]; // spD0
        char missiontext[18];   // spBC: "Mission <chapter>.<part>\n"
#endif
        s32 padding3;
        struct coord3d * folderworldpos;

        folderworldpos = &folderpositions_camspace[foldernum];

        transform3Dto2DCoords(folderworldpos, &folderpos2d);

        if (foldernum == folder_selected_for_deletion)
        {
            textpos.p[1] = (s32) floorFloat(folderpos2d.f[0]) - 0x31;
            textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x19;

            DL = microcode_constructor_related_to_menus(DL, textpos.p[1], textpos.p[0], textpos.p[1] + 0x63, textpos.p[0] + 0x2A, 0x32);

            langp = langGet(getStringID(LTITLE, TITLE_STR_23_ERASEFILE)); /* Erase file? */
            textpos.p[1] = (s32) floorFloat(folderpos2d.f[0]) - 0x2F;
            textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x1E;

            DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0xEBD879FF, viGetX(), viGetY(), 0, 0);

            langp = langGet(getStringID(LTITLE, TITLE_STR_24_CANCEL)); /* cancel */
            textpos.p[1] = (s32) floorFloat(folderpos2d.f[0]) - 0x2F;
            textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x32;

            if (folder_selected_for_deletion_choice != 0)
            {
                textsize.p[0] = 0;
                textsize.p[1] = 0;
                textMeasure(&textsize.p[1], &textsize.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                DL = microcode_constructor_related_to_menus(DL, textpos.p[1] - 1, textpos.p[0] - 1, textsize.p[0] + textpos.p[1] + 3, textsize.p[1] + textpos.p[0], 0x32);
                DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
            }
            else
            {
                DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0xEBD879FF, viGetX(), viGetY(), 0, 0);
            }

            langp = langGet(getStringID(LTITLE, TITLE_STR_25_CONFIRM)); /* confirm */

            folderx = floorFloat(folderpos2d.f[0]);
            textpos.p[1] = (((j_text_trigger != 0) ? 0x17 : -1) + (s32) folderx) - 1;
            textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x32;

            if (folder_selected_for_deletion_choice != 0)
            {
                DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0xEBD879FF, viGetX(), viGetY(), 0, 0);
            }
            else
            {
                textsize.p[0] = 0;
                textsize.p[1] = 0;
                textMeasure(&textsize.p[1], &textsize.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                DL = microcode_constructor_related_to_menus(DL, textpos.p[1] - 1, textpos.p[0] - 1, textsize.p[0] + textpos.p[1] + 3, textsize.p[1] + textpos.p[0], 0x32);
                DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
            }

        }
        else
        {
            fileGetHighestStageDifficultyCompletedForFolder(foldernum, &higheststage, &highestdifficulty);

            if ((higheststage >= SP_LEVEL_DAM) && (highestdifficulty >= DIFFICULTY_AGENT))
            {
                langp = get_ptr_difficulty_name(highestdifficulty);

#ifdef GEVR
                if (!langIsNone((const u8 *) langp))   /* NULL, or a hack's stand-in (language.c) */
#else
                if (langp != NULL)
#endif
                {
                    strcpy((char *)&difficultytext, langp);
                    strcat((char *)&difficultytext, "\n");

                    textsize.p[0] = 0;
                    textsize.p[1] = 0;

                    textMeasure(&textsize.p[1], &textsize.p[0], (char *)&difficultytext, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                    textpos.p[1] = ((s32) floorFloat(folderpos2d.f[0]) - (textsize.p[0] / 2)) - 1;
                    textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x15;
                    DL = textRender(DL, &textpos.p[1], &textpos.p[0], (char *)&difficultytext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xEBD879FF, viGetX(), viGetY(), 0, 0);
                }

                if (highestdifficulty != DIFFICULTY_007)
                {
                    chapterindex = -1;

                    strcpy(missiontext, langGet(getStringID(LTITLE, TITLE_STR_26_MISSION))); /* Mission */

                    for (missionindex = 0; mission_folder_setup_entries[missionindex].folder_text_preset != 0; missionindex++)
                    {
                        if (higheststage == mission_folder_setup_entries[missionindex].mission_num)
                        {
                            chapterindex = get_chapter_briefing_entry(missionindex);
                            break;
                        }
                    }

                    if (chapterindex >= 0)
                    {
                        strcat((char *)missiontext, (char *)mission_folder_setup_entries[chapterindex].string_ptr);
                        strcat((char *)missiontext, ".");
                    }

                    strcat((char *)missiontext, (char *)mission_folder_setup_entries[missionindex].string_ptr);
                    strcat((char *)missiontext, "\n");
                    textsize.p[0] = 0;
                    textsize.p[1] = 0;

                    textMeasure(&textsize.p[1], &textsize.p[0], (char *)missiontext, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                    textpos.p[1] = ((s32) floorFloat(folderpos2d.f[0]) - (textsize.p[0] / 2)) - 1;
                    textpos.p[0] = (s32) floorFloat(folderpos2d.f[1]) + 0x2D;

                    DL = textRender(DL, &textpos.p[1], &textpos.p[0], (char *)missiontext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xEBD879FF, viGetX(), viGetY(), 0, 0);
                }
            }
        }
    }

    {
        // The above for loops makes a lot of compiler temp variables on the stack,
        // These need to be declared sometime after the above for loop.
        struct coord2d copypos;
        struct coord2d copyhalfsize;
        struct coord2d erasepos;
        struct coord2d erasehalfsize;
        struct coord2d selectpos;
        struct coord2d selecthalfsize;

        setTextSpacingInverted(0);

        langp = langGet(getStringID(LTITLE, TITLE_STR_27_COPY)); /* Copy */

        textsize.p[0] = 0;
        textsize.p[1] = 0;

        textMeasure(&textsize.p[1], &textsize.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        textpos.p[0] = 285 - (textsize.p[1] / 2);
        textpos.p[1] = 247;

        DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
        folder_option_COPY_bound.right = (f32) (textsize.p[0] + textpos.p[1]);

        langp = langGet(getStringID(LTITLE, TITLE_STR_28_ERASE)); /* Erase */

        textsize.p[0] = 0;
        textsize.p[1] = 0;

        textMeasure(&textsize.p[1], &textsize.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        textpos.p[1] = 357;
        textpos.p[0] = 285 - (textsize.p[1] / 2);

        DL = textRender(DL, &textpos.p[1], &textpos.p[0], langp, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);

        folder_option_ERASE_bound.right = (f32) (textsize.p[0] + textpos.p[1]);

        copypos.f[0] = 225.0f;
        copypos.f[1] = 285.0f;

        copyhalfsize.f[0] = (f32) (mainfolderimages + IMG_COPY)->width * 0.5f;
        copyhalfsize.f[1] = (f32) (mainfolderimages + IMG_COPY)->height * 0.5f;

        texSelect(&DL, mainfolderimages, 4, 0, 0);
        display_image_at_position(&DL, &copypos.f[0], &copyhalfsize.f[0], mainfolderimages->width, mainfolderimages->height, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, (s32) mainfolderimages->level > 0, 0);

        folder_option_COPY_bound.left = copypos.f[0] - copyhalfsize.f[0];
        folder_option_COPY_bound.up = copypos.f[1] - copyhalfsize.f[1];
        folder_option_COPY_bound.down = copypos.f[1] + copyhalfsize.f[1];

        erasepos.f[0] = 335.0f;
        erasepos.f[1] = 285.0f;

        erasehalfsize.f[0] = (mainfolderimages + IMG_DEL)->width * 0.5f;
        erasehalfsize.f[1] = (mainfolderimages + IMG_DEL)->height * 0.5f;

        texSelect(&DL, mainfolderimages + IMG_DEL, 4, 0, 0);
        display_image_at_position(&DL, &erasepos.f[0], &erasehalfsize.f[0], (mainfolderimages + IMG_DEL)->width, (mainfolderimages + IMG_DEL)->height, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, (s32) (mainfolderimages + IMG_DEL)->level > 0, 0);

        folder_option_ERASE_bound.left = (f32) (erasepos.f[0] - erasehalfsize.f[0]);
        folder_option_ERASE_bound.up = (f32) (erasepos.f[1] - erasehalfsize.f[1]);
        folder_option_ERASE_bound.down = (f32) (erasepos.f[1] + erasehalfsize.f[1]);

        selectpos.f[0] = 110.0f;
        selectpos.f[1] = 285.0f;

        selecthalfsize.f[0] = (mainfolderimages + IMG_SEL)->width * 0.5f;
        selecthalfsize.f[1] = (mainfolderimages + IMG_SEL)->height * 0.5f;

        texSelect(&DL, mainfolderimages + IMG_SEL, 4, 0, 0);
        display_image_at_position(&DL, &selectpos.f[0], &selecthalfsize.f[0], (mainfolderimages + IMG_SEL)->width, (mainfolderimages + IMG_SEL)->height, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, (s32) (mainfolderimages + IMG_SEL)->level > 0, 0);
#ifdef GEVR
        {
            s32 x = GEVR_OPTIONS_X;
            s32 y = GEVR_OPTIONS_Y;
            s32 h = 0;
            s32 w = 0;

            textMeasure(&h, &w, "Options", ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            gevr_folder_option_OPTIONS_bound.left = (f32)(x - 4);
            gevr_folder_option_OPTIONS_bound.right = (f32)(x + w + 4);
            gevr_folder_option_OPTIONS_bound.up = (f32)(y - 3);
            gevr_folder_option_OPTIONS_bound.down = (f32)(y + 15);
            /* white as Copy and Erase are, gold under the cursor, grey while they're chosen */
            DL = textRender(DL, &x, &y, "Options", ptrFontZurichBoldChars, ptrFontZurichBold,
                            folder_selection_screen_option_icon != 0 ? 0x707070FF : gevrOnOptions() ? 0xEBD879FF : -1,
                            viGetX(), viGetY(), 0, 0);
            /* an update waiting (the update check's, vr_menus.cpp): a red dot at the word's
             * top right, 7 pixels round, a row at a time as frontScrollArrow's triangle */
            if (gevrUpdateWaiting())
            {
                static const s8 dot[7] = { 1, 2, 3, 3, 3, 2, 1 };
                const s32 cx = GEVR_OPTIONS_X + w + 4;
                s32 k;

                for (k = 0; k < 7; k++)
                {
                    DL = microcode_constructor_related_to_menus(DL, cx - dot[k], GEVR_OPTIONS_Y - 4 + k, cx + dot[k] + 1,
                                                                GEVR_OPTIONS_Y - 3 + k, 0xE0402CFF);
                }
            }
        }
        {
            /* a line under the folders (vr_menus.cpp gevrTitleInfoLine): the save check
             * while it looks (it never holds the game up), as v0.5.34's launcher showed it */
            extern const char *gevrTitleInfoLine(void);
            const char *line = gevrTitleInfoLine();

            if (line != NULL && line[0])
            {
                s32 lx = 0;
                s32 ly = 308;
                s32 lh = 0;
                s32 lw = 0;

                textMeasure(&lh, &lw, (char *)line, ptrFontBankGothicChars, ptrFontBankGothic, 0);
                lx = 220 - lw / 2;
                if (lx < 8) lx = 8;
                DL = textRender(DL, &lx, &ly, (char *)line, ptrFontBankGothicChars, ptrFontBankGothic, 0xB0B0B0FF,
                                viGetX(), viGetY(), 0, 0);
            }
        }
#endif
    }

    if (folder_selected_for_deletion < 0)
    {
        DL = frontDrawCursor(DL);
    }

    return DL;
}


//********************************************************************************************************
//MODE SELECT
//********************************************************************************************************
#ifdef GEVR
/*
 * Bean's folder: the release lays its main menu out higher and to the right
 * of GoldenEye's, its rows closer (measured on the release's own main menu in
 * Xenia, 2026-12-16): the first row's text at (200, 125) of the 440x330
 * canvas, 27 apart. Under Bond's photograph a hint with the release's A
 * button says what the highlighted row does (owner: our rows, the release's
 * layout and hint).
 */
#define MODESEL_X(x)   ((x) + (gevrBeanFolderUp() ? 50 : 0))
#define MODESEL_ROW(r) (gevrBeanFolderUp() ? 125 + (r) * 27 : MODE_ROW_Y(r))

static Gfx *frontModeselHint(Gfx *DL)
{
    static const char *const hints[] = { "Play a mission\non your own\n", "Play with\nfriends\n", "Turn cheats\non and off\n", "See what\nyou have earned\n" };
    const s32 row = mission_difficulty_highlighted == DIFFICULTY_AGENT ? 0 : mission_difficulty_highlighted == DIFFICULTY_SECRET ? 1
                  : mission_difficulty_highlighted == DIFFICULTY_00 ? 2 : mission_difficulty_highlighted == DIFFICULTY_007 ? 3 : -1;
    s32 x = 70, y = 219;
    if (!gevrBeanFolderUp() || row < 0)
        return DL;
    DL = frontBeanButton(DL, "a", 51, 218, 15, 15);
    return frontPrintText(DL, &x, &y, (s8 *)hints[row], ptrFontZurichBoldChars, ptrFontZurichBold, 0x80, viGetX(), viGetY(), 0, 0);
}
#else
#define MODESEL_X(x)   (x)
#define MODESEL_ROW(r) (0xdc + (r) * 0x20)
#endif

void init_menu06_modeselect(void)
{
#ifdef GEVR_FLAT
    /* out of Multiplayer: every device is player 1's again (a join's seats) */
    gevrJoinOpen = FALSE;
    gevrJoinCoop = FALSE;
    /* out of a couch co-op party's menus: the party ends (net_core.c netCouchCoopStart) */
    gevrCouchCoopLeave();
    inputSeatsClear();
#endif
#ifdef GEVR
    gevrOnlineEntering = FALSE;
    gevrOnlineFolderClose();
#endif
#ifdef GEVR_PC
    /* the Cheat Options page's Unlock all, read live (test_cheats_page_play.py) */
    sysLogPrintf(LOG_NOTE, "cheats: Facility=%d 007=%d",
                 fileIsStageUnlockedAtDifficulty(selected_folder_num, SP_LEVEL_FACILITY, DIFFICULTY_AGENT),
                 fileIs007ModeUnlocked(selected_folder_num) || get_debug_007_unlock_flag());
#endif
    gamemode = GAMEMODE_INTRO;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    load_walletbond();
    fileUpdateBondInCurrentFolder();
}


void update_menu06_modesel(void) 
{
    return;
}


void interface_menu06_modesel(void)
{
    u32 i;

    is_cheat_menu_available = FALSE;
    for (i=CHEAT_EXTRA_MP_CHARS; i != CHEAT_INVALID; i++)
    {
        if (frontCheckIfCheatIsUnlocked(i))
        {
            cheat_available[i] = TRUE;
            is_cheat_menu_available = TRUE;
        }
        else
        {
            cheat_available[i] = FALSE;
        }
    }
#ifdef GEVR
    /* the one cheat page (gevrCheatRowsBuild): its Unlock all and Gun size rows are
     * there before the file has earned a cheat */
    if (!netIsActive()) is_cheat_menu_available = TRUE;
#endif
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);

    disable_all_switches(walletinst[0]);
    select_load_bond_picture(walletinst[0], fileGetBondForFolder(selected_folder_num));
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PHOTOBOND, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_EYESONLY, 1);
    tab_prev_highlight = FALSE;
    mission_difficulty_highlighted = DIFFICULTY_MULTI;
    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = TRUE;
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
        {
            tab_prev_selected = TRUE;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, 0);
        }
    }
#ifdef GEVR
    else if (MODE_ROW_AT(3) <= cursor_v_pos)
    {
        mission_difficulty_highlighted = DIFFICULTY_007;   /* the fourth row's highlight */
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
        {
            gevrAchPageWanted = TRUE;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, 0);
        }
    }
#endif
    else if ((is_cheat_menu_available) && (MODE_ROW_AT(2) <= cursor_v_pos))
    {
        mission_difficulty_highlighted = DIFFICULTY_00;
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
        {
            gamemode = GAMEMODE_CHEATS;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, 0);
        }
    }
    else if ((MODE_ROW_AT(1) <= cursor_v_pos) && GEVR_MP_SELECTABLE())
    {
        mission_difficulty_highlighted = DIFFICULTY_SECRET;
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
        {
            gamemode = GAMEMODE_MULTI;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, 0);
        }
    }
    else
    {
        mission_difficulty_highlighted = DIFFICULTY_AGENT;
        if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
        {
            gamemode = GAMEMODE_SOLO;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, 0);
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, 0);
    }
    frontUpdateControlStickPosition();
    if (gamemode == GAMEMODE_SOLO)
    {
        frontChangeMenu(MENU_MISSION_SELECT, FALSE);
        set_cursor_to_stage_solo(0);
        return;
    }
    if (gamemode == GAMEMODE_MULTI)
    {
#ifdef GEVR
        if (!netIsActive())
        {
            gevrMpFolderOpen();   /* Coop Campaign, Online or Local Multiplayer (gevr_online.c) */
        }
#endif
        frontChangeMenu(MENU_MP_OPTIONS, FALSE);
        return;
    }
    if (gamemode == GAMEMODE_CHEATS)
    {
#ifdef GEVR
        gevrCheatsFor = GEVR_CHEATS_SOLO;
#endif
        frontChangeMenu(MENU_CHEAT, FALSE);
        return;
    }
#ifdef GEVR
    if (gevrAchPageWanted)
    {
        gevrAchPageWanted = FALSE;
        frontChangeMenu(MENU_ACHIEVEMENTS, FALSE);
        return;
    }
#endif
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_FILE_SELECT, FALSE);
    }
}


// Address 0x7F00D5E8 NTSC
Gfx *frontSetupMenuBackground(Gfx *DL)
{
    s32 padding;
    f32 temp_f0;
    f32 temp_f2;
    ModelRenderData sp10C;
    s32 i;
    Mtxf spC8;
    Mtxf sp88;
    Mtxf sp48;

    temp_f0 = folderpositions[selected_folder_num].f[0];
    temp_f2 = folderpositions[selected_folder_num].f[1];

    sp10C = D_8002AF84;

    temp_f0 += D_8002AFC4;
    temp_f2 += D_8002AFC8;

    matrix_4x4_set_lookat_target(&spC8, temp_f0, temp_f2, 4000.0f + D_8002AFCC, temp_f0, temp_f2, 0.0f, 0.0f, 1.0f, 0.0f);
    matrix_4x4_set_identity_and_position(&folderpositions[selected_folder_num], &sp88);
    matrix_scalar_multiply(0.25f, sp88.m[0]);
    matrix_4x4_multiply_in_place(&spC8, &sp88);

    sp10C.basemtx = &sp88;

    sp10C.mtxlist = dynAllocate(walletinst[0]->obj->numMatrices << 6);

    matrix_4x4_copy(&sp88, sp10C.mtxlist);

    walletinst[0]->render_pos = (union RenderPosView*)sp10C.mtxlist;

    sp10C.flags = 3;
    sp10C.zbufferenabled = FALSE;
    sp10C.gdl = DL;

#ifdef GEVR
    /*
     * PORT probe. The mission-select background is this 3D wallet/folder
     * scene, and it is coming out black. Report once a second what the scene
     * is being built from, so one capture distinguishes "never submitted"
     * from "submitted but positioned off-screen" - they need different fixes.
     */
    {
        static u32 lastLog = 0;
        u32 now = sysGetMicroseconds() / 1000000;
        if (now != lastLog) {
            lastLog = now;
            /* Trace only the first two background draws, keeping logcat bounded. */
            static u32 traceCount = 0;
            if (traceCount < 2) {
                gevrModelTraceNextDraw();
                traceCount++;
            }
            sysLogPrintf(LOG_NOTE,
                "menubg: folder=%d pos=(%.1f,%.1f) mtx=%d inst=%p obj=%p list=%p",
                (s32)selected_folder_num,
                (double)folderpositions[selected_folder_num].f[0],
                (double)folderpositions[selected_folder_num].f[1],
                (s32)walletinst[0]->obj->numMatrices,
                (void *)walletinst[0], (void *)walletinst[0]->obj,
                (void *)sp10C.mtxlist);
        }
    }
#endif
    {
        Gfx *gevrBefore = sp10C.gdl;
#ifdef GEVR
        gDPNoOpTag(sp10C.gdl++, 0x47450000 | (current_menu & 0xff));
#endif
        subdraw(&sp10C, walletinst[0]);
#ifdef GEVR
        gDPNoOpTag(sp10C.gdl++, 0x4745ffff);
        /*
         * PORT probe. The DL dump showed geometry reaching the renderer with a
         * correct 440x330 scissor and colour image, so the question is whether
         * any of it is the wallet. This is the command count subdraw emitted
         * for it: ~0 means the model produced nothing and the fault is in the
         * model/skeleton walk, a few hundred means it is drawn and landing
         * somewhere invisible.
         */
        {
            static u32 lastCmdLog = 0;
            u32 nowCmd = sysGetMicroseconds() / 1000000;
            if (nowCmd != lastCmdLog) {
                lastCmdLog = nowCmd;
                sysLogPrintf(LOG_NOTE, "menubg: subdraw emitted %d Gfx commands",
                        (s32)(sp10C.gdl - gevrBefore));
            }
        }
#endif
    }

    DL = sp10C.gdl;

    for (i=0; i<walletinst[0]->obj->numMatrices; i++)
    {
        // hack: source address steps by sizeof(Mtxf), but can't get that to match
        matrix_4x4_copy(&((s8*)walletinst[0]->render_pos)[i*0x40], &sp48);
        matrix_4x4_f32_to_s32(&sp48, &((Mtxf*)walletinst[0]->render_pos)[i]);
    }


    return DL;
}



void setCursorPOSforMode(int mode)
{
    cursor_h_pos = (f32)MODESEL_X(126);
    cursor_v_pos = (f32)(MODESEL_ROW(mode) + 6);
}




Gfx* constructor_menu06_modesel(Gfx* DL)
{
    char *textstring;
    s32 x;
    s32 y;
    s32 y2;
    s32 x2;
    s32 text_color;

    DL = viSetFillColor(DL,0,0,0);
    DL = viFillScreen(DL);
    #ifdef VERSION_EU
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
    #endif
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    x = MODESEL_X(0x96);
    y = MODESEL_ROW(0);
    DL = frontPrintText(DL, &x, &y, "1.\n", ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    textstring = langGet((g_AppendCheatSinglePlayer != 0) ? getStringID(LTITLE, TITLE_STR_117_CHEATSELECTMISSION) : getStringID(LTITLE, TITLE_STR_29_SELECTMISSION));

    textMeasure(&x2, &y2, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    x = MODESEL_X(0xAA);
    y = MODESEL_ROW(0);
    if (mission_difficulty_highlighted == 0)
    {
        DL = microcode_constructor_related_to_menus(DL, MODESEL_X(0x94), MODESEL_ROW(0) - 2, MODESEL_X(y2 + 0xAF), MODESEL_ROW(0) + 14, 0x32);
    }

    DL = frontPrintText(DL, &x, &y, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    x = MODESEL_X(0x96);
    y = MODESEL_ROW(1);
    if (GEVR_MP_SELECTABLE())
    {
        text_color = 0xFF;
    }
    else
    {
        text_color = 0x70;
    }
    DL = frontPrintText(DL, &x, &y, "2.\n", ptrFontZurichBoldChars, ptrFontZurichBold, text_color, viGetX(), viGetY(), 0, 0);

    textstring = langGet((g_AppendCheatMultiPlayer != 0) ? getStringID(LTITLE, TITLE_STR_276_CHEATMULTIPLAYER) : getStringID(LTITLE, TITLE_STR_30_MULTIPLAYER));

    textMeasure(&x2, &y2, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    x = MODESEL_X(0xAA);
    y = MODESEL_ROW(1);
    if (mission_difficulty_highlighted == 1)
    {
        DL = microcode_constructor_related_to_menus(DL, MODESEL_X(0x94), MODESEL_ROW(1) - 2, MODESEL_X(y2 + 0xAF), MODESEL_ROW(1) + 14, 0x32);
    }
    DL = frontPrintText(DL, &x, &y, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, text_color, viGetX(), viGetY(), 0, 0);

    if (is_cheat_menu_available != 0)
    {
        x = MODESEL_X(0x96);
        y = MODESEL_ROW(2);
        DL = frontPrintText(DL, &x, &y, "3.\n", ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        textstring = langGet(getStringID(LTITLE, TITLE_STR_31_CHEATOPTIONS));

        textMeasure(&x2, &y2, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        x = MODESEL_X(0xAA);
        y = MODESEL_ROW(2);
        if (mission_difficulty_highlighted == 2)
        {
            DL = microcode_constructor_related_to_menus(DL, MODESEL_X(0x94), MODESEL_ROW(2) - 2, MODESEL_X(y2 + 0xAF), MODESEL_ROW(2) + 14, 0x32);
        }
        DL = frontPrintText(DL, &x, &y, textstring, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }

#ifdef GEVR
    {
        /* 4. Achievements, with the count (the page: init_menu_achievements) */
        char label[40];

        x = MODESEL_X(0x96);
        y = MODESEL_ROW(3);
        DL = frontPrintText(DL, &x, &y, is_cheat_menu_available ? "4.\n" : "3.\n", ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        snprintf(label, sizeof(label), "ACHIEVEMENTS %d/%d\n", gevrAchUnlockedCount(), gevrAchCount());
        textMeasure(&x2, &y2, label, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = MODESEL_X(0xAA);
        y = MODESEL_ROW(3);
        if (mission_difficulty_highlighted == DIFFICULTY_007)
        {
            DL = microcode_constructor_related_to_menus(DL, MODESEL_X(0x94), MODESEL_ROW(3) - 2, MODESEL_X(y2 + 0xAF), MODESEL_ROW(3) + 14, 0x32);
        }
        DL = frontPrintText(DL, &x, &y, label, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }
    DL = frontModeselHint(DL);
#endif
    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);
    return DL;
}


#ifdef GEVR
/*
 * The Achievements page (docs/achievements.md), the mode select's fourth row:
 * the game's own view of the list the in-game panel also shows
 * (port/vr/gevr_achievements_ui.h). The rules and what is unlocked are
 * gevr_achievements.c's, read here each frame; this page keeps only which
 * page it is on. Fifteen to a page in the rules' order, turned as the
 * briefing's are (owner, 2026-12-15: pages, not a scrolling list): NEXT and
 * PREVIOUS, or left and right (the d-pad, L and R, the C buttons); PREVIOUS
 * or B on the first page goes back. A row: the name ("???" for a secret one
 * still locked, "[VR]" for a headset's), and on the right the day it was
 * unlocked (red), a counted one's progress, or Locked. The highlighted one's
 * description sits under the list.
 */
#include <time.h>

#define GEVR_ACHP_ROWS  15      /* four pages of the sixty (owner: the page's foot was empty) */
#define GEVR_ACHP_TOP   0x36
#define GEVR_ACHP_PITCH 0x0F
#define GEVR_ACHP_LEFT  0x37
#define GEVR_ACHP_RIGHT 0x17A

static s32 gevrAchPage;         /* the page shown, from 0 */
static s32 gevrAchPageHi;       /* the highlighted one, of the whole list */

static s32 gevrAchPageCount(void)
{
    return (gevrAchCount() + GEVR_ACHP_ROWS - 1) / GEVR_ACHP_ROWS;
}

/* this page's first one and how many it holds */
static s32 gevrAchPageFirst(void) { return gevrAchPage * GEVR_ACHP_ROWS; }
static s32 gevrAchPageRows(void)
{
    const s32 left = gevrAchCount() - gevrAchPageFirst();
    return left < GEVR_ACHP_ROWS ? left : GEVR_ACHP_ROWS;
}

static void gevrAchPageName(s32 i, char *out, s32 size)
{
    const GevrAchDef *d = gevrAchDef(i);
    const s32 secret = !gevrAchUnlockedAt(i) && (d->flags & GEVR_ACH_HIDDEN);

    snprintf(out, size, "%s%s\n", secret ? "???" : d->name, (d->flags & GEVR_ACH_VRONLY) ? " [VR]" : "");
}

static void gevrAchPageStatus(s32 i, char *out, s32 size)
{
    const long long at = gevrAchUnlockedAt(i);
    s32 got = 0, need = 0;

    if (at)
    {
        time_t t = (time_t)at;
        struct tm *tm = localtime(&t);

        if (!tm || !strftime(out, size, "%Y-%m-%d\n", tm)) snprintf(out, size, "Unlocked\n");
        return;
    }
    gevrAchProgress(i, &got, &need);
    if (need > 0) snprintf(out, size, "%d/%d\n", (int)got, (int)need);
    else snprintf(out, size, "Locked\n");
}

/* to another page, its first row highlighted (the cursor left where it is) */
static void gevrAchPageTurn(s32 page)
{
    if (page < 0 || page >= gevrAchPageCount() || page == gevrAchPage) return;
    gevrAchPage = page;
    gevrAchPageHi = gevrAchPageFirst();
    sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
}

/* text in the page's width, broken at spaces, from y down */
static Gfx *gevrAchPageWrap(Gfx *DL, const char *text, s32 *y)
{
    char line[200];
    const char *p = text;

    while (*p && *y < 0x13A)
    {
        const char *end = NULL, *q = p;
        s32 h = 0, w = 0, x = GEVR_ACHP_LEFT, n;

        while (*q)
        {
            const char *e = q;

            while (*e == ' ') e++;
            while (*e && *e != ' ') e++;
            n = (s32)(e - p) < (s32)sizeof(line) - 2 ? (s32)(e - p) : (s32)sizeof(line) - 2;
            memcpy(line, p, n);
            line[n] = '\n';
            line[n + 1] = 0;
            textMeasure(&h, &w, (u8 *)line, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            if (end != NULL && w > GEVR_ACHP_RIGHT - GEVR_ACHP_LEFT) break;
            end = e;
            q = e;
        }
        n = (s32)(end - p) < (s32)sizeof(line) - 2 ? (s32)(end - p) : (s32)sizeof(line) - 2;
        memcpy(line, p, n);
        line[n] = '\n';
        line[n + 1] = 0;
        {
            s32 yy = *y;
            DL = frontPrintText(DL, &x, &yy, (u8 *)line, ptrFontBankGothicChars, ptrFontBankGothic, 0x404040FF,
                                viGetX(), viGetY(), 0, 0);
        }
        textMeasure(&h, &w, (u8 *)line, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        *y += h + 2;
        p = end;
        while (*p == ' ') p++;
    }
    return DL;
}

void init_menu_achievements(void)
{
    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;
    gevrAchPage = 0;
    gevrAchPageHi = 0;
    /* the cursor on the first row, as Cheat Options opens */
    cursor_h_pos = GEVR_ACHP_LEFT + 0x20;
    cursor_v_pos = GEVR_ACHP_TOP + 7;
    frontPointerRelease();
    load_walletbond();
#ifdef GEVR_PC
    sysLogPrintf(LOG_NOTE, "achievements page: open, %d of %d unlocked, %d pages", gevrAchUnlockedCount(),
                 gevrAchCount(), gevrAchPageCount());
#endif
}

void interface_menu_achievements(void)
{
    const s32 last = gevrAchPageCount() - 1;
    s32 back = FALSE;
#ifdef GEVR_PC
    const s32 wasPage = gevrAchPage, wasHi = gevrAchPageHi;
#endif

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = TRUE;
    }
    else if (frontCheckCursorOnNextTab())
    {
        tab_next_highlight = gevrAchPage < last;
    }
    else if ((s32)cursor_v_pos >= GEVR_ACHP_TOP && (s32)cursor_v_pos < GEVR_ACHP_TOP + gevrAchPageRows() * GEVR_ACHP_PITCH)
    {
        gevrAchPageHi = gevrAchPageFirst() + ((s32)cursor_v_pos - GEVR_ACHP_TOP) / GEVR_ACHP_PITCH;
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON|Z_TRIG|START_BUTTON))
    {
        if (tab_next_highlight) gevrAchPageTurn(gevrAchPage + 1);
        else if (tab_prev_highlight) { if (gevrAchPage > 0) gevrAchPageTurn(gevrAchPage - 1); else back = TRUE; }
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, R_JPAD|R_TRIG|R_CBUTTONS))
    {
        gevrAchPageTurn(gevrAchPage + 1);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, L_JPAD|L_TRIG|L_CBUTTONS))
    {
        gevrAchPageTurn(gevrAchPage - 1);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        if (gevrAchPage > 0) gevrAchPageTurn(gevrAchPage - 1); else back = TRUE;
    }
    if (back)
    {
        tab_prev_selected = TRUE;
        sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();

#ifdef GEVR_PC
    if (gevrAchPage != wasPage || gevrAchPageHi != wasHi)
    {
        sysLogPrintf(LOG_NOTE, "achievements page: page %d of %d (rows %d-%d), highlighted %d (%s)", gevrAchPage + 1,
                     last + 1, gevrAchPageFirst() + 1, gevrAchPageFirst() + gevrAchPageRows(), gevrAchPageHi,
                     gevrAchDef(gevrAchPageHi)->key);
    }
#endif
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MODE_SELECT, 0);
        setCursorPOSforMode(3);   /* back on the Achievements row */
    }
}

Gfx *constructor_menu_achievements(Gfx *DL)
{
    const s32 count = gevrAchCount(), first = gevrAchPageFirst(), rows = gevrAchPageRows();
    char text[96];
    s32 k, x, y, h, w;

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    /* the heading: how many, and which page */
    x = GEVR_ACHP_LEFT;
    y = GEVR_ACHP_TOP - 0x14;
    snprintf(text, sizeof(text), "ACHIEVEMENTS  %d OF %d\n", gevrAchUnlockedCount(), count);
    DL = frontPrintText(DL, &x, &y, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    snprintf(text, sizeof(text), "PAGE %d/%d\n", gevrAchPage + 1, gevrAchPageCount());
    textMeasure(&h, &w, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = GEVR_ACHP_RIGHT - w;
    y = GEVR_ACHP_TOP - 0x14;
    DL = frontPrintText(DL, &x, &y, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0x70, viGetX(), viGetY(), 0, 0);

    for (k = 0; k < rows; k++)
    {
        const s32 i = first + k, at = gevrAchUnlockedAt(i) != 0;
        const s32 ry = GEVR_ACHP_TOP + k * GEVR_ACHP_PITCH;

        gevrAchPageName(i, text, sizeof(text));
        textMeasure(&h, &w, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = GEVR_ACHP_LEFT;
        y = ry;
        if (i == gevrAchPageHi && !tab_prev_highlight && !tab_next_highlight)
        {
            DL = microcode_constructor_related_to_menus(DL, x - 2, ry - 1, x + w + 5, ry + 0xE, 0x32);
        }
        DL = frontPrintText(DL, &x, &y, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, at ? 0xA00000FF : 0xFF,
                            viGetX(), viGetY(), 0, 0);
        gevrAchPageStatus(i, text, sizeof(text));
        textMeasure(&h, &w, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = GEVR_ACHP_RIGHT - w;
        y = ry;
        DL = frontPrintText(DL, &x, &y, (u8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, at ? 0xA00000FF : 0x70,
                            viGetX(), viGetY(), 0, 0);
    }

    /* what earns the highlighted one */
    if (gevrAchPageHi >= first && gevrAchPageHi < first + rows)
    {
        const GevrAchDef *d = gevrAchDef(gevrAchPageHi);
        const s32 secret = !gevrAchUnlockedAt(gevrAchPageHi) && (d->flags & GEVR_ACH_HIDDEN);

        y = GEVR_ACHP_TOP + GEVR_ACHP_ROWS * GEVR_ACHP_PITCH + 5;
        DL = gevrAchPageWrap(DL, secret ? "A secret achievement." : d->desc, &y);
    }
    if (gevrAchPage < gevrAchPageCount() - 1)
    {
        DL = frontAddNextTabText(DL);
    }
    DL = frontAddPreviousTabText(DL);
    return frontDrawCursor(DL);
}
#endif

s32 pull_and_display_text_for_folder_a0(s32 arg0)
{
    int i;

    for (i=0; mission_folder_setup_entries[i].folder_text_preset != 0 ; i++)
    {
        if (arg0 == mission_folder_setup_entries[i].mission_num)
        {
            return i;
        }
    }

    return -1;
}


s32 check_if_stage_completed_on_difficulty(int stage, DIFFICULTY difficulty)
{
    s32 num;

    num = mission_folder_setup_entries[stage].mission_num;
    if (num >= 0)
    {
        return fileIsStageUnlockedAtDifficulty(selected_folder_num, num, difficulty);
    }
    return 0;
}





s32 get_highest_unlocked_difficulty_for_level(s32 arg0)
{
    s32 num;
    s32 difficulty;
    s32 temp_v0;

    if (mission_folder_setup_entries[pull_and_display_text_for_folder_a0(arg0)].stage_id >= 0)
    {
        num = DIFFICULTY_00;
        if (fileIs007ModeUnlocked(selected_folder_num) || get_debug_007_unlock_flag())
        {
            num = DIFFICULTY_007;
        }

        for (difficulty=num; difficulty >= 0; difficulty--)
        {
#ifdef GEVR
            extern int VrUnlockAll;
#endif
            temp_v0 = fileIsStageUnlockedAtDifficulty(selected_folder_num, arg0, difficulty);
            /*
             * With a cheat on, the game offers only completed stages. Unlock
             * all (issue #54) opens every stage without writing completions
             * into the save, so it offers the unlocked ones too.
             */
#ifdef GEVR
            if (g_AppendCheatSinglePlayer == 0 || VrUnlockAll)
#else
            if (g_AppendCheatSinglePlayer == 0)
#endif
            {
                if (temp_v0 != DIFFICULTY_AGENT)
                {
                    return difficulty;
                }
            }
            else if (temp_v0 == DIFFICULTY_007)
            {
                return difficulty;
            }
        }
    }

    return -1;
}


//********************************************************************************************************
//MISSION SELECT
//********************************************************************************************************
void init_menu07_missionselect(void)
{
    selected_stage = LEVELID_NONE;
    briefingpage = BRIEFING_INVALID;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    if (maybe_is_in_menu)
    {
        musicTrack1Play(M_FOLDERS);
        maybe_is_in_menu = FALSE;
    }
    load_walletbond();
}


void update_menu07_missionsel(void) 
{
    return;
}


// Address 0x7F00DEB8 NTSC
void interface_menu07_missionsel(void)
{
    s32 var_s4;
    s32 var_s2;
    struct ModelRwData_DisplayList_CollisionRecord *temp_s1;
    s32 temp_a0;
    s32 i;
    s32 var_s1;
    struct ModelRoData_DisplayList_CollisionRecord *temp_s4;
    ModelNode *mnode;
    s32 padding;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], 0, 1);
    set_item_visibility_in_objinstance(walletinst[0], 0x13, 1);
    set_item_visibility_in_objinstance(walletinst[0], 0x14, 1);
    tab_prev_highlight = 0;
    mission_difficulty_highlighted = -1;

    if (frontCheckCursorOnPreviousTab() != 0)
    {
        tab_prev_highlight = 1;
    }
    else
    {
        for (var_s4 = 0; var_s4 < 5; )
        {
            if (var_s4 < 4)
            {
                if(!((cursor_xpos_table_mission_select[var_s4] + cursor_xpos_table_mission_select[var_s4+1]) * 0.5f > cursor_h_pos))
                {
                    var_s4++;
                    continue;
                }
            }

            break;
        }

        for (var_s2 = 0; var_s2 < 4; )
        {
            if (var_s2 < 3)
            {
                if(!((cursor_ypos_table_mission_select[var_s2] + cursor_ypos_table_mission_select[var_s2+1]) * 0.5f > cursor_v_pos))
                {
                    var_s2++;
                    continue;
                }
            }

            break;
        }

        for ( ; var_s2 > 0; var_s2--)
        {
            for (var_s1 = 0; var_s1 < 5; var_s1++)
            {
                if (get_highest_unlocked_difficulty_for_level((var_s2 * 5) + var_s1) >= 0)
                {
                    break;
                }
            }

            if (var_s1 < 5)
            {
                break;
            }

            if (1);
        }

        for ( ; var_s4 >= 0; var_s4--)
        {
            if (get_highest_unlocked_difficulty_for_level((var_s2 * 5) + var_s4) >= 0)
            {
                break;
            }
        }

        if (var_s4 < 0)
        {
            for (var_s4 = 0; var_s4 < 5; var_s4++)
            {
                if (get_highest_unlocked_difficulty_for_level((var_s2 * 5) + var_s4) >= 0)
                {
                    break;
                }
            }
        }

        mission_difficulty_highlighted = (var_s2 * 5) + var_s4;
    }

    mnode = walletinst[0]->obj->Switches[0x15];

    if (mnode != NULL)
    {
        temp_s4 = (struct ModelRoData_DisplayList_CollisionRecord *)mnode->Data;

        temp_s1 = (struct ModelRwData_DisplayList_CollisionRecord *)modelGetNodeRwData(walletinst[0], mnode);
        temp_s1->Vertices = dynAllocateVertices(temp_s4->numVertices);

        for (i = 0; i < temp_s4->numVertices; i++)
        {
            // struct copy
            temp_s1->Vertices[i] = temp_s4->Vertices[i];

            temp_a0 = i / 4;

            if (get_highest_unlocked_difficulty_for_level(temp_a0) >= 0)
            {
                if (temp_a0 == mission_difficulty_highlighted)
                {
                    temp_s1->Vertices[i].r = 0xff;
                    temp_s1->Vertices[i].g = 0xff;
                    temp_s1->Vertices[i].b = 0xff;
                    temp_s1->Vertices[i].a = 0xf5;
                }
                else
                {
                    temp_s1->Vertices[i].r = 0x6e;
                    temp_s1->Vertices[i].g = 0x6e;
                    temp_s1->Vertices[i].b = 0x6e;
                    temp_s1->Vertices[i].a = 0xff;
                }
            }
            else
            {
                temp_s1->Vertices[i].r = 0xf;
                temp_s1->Vertices[i].g = 0xf;
                temp_s1->Vertices[i].b = 0xf;
                temp_s1->Vertices[i].a = 0xff;
            }
        }
#ifdef GEVR
        {
            /* the release's own folder (Bean) draws slides of its own, lit the same way */
            extern void gevrBeanFolderColourSlides(void *node, const void *vertices, int numvertices);

            gevrBeanFolderColourSlides(mnode, temp_s1->Vertices, temp_s4->numVertices);
        }
#endif
    }

    if (joyGetButtonsPressedThisFrame(0, A_BUTTON | START_BUTTON | Z_TRIG) != 0)
    {
        if (tab_prev_highlight != 0)
        {
            tab_prev_selected = 1;

            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
        else if (mission_difficulty_highlighted >= 0)
        {
            briefingpage = pull_and_display_text_for_folder_a0(mission_difficulty_highlighted);
            selected_stage = mission_folder_setup_entries[briefingpage].stage_id;
            tab_next_selected = 1;

            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }
    else if (joyGetButtonsPressedThisFrame(0, B_BUTTON) != 0)
    {
        tab_prev_selected = 1;

        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    frontUpdateControlStickPosition();

    if (tab_next_selected != 0)
    {
        frontChangeMenu(MENU_DIFFICULTY, 0);

#if defined(VERSION_JP) || defined(VERSION_EU)
        if (j_text_trigger != 0)
        {
            set_cursor_pos_difficulty(0);
        }
        else
#endif
        {
            set_cursor_pos_difficulty(get_highest_unlocked_difficulty_for_level(mission_folder_setup_entries[briefingpage].mission_num));
        }
    }
    else if (tab_prev_selected != 0)
    {
#ifdef GEVR
        /* co-op (#94): no mode select. An online host: its Hosting page. Couch co-op (and
         * a teammate, who follows the host's screens and presses nothing here): the party
         * ends, back on the Coop Campaign page it began on. Not the folders: a folder
         * chosen there is the party's mission select again (owner 2026-12-20) */
        if (gevrCoopSession())
        {
            if (gevrCoopHostsOnline())
            {
                frontChangeMenu(MENU_MP_OPTIONS, 0);
                gevrMpFolderOpenHosting();
                return;
            }
            gevrCoopPartyEnd();
            gamemode = GAMEMODE_MULTI;
            frontChangeMenu(MENU_MP_OPTIONS, 0);
            gevrMpFolderOpenCoop();
            return;
        }
#endif
        frontChangeMenu(MENU_MODE_SELECT, 0);
        setCursorPOSforMode(0);
    }
}


void set_cursor_to_stage_solo(LEVEL_SOLO_SEQUENCE level)
{
    cursor_h_pos = cursor_xpos_table_mission_select[level % 5];
    cursor_v_pos = cursor_ypos_table_mission_select[level / 5];
}

// Address 0x7F00E458 NTSC
Gfx *constructor_menu07_missionsel(Gfx *DL)
{
    s32 i;
    s32 spD8;
    s32 padding[3];
    s32 spC8;
    s32 spC4;
    s32 temp_s0;
    s32 var_s5;
    s32 padding2[5];
    u8 sp90[24];
    s32 sp8C;
    s32 sp88;
    s32 temp_v0_3;
    u8 *var_v0;
    s32 var_s3;

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    gDPSetFogColor(DL++, 0xFF, 0xFF, 0xFF, 0xFF);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    for (spD8 = 0; spD8 < 5; spD8++)
    {
        var_s3 = spD8;

        for (i = 0; i < 4 ; i++, var_s3 += 5)
        {
            temp_s0 = pull_and_display_text_for_folder_a0(var_s3);

            if (get_highest_unlocked_difficulty_for_level(var_s3) >= 0)
            {
                var_s5 = 0x96969600;

                if (var_s3 == mission_difficulty_highlighted)
                {
                    var_s5 = -0x100;
                }

                if (mission_folder_setup_entries[temp_s0].icon_text_preset)
                {
                    strcpy(sp90, langGet(mission_folder_setup_entries[temp_s0].icon_text_preset));
                }
                else
                {
                    strcpy(sp90, langGet(mission_folder_setup_entries[temp_s0].folder_text_preset));
                }

                if (j_text_trigger == 0)
                {
                    temp_v0_3 = strlen(sp90) - 1;
                    for (; temp_v0_3 >= 0; temp_v0_3--)
                    {
                        if (sp90[temp_v0_3] >= 'a')
                        {
                            sp90[temp_v0_3] -= 0x20;
                        }
                    }
                }

                strcat(sp90, "\n");

                spC4 = 0;
                spC8 = 0;

                textMeasure(&spC8, &spC4, sp90, ptrFontBankGothicChars, ptrFontBankGothic, 0);

                sp8C = cursor_xpos_table_mission_select[spD8] - 0x1F;
                sp88 = (cursor_ypos_table_mission_select[i] - spC8) + 0x1D;

                DL = microcode_constructor_related_to_menus(DL, sp8C, sp88, sp8C + spC4, sp88 + spC8, 0);
                DL = textRender(DL, &sp8C, &sp88, sp90, ptrFontBankGothicChars, ptrFontBankGothic, var_s5 | 0xFF, viGetX(), viGetY(), 0, 0);

                sp8C = cursor_xpos_table_mission_select[spD8] - 0x1F;
                sp88 = (cursor_ypos_table_mission_select[i] - spC8) + 0x1D;

                DL = textRender(DL, &sp8C, &sp88, sp90, ptrFontBankGothicChars, ptrFontBankGothic, var_s5 | 0x64, viGetX(), viGetY(), 0, 0);

            }
        }
    }

    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);
    return DL;
}



//********************************************************************************************************
//DIFFICULTY SELECT
//********************************************************************************************************
void init_menu08_difficultyselect(void)
{
    selected_difficulty = DIFFICULTY_MULTI;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    load_walletbond();
}

void update_menu08_difficulty(void) {
    return;
}


void interface_menu08_difficulty(void)
{
    s32 unlockedDifficulty;

    unlockedDifficulty = get_highest_unlocked_difficulty_for_level(mission_folder_setup_entries[briefingpage].mission_num);
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CONFIDENTIAL, 1);
    tab_prev_highlight = FALSE;
    mission_difficulty_highlighted = DIFFICULTY_MULTI;

    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = TRUE;
    }
    else if ((unlockedDifficulty >= DIFFICULTY_007) && (cursor_v_pos >= 275.0f))
    {
        mission_difficulty_highlighted = DIFFICULTY_007;
    }
    else if ((unlockedDifficulty >= DIFFICULTY_00) && (cursor_v_pos >= 243.0f))
    {
        mission_difficulty_highlighted = DIFFICULTY_00;
    }
    else if ((unlockedDifficulty > DIFFICULTY_AGENT) && (cursor_v_pos >= 211.0f))
    {
        mission_difficulty_highlighted = DIFFICULTY_SECRET;
    }
    else
    {
        mission_difficulty_highlighted = DIFFICULTY_AGENT;
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
    {
        if (tab_prev_highlight)
        {
            tab_prev_selected = TRUE;

            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
        else
        {
            if (mission_difficulty_highlighted >= DIFFICULTY_AGENT)
            {
                selected_difficulty = mission_difficulty_highlighted;
                tab_next_selected = TRUE;

                sndPlaySfx(g_musicSfxBufferPtr, PAPER_TURN_SFX, NULL);
            }
        }
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    frontUpdateControlStickPosition();

    if (tab_next_selected)
    {
        if (selected_difficulty == DIFFICULTY_007)
        {
            frontChangeMenu(MENU_007_OPTIONS, FALSE);
            frontSetCursorPositionToNextTab();

            return;
        }

        frontChangeMenu(MENU_BRIEFING, FALSE);
        frontSetCursorPositionToNextTab();

        return;
    }
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MISSION_SELECT, FALSE);
        set_cursor_to_stage_solo(mission_folder_setup_entries[briefingpage].mission_num);
    }
}


Gfx * print_current_solo_briefing_stage_name(Gfx *DL, char *text)
{
    s32 x;
    s32 y;

    int chapter;

    if (selected_difficulty >= DIFFICULTY_AGENT)
    {
        strcpy(text, get_ptr_difficulty_name(selected_difficulty));
        strcat(text, langGet(getStringID(LTITLE, TITLE_STR_32_JB)));
        x = 0x37;
        y = 0x57;
        DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
    }

    chapter = get_chapter_briefing_entry(briefingpage);
    if (chapter >=0 )
    {
        strcpy(text, langGet(getStringID(LTITLE, TITLE_STR_33_MISSION2)));
        strcat(text, mission_folder_setup_entries[chapter].string_ptr);
        strcat(text, ": ");
        strcat(text, langGet(mission_folder_setup_entries[chapter].folder_text_preset));
        strcat(text, "\n");
        x = 0x37;
        y = 0x67;
        DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
    }

    strcpy(text, langGet(getStringID(LTITLE, TITLE_STR_34_PART)));
    strcat(text, mission_folder_setup_entries[briefingpage].string_ptr);
    strcat(text, ": ");
    strcat(text, langGet(mission_folder_setup_entries[briefingpage].folder_text_preset));
    strcat(text, "\n");
    x = 0x37;
    y = 0x77;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
    return DL;
}


void set_cursor_pos_difficulty(int difficulty)
{
    cursor_h_pos = 106.0;
    cursor_v_pos = difficulty * 0x1e + 0xba;
}





/**
 * See notes below. Assume this is not in original codebase.
*/
struct MatchHack_front_rodata_3000 { u8 data[0xbb8]; };

/**
 * See notes below. Assume this is not in original codebase.
 * (the struct isn't, but the 3000 character newline string is)
*/
#ifndef VERSION_EU
const struct MatchHack_front_rodata_3000 asc_D_8004F4B4 = { "\n" };
#endif

Gfx *constructor_menu08_difficulty(Gfx *DL)
{
    u8 *text_sp3180;
    s32 unlockedDifficulty; // sp3176
    u8 *text_sp3172;
    s32 x;    // sp3168
    s32 y;    // sp3164 (sp164 + 3000)

    // This should be a `u8 [3000]`, see notes below.
    struct MatchHack_front_rodata_3000 stagename_struct;

    u8 *text_sp160; // sp ??
    s32 sp9C;                         // sp156
    s32 sp98;                         // sp152
    f32 xypos[2];                     // sp144
    f32 halfedxy[2];                  // sp136
    struct sImageTableEntry *image;   // sp ??
    s32 i;

    unlockedDifficulty = get_highest_unlocked_difficulty_for_level(mission_folder_setup_entries[briefingpage].mission_num);

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
#ifdef VERSION_EU
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
#endif
    DL = frontSetupMenuBackground(DL);

#ifndef VERSION_EU
    /**
     * MatchHack notes:
     *
     * There is a chunk of auto generated code that copies 3000 characters
     * into the `stagename` variable. These 3000 characters are .rodata.
     * It would make sense that this is an array initialization spot,
     * but that means this is the start of a basic block which causes
     * problems ... but that might indicate there was a seperate DEBUG
     * difficulty menu. Anyways, a basic block split here messes
     * with the `DL` variable.
     * So that leaves struct copy, which just seems wrong.
     * But at least it matches.
     * -BB Feb 3, 2022
    */
    stagename_struct = asc_D_8004F4B4;
#endif

    DL = microcode_constructor(DL);
    DL = print_current_solo_briefing_stage_name(DL, &stagename_struct);

    //  "DIFFICULTY:\n"
    text_sp3180 = langGet(getStringID(LTITLE, TITLE_STR_35_DIFFICULTY));
    x = 0x37;
    y = 0x8F;
    DL = frontPrintText(DL, &x, &y, text_sp3180, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    if (mission_difficulty_highlighted >= 0)
    {
        DL = microcode_constructor_related_to_menus(
            DL,
            0x7E - (j_text_trigger ? 0x32 : 0),
            (mission_difficulty_highlighted * 0x1E) + 0xB2,
            0xF0,
            (mission_difficulty_highlighted * 0x1E) + 0xC3,
            0x32);
    }

    /**
     * Draw the list of available difficulties. Each item is
     * prefixed with a number.
    */
    for (i=0; i<DIFFICULTY_MAX; i++)
    {
        if (i == 0 || unlockedDifficulty >= i)
        {
            if (j_text_trigger)
            {
                switch (i)
                {
                    case 0:
                        text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_265_1DOT)); // "1.\n"
                        break;
                    case 1:
                        text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_266_2DOT)); // "2.\n"
                        break;
                    case 2:
                        text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_267_3DOT)); // "3.\n"
                        break;
                    case 3:
                        text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_268_4DOT)); // "4.\n"
                        break;
                }
            }
            else
            {
                sprintf(&stagename_struct, "%d.\n", i + 1);
                text_sp160 = &stagename_struct;
            }

            textMeasure(&sp98, &sp9C, text_sp160, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            x = 0x82 - (j_text_trigger ? (sp9C - 0xA) : 0);
            y = (i * 0x1E) + 0xB4;
            DL = frontPrintText(DL, &x, &y, text_sp160, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

            switch (i)
            {
                case 0:
                    text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_36_AGENT2)); // "Agent\n"
                    break;
                case 1:
                    text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_37_SECRETAGENT2)); // "Secret Agent\n"
                    break;
                case 2:
                    text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_38_00AGENT2)); // "00 Agent\n"
                    break;
                case 3:
                    text_sp160 = langGet(getStringID(LTITLE, TITLE_STR_39_0072)); // "007\n"
                    break;
            }

            x = 0x96;
            y = (i * 0x1E) + 0xB4;
            DL = frontPrintText(DL, &x, &y, text_sp160, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = frontAddPreviousTabText(DL);

    /**
     * Draw the checkmark for completed difficulties.
    */
    for (i=0; i<3; i++)
    {
        if ((i == 0 || unlockedDifficulty >= i)
            && (check_if_stage_completed_on_difficulty(briefingpage, i) == 3))
        {
            image = &mainfolderimages[IMAGE_CHECK];

            xypos[0] = 280.0f;
            xypos[1] = (f32) ((i * 0x1E) + 0xBA);

            halfedxy[0] = image->width * 0.5f;
            halfedxy[1] = image->height * 0.5f;

            texSelect(&DL, image, 4, 0, 0);
            display_image_at_position(&DL, &xypos, &halfedxy, image->width, image->height, 0, 0, 1, 0xB4, 0, 0, 0xFF, image->level > 0, 0);
        }
    }

    DL = frontDrawCursor(DL);

    return DL;
}

//********************************************************************************************************
//007 DIFFICULTY SELECT
//********************************************************************************************************

void init_menu09_007difficultyselect(void)
{
    tab_start_selected = 0;
    tab_next_selected = 0;
    tab_prev_selected = 0;
    tab_prev_highlight = 0;
    tab_next_highlight = 0;
    tab_start_highlight = 0;
    highlight_enemy_reaction = 0;
    highlight_enemy_health = 0;
    highlight_enemy_damage = 0;
    highlight_enemy_accuracy = 0;
    load_walletbond();
}


void update_menu09_007options(void) 
{
    return;
}


void interface_menu09_007options(void)
{
    f32 temp_x;
    s32 temp_y;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);
    if (joyGetButtons(PLAYER_1, Z_TRIG|A_BUTTON) == 0)
    {
        tab_prev_highlight = FALSE;
        tab_next_highlight = FALSE;
        tab_start_highlight = FALSE;
        highlight_enemy_reaction = FALSE;
        highlight_enemy_health = FALSE;
        highlight_enemy_damage = FALSE;
        highlight_enemy_accuracy = FALSE;

        if (frontCheckCursorOnPreviousTab())
        {
            tab_prev_highlight = TRUE;
        }
        else if (frontCheckCursorOnNextTab())
        {

            tab_next_highlight = TRUE;
        }
        else if (frontCheckCursorOnStartTab())
        {
            tab_start_highlight = TRUE;
        }
        else
        {
            temp_y = (s32) cursor_v_pos;
            if (temp_y >= 0x107)
            {
                highlight_enemy_reaction = TRUE;
            }
            else if (temp_y >= 0xE6)
            {
                highlight_enemy_accuracy = TRUE;
            }
            else if (temp_y >= 0xC5)
            {
                highlight_enemy_damage = TRUE;
            }
            else if (temp_y >= 0xA4)
            {
                highlight_enemy_health = TRUE;
            }
            else
            {
                tab_next_highlight = TRUE;
            }
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON))
    {
        tab_start_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, Z_TRIG|A_BUTTON))
    {
        if (tab_next_highlight)
        {
            tab_next_selected = TRUE;
        }
        else if (tab_prev_highlight)
        {
            tab_prev_selected = TRUE;
        }
        else if (tab_start_highlight)
        {
            tab_start_selected = TRUE;
        }
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    if (joyGetButtons(PLAYER_1, Z_TRIG|A_BUTTON))
    {
        temp_x = (cursor_h_pos - 55.0f) / 300.0f;

        if (temp_x > 1.0f)
        {
            temp_x = 1.0f;
        }

        if (temp_x < 0.0f)
        {
            temp_x = 0.0f;
        }

        if (highlight_enemy_reaction)
        {
            slider_007_mode_reaction = temp_x;
        }
        else if (highlight_enemy_health)
        {
            slider_007_mode_health = (f32) (temp_x * temp_x * 10.0f);
        }
        else if (highlight_enemy_damage)
        {
            slider_007_mode_damage = (f32) (temp_x * temp_x * 10.0f);
        }
        else if (highlight_enemy_accuracy)
        {
            slider_007_mode_accuracy = (f32) (temp_x * temp_x * 10.0f);
        }
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();

    if (tab_start_selected)
    {
        frontChangeMenu(MENU_RUN_STAGE, TRUE);
        return;
    }

    if (tab_next_selected)
    {
        frontChangeMenu(MENU_BRIEFING, FALSE);
        return;
    }

    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_DIFFICULTY, FALSE);
        set_cursor_pos_difficulty(selected_difficulty);
    }
}


#if !defined(VERSION_EU)
const struct MatchHack_front_rodata_3000 asc_D_80050074 = { "\n" };
#endif

/**
 * Render the 007 Mode options. The slider bars are 300 pixels wide and
 * sit 33 pixels apart vertically.
 */
Gfx *constructor_menu09_007options(Gfx *DL)
{
    u8 *labeltext;
    s32 textx;
    s32 texty;
    struct MatchHack_front_rodata_3000 textbuffer;
    s32 textheight;
    s32 textwidth;
    s32 barwidth;

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
#if defined(VERSION_EU)
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
#endif
    DL = frontSetupMenuBackground(DL);

#if !defined(VERSION_EU)
    textbuffer = asc_D_80050074;
#endif

    DL = microcode_constructor(DL);
    DL = print_current_solo_briefing_stage_name(DL, (char*)&textbuffer);

    labeltext = langGet(getStringID(LTITLE, TITLE_STR_40_SPECOPS)); /* SPECIAL OPTIONS */

    textx = 55;
    texty = 143;

    DL = frontPrintText(DL, &textx, &texty, (s8 *)labeltext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    /**
     * ENEMY HEALTH
     */
    labeltext = langGet(getStringID(LTITLE, TITLE_STR_42_HEALTH)); /* Enemy health */

    textx = 57;
    texty = 164;

    // Render the bar background with a black color and an opacity of 50/255.
    DL = microcode_constructor_related_to_menus(DL, 55, 181, 355, 192, 0x00000032);

    barwidth = (sqrtf(slider_007_mode_health / 10.0f)) * 300.0f;

    // Render the filled portion of the bar with a black color and an opacity of 100/255.
    DL = microcode_constructor_related_to_menus(DL, 55, texty + 17, barwidth + 55, texty + 28, 0x00000064);

    if (highlight_enemy_health != 0)
    {
        // Render a black rectangle over the "Enemy health" text to indicate it's highlighted.
        DL = microcode_constructor_related_to_menus(DL, 55, texty - 1, 199, texty + 14, 0x00000032);
    }

    // Render "Enemy health" text.
    DL = frontPrintText(DL, &textx, &texty, (s8 *)labeltext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    sprintf((char*)&textbuffer, "%d%%\n", (s32) (slider_007_mode_health * 100.0f));

    textwidth = 0;
    textheight = 0;

    textMeasure(&textheight, &textwidth, (char*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    textx = 285 - textwidth;
    texty = 164;

    // Render enemy health percentage text.
    DL = frontPrintText(DL, &textx, &texty, (s8*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    /**
     * ENEMY DAMAGE
     */
    labeltext = langGet(getStringID(LTITLE, TITLE_STR_43_DAMAGE)); /* Enemy damage */

    textx = 57;
    texty = 197;

    DL = microcode_constructor_related_to_menus(DL, 55, 214, 355, 225, 0x00000032);
    barwidth = (sqrtf(slider_007_mode_damage / 10.0f)) * 300.0f;
    DL = microcode_constructor_related_to_menus(DL, 55, texty + 17, barwidth + 55, texty + 28, 0x00000064);

    if (highlight_enemy_damage != 0)
    {
        DL = microcode_constructor_related_to_menus(DL, 55, texty - 1, 199, texty + 14, 0x00000032);
    }

    DL = frontPrintText(DL, &textx, &texty, (s8*)labeltext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    sprintf((char*)&textbuffer, "%d%%\n", (s32) (slider_007_mode_damage * 100.0f));

    textwidth = 0;
    textheight = 0;

    textMeasure(&textheight, &textwidth, (char*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    textx = 285 - textwidth;
    texty = 197;

    // Render enemy damage percentage text.
    DL = frontPrintText(DL, &textx, &texty, (s8*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    /**
     * ENEMY ACCURACY
     */
    labeltext = langGet(getStringID(LTITLE, TITLE_STR_44_ACCURACY)); /* Enemy accuracy */

    textx = 57;
    texty = 230;

    DL = microcode_constructor_related_to_menus(DL, 55, 247, 355, 258, 0x00000032);
    barwidth = (sqrtf(slider_007_mode_accuracy / 10.0f)) * 300.0f;
    DL = microcode_constructor_related_to_menus(DL, 55, texty + 17, barwidth + 55, texty + 28, 0x00000064);

    if (highlight_enemy_accuracy != 0)
    {
        DL = microcode_constructor_related_to_menus(DL, 55, texty - 1, 199, texty + 14, 0x00000032);
    }

    DL = frontPrintText(DL, &textx, &texty, (s8*)labeltext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    sprintf((char*)&textbuffer, "%d%%\n", (s32) (slider_007_mode_accuracy * 10.0f));

    textwidth = 0;
    textheight = 0;

    textMeasure(&textheight, &textwidth, (char*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    textx = 285 - textwidth;
    texty = 230;

    // Render enemy accuracy percentage text.
    DL = frontPrintText(DL, &textx, &texty, (s8*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    /**
     * ENEMY REACTION
     */
    labeltext = langGet(getStringID(LTITLE, TITLE_STR_41_REACTION)); /* Enemy reaction speed */

    textx = 57;
    texty = 263;

    DL = microcode_constructor_related_to_menus(DL, 55, 280, 355, 291, 0x00000032);
    DL = microcode_constructor_related_to_menus(DL, 55, texty + 17, (s32) (slider_007_mode_reaction * 300.0f * 1) + 55, texty + 28, 0x00000064);

    if (highlight_enemy_reaction != 0)
    {
        DL = microcode_constructor_related_to_menus(DL, 55, texty - 1, 199, texty + 14, 0x00000032);
    }

    DL = frontPrintText(DL, &textx, &texty, (s8*)labeltext, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    sprintf((char*)&textbuffer, "%d%%\n", (s32) (slider_007_mode_reaction * 100.0f));

    textwidth = 0;
    textheight = 0;

    textMeasure(&textheight, &textwidth, (char*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    textx = 285 - textwidth;
    texty = 263;

    // Render enemy reaction speed percentage text.
    DL = frontPrintText(DL, &textx, &texty, (s8*)&textbuffer, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    DL = frontAddStartTabText(DL);
    DL = frontAddPreviousTabText(DL);
    DL = frontAddNextTabText(DL);
    DL = frontDrawCursor(DL);

    return DL;
}


u32 get_player_control_style(s32 playernum)
{
  return controlstyle_player[playernum];
}


s32 check_if_mp_stage_unlocked(s32 stage)
{
    s32 players;
    if (!multi_stage_setups[stage].min_player)
    {
        return FALSE;
    }
    players=get_selected_num_players();
    if (multi_stage_setups[stage].max_player < players)
    {
        return FALSE;
    }
    if (multi_stage_setups[stage].unlock_after == -1)
    {
        return TRUE;
    }
    if ( fileIsStageUnlockedAtDifficulty(selected_folder_num, multi_stage_setups[stage].unlock_after, DIFFICULTY_AGENT))
    {
        return TRUE;
    }
    return FALSE;
}


void select_game_length(void)
{
    if (scenario != SCENARIO_TLD)
    {
        game_length = (s32) ((s32) (game_length + 1) % 7);
        return;
    }
    game_length = (s32) ((s32) (game_length + 1) % 4);
}


void copy_aim_settings_to_playerdata(void)
{
    s32 i;
    struct player_data * p;

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        p = &g_playerPlayerData[i];
        p->autoaim = mp_sight_adjust_table[aim_sight_adjustment].autoaim;
        p->sight   = mp_sight_adjust_table[aim_sight_adjustment].sight;
    }
}


void advance_aim_settings_selection(void)
{
    aim_sight_adjustment = (s32) ((s32) (aim_sight_adjustment + 1) % 4);
    copy_aim_settings_to_playerdata();
}


void unlock_all_mp_chars(void) {
    num_chars_selectable_mp = 0x40;
}


s32 get_selected_num_players(void)
{
    if (gamemode == GAMEMODE_MULTI)
    {
        return selected_num_players;
    }
    return 1;
}

u16 get_player_mp_char_head(s32 player)
{
#ifdef GEVR
    /* the look (gevr_look.c): an outfit and a head on top of the character */
    return gevrLookHead(player, player_char[player] < 0 ? player : player_char[player]);
#endif
    if (player_char[player] < 0)
    {
        return mp_chr_setup[player].head;
    }
    return mp_chr_setup[player_char[player]].head;
}

u8 get_player_mp_char_gender(s32 player)
{
#ifdef GEVR
    /* the look (gevr_look.c): an outfit and a head on top of the character */
    return gevrLookGender(player, player_char[player] < 0 ? player : player_char[player]);
#endif
    if (player_char[player] < 0)
    {
        return mp_chr_setup[player].gender;
    }
    return mp_chr_setup[player_char[player]].gender;
}

u16 get_player_mp_char_body(s32 player)
{
#ifdef GEVR
    /* the look (gevr_look.c): an outfit and a head on top of the character */
    return gevrLookBody(player, player_char[player] < 0 ? player : player_char[player]);
#endif
    if (player_char[player] < 0)
    {
        return mp_chr_setup[player].body;
    }
    return mp_chr_setup[player_char[player]].body;
}

f32 get_player_mp_handicap(s32 player)
{
    return MP_handicap_table[player_handicap[player]].damage_modifier;
}

f32 get_player_mp_char_height(s32 player)
{
#ifdef GEVR
    /* the look (gevr_look.c): an outfit and a head on top of the character */
    return gevrLookHeight(player, player_char[player] < 0 ? player : player_char[player]);
#endif
    if (player_char[player] < 0) {
        return mp_chr_setup[player].pov;
    }
    return mp_chr_setup[player_char[player]].pov;
}

s32 get_mp_timelimit(void) {
  return multi_game_lengths[game_length].time;
}

s32 get_mp_pointlimit(void) {
#ifdef GEVR
  /* Gun Game (net_match.c): the ladder's last gun's kill wins */
  extern int netGunGameActive(void);
  extern int netGunGameRungs(void);
  if (netGunGameActive()) return netGunGameRungs();
#endif
  return multi_game_lengths[game_length].points;
}

void reset_mp_options_for_scenario(MPSCENARIOS scenarioid)
{
    scenario = scenarioid;

    unlock_stage_select = 1;
    unlock_game_length = 1;
    unlock_chars = 1;
    unlock_weapon_select = 1;
    unlock_handicap = 1;
    unlock_control_style = 1;
    unlock_aim_sight = 1;


    switch(scenario)
    {
    case SCENARIO_NORMAL:
    case SCENARIO_2v2:
    case SCENARIO_3v1:
    case SCENARIO_2v1:
        if (6 < game_length)
        {
            game_length = 2;
        }
        if (0xd < getMPWeaponSet())
        {
            setMPWeaponSet(0xd);
        }
        break;
    case SCENARIO_YOLT:
        game_length = 7;

        if (0xd < getMPWeaponSet())
        {
            setMPWeaponSet(0xd);
        }
        unlock_game_length = 0;
        break;
    case SCENARIO_TLD:
        if (3 < game_length)
        {
            game_length = 2;
        }
        if (0xd < getMPWeaponSet())
        {
            setMPWeaponSet(0xd);
        }
        break;
    case SCENARIO_MWTGG:
        if (6 < game_length)
        {
            game_length = 2;
        }
        setMPWeaponSet(0xd);
        unlock_weapon_select = 0;
        break;
    case SCENARIO_LTK:
        if (6 < game_length)
        {
            game_length = 2;
        }
        setMPWeaponSet(1);
        unlock_handicap = 0;
    }
    return;
}




// Address 0x7F010608 NTSC
void init_mp_options_for_scenario(s32 numplayers)
{
    s32 i;

    if (numplayers < 2)
    {
        numplayers = 2;
    }

    selected_num_players = numplayers;

    for (i=0; i < selected_num_players; i++)
    {
        if (player_char[i] == -1)
        {
            player_char[i] = i;
            player_handicap[i] = 5;
        }

        if ((numplayers >= 3) && (controlstyle_player[i] >= CONTROLLER_CONFIG_PLENTY))
        {
            controlstyle_player[i] = CONTROLLER_CONFIG_HONEY;
        }
    }

    if ((mp_player_counts[scenario].max < selected_num_players) || (selected_num_players < mp_player_counts[scenario].min))
    {
        reset_mp_options_for_scenario(SCENARIO_NORMAL);

    }

    if (multi_stage_setups[MP_stage_selected].max_player < selected_num_players)
    {
        MP_stage_selected = MP_STAGE_TEMPLE;
    }
}


//********************************************************************************************************
//MULTIPLAYER OPTIONS
//********************************************************************************************************
void init_menu0E_mpoptions(void)
{
    int numplayers;

    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;

    if (maybe_is_in_menu)
    {
        sndApplyVolumeAllSfxSlot(GEVR_MENU_SFX_VOL);
        musicTrack1ApplySeqpVol(GEVR_MENU_MUSIC_VOL);
        g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
        musicTrack1Play(M_FOLDERS);
        maybe_is_in_menu = FALSE;
    }

    if (selected_num_players == 0)
    {
        numplayers = joyGetControllerCount();
        init_mp_options_for_scenario(numplayers);
    }

    if (check_if_mp_stage_unlocked(MP_stage_selected) == FALSE)
    {
        MP_stage_selected = MP_STAGE_TEMPLE;
    }

    highlight_players = FALSE;
    highlight_scenario = FALSE;
    highlight_gameselect = FALSE;
    highlight_gamelength = FALSE;
    highlight_character = FALSE;
    highlight_weaponselect = FALSE;
    highlight_health = FALSE;
    highlight_controlstyle = FALSE;
    highlight_aimadjustment = FALSE;
    load_walletbond();
}

void update_menu0E_mpoptions(void)
{
    return;
}





// Address 0x7F010848 NTSC
void interface_menu0E_mpoptions(void)
{
    s32 players_selected = 0;
    s32 scenario_selected = 0;
    s32 gameselect_selected = 0;
    s32 gamelength_selected = 0;
    s32 character_selected = 0;
    s32 weapon_selected = 0;
    s32 health_selected = 0;
    s32 controlstyle_selected = 0;
    s32 aimadjust_selected = 0;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

#ifdef GEVR
    if (gevrOnlineFolderIsOpen() || gevrOnlineEntering)
    {
        disable_all_switches(walletinst[0]);
        set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
        if (gevrMpFolderLevelsUp())
        {
            /* the Level grid: the Select Mission page's film strips (interface_menu07_missionsel's
             * SW_SLIDES), without its mission photos (SW_PICS): the grid's own go in its frames */
            set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 0);
            set_item_visibility_in_objinstance(walletinst[0], SW_SLIDES, 1);
        }
        else
        {
            set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
            set_item_visibility_in_objinstance(walletinst[0], SW_CONFIDENTIAL2, 1);
        }
        if (gevrMpFolderFirstPage())
        {
            /* the first page beside the paper-clipped Bond photo, as the mode select's */
            select_load_bond_picture(walletinst[0], fileGetBondForFolder(selected_folder_num));
            set_item_visibility_in_objinstance(walletinst[0], SW_PHOTOBOND, 1);
        }
        if (gevrOnlineEntering)
        {
            /* hosted or joined: the stage or the lobby's screen is on its way; a session that ended stays here */
            if (!gevrOnlineInSession())
            {
                gevrOnlineEntering = FALSE;
                gevrOnlineFolderOpen();
            }
            return;
        }
        gevrOnlineFolderTickWas = gevrOnlineFolderTick();
        switch (gevrOnlineFolderTickWas)
        {
            case GEVR_MPFOLDER_MATCH:
                gevrOnlineEntering = TRUE;
                break;
            case GEVR_MPFOLDER_OUT:
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
                frontChangeMenu(MENU_MODE_SELECT, 0);
                setCursorPOSforMode(gamemode);
                break;
            case GEVR_MPFOLDER_MISSIONS:
                /* hosting co-op, START: the party's mission select, as its folder leads there */
                gamemode = GAMEMODE_SOLO;
                frontChangeMenu(MENU_MISSION_SELECT, FALSE);
                set_cursor_to_stage_solo(0);
                break;
#ifdef GEVR_FLAT
            case GEVR_MPFOLDER_LOCAL:
            case GEVR_MPFOLDER_COUCH:
            {
                /* the join page next: versus needs two players, co-op one (others drop in) */
                const s32 coop = gevrOnlineFolderTickWas == GEVR_MPFOLDER_COUCH;

                gevrJoinCoop = coop;
                gevrJoinOpen = TRUE;
                inputJoinSetMinimum(coop ? 1 : 2);
                inputJoinBegin();
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, NULL);
                break;
            }
#endif
            default:
                break;
        }
        return;
    }
#endif
#ifdef GEVR_FLAT
    if (gevrJoinOpen)
    {
        s32 r;

        tab_prev_highlight = frontCheckCursorOnPreviousTab();
        tab_start_highlight = frontCheckCursorOnStartTab();
        r = inputJoinFrame(tab_prev_highlight, tab_start_highlight);
        disable_all_switches(walletinst[0]);
        set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_CONFIDENTIAL2, 1);
        frontUpdateControlStickPosition();
        if (r < 0)
        {
            /* back to the folder's page: Coop Campaign, or Multiplayer's on Local Multiplayer */
            inputSeatsClear();
            gevrJoinOpen = FALSE;
            if (gevrJoinCoop) gevrMpFolderOpenCoop();
            else gevrMpFolderOpenLocal();
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
        else if (r == 1 && gevrJoinCoop)
        {
            /* seated for couch co-op: the party, on this machine only, then its mission select */
            gevrJoinOpen = FALSE;
            gevrJoinCoop = FALSE;
            inputJoinOwnFirst();   /* the party's first seat has the own controls, as online */
            if (netCouchCoopStart(inputSeated()))
            {
                inputCouchCoopAdopt();
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, NULL);
                frontChangeMenu(MENU_MISSION_SELECT, FALSE);
                set_cursor_to_stage_solo(0);
            }
            else
            {
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
                frontChangeMenu(MENU_MODE_SELECT, 0);
            }
        }
        else if (r == 1)
        {
            /* seated: the options, with as many players as joined */
            gevrJoinOpen = FALSE;
            init_mp_options_for_scenario(inputSeated());
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, NULL);
        }
        else if (r == 2)
        {
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
        return;
    }
#endif

    if (GEVR_MP_PADS() < 2)
    {
        frontChangeMenu(MENU_MODE_SELECT, 0);
        setCursorPOSforMode(gamemode);
    }

    if (GEVR_MP_PADS() < selected_num_players)
    {
        init_mp_options_for_scenario(GEVR_MP_PADS());
    }

    if (joyGetButtons(PLAYER_1, Z_TRIG|A_BUTTON) == 0)
    {
        tab_prev_highlight = 0;
        tab_next_highlight = 0;
        tab_start_highlight = 0;
        highlight_players = 0;
        highlight_scenario = 0;
        highlight_gameselect = 0;
        highlight_gamelength = 0;
        highlight_character = 0;
        highlight_weaponselect = 0;
        highlight_health = 0;
        highlight_controlstyle = 0;
        highlight_aimadjustment = 0;

        if (frontCheckCursorOnPreviousTab())
        {
            tab_prev_highlight = 1;
        }
        else if (frontCheckCursorOnStartTab())
        {
            tab_start_highlight = 1;
        }
        else
        {
            s32 temp_f6 = cursor_v_pos;
            if ((temp_f6 >= 0x119) && (unlock_aim_sight))
            {
                highlight_aimadjustment = 1;
            }
            else if ((temp_f6 >= 0x105) && (unlock_control_style))
            {
                highlight_controlstyle = 1;
            }
            else if ((temp_f6 >= 0xF1) && (unlock_handicap))
            {
                highlight_health = 1;
            }
            else if ((temp_f6 >= 0xDD) && (unlock_chars))
            {
                highlight_character = 1;
            }
            else if ((temp_f6 >= 0xC9) && (unlock_weapon_select))
            {
                highlight_weaponselect = 1;
            }
            else if ((temp_f6 >= 0xB5) && (unlock_game_length))
            {
                highlight_gamelength = 1;
            }
            else if ((temp_f6 >= 0xA1) && (unlock_stage_select))
            {
                highlight_gameselect = 1;
            }
            else if (temp_f6 >= 0x8D)
            {
                highlight_scenario = 1;
            }
            else
            {
                highlight_players = 1;
            }
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON))
    {
        tab_start_selected = 1;
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, Z_TRIG|A_BUTTON))
    {
        if (tab_prev_highlight)
        {
            tab_prev_selected = 1;
        }

        if (tab_start_highlight)
        {
            tab_start_selected = 1;
        }
        else if (highlight_players)
        {
            players_selected = 1;
        }
        else if (highlight_scenario)
        {
            scenario_selected = 1;
        }
        else if (highlight_gameselect)
        {
            gameselect_selected = 1;
        }
        else if (highlight_gamelength)
        {
            gamelength_selected = 1;
        }
        else if (highlight_character)
        {
            character_selected = 1;
        }
        else if (highlight_weaponselect)
        {
            weapon_selected = 1;
        }
        else if (highlight_health)
        {
            health_selected = 1;
        }
        else if (highlight_controlstyle)
        {
            controlstyle_selected = 1;
        }
        else if (highlight_aimadjustment)
        {
            aimadjust_selected = 1;
        }

        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = 1;
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CONFIDENTIAL2, 1);
    frontUpdateControlStickPosition();

    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MODE_SELECT, 0);
        setCursorPOSforMode(gamemode);
        return;
    }

    if (tab_start_selected)
    {
        if (multi_stage_setups[MP_stage_selected].stage_id < 0)
        {
            s32 temp_hi;
            do
            {
                temp_hi = randomGetNext() % (u32)(MP_STAGE_SELECTED_MAX - 1);
                selected_stage = multi_stage_setups[1 + temp_hi].stage_id;
            } while (check_if_mp_stage_unlocked(temp_hi + 1) == 0);
        }
        else
        {
            selected_stage = multi_stage_setups[MP_stage_selected].stage_id;
        }

        briefingpage = -1;
        frontChangeMenu(MENU_RUN_STAGE, 1);

        return;
    }

    if (players_selected)
    {
        s32 tmpNumPlayers;

        if (GEVR_MP_PADS() < selected_num_players + 1)
        {
            tmpNumPlayers = 2;
        }
        else
        {
            tmpNumPlayers = selected_num_players + 1;
        }

        init_mp_options_for_scenario(tmpNumPlayers);

        return;
    }
    if (scenario_selected)
    {
        frontChangeMenu(MENU_MP_SCENARIO_SELECT, 0);
        return;
    }
    if (gameselect_selected)
    {
        frontChangeMenu(MENU_MP_STAGE_SELECT, 0);
        return;
    }
    if (gamelength_selected)
    {
        select_game_length();
        return;
    }
    if (character_selected)
    {
        frontChangeMenu(MENU_MP_CHAR_SELECT, 0);
        return;
    }
    if (weapon_selected)
    {
        incrementMPWeaponSet();
        return;
    }
    if (health_selected)
    {
        frontChangeMenu(MENU_MP_HANDICAP, 0);
        return;
    }
    if (controlstyle_selected)
    {
        frontChangeMenu(MENU_MP_CONTROL_STYLE, 0);
        return;
    }
    if (aimadjust_selected)
    {
        advance_aim_settings_selection();
    }
}


#ifdef GEVR_FLAT
/* The join page (interface_menu0E_mpoptions): who plays, in the order they joined */
static Gfx *gevrJoinPageDraw(Gfx *DL)
{
    char line[48];
    s32 x;
    s32 y;
    s32 i;
    const s32 joined = inputJoinCount();

    x = 0x37;
    y = 0x5f;
    DL = frontPrintText(DL, &x, &y, (s8 *)(gevrJoinCoop ? "CO-OP:" : "MULTIPLAYER:"), ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
    x = 0x39;
    y = 0x79;
    DL = frontPrintText(DL, &x, &y, (s8 *)"Press A on a controller to join", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
#ifndef GEVR_TVOS
    x = 0x39;
    y = 0x8d;
#if defined(GEVR_MOBILE) || defined(GEVR_IOS)
    DL = frontPrintText(DL, &x, &y, (s8 *)"or tap the screen.", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
#else
    DL = frontPrintText(DL, &x, &y, (s8 *)"or Enter on the keyboard.", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
#endif
#endif

    for (i = 0; i < 4; i++)
    {
        const char *name = inputJoinName(i);

        sprintf(line, "%d.", i + 1);
        x = 0x39;
        y = 0xa5 + i * 0x14;
        DL = frontPrintText(DL, &x, &y, (s8 *)line, ptrFontZurichBoldChars, ptrFontZurichBold, name ? 0xff : 0x70, viGetX(), viGetY(), 0, 0);
        if (name)
        {
            x = 0x4b;
            y = 0xa5 + i * 0x14;
            DL = frontPrintText(DL, &x, &y, (s8 *)name, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
        }
    }

    x = 0x39;
    y = 0xf9;
    if (joined >= inputJoinMinimum())
    {
#ifdef GEVR_TVOS
        DL = frontPrintText(DL, &x, &y, (s8 *)"START to play, B to leave.", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
#else
        DL = frontPrintText(DL, &x, &y, (s8 *)"START or Enter to play,", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
        x = 0x39;
        y = 0x10d;
        DL = frontPrintText(DL, &x, &y, (s8 *)"B or Escape to leave.", ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);
#endif
    }
    else
    {
        DL = frontPrintText(DL, &x, &y, (s8 *)(inputJoinMinimum() > 1 ? "Two players are needed." : "More can drop in later."), ptrFontZurichBoldChars, ptrFontZurichBold, 0x70, viGetX(), viGetY(), 0, 0);
    }
    DL = frontAddPreviousTabText(DL);
    DL = frontAddStartTabText(DL);
    DL = frontDrawCursor(DL);
    return DL;
}
#endif

Gfx * constructor_menu0E_mpoptions(Gfx *DL)
{
    u8 *text;

    char acStack12 [8];

    s32 x;
    s32 y;

    int iStack24;
    int iStack28;
    u32 entry;


  DL = viSetFillColor(DL,0,0,0);
  DL = viFillScreen(DL);
  #if defined(BUGFIX_R2)
  DL = viFillScreen(DL);
  DL = viFillScreen(DL);
  #endif
  DL = frontSetupMenuBackground(DL);
  DL = microcode_constructor(DL);
#ifdef GEVR
  if (gevrOnlineFolderIsOpen() || gevrOnlineEntering) {
    /* its pages on the folder's paper (gevr_online.c) */
    return gevrOnlineFolderDraw(DL);
  }
#endif
#ifdef GEVR_FLAT
  if (gevrJoinOpen) {
    return gevrJoinPageDraw(DL);
  }
#endif
  text = langGet(getStringID(LTITLE, TITLE_STR_76_MPOPTIONS));
  x = 0x37;
  y = 0x5f;
  DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);

  text = langGet(getStringID(LTITLE, TITLE_STR_77_PLAYERS));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0x79;
  if (highlight_players) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0x78,iStack28 + 0x3c,0x87,0x32);
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,0xff,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_78_SCENARIO));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0x8d;
  if (highlight_scenario) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0x8c,iStack28 + 0x3c,0x9b,0x32);
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,0xff,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_79_LEVEL));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0xa1;
  if (highlight_gameselect) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0xa0,iStack28 + 0x3c,0xaf,0x32);
  }
  if (unlock_stage_select) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_80_GAMELENGTH));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0xb5;
  if (highlight_gamelength) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0xb4,iStack28 + 0x3c,0xc3,0x32);
  }
  if (unlock_game_length) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_81_WEAPONS));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0xc9;
  if (highlight_weaponselect) {
    DL = microcode_constructor_related_to_menus(DL,0x37,200,iStack28 + 0x3c,0xd7,0x32);
  }
  if (unlock_weapon_select) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_82_CHARACTER));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0xdd;
  if (highlight_character) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0xdc,iStack28 + 0x3c,0xeb,0x32);
  }
  if (unlock_chars) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_83_HEALTH));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0xf1;
  if (highlight_health) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0xf0,iStack28 + 0x3c,0xff,0x32);
  }
  if (unlock_handicap) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_286_CONTROLSTYLE));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0x105;
  if (highlight_controlstyle) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0x104,iStack28 + 0x3c,0x113,0x32);
  }
  if (unlock_control_style) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(getStringID(LTITLE, TITLE_STR_84_AIM));
  textMeasure(&iStack24,&iStack28,text,ptrFontZurichBoldChars,ptrFontZurichBold,0);
  x = 0x39;
  y = 0x119;
  if (highlight_aimadjustment) {
    DL = microcode_constructor_related_to_menus(DL,0x37,0x118,iStack28 + 0x3c,0x127,0x32);
  }
  if (unlock_aim_sight) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  sprintf(acStack12,"%d",selected_num_players);
  x = 0xa0;
  y = 0x79;
  DL = frontPrintText(DL, &x, &y, acStack12, ptrFontZurichBoldChars, ptrFontZurichBold, 0xff, viGetX(), viGetY(), 0, 0);

  text = langGet(mp_player_counts[scenario].stage);
  x = 0xa0;
  y = 0x8d;
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,0xff,viGetX(),viGetY(),0,0);

  text = langGet(multi_stage_setups[MP_stage_selected].folder_text_preset);
  x = 0xa0;
  y = 0xa1;
  if (unlock_stage_select) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(multi_game_lengths[game_length].text_preset);
  x = 0xa0;
  y = 0xb5;
  if (unlock_game_length) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);


  text = langGet(*(getPtrMPWeaponSetTextID()));
  x = 0xa0;
  y = 0xc9;
  if (unlock_weapon_select) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);

  text = langGet(mp_sight_adjust_table[aim_sight_adjustment].anonymous_0);
  x = 0xa0;
  y = 0x119;
  if (unlock_aim_sight) {
    entry = 0xFF;
  }
  else {
    entry = 0x70;
  }
  DL = frontPrintText(DL,&x,&y,text,ptrFontZurichBoldChars,ptrFontZurichBold,entry,viGetX(),viGetY(),0,0);
  DL = frontAddPreviousTabText(DL);
  DL = frontAddStartTabText(DL);
  DL = frontDrawCursor(DL);
  return DL;
}


bool get_players_who_have_selected_mp_char(s32 character)
{
    s32 i;
    bool char_is_selected;

    char_is_selected = FALSE;

    for (i = 0; i < selected_num_players; i++)
    {
        if (player_has_selected_char[i] && character == player_char[i])
        {
            char_is_selected = TRUE;
        }
    }

    return char_is_selected;
}

// Address 0x7F011C3C NTSC
void init_menu0f_mpcharsel(void)
{
    s32 i;

    tab_start_selected = 0;
    tab_next_selected = 0;
    tab_prev_selected = 0;
    tab_prev_highlight = 0;
    tab_next_highlight = 0;
    tab_start_highlight = 0;

    for ( i = 0; i < 64; i += 1)
    {
        s32 selected_photo = mp_chr_setup[i].select_photo;

        // Multiplayer character images are composed of 4 textures.

        // upper left
        if (mpcharselimages[selected_photo * 4 + 0].index < (u32)(MAX_TEXTURES - 1))
        {
            texLoadFromTextureNum(mpcharselimages[selected_photo * 4 + 0].index, 0);
        }

        // upper right
        if (mpcharselimages[selected_photo * 4 + 1].index < (u32)(MAX_TEXTURES - 1))
        {
            texLoadFromTextureNum(mpcharselimages[selected_photo * 4 + 1].index, 0);
        }

        // lower left
        if (mpcharselimages[selected_photo * 4 + 2].index < (u32)(MAX_TEXTURES - 1))
        {
            texLoadFromTextureNum(mpcharselimages[selected_photo * 4 + 2].index, 0);
        }

        // lower right
        if (mpcharselimages[selected_photo * 4 + 3].index < (u32)(MAX_TEXTURES - 1))
        {
            texLoadFromTextureNum(mpcharselimages[selected_photo * 4 + 3].index, 0);
        }
    }

    if (num_chars_selectable_mp != 0x40)
    {
        if (fileIsStageUnlockedAtDifficulty(selected_folder_num, GEVR_SP_CRADLE, DIFFICULTY_AGENT) == STAGESTATUS_COMPLETED)
        {
            num_chars_selectable_mp = 0x21;
        }
        else
        {
            num_chars_selectable_mp = 8;

            for ( i = 0; i < MAX_PLAYER_COUNT; i++)
            {
                if (player_char[i] >= num_chars_selectable_mp)
                {
                    s32 count = 0;

                    while (count < num_chars_selectable_mp)
                    {
                        if (get_players_who_have_selected_mp_char(count) != 0)
                        {
                            count++;
                            continue;
                        }

                        break;
                    }

                    player_char[i] = count;
                }
            }
        }
    }

    for (i = 0; i < MAX_PLAYER_COUNT; i++)
    {
        mp_char_cur_select_player[i] = player_char[i];
        mp_char_prev_select_player[i] = player_char[i];
        mp_char_select_scroll_offset[i] = 0;
        player_has_selected_char[i] = 0;
        size_mp_select_image_player[i] = 0;
    }

    load_walletbond();
}



#ifdef GEVR
/*
 * The Select Character panel inside one player's view of a match (online,
 * mpmenu.c): the same panel, its 440 x 330 folder coordinates mapped onto
 * the view. The portraits take the mapping as their projection, the text
 * and the scissor as a scale and an offset; the front end's is the whole
 * screen as ever. Online anyone may play anyone (the launcher's list), so
 * no portrait dims for being taken.
 */
static f32 s_charSelOrtho[4] = { 0.0f, 440.0f, 0.0f, 330.0f };
static f32 s_charSelScale = 1.0f;
static s32 s_charSelOffX;
static s32 s_charSelOffY;
static s32 s_charSelAnyone;
static s32 s_charSelPointerAte;
/* whose character the slot's screen chooses, when not its own (a host's bot, #397;
 * frontCharSelectSetWhose), and whether ^ and v step to the next one */
static char s_charSelWhose[MAX_PLAYER_COUNT][32];
static s32 s_charSelSteps[MAX_PLAYER_COUNT];
/*
 * A player's front photo is their portrait (6b): the strip's tile of the
 * character they have (frontCharSelectBegin's, then the one chosen) shows it
 * when their look puts the photo on that character's head. Per slot, the seat
 * + 1 (0: none, a bot's) and the character + 1; while a panel draws, the
 * seat and character frontRenderCharacterPortrait pictures so.
 */
static s32 s_charSelPhotoSeat[MAX_PLAYER_COUNT];
static s32 s_charSelHasChr[MAX_PLAYER_COUNT];
static s32 s_portraitPhotoSeat = -1;
static s32 s_portraitPhotoChr = -1;
extern int VrMpOutfit[4], VrMpHead[4];   /* the look over each seat's character (gevr_look.c) */

/* the look over a photo's player's character shows the photo (gevr_look.c gevrLookPhotoShows):
 * a seat's own choice, or another player's lobby slot (step 6c, GEVR_PHOTO_OTHER) */
static s32 frontPhotoLookShows(s32 id, s32 chr)
{
    s32 outfit;
    s32 head;

    if (GEVR_PHOTO_IS_SEAT(id))
    {
        outfit = VrMpOutfit[id];
        head = VrMpHead[id];
    }
    else gevrLookOf(id - GEVR_PHOTO_OTHER(0), &outfit, &head);
    return gevrLookPhotoShows(chr, outfit, head);
}

/*
 * A host's bot's strip ends with the saved faces (2026-12-05, the face library,
 * gevr_photo.h gevrFace*): after the characters' tiles, one tile a face, named for
 * it and pictured as its character (with the bot's photo on the face the bot
 * wears). The callers count the characters; the strip's tiles are those and the
 * faces (frontCharSelectSetFaces). A tile's portrait is s_portraitTile while it
 * draws, so the photo goes on a tile, not on every tile of its character.
 */
extern s32 gevrFaceUsed(s32 face);
extern const char *gevrFaceName(s32 face);
extern s32 gevrFaceLook(s32 face, s32 *chr, s32 *outfit, s32 *head);
#define CHARSEL_FACES 10   /* GEVR_FACES */
static s32 s_charSelChars[MAX_PLAYER_COUNT];                  /* the characters' tiles, then the faces' */
static s32 s_charSelFaceCount[MAX_PLAYER_COUNT];
static s8 s_charSelFace[MAX_PLAYER_COUNT][CHARSEL_FACES];     /* each face tile's face */
static s32 s_portraitTile = -1;

/* the tiles of the slot's strip: count characters and its faces */
static s32 frontCharSelTiles(s32 slot, s32 count)
{
    return count + (s_charSelAnyone && slot >= 0 && slot < MAX_PLAYER_COUNT ? s_charSelFaceCount[slot] : 0);
}

/* the character a tile pictures (a face's own, a character's tile itself) */
static s32 frontCharSelTileChr(s32 slot, s32 tile)
{
    s32 chr = tile;

    if (s_charSelAnyone && slot >= 0 && slot < MAX_PLAYER_COUNT && tile >= s_charSelChars[slot] &&
        tile < s_charSelChars[slot] + s_charSelFaceCount[slot])
    {
        s32 outfit;
        s32 head;

        chr = 0;
        if (!gevrFaceLook(s_charSelFace[slot][tile - s_charSelChars[slot]], &chr, &outfit, &head) ||
            chr < 0 || chr >= s_charSelChars[slot])
        {
            chr = 0;
        }
    }
    return chr;
}

/* a tile about to be drawn: its character, the tile noted for the photo */
static s32 frontCharSelTile(s32 slot, s32 tile)
{
    s_portraitTile = tile;
    return frontCharSelTileChr(slot, tile);
}
#define CHARSEL_X(x) (s_charSelOffX + (s32)((x) * s_charSelScale))
#define CHARSEL_Y(y) (s_charSelOffY + (s32)((y) * s_charSelScale))
#define CHARSEL_TILE(p, t) frontCharSelTile(p, t)
#else
#define CHARSEL_X(x) (x)
#define CHARSEL_Y(y) (y)
#define CHARSEL_TILE(p, t) (t)
#endif

#ifdef GEVR
/*
 * A folder page for each player at this machine (the pre-match lobby on a split screen,
 * frontFolderPageBegin): the slot whose page is being drawn or stepped (0, the title's one
 * player, everywhere else), and the part of the screen each slot's page is in, in fractions
 * of it (w 0: all of it).
 */
static s32 s_folderSlot;
static f32 s_folderBox[MAX_PLAYER_COUNT][4];   /* x y w h */

static s32 frontFolderSplit(void)
{
    return current_menu == MENU_MP_LOBBY && gevrLocalViewCount() > 1;
}

void frontFolderFor(s32 slot)
{
    s_folderSlot = slot >= 0 && slot < MAX_PLAYER_COUNT ? slot : 0;
}

/*
 * Bean's own folder on a 16:9 screen: the front end stretched across it, as the
 * release draws its 4:3 menu on a wide television (owner, 2026-12-16). The 4:3
 * shape, and a window wider than 16:9 (Fit window), keep the pillarbox; so do a
 * split screen's lobby pages, each in a 4:3 part of the screen of its own.
 */
static int gevrBeanFolderStretched(void)
{
    const f32 aspect = portNativeAspect();
    return gevrBeanFolderUp() && aspect > 1.3334f && aspect < 1.7790f && !frontFolderSplit();
}
/*
 * A pointer at the screen (the headset's laser on the virtual screen, a flat
 * window's free mouse: gevrVrScreenPointer) as a point of the viGetX x viGetY
 * frame. The front end is drawn 4:3, centred on a wider screen (menu_jump_
 * constructor_handler, PORT_HUD_ASPECT, which a split screen's views skip),
 * and u runs across the whole screen: into the canvas, or the cursor sat
 * inside the spot, by an eighth at the edges (user, SteamVR screenshot).
 * slot: whose page. In a split screen's lobby it is in its own part of the
 * screen; a point outside it stays outside (another player's page).
 */
static void frontPointerToFrame(s32 slot, f32 u, f32 v, f32 *x, f32 *y)
{
    const f32 wide = portNativeAspect();
    const f32 canvas = (f32)viGetX() / (f32)viGetY();

    if (frontFolderSplit() && s_folderBox[slot][2] > 0.0f)
    {
        *x = (u - s_folderBox[slot][0]) / s_folderBox[slot][2] * (f32)viGetX();
        *y = (v - s_folderBox[slot][1]) / s_folderBox[slot][3] * (f32)viGetY();
        return;
    }

    /* pillarboxed only on the title stage (the front end's 4:3); in a match the
     * screens draw with the HUD, stretched over the whole width */
    if (wide > 1.3334f && canvas > 0.0f && bossGetStageNum() == LEVELID_TITLE && !gevrBeanFolderStretched())
    {
        u = 0.5f + (u - 0.5f) * wide / canvas;
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;   /* on a bar: the canvas's edge */
    }
    *x = u * (f32)viGetX();
    *y = v * (f32)viGetY();
}

/*
 * The pointer on the game's screens in a match and the pre-match lobby
 * (Select Character, the Select Stage grid, Handicap, Teams), as on the
 * launcher and the pause window (owner, 2026-11-25: "we need to be
 * consistent and polished"). Each screen notes where it drew what may be
 * pointed at as it draws (frontPanelHit, for the slot frontPanelHitsBegin
 * names); the next tick asks what is under the pointer and whether it chose
 * (frontPanelPointer). As the folders' cursor: the pointer takes over when it
 * moves and gives way to the stick, the d-pad or the C buttons as soon as one
 * is used. It is this machine's first player's: the headset's, the window's
 * mouse. The trigger (Z) or a click (A) chooses.
 */
#define FRONT_PANEL_HITS 96
typedef struct { s16 id; s16 l; s16 t; s16 r; s16 b; } FrontPanelHit;
static FrontPanelHit s_panelHits[MAX_PLAYER_COUNT][FRONT_PANEL_HITS];
static s32 s_panelHitCount[MAX_PLAYER_COUNT];
static s32 s_panelHitSlot = -1;
static s32 s_panelPointing[MAX_PLAYER_COUNT];
static f32 s_panelPointX[MAX_PLAYER_COUNT];   /* where it points, frame pixels: the crosshair (frontCrosshairDraw) */
static f32 s_panelPointY[MAX_PLAYER_COUNT];

/*
 * The crosshair on these screens, as on the folder's own pages: always there, whatever moves it
 * (owner, 2026-12-28: "make the crosshair pointer consistant accorss screens"). It rests on the
 * line the cursor is on (s_crossRest, a page's drawing says where) while the d-pad, the keys or
 * the other stick step the lines; the player's stick moves it from there, and the laser, the
 * mouse or a finger. A screen whose own is the stick (Select Character's strip, Handicap, Teams:
 * GoldenEye's have no crosshair) gives no rest, and shows it only where the pointer is.
 */
extern s32 gevrOnlineFolderPoints(void);   /* gevr_online.c */
static s32 frontPointerSlot(void);
static Gfx *frontPanelEnd(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh);
static s32 s_crossRest[2] = { -1, -1 };         /* the page being drawn */
static struct
{
    s32 l, t, r, b;     /* the page's view, frame pixels */
    s32 stick;          /* the stick moved it last */
    s32 takes;          /* the page takes the stick */
    u32 read;           /* the stick's reading last taken (input.c inputMenuStick) */
    u64 at;             /* when the page was last drawn, us */
} s_cross[MAX_PLAYER_COUNT];
#define CROSS_GONE_US 250000

static s32 frontCrosshairUp(s32 slot)
{
    return slot >= 0 && slot < MAX_PLAYER_COUNT && s_cross[slot].at != 0 && sysGetMicroseconds() - s_cross[slot].at < CROSS_GONE_US;
}

/* slot's page is up and its stick moves the crosshair (input.c inputStickMenuPush) */
s32 frontCrosshairTakesStick(s32 slot) { return frontCrosshairUp(slot) && s_cross[slot].takes; }

/* this machine's pointer is on a page that draws the crosshair for it: no other pointer there
 * (input.c inputUpdateCursor). Not over another player's view */
s32 frontCrosshairIsPointer(void)
{
    const s32 slot = frontPointerSlot();

    return frontCrosshairUp(slot) && (!s_panelPointing[slot] || (s_panelPointX[slot] >= s_cross[slot].l && s_panelPointX[slot] < s_cross[slot].r
                                                                 && s_panelPointY[slot] >= s_cross[slot].t && s_panelPointY[slot] < s_cross[slot].b));
}

/* the mouse or a finger is over another player's part of a split screen, now: input.c asks as it
 * reads the click or the tap, which chose the lit line of the first player's page there ("a click
 * on nothing", frontPanelPointer) */
s32 frontPointerElsewhere(void)
{
    const s32 slot = frontPointerSlot();
    f32 u;
    f32 v;
    f32 x;
    f32 y;

    if (gevrLocalViewCount() <= 1 || !frontCrosshairUp(slot) || !frontScreenPointer(&u, &v, 0)) return 0;
    frontPointerToFrame(slot, u, v, &x, &y);
    return x < s_cross[slot].l || x >= s_cross[slot].r || y < s_cross[slot].t || y >= s_cross[slot].b;
}

/* the stick moved slot's crosshair last, not the laser or the mouse */
s32 frontCrosshairOnStick(s32 slot) { return slot >= 0 && slot < MAX_PLAYER_COUNT && s_cross[slot].stick; }

/* a page is up: a crosshair the stick left somewhere goes to its first line, as the folder's
 * own pages put theirs; the laser's or the mouse's stays where that is */
void frontCrosshairRest(s32 slot)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT || !s_cross[slot].stick) return;
    s_cross[slot].stick = 0;
    s_panelPointing[slot] = 0;
}

/*
 * A page comes up under the pointer that chose the row before: whatever row is there now was not
 * pointed at (Coop Campaign clicked, "Your Name" lit under it, and Enter typed a name). It counts
 * once it moves, is clicked, or a finger is let go; until then a pad's A or Enter is the lit row's,
 * the page's first. frontPointerHold: slot's page is up, the pointer as it is; frontPointerStill,
 * after frontPanelPointer (whose call takes the pointer's "moved"): it has not moved since.
 */
static struct { s32 still; f32 u; f32 v; } s_pointerHeld[MAX_PLAYER_COUNT];

void frontPointerHold(s32 slot)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    frontCrosshairRest(slot);
    s_pointerHeld[slot].still = slot == frontPointerSlot() && frontScreenPointer(&s_pointerHeld[slot].u, &s_pointerHeld[slot].v, 1) != 0;
}

s32 frontPointerStill(s32 slot)
{
    f32 u;
    f32 v;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return 0;
    if (s_pointerHeld[slot].still && (frontCrosshairOnStick(slot) || !frontScreenPointer(&u, &v, 1)
                                      || u - s_pointerHeld[slot].u > 0.01f || s_pointerHeld[slot].u - u > 0.01f
                                      || v - s_pointerHeld[slot].v > 0.01f || s_pointerHeld[slot].v - v > 0.01f))
        s_pointerHeld[slot].still = 0;
    return s_pointerHeld[slot].still;
}

/* the stick pushed: the crosshair moved from where it is, at the speed of the folder's own
 * (frontUpdateControlStickPosition), in a split view as much slower as it is narrower */
static s32 frontCrosshairPush(s32 slot)
{
    extern void gevrMenuActivity(void);
    extern u32 inputMenuStick(s32 slot, s32 *x, s32 *y);
    const f32 time = g_GlobalTimerDelta > 0.0f ? g_GlobalTimerDelta : 1.0f;
    s32 push[2];
    f32 step[2];
    f32 inset;
    u32 read;
    s32 i;

    if (!frontCrosshairTakesStick(slot) || (read = inputMenuStick(slot, &push[0], &push[1])) == 0) return 0;
    if (read == s_cross[slot].read) return 1;   /* asked twice this frame */
    s_cross[slot].read = read;
    for (i = 0; i < 2; i++)
    {
        const s32 dead = push[i] < -5 ? push[i] + 5 : push[i] > 5 ? push[i] - 5 : 0;
        const s32 most = dead < -70 ? -70 : dead > 70 ? 70 : dead;

        step[i] = most == 0 ? 0.0f : (most * 0.075f + (most > 0 ? 0.5f : -0.5f)) * time * (s_cross[slot].r - s_cross[slot].l) / 440.0f;
    }
    inset = (s_cross[slot].r - s_cross[slot].l) * (20.0f / 440.0f);
    s_panelPointX[slot] += step[0];
    s_panelPointY[slot] -= step[1];
    if (s_panelPointX[slot] < s_cross[slot].l + inset) s_panelPointX[slot] = s_cross[slot].l + inset;
    if (s_panelPointX[slot] > s_cross[slot].r - inset) s_panelPointX[slot] = s_cross[slot].r - inset;
    if (s_panelPointY[slot] < s_cross[slot].t + inset) s_panelPointY[slot] = s_cross[slot].t + inset;
    if (s_panelPointY[slot] > s_cross[slot].b - inset) s_panelPointY[slot] = s_cross[slot].b - inset;
    gevrMenuActivity();   /* the file select's attract timeout starts again, as for a press */
    return 1;
}

/* the crosshair on top of slot's page, over the view vx, vy, vw x vh; the page is drawn */
static Gfx *frontCrosshairDraw(Gfx *DL, s32 slot, s32 vx, s32 vy, s32 vw, s32 vh)
{
    extern void gevrVrScreenPointerOwnCursor(void);
    /* one size on the screen, a match's smaller frame or the title's; less over a quarter of it */
    const f32 scale = viGetY() / 330.0f * (vw * 2 <= viGetX() ? 0.7f : 1.0f);
    f32 at[2];
    f32 half[2];

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return DL;
    s_cross[slot].l = vx;
    s_cross[slot].t = vy;
    s_cross[slot].r = vx + vw;
    s_cross[slot].b = vy + vh;
    s_cross[slot].takes = s_crossRest[0] >= 0;
    s_cross[slot].at = sysGetMicroseconds();
    if (slot == frontPointerSlot()) gevrVrScreenPointerOwnCursor();   /* the laser draws no spot of its own */
    if (!s_panelPointing[slot])
    {
        if (s_crossRest[0] < 0) return DL;
        s_panelPointX[slot] = (f32)s_crossRest[0];
        s_panelPointY[slot] = (f32)s_crossRest[1];
    }
    s_crossRest[0] = -1;
    texSelect(&DL, crosshairimage, 4, 0, 0);
    at[0] = floorFloat(s_panelPointX[slot] + 0.5f);
    at[1] = floorFloat(s_panelPointY[slot] + 0.5f);
    half[0] = crosshairimage->width * 0.5f * scale * frontCrosshairSqueeze();
    half[1] = crosshairimage->height * 0.5f * scale;
    display_image_at_position(&DL, at, half, crosshairimage->width, crosshairimage->height, 0, 0, 1, 255, 255, 255, 220,
                              crosshairimage->level > 0, 0);
    return DL;
}

/* slot's screen is being drawn: what it notes now replaces the last frame's */
static void frontPanelHitsBegin(s32 slot)
{
    s_panelHitSlot = slot >= 0 && slot < MAX_PLAYER_COUNT ? slot : -1;
    if (s_panelHitSlot >= 0) s_panelHitCount[s_panelHitSlot] = 0;
}

/* id drawn over l..r x t..b, screen pixels */
static void frontPanelHit(s32 id, s32 l, s32 t, s32 r, s32 b)
{
    FrontPanelHit *h;

    if (s_panelHitSlot < 0 || s_panelHitCount[s_panelHitSlot] >= FRONT_PANEL_HITS || r <= l || b <= t) return;
    h = &s_panelHits[s_panelHitSlot][s_panelHitCount[s_panelHitSlot]++];
    h->id = (s16)id;
    h->l = (s16)l;
    h->t = (s16)t;
    h->r = (s16)r;
    h->b = (s16)b;
}

/* a screen drawn outside front.c (mpmenu.c's pause page) notes its own (frontPanelHitsBegin, frontPanelHit) */
void frontPanelNoteBegin(s32 slot) { frontPanelHitsBegin(slot); }
void frontPanelNote(s32 id, s32 l, s32 t, s32 r, s32 b) { frontPanelHit(id, l, t, r, b); }

/* the A and B words of a footer ("A:OK  B:BACK") drawn in font from (x, y), lineh tall */
static void frontPanelHitButtons(const char *text, s32 x, s32 y, s32 lineh, struct fontchar *chars, struct font *font)
{
    static const char keys[2] = { 'A', 'B' };
    char part[96];
    s32 k;

    for (k = 0; k < 2; k++)
    {
        const char *at;
        const char *end;
        s32 th;
        s32 start;
        s32 w;

        for (at = text; (at = strchr(at, keys[k])) != NULL; at++)
        {
            if (at[1] == ':' && (at == text || at[-1] == ' ')) break;
        }
        if (at == NULL) continue;
        end = strstr(at, "  ");
        if (end == NULL) end = at + strlen(at);
        snprintf(part, sizeof(part), "%.*s", (int)(at - text), text);
        textMeasure(&th, &start, part, chars, font, 0);
        if (part[0] == '\0') start = 0;
        snprintf(part, sizeof(part), "%.*s", (int)(end - at), at);
        textMeasure(&th, &w, part, chars, font, 0);
        frontPanelHit(k == 0 ? FRONT_HIT_OK : FRONT_HIT_BACK, x + start - 3, y - 2, x + start + w + 3, y + lineh + 2);
    }
}

/*
 * The slot whose screen the pointer (the window's mouse, the headset's laser) and the
 * mouse wheel are on: this machine's first player's. In a match online, its own slot;
 * on the title stage the folder's, 0, as the folder's pages and grids are slot 0's
 * (gevr_online.c), whatever slot a game being joined or hosted has given this machine
 * (a join under way, a migrated host: not always 0, and the folder's wheel and clicks
 * did nothing there, 2026-12-10). The pre-match lobby's folders there are each slot's
 * own, as a match's.
 */
static s32 frontPointerSlot(void)
{
    extern int netGetLocalSlot(void);
    extern s32 gevrInMatchLobby(void);

    if (!netIsActive() || (bossGetStageNum() == LEVELID_TITLE && !gevrInMatchLobby())) return 0;
    return netGetLocalSlot();
}

/* A page's rows, what the player saw of them and what they are now (front.h) */
static struct { u32 key[FRONT_ROWS_MAX]; s32 count; } s_rowsDrawn[MAX_PLAYER_COUNT];
u32 frontRowsKey(u32 key, s32 id, const char *label)
{
    key = ((key != 0 ? key : 2166136261u) ^ (u32)id) * 16777619u;
    for (; label != NULL && *label != '\0'; label++) key = (key ^ (u8)*label) * 16777619u;
    return key;
}
void frontRowsBegin(s32 slot) { if (slot >= 0 && slot < MAX_PLAYER_COUNT) s_rowsDrawn[slot].count = 0; }
void frontRowDrawn(s32 slot, u32 key)
{
    if (slot >= 0 && slot < MAX_PLAYER_COUNT && s_rowsDrawn[slot].count < FRONT_ROWS_MAX) s_rowsDrawn[slot].key[s_rowsDrawn[slot].count++] = key;
}
s32 frontRowUnseen(s32 slot, s32 row, u32 key)
{
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return 0;
    for (i = 0; i < s_rowsDrawn[slot].count; i++)
    {
        if (s_rowsDrawn[slot].key[i] == key && (row < 0 || row == i)) return 0;
    }
    return 1;
}

/*
 * The pointer on slot's screen this frame: 0 when it is not pointing (none at
 * the screen, the d-pad or the keys used); else 1, with *id what is under it
 * (-1 nothing) and *click whether it chose there. The laser, the mouse and a
 * finger are the first player's; the stick on the crosshair, each player's.
 */
s32 frontPanelPointer(s32 slot, s32 *id, s32 *click)
{
    const u16 pad = L_JPAD | R_JPAD | U_JPAD | D_JPAD | L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS;
    f32 u;
    f32 v;
    f32 px;
    f32 py;
    s32 hit;
    s32 sx;
    s32 sy;
    s32 i;

    *id = -1;
    *click = 0;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return 0;
    u = v = 0.0f;
    hit = slot == frontPointerSlot() ? frontScreenPointer(&u, &v, 1) : 0;
    sx = joyGetStickX(slot);
    sy = joyGetStickY(slot);
    {
        const s32 pushed = frontCrosshairPush(slot);
        const s32 takes = frontPointerTakes(slot, pushed, hit, u, v);

        if (joyGetButtons(slot, pad) || sx > 30 || sx < -30 || sy > 30 || sy < -30) s_panelPointing[slot] = s_cross[slot].stick = 0;
        else if (pushed) s_panelPointing[slot] = s_cross[slot].stick = 1;
        else if (takes)
        {
            s_panelPointing[slot] = 1;
            s_cross[slot].stick = 0;
        }
        else if (hit == 0 && !s_cross[slot].stick) s_panelPointing[slot] = 0;
    }
    if (!s_panelPointing[slot]) return 0;
    /* B (back) and START are the pad's: the screen's own handling takes them,
     * pointer or not (they did nothing while it pointed) */
    if (joyGetButtonsPressedThisFrame(slot, B_BUTTON | START_BUTTON)) return 0;
    if (!s_cross[slot].stick) frontPointerToFrame(slot, u, v, &s_panelPointX[slot], &s_panelPointY[slot]);
    px = s_panelPointX[slot];
    py = s_panelPointY[slot];
    for (i = s_panelHitCount[slot] - 1; i >= 0; i--)   /* the last drawn is on top */
    {
        const FrontPanelHit *h = &s_panelHits[slot][i];

        if (px >= h->l && px < h->r && py >= h->t && py < h->b)
        {
            *id = h->id;
            break;
        }
    }
    *click = joyGetButtonsPressedThisFrame(slot, A_BUTTON | Z_TRIG) != 0;
    if (*click && *id < 0)
    {
        *click = 0;
        return 0;   /* a click on nothing: A as the pad's, on what is highlighted */
    }
    return 1;
}
#endif

//********************************************************************************************************
//MULTIPLAYER CHARACTER SELECT
//********************************************************************************************************

void update_menu0F_mpcharsel(void) 
{
    return;
}


/*
 * One player's turn of the Select Character screen, player i's pad on panel
 * i: B takes a choice back, the d-pad, the C buttons and the stick move along
 * the strip of count portraits, A, Z or START chooses one nobody else has,
 * and the strip slides 12 pixels a frame towards the one shown. Returns
 * whether the player has chosen and the portrait has grown to full size.
 * (GEVR: the online panel, mpmenu.c, runs it for a match slot; there anyone
 * may play anyone, and the choice is the caller's to apply.)
 */
static s32 frontCharSelectPlayerTick(s32 i, s32 count)
{
    s32 temp_v1_3;

    if (player_has_selected_char[i])
    {
        if ((size_mp_select_image_player[i] < 0xb) && (mp_char_prev_select_player[i] == mp_char_cur_select_player[i]))
        {
            size_mp_select_image_player[i] = size_mp_select_image_player[i] + 1;
        }

        if (joyGetButtonsPressedThisFrame(i, B_BUTTON))
        {
            player_has_selected_char[i] = 0;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }

    if (player_has_selected_char[i] == 0 && size_mp_select_image_player[i] > 0)
    {
        size_mp_select_image_player[i] = size_mp_select_image_player[i] - 1;
    }
    else if (player_has_selected_char[i] == 0)
    {
        if (joyGetButtonsPressedThisFrame(i, L_JPAD|L_CBUTTONS)) // 0x202
        {
            if (mp_char_cur_select_player[i] > 0)
            {
                mp_char_cur_select_player[i]--;
            }
        }
        else if (joyGetButtonsPressedThisFrame(i, R_JPAD|R_CBUTTONS)) // 0x101
        {
            if (mp_char_cur_select_player[i] < (count - 1))
            {
                mp_char_cur_select_player[i]++;
            }
        }
        else if (joyGetButtonsPressedThisFrame(i, A_BUTTON|Z_TRIG|START_BUTTON)
#ifdef GEVR
                 && !s_charSelPointerAte   /* the pointer's click, already taken (frontCharSelectTick) */
#endif
                ) // 0xb000
        {
#ifdef GEVR
            if (s_charSelAnyone)
            {
                size_mp_select_image_player[i] = 1;
                player_has_selected_char[i] = 1;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
            else
#endif
            if (get_players_who_have_selected_mp_char(mp_char_cur_select_player[i]) == 0)
            {
                player_char[i] = mp_char_cur_select_player[i];
                size_mp_select_image_player[i] = 1;
                player_has_selected_char[i] = 1;

                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
        }
#ifdef GEVR
        /*
         * A flat pad's d-pad (bound to the C buttons) is also its stick in the menus (input.c
         * inputFlatPadSticks), so a press held past the portrait's slide
         * (about 7 frames) stepped once as the button and again as the
         * stick's hold-to-repeat, two characters for one press (owner,
         * 2026-11-24). On the N64 the d-pad never moved the stick: while it
         * is held, only its press counts.
         */
        else if (joyGetButtons(i, L_JPAD | R_JPAD | L_CBUTTONS | R_CBUTTONS))
        {
        }
#endif
        else if (joyGetStickXInRange(i, -2, 1) > 0)
        {
            if (mp_char_select_scroll_offset[i] == 0)
            {
                if (mp_char_cur_select_player[i] < (count - 1))
                {
                    mp_char_cur_select_player[i]++;
                }
            }
        }
        else if ((joyGetStickXInRange(i, -2, 1) < -1) && (mp_char_select_scroll_offset[i] == 0))
        {
            if (mp_char_cur_select_player[i] > 0)
            {
                mp_char_cur_select_player[i]--;
            }
        }
    }

    temp_v1_3 = (mp_char_prev_select_player[i] * 0x54) + mp_char_select_scroll_offset[i];

    if (mp_char_cur_select_player[i] * 0x54 < temp_v1_3)
    {
        mp_char_select_scroll_offset[i] -= 0xc;
        if (mp_char_select_scroll_offset[i] < 0)
        {
            mp_char_select_scroll_offset[i] += 0x54;
            mp_char_prev_select_player[i]--;
        }
    }
    else if (temp_v1_3 < mp_char_cur_select_player[i] * 0x54)
    {
        mp_char_select_scroll_offset[i] += 0xC;
        if (mp_char_select_scroll_offset[i] >= 0x54)
        {
            mp_char_select_scroll_offset[i] -= 0x54;
            mp_char_prev_select_player[i]++;
        }
    }

    return player_has_selected_char[i] != 0 && size_mp_select_image_player[i] == 0xb;
}

// Address 0x7F011ED4 NTSC
void interface_menu0F_mpcharsel(void)
{
    s32 numplayers;
    s32 padding;
    s32 ready_players;
    s32 padding2;
    s32 i;

    numplayers = get_selected_num_players();
    ready_players = 0;
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    for (i = 0; i < numplayers; i++)
    {
        if (frontCharSelectPlayerTick(i, num_chars_selectable_mp))
        {
            ready_players++;
        }
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    frontUpdateControlStickPosition();

    if (ready_players == numplayers)
    {
        frontChangeMenu(MENU_MP_OPTIONS, 0);
    }
}



s32 frontCalculateCharacterImageAlpha(s32 arg0, s32 arg1, s32 arg2)
{
    if ((arg1 >= arg0) || (arg0 >= arg2))
    {
        return 0;
    }

    if (arg0 < (arg1 + 0x28))
    {
        return 0xF - ((arg1 - arg0) * 6);
    }

    if ((arg2 - 0x28) < arg0)
    {
        return 0xF - ((arg0 - arg2) * 6);
    }

    return 0xFF;
}


// Address 0x7F01231C NTSC
Gfx *frontRenderCharacterPortrait(Gfx *DL, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6)
{
    Mtx* spD4;
    Mtx* spD0;
    Vertex* spCC;
    s32 padding[26];
    u32 var_s2;
    u32 var_s3;
    s32 sp58;
    s32 sp54;
    s32 sp50;
    s32 var_v0;
    s32 selected_photo;
    s32 vtx_index;
    struct MP_selectable_chars *mpc;
    struct sImageTableEntry *simage;
    s32 j;
    s32 i;

    spD4 = dynAllocateMatrix();
    spD0 = dynAllocateMatrix();
    spCC = dynAllocateVertices(16);
    DL = microcode_constructor(DL);

#ifdef GEVR
    guOrtho(spD4, s_charSelOrtho[0], s_charSelOrtho[1], s_charSelOrtho[2], s_charSelOrtho[3], 1.0f, 10.0f, 1.0f);
#else
    guOrtho(spD4, 0.0f, 440.0f, 0.0f, 330.0f, 1.0f, 10.0f, 1.0f);
#endif
    guRotate(spD0, 3.1415927f, 1.0f, 0.0f, 0.0f);

    vtx_index = 0;

    for (i = 0; i < 4; i++)
    {
        sp58 = arg6 + 0x23;
        sp54 = 0x14A - arg4;
        sp50 = arg6 + 0x2a;

        for (j = 0; j < 4; j++)
        {
            var_s3 = (j >= 2) ? j - 1 : j;
            var_s2 = (i >= 2) ? i - 1 : i;

#ifdef GEVR
            if (!s_charSelAnyone && (get_players_who_have_selected_mp_char(arg5)) && (arg6 == 0))
#else
            if ((get_players_who_have_selected_mp_char(arg5)) && (arg6 == 0))
#endif
            {
                var_v0 = 0x6E;
            }
            else
            {
                var_v0 = 0xFF;
            }

            spCC[vtx_index].coord.AsArray[0] = ((var_s3 - 1) * sp58) + arg3;
            spCC[vtx_index].coord.AsArray[1] = sp54 + ((var_s2 - 1) * sp50) + arg6;
            spCC[vtx_index].coord.AsArray[2] = -5;
            spCC[vtx_index].index = 0;

            if (j & 1)
            {
                spCC[vtx_index].s = 0x1000;
            }
            else
            {
                spCC[vtx_index].s = 0;
            }

#ifdef GEVR
            if (s_charSelAnyone)
            {
                /*
                 * In a match the scissor does not hold the strip in the
                 * player's view (fast3d draws the watch layer unclipped:
                 * a portrait faded at the panel's edge ran on into the next
                 * player's view, 2026-11-24). Cut each half portrait at the
                 * fade's ends instead, its texture with it: the alpha below
                 * is 0 there, as the panel's scissor left it on the N64.
                 */
                s32 x = spCC[vtx_index].coord.AsArray[0];
                s32 half_left = (j < 2) ? arg3 - sp58 : arg3;

                if (x < arg1) x = arg1;
                if (x > arg2) x = arg2;
                spCC[vtx_index].coord.AsArray[0] = x;
                spCC[vtx_index].s = ((x - half_left) * 0x1000) / sp58;
            }
#endif

            if (i & 1)
            {
                spCC[vtx_index].t = 0x1000;
            }
            else
            {
                spCC[vtx_index].t = 0;
            }

            spCC[vtx_index].r = var_v0;
            spCC[vtx_index].g = var_v0;
            spCC[vtx_index].b = var_v0;

            if (arg6 == 0)
            {
                spCC[vtx_index].a = frontCalculateCharacterImageAlpha(spCC[vtx_index].coord.AsArray[0], arg1, arg2);
            }
            else
            {
                spCC[vtx_index].a = 0xFF;
            }

            vtx_index++;
        }
    }

    gSPMatrix(DL++, OS_PHYSICAL_TO_K0(spD4), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(DL++, OS_PHYSICAL_TO_K0(spD0), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);

#ifdef GEVR
    /*
     * The vertices take the texture scale as they load (fast3d, as the RSP),
     * and the texSelect below that sets it comes after them: each portrait
     * drew with the one before's, and the first with whatever the frame had.
     * In a match the world leaves the full scale; on the pre-match lobby's
     * title stage nothing had, and the first portrait drawn each frame came
     * out in flat colours (one texel a quarter, 2026-11-25). Say it first.
     */
    gSPTexture(DL++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    if (s_portraitPhotoSeat >= 0 && (s_portraitTile >= 0 ? s_portraitTile : arg5) == s_portraitPhotoChr)
    {
        /*
         * The player's front photo (6b), its middle 3:4 as the grids' tiles show it.
         * The portraits' four quarters are stored bottom row first; the photo is one
         * picture, upright: each corner's place in the portrait, from its row and
         * column (the middle ones shared) and its s, cut at the fade as above.
         */
        for (i = 0; i < 4; i++)
        {
            for (j = 0; j < 4; j++)
            {
                Vertex *c = &spCC[i * 4 + j];
                const f32 u = ((j >= 2 ? 1.0f : 0.0f) + c->s / 4096.0f) * 0.5f;
                const f32 v = 1.0f - ((i >= 2) ? i - 1 : i) * 0.5f;

                c->s = gevrPhotoTexel((1.0f + 6.0f * u) / 16.0f);
                c->t = gevrPhotoTexel(v);
            }
        }
        gSPVertex(DL++, spCC, 16, 0);
        gDPPipeSync(DL++);
        gDPSetCycleType(DL++, G_CYC_1CYCLE);
        gDPSetTexturePersp(DL++, G_TP_PERSP);   /* the strip's is off: its s and t count double (fast3d uvHalf) */
        gDPSetTextureLUT(DL++, G_TT_NONE);
        gDPSetTextureFilter(DL++, G_TF_BILERP);
        gDPSetCombineLERP(DL++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
        gDPLoadTextureBlock(DL++, gevrPhotoStandin(s_portraitPhotoSeat), G_IM_FMT_I, G_IM_SIZ_8b, 16, 16, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
        gSP1Triangle(DL++, 0, 1, 4, 0);
        gSP1Triangle(DL++, 4, 1, 5, 0);
        gSP1Triangle(DL++, 2, 3, 6, 0);
        gSP1Triangle(DL++, 6, 3, 7, 0);
        gSP1Triangle(DL++, 8, 9, 12, 0);
        gSP1Triangle(DL++, 12, 9, 13, 0);
        gSP1Triangle(DL++, 10, 11, 14, 0);
        gSP1Triangle(DL++, 14, 11, 15, 0);
        return microcode_constructor(DL);   /* the strip's own state back */
    }
#endif
    gSPVertex(DL++, spCC, 16, 0);

    selected_photo = mp_chr_setup[arg5].select_photo * 4;
    simage = &mpcharselimages[mp_chr_setup[arg5].select_photo * 4];
    texSelect(&DL, simage + 2, 2, 0, 2);
    gSP1Triangle(DL++, 0, 1, 4, 0);
    gSP1Triangle(DL++, 4, 1, 5, 0);

    selected_photo = mp_chr_setup[arg5].select_photo * 4;
    simage = &mpcharselimages[mp_chr_setup[arg5].select_photo * 4];
    texSelect(&DL, simage + 3, 2, 0, 2);
    gSP1Triangle(DL++, 2, 3, 6, 0);
    gSP1Triangle(DL++, 6, 3, 7, 0);

    selected_photo = mp_chr_setup[arg5].select_photo * 4;
    simage = &mpcharselimages[mp_chr_setup[arg5].select_photo * 4];
    texSelect(&DL, simage + 0, 2, 0, 2);
    gSP1Triangle(DL++, 8, 9, 12, 0);
    gSP1Triangle(DL++, 12, 9, 13, 0);

    selected_photo = mp_chr_setup[arg5].select_photo * 4;
    simage = &mpcharselimages[mp_chr_setup[arg5].select_photo * 4];
    texSelect(&DL, simage + 1, 2, 0, 2);
    gSP1Triangle(DL++, 10, 11, 14, 0);
    gSP1Triangle(DL++, 14, 11, 15, 0);

    return DL;
}


/*
 * One player's panel of the Select Character screen, in folder coordinates:
 * "Select Character" until they choose, the name of the character shown, and
 * the strip of count portraits sliding under it (the chosen portrait alone
 * once chosen, growing).
 */
static Gfx *frontCharSelectPanel(Gfx *DL, s32 playernum, s32 panel_left, s32 panel_top, s32 panel_width, s32 count)
{
    u8 *text;
    s32 portrait_y_base;
    s32 select_char_height;
    s32 select_char_width;
    s32 select_char_x;
    s32 select_char_y;
    s32 panel_center_x;
    s32 name_height;
    s32 name_width;
    s32 name_x;
    s32 name_y;

    gDPSetScissor(DL++, G_SC_NON_INTERLACE, CHARSEL_X(panel_left + 6), CHARSEL_Y(panel_top + 5), CHARSEL_X(panel_left + panel_width - 6), CHARSEL_Y(panel_top + 0x8C - 5));
#ifdef GEVR
    count = frontCharSelTiles(playernum, count);   /* a bot's strip: the saved faces after the characters */
#endif

    panel_center_x = (panel_width >> 1) + panel_left;

    if ((player_has_selected_char[playernum] == 0) && (size_mp_select_image_player[playernum] == 0))
    {
        text = langGet(getStringID(LTITLE, TITLE_STR_85_SELECTCHARACTER));
#ifdef GEVR
        if (s_charSelAnyone && s_charSelWhose[playernum][0]) text = (u8 *)s_charSelWhose[playernum];
#endif
        textMeasure(&select_char_height, &select_char_width, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        select_char_x = CHARSEL_X(panel_center_x) - (select_char_width >> 1);
        select_char_y = CHARSEL_Y(panel_top + 5);
        DL = microcode_constructor(DL);
        DL = frontPrintText(DL, &select_char_x, &select_char_y, (s8 *) text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
#ifdef GEVR
        if (s_charSelAnyone && s_charSelSteps[playernum])
        {
            /* the host's seat: ^ and v (up and down, or the pointer) to its bots' */
            static const char *const marks[2] = { "^", "v" };
            s32 k;

            for (k = 0; k < 2; k++)
            {
                s32 x = k == 0 ? panel_left + 10 : panel_left + panel_width - 18;
                s32 sx = CHARSEL_X(x);
                s32 sy = CHARSEL_Y(panel_top + 6);

                frontPanelHit(k == 0 ? FRONT_HIT_UP : FRONT_HIT_DOWN, CHARSEL_X(x - 6), CHARSEL_Y(panel_top + 2),
                              CHARSEL_X(x + 14), CHARSEL_Y(panel_top + 22));
                DL = frontPrintText(DL, &sx, &sy, (s8 *)marks[k], ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetX(), viGetY(), 0, 0);
            }
        }
#endif
    }

#ifdef GEVR
    if (s_charSelAnyone && mp_char_cur_select_player[playernum] >= s_charSelChars[playernum])
        text = (u8 *)gevrFaceName(s_charSelFace[playernum][(mp_char_cur_select_player[playernum] - s_charSelChars[playernum]) % CHARSEL_FACES]);
    else
#endif
    text = langGet(mp_chr_setup[mp_char_cur_select_player[playernum]].text_preset);
    textMeasure(&name_height, &name_width, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    portrait_y_base = panel_top;
    name_x = CHARSEL_X(panel_center_x) - (name_width >> 1);
    name_y = CHARSEL_Y((portrait_y_base + 0x46) + 0x32);
    DL = microcode_constructor(DL);
    DL = frontPrintText(DL, &name_x, &name_y, (s8 *) text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
#ifdef GEVR
    {
        /* the player's photo on the character they have: the screen's own player in GoldenEye's
         * Select Character, else the seat frontCharSelectSetPhotoSeat named */
        const s32 seat = s_charSelAnyone ? s_charSelPhotoSeat[playernum] - 1 : playernum < 4 ? playernum : -1;
        /* (a bot's strip with faces: its photo stays on the tile it wears until the pick is made) */
        const s32 chosen = (player_has_selected_char[playernum] || size_mp_select_image_player[playernum]) &&
                           !(s_charSelAnyone && s_charSelFaceCount[playernum] > 0);
        const s32 chr = chosen ? mp_char_cur_select_player[playernum] : s_charSelAnyone ? s_charSelHasChr[playernum] - 1 : -1;

        s_portraitPhotoSeat = -1;
        if ((GEVR_PHOTO_IS_SEAT(seat) || GEVR_PHOTO_IS_OTHER(seat)) && chr >= 0 && gevrPhotoHas(seat, GEVR_PHOTO_FRONT)
            && frontPhotoLookShows(seat, frontCharSelTileChr(playernum, chr)))
        {
            s_portraitPhotoSeat = seat;
            s_portraitPhotoChr = chr;   /* the tile */
        }
    }
#endif
    DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, panel_center_x - mp_char_select_scroll_offset[playernum], portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum]), size_mp_select_image_player[playernum]);
#ifdef GEVR
    if (s_charSelAnyone && !player_has_selected_char[playernum] && size_mp_select_image_player[playernum] == 0)
    {
        /* each portrait in sight, where the pointer may choose it (frontCharSelectTick) */
        s32 d;

        for (d = -3; d <= 3; d++)
        {
            s32 chr = mp_char_prev_select_player[playernum] + d;
            s32 cx = panel_center_x - mp_char_select_scroll_offset[playernum] + d * 0x54;
            s32 l = cx - 0x23;
            s32 r = cx + 0x23;

            if (chr < 0 || chr >= count) continue;
            if (l < panel_left + 0xD) l = panel_left + 0xD;
            if (r > panel_left + panel_width - 0xE) r = panel_left + panel_width - 0xE;
            if (r - l < 12) continue;
            frontPanelHit(chr, CHARSEL_X(l), CHARSEL_Y(portrait_y_base + 0x46 - 0x2A), CHARSEL_X(r), CHARSEL_Y(portrait_y_base + 0x46 + 0x2A));
        }
    }
#endif

    if (((player_has_selected_char[playernum] == 0) && (size_mp_select_image_player[playernum] == 0)) || (mp_char_prev_select_player[playernum] != mp_char_cur_select_player[playernum]))
    {
        if (mp_char_prev_select_player[playernum] >= 3)
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) - 0xFC, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] - 3), size_mp_select_image_player[playernum]);
        }

        if (mp_char_prev_select_player[playernum] >= 2)
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) - 0xA8, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] - 2), size_mp_select_image_player[playernum]);
        }

        if (mp_char_prev_select_player[playernum] >= 1)
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) - 0x54, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] - 1), size_mp_select_image_player[playernum]);
        }

        if (mp_char_prev_select_player[playernum] < (count - 1))
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) + 0x54, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] + 1), size_mp_select_image_player[playernum]);
        }

        if (mp_char_prev_select_player[playernum] < (count - 2))
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) + 0xA8, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] + 2), size_mp_select_image_player[playernum]);
        }

        if (mp_char_prev_select_player[playernum] < (count - 3))
        {
            DL = frontRenderCharacterPortrait(DL, panel_left + 0xD, (panel_left + panel_width) - 0xE, (panel_center_x - mp_char_select_scroll_offset[playernum]) + 0xFC, portrait_y_base + 0x46, CHARSEL_TILE(playernum, mp_char_prev_select_player[playernum] + 3), size_mp_select_image_player[playernum]);
        }
    }
#ifdef GEVR
    s_portraitTile = -1;
#endif

    return DL;
}


Gfx *constructor_menu0F_mpcharsel(Gfx *DL)
{
    s32 numplayers;
    s32 playernum;
    s32 panel_left;  // X position where the portraits completely fade out on the left.
    s32 panel_top;
    s32 panel_width; // Width of the character portrait panel (1 panel per player)
    s32 grid_offset; // Distance between the portrait panels

    numplayers = get_selected_num_players();

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, 0x26, 0xA9, 0x184, 0xAB, 0x90);

    if (numplayers >= 3)
    {
        DL = microcode_constructor_related_to_menus(DL, 0xD4, 0x1E, 0xD6, 0x136, 0x80);
    }

    for (playernum = 0; playernum < numplayers; playernum++)
    {
        panel_top = 0;

        if (numplayers == 2)
        {
            panel_left = 0x26;
            panel_width = 0x15E;
            grid_offset = (playernum > 0) ? (0x8C) : (0);
            panel_top = grid_offset + 0x1E;
        }
        else
        {
            panel_width = 0xAF;
            grid_offset = (playernum >= 2) ? (0x8C) : (0);
            panel_top = grid_offset + 0x1E;
            grid_offset = (playernum & 1) ? (0xAF) : (0);
            panel_left = grid_offset + 0x26;
        }

        DL = frontCharSelectPanel(DL, playernum, panel_left, panel_top, panel_width, num_chars_selectable_mp);
    }

    DL = combiner_bayer_lod_perspective(DL);

    return DL;
}


#ifdef GEVR
/*
 * The Select Character panel in a match (online, mpmenu.c): the front end's
 * own screen for one match slot, with its pad, drawn into that player's view.
 * It keeps its state in the front end's arrays, which have a row for every
 * slot and are idle in a match. count is the online list's length
 * (net_match.c), front.c's mp_chr_setup rows one for one, so a hack's own
 * characters (gevr_romcampaign.c installMpChars) show their own names and
 * portraits.
 */
void frontCharSelectBegin(s32 slot, s32 chr, s32 count)
{
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    if (count > gevrMpCharRows) count = gevrMpCharRows;
    if (chr < 0 || chr >= count) chr = 0;

    /* Each portrait is four textures, as init_menu0f_mpcharsel loads them. */
    for (i = 0; i < count * 4; i++)
    {
        s32 image = mp_chr_setup[i >> 2].select_photo * 4 + (i & 3);

        if (mpcharselimages[image].index < (u32)(MAX_TEXTURES - 1))
        {
            texLoadFromTextureNum(mpcharselimages[image].index, 0);
        }
    }

    mp_char_cur_select_player[slot] = chr;
    mp_char_prev_select_player[slot] = chr;
    mp_char_select_scroll_offset[slot] = 0;
    player_has_selected_char[slot] = 0;
    size_mp_select_image_player[slot] = 0;
    s_charSelWhose[slot][0] = '\0';
    s_charSelSteps[slot] = 0;
    s_charSelHasChr[slot] = chr + 1;
    s_charSelPhotoSeat[slot] = 0;
    s_charSelChars[slot] = count;
    s_charSelFaceCount[slot] = 0;
}

/* The saved faces after the characters (a host's bot, mpmenu.c): n of them, and the
 * one the bot wears (an index of faces, -1 none) where the strip starts */
void frontCharSelectSetFaces(s32 slot, s32 n, const s32 *faces, s32 worn)
{
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    if (n < 0) n = 0;
    if (n > CHARSEL_FACES) n = CHARSEL_FACES;
    for (i = 0; i < n; i++) s_charSelFace[slot][i] = (s8)faces[i];
    s_charSelFaceCount[slot] = n;
    if (worn >= 0 && worn < n)
    {
        mp_char_cur_select_player[slot] = mp_char_prev_select_player[slot] = s_charSelChars[slot] + worn;
        s_charSelHasChr[slot] = s_charSelChars[slot] + worn + 1;
    }
}

/* the face a tile of the slot's strip is, or -1 (a character's) */
s32 frontCharSelectFaceAt(s32 slot, s32 tile)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT || tile < s_charSelChars[slot] ||
        tile >= s_charSelChars[slot] + s_charSelFaceCount[slot])
    {
        return -1;
    }
    return s_charSelFace[slot][tile - s_charSelChars[slot]];
}

/* The screen's header: whose character it chooses (NULL: its own player's,
 * "Select Character"), and whether ^ and v show to step to another (mpmenu.c) */
void frontCharSelectSetWhose(s32 slot, const char *whose, s32 steps)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    snprintf(s_charSelWhose[slot], sizeof(s_charSelWhose[slot]), "%s", whose != NULL ? whose : "");
    s_charSelSteps[slot] = steps;
}

void frontCharSelectSetPhotoSeat(s32 slot, s32 seat)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    s_charSelPhotoSeat[slot] = GEVR_PHOTO_IS_SEAT(seat) || GEVR_PHOTO_IS_OTHER(seat) ? seat + 1 : 0;
}

/* A frame of the slot's panel: 1 chosen (frontCharSelectShown has it), -1 B
 * before choosing (leave it as it was), 0 still choosing. */
s32 frontCharSelectTick(s32 slot, s32 count)
{
    s32 done;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return -1;
    if (count > gevrMpCharRows) count = gevrMpCharRows;
    if (!player_has_selected_char[slot] && size_mp_select_image_player[slot] == 0
        && joyGetButtonsPressedThisFrame(slot, B_BUTTON))
    {
        return -1;
    }
    s_charSelAnyone = 1;
    s_charSelPointerAte = 0;
    count = frontCharSelTiles(slot, count);   /* the saved faces after the characters */
    if (!player_has_selected_char[slot] && size_mp_select_image_player[slot] == 0)
    {
        /* the pointer: a click on a side portrait slides the strip to it, on the centre one chooses it */
        s32 id;
        s32 click;

        if (frontPanelPointer(slot, &id, &click) && click)
        {
            if (id == FRONT_HIT_BACK)
            {
                /* the folder's PREVIOUS tab: B's, before a character is chosen */
                s_charSelAnyone = 0;
                return -1;
            }
            s_charSelPointerAte = 1;
            if (id >= 0 && id < count && id != mp_char_cur_select_player[slot])
            {
                mp_char_cur_select_player[slot] = id;
                mpwatchPlayBeep();
            }
            else if (id >= 0 && id < count && mp_char_select_scroll_offset[slot] == 0)
            {
                s_charSelPointerAte = 0;   /* the centre portrait: chosen, as A chooses it */
            }
        }
    }
    done = frontCharSelectPlayerTick(slot, count);
    s_charSelAnyone = 0;
    s_charSelPointerAte = 0;
    return done ? 1 : 0;
}

/* the slot's screen is still choosing: no portrait taken yet */
s32 frontCharSelectChoosing(s32 slot)
{
    return slot >= 0 && slot < MAX_PLAYER_COUNT && !player_has_selected_char[slot] && size_mp_select_image_player[slot] == 0;
}

s32 frontCharSelectShown(s32 slot)
{
    return slot >= 0 && slot < MAX_PLAYER_COUNT ? mp_char_cur_select_player[slot] : 0;
}

/*
 * The next draw is on the folder (a player's page of the pre-match lobby): GoldenEye's
 * own Select Character as it stands, its two-player panel's width at its size on the
 * folder's blank paper (interface_menu0F_mpcharsel), halfway down it, and the PREVIOUS tab.
 */
static s32 s_charSelOnFolder;
void frontCharSelectOnFolder(void) { s_charSelOnFolder = 1; }
static Gfx *frontFolderTabsEnd(Gfx *DL, const char *start, s32 startlit, s32 startdim);

/*
 * The slot's panel over the view at (vx, vy), vw x vh screen pixels: a sheet
 * of the folder's paper, and on it the panel at the 4-player size (175 x 140)
 * scaled to the view's height, widened to its shape so a wide view shows
 * more of the strip. The text keeps its size; the portraits scale.
 */
Gfx *frontCharSelectDraw(Gfx *DL, s32 slot, s32 count, s32 vx, s32 vy, s32 vw, s32 vh)
{
    extern u8 g_ViBackIndex;
    Vp *viewport;
    f32 scale;
    s32 panel_width;
    s32 sw = viGetX();
    s32 sh = viGetY();
    const s32 folder = s_charSelOnFolder;

    s_charSelOnFolder = 0;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT || vw <= 0 || vh <= 0) return DL;
    if (count > gevrMpCharRows) count = gevrMpCharRows;
    if (folder)
    {
        s_charSelAnyone = 1;
        frontPanelHitsBegin(slot);
        gSPClearGeometryMode(DL++, G_CULL_BOTH | G_LIGHTING | G_ZBUFFER);
        DL = frontCharSelectPanel(DL, slot, 0x26, (0x1E + 0x136) / 2 - 0x46, 0x15E, count);
        s_charSelAnyone = 0;
        gDPPipeSync(DL++);
        gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, sw, sh);
        return frontFolderTabsEnd(microcode_constructor(DL), NULL, 0, 0);
    }

    scale = (f32)vh / 140.0f;
    if ((f32)vw / scale < 175.0f) scale = (f32)vw / 175.0f;
    panel_width = (s32)((f32)vw / scale);
    if (panel_width > 440) panel_width = 440;
    s_charSelScale = scale;
    s_charSelOffX = vx + (vw - (s32)(panel_width * scale)) / 2;
    s_charSelOffY = vy + (vh - (s32)(140 * scale)) / 2;
    /* folder x = (screen x - offset) / scale; folder y counts up from 330 at the panel's top */
    s_charSelOrtho[0] = -(f32)s_charSelOffX / scale;
    s_charSelOrtho[1] = (f32)(sw - s_charSelOffX) / scale;
    s_charSelOrtho[2] = 330.0f - (f32)(sh - s_charSelOffY) / scale;
    s_charSelOrtho[3] = 330.0f + (f32)s_charSelOffY / scale;
    s_charSelAnyone = 1;
    frontPanelHitsBegin(slot);

    /* The portraits are shaded triangles: the whole screen's viewport, no depth test. */
    viewport = dynAllocate(sizeof(Vp));
    *viewport = g_CurrentPlayer->viewports[g_ViBackIndex];
    viewport->vp.vscale[0] = viewport->vp.vtrans[0] = sw * 2;
    viewport->vp.vscale[1] = viewport->vp.vtrans[1] = sh * 2;

    gDPPipeSync(DL++);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, vx, vy, vx + vw, vy + vh, 0xC8B488F0);
    gSPViewport(DL++, osVirtualToPhysical(viewport));
    gSPClearGeometryMode(DL++, G_CULL_BOTH | G_LIGHTING | G_ZBUFFER);
    DL = frontCharSelectPanel(DL, slot, 0, 0, panel_width, count);
    DL = combiner_bayer_lod_perspective(DL);
    gDPPipeSync(DL++);
    /* depth back on for the next view, as bondview2.c gevrRenderRadarGauges: the frame sets it once (lv.c) */
    gSPSetGeometryMode(DL++, G_ZBUFFER);
    gSPMatrix(DL++, osVirtualToPhysical(currentPlayerGetProjectionMatrix()), G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPViewport(DL++, osVirtualToPhysical(&g_CurrentPlayer->viewports[g_ViBackIndex]));
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);

    s_charSelAnyone = 0;
    DL = frontCrosshairDraw(DL, slot, vx, vy, vw, vh);
    s_panelHitSlot = -1;   /* the portraits' places are noted */
    s_charSelScale = 1.0f;
    s_charSelOffX = 0;
    s_charSelOffY = 0;
    s_charSelOrtho[0] = 0.0f;
    s_charSelOrtho[1] = 440.0f;
    s_charSelOrtho[2] = 0.0f;
    s_charSelOrtho[3] = 330.0f;
    return DL;
}
#endif


//********************************************************************************************************
//MULTIPLAYER HANDICAP
//********************************************************************************************************
void init_menu10_mphandicap(void)
{
    s32 i = 0;
    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;
    for (i = 0; i < MAX_PLAYER_COUNT; i++) {
        player_has_selected_char[i] = FALSE;
        dword_CODE_bss_80069760[i] = 0;
    }
    load_walletbond();
}

void update_menu10_mphandicap(void) 
{
    return;
}


// Address 0x7F012EC4 NTSC
void interface_menu10_mphandicap(void)
{
    s32 sp44;
    s32 i;
    s32 var_fp;

    sp44 = get_selected_num_players();
    var_fp = 0;
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    for (i = 0; i < sp44; i++)
    {
        if (player_has_selected_char[i] && joyGetButtonsPressedThisFrame(i, B_BUTTON))
        {
            player_has_selected_char[i] = 0;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }

        if (player_has_selected_char[i] == 0)
        {
            // 0x202
            if (joyGetButtonsPressedThisFrame(i, L_JPAD|L_CBUTTONS) || ((joyGetStickXInRange(i, -2, 1) < -1) && dword_CODE_bss_80069760[i] != 0))
            {
                if (player_handicap[i] > 0)
                {
                    player_handicap[i]--;
                }
            }
            // 0x101
            else if (joyGetButtonsPressedThisFrame(i, R_JPAD|R_CBUTTONS) || ((joyGetStickXInRange(i, -2, 1) > 0) && dword_CODE_bss_80069760[i] != 0))
            {
                if (player_handicap[i] < 0xA)
                {
                    player_handicap[i]++;
                }
            }
            else if (joyGetButtonsPressedThisFrame(i, A_BUTTON|Z_TRIG|START_BUTTON)) // 0xb000
            {
                player_has_selected_char[i] = 1;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }

            if ((joyGetStickXInRange(i, -2, 1) == -1) || (joyGetStickXInRange(i, -2, 1) == 0))
            {
                dword_CODE_bss_80069760[i] = 1;
            }
            else
            {
                dword_CODE_bss_80069760[i] = 0;
            }
        }

        if (player_has_selected_char[i] != 0)
        {
            var_fp++;
        }
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    frontUpdateControlStickPosition();

    if (var_fp == sp44)
    {
        frontChangeMenu(MENU_MP_OPTIONS, 0);
    }
}



// Address 0x7F01317C NTSC
Gfx * constructor_menu10_mphandicap(Gfx *DL)
{
    s32 spCC;
    s32 i; // spE0
    u8 *text;
    s32 var_s3;
    s32 var_s5;
    s32 var_v1;
    u8 *text2;
    s32 padding4;
    s32 padding1;
    s32 var_s2;
    s32 spA4;
    s32 spA0;
    s32 sp9C;
    s32 sp98;
    s32 padding2;
    s32 sp90;
    s32 sp8C;
    s32 sp88;
    s32 sp84;
    s32 padding5;

    spCC = get_selected_num_players();

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, 0x26, 0xA9, 0x184, 0xAB, 0x90);

    if (spCC >= 3)
    {
        DL = microcode_constructor_related_to_menus(DL, 0xD4, 0x1E, 0xD6, 0x136, 0x80);
    }

    for (i = 0; i < spCC; i++)
    {
        padding4 = player_has_selected_char[i];
        padding1 = player_handicap[i];

        var_s2 = 0;

        if (spCC == 2)
        {
            var_s3 = 0x26;
            var_s5 = 0x15E;
            var_v1 = (i > 0) ? 0x8C : 0;
            var_s2 = (var_v1) + 0x1E;
        }
        else
        {
            var_s5 = 0xAF;
            var_v1 = (i >= 2) ? 0x8C : 0;
            var_s2 = (var_v1) + 0x1E;
            var_v1 = (i & 1) ? 0xAF : 0;
            var_s3 = (var_v1) + 0x26;
        }

        gDPSetScissor(DL++, G_SC_NON_INTERLACE, (var_s3 + 6), var_s2 + 5, (var_s3 + var_s5 - 6), (var_s2 + 0x8C - 5));

        padding2 = ((var_s5 >> 1) + var_s3);
        padding5 = var_s2 + 0x46;

        if (player_has_selected_char[i] == 0)
        {
            text = langGet(getStringID(LTITLE, TITLE_STR_86_SELECTHANDICAP));
            textMeasure(&spA4, &spA0, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            sp9C = padding2 - (spA0 >> 1);
            sp98 = padding5 - (spA4 >> 1) - 0xf;

            DL = microcode_constructor(DL);
            DL = frontPrintText(DL, &sp9C, &sp98, (s8*)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }

        {
            text2 = langGet(MP_handicap_table[player_handicap[i]].text_preset);
            textMeasure(&sp90, &sp8C, text2, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            sp88 = padding2 - (sp8C >> 1);
            sp84 = padding5 - (sp90 >> 1) + 0xf;

            DL = microcode_constructor(DL);
            DL = frontPrintText(DL, &sp88, &sp84, (s8*)text2, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = combiner_bayer_lod_perspective(DL);

    return DL;
}



//********************************************************************************************************
//MULTIPLAYER CONTROL OPTIONS
//********************************************************************************************************
void init_menu11_mpcontrol(void)
{
    s32 i;
    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;

    for (i = 0; i < MAX_PLAYER_COUNT; i++) {
        player_has_selected_char[i] = FALSE;
        dword_CODE_bss_80069760[i] = 0;
    }

    load_walletbond();
}

void update_menu11_mpcontrols(void) {
    return;
}






// Address 0x7F013608 NTSC
// Address 0x7F013648 NTSC-J
void interface_menu11_mpcontrols(void)
{
    s32 sp44;
    s32 i;
    s32 var_fp;

    sp44 = get_selected_num_players();
    var_fp = 0;
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

#if defined(BUGFIX_R1)
    #define MAYBE_OR_JOYCOUNT_NOT_4 || joyGetControllerCount() != 4
    #define MAYBE_AND_JOYCOUNT_4 && joyGetControllerCount() == 4
#else
    #define MAYBE_OR_JOYCOUNT_NOT_4
    #define MAYBE_AND_JOYCOUNT_4
#endif


    for (i = 0; i < sp44; i++)
    {
        if (player_has_selected_char[i] && joyGetButtonsPressedThisFrame(i, B_BUTTON))
        {
            player_has_selected_char[i] = 0;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }

        if (player_has_selected_char[i] == 0)
        {
            // 0x202
            if (joyGetButtonsPressedThisFrame(i, L_JPAD|L_CBUTTONS) || ((joyGetStickXInRange(i, -2, 1) < -1) && dword_CODE_bss_80069760[i] != 0))
            {
                // if greater than 0
                if (controlstyle_player[i] > CONTROLLER_CONFIG_HONEY)
                {
                    // ... OR PLAYER_1 is 1.x OR controlstyle_player[i] is 1 + 2.x
                    if ((sp44 != 2) || (i != PLAYER_2) MAYBE_OR_JOYCOUNT_NOT_4 || (controlstyle_player[PLAYER_1] < CONTROLLER_CONFIG_PLENTY) || (controlstyle_player[i] >= CONTROLLER_CONFIG_GALORE))
                    {
                        controlstyle_player[i]--;
                    }

                    // ... AND PLAYER_1 is 1.x AND PLAYER_2 is 2.x
                    if ((sp44 == 2) && (i == PLAYER_1) MAYBE_AND_JOYCOUNT_4 && (controlstyle_player[PLAYER_1] < CONTROLLER_CONFIG_PLENTY) && (controlstyle_player[PLAYER_2] >= CONTROLLER_CONFIG_PLENTY))
                    {
                        // PLAYER_2 is 1.1
                        controlstyle_player[PLAYER_2] = CONTROLLER_CONFIG_HONEY;
                    }
                }
            }
            // 0x101
            else if (joyGetButtonsPressedThisFrame(i, R_JPAD|R_CBUTTONS) || ((joyGetStickXInRange(i, -2, 1) > 0) && dword_CODE_bss_80069760[i] != 0))
            {
                // ... controlstyle_player[i] is 2.x
                if (((sp44 == 2) && (i == PLAYER_1) MAYBE_AND_JOYCOUNT_4) || controlstyle_player[i] >= CONTROLLER_CONFIG_PLENTY)
                {
                    // if controlstyle_player[i] < 2.4
                    if (controlstyle_player[i] < CONTROLLER_CONFIG_GOODHEAD)
                    {
                        controlstyle_player[i]++;

                        // ... AND PLAYER_1 is 2.1 AND PLAYER_2 is 1.x
                        if ((i == PLAYER_1) && (controlstyle_player[PLAYER_1] == CONTROLLER_CONFIG_PLENTY) && (controlstyle_player[PLAYER_2] < CONTROLLER_CONFIG_PLENTY))
                        {
                            // PLAYER_2 is 2.1
                            controlstyle_player[PLAYER_2] = CONTROLLER_CONFIG_PLENTY;
                        }
                    }
                }
                // else if controlstyle_player[i] < 1.45
                else if (controlstyle_player[i] < CONTROLLER_CONFIG_GOODNIGHT)
                {
                    controlstyle_player[i]++;
                }

            }
            else if (joyGetButtonsPressedThisFrame(i, A_BUTTON|Z_TRIG|START_BUTTON)) // 0xb000
            {
                player_has_selected_char[i] = 1;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }

#if defined(VERSION_JP) || defined(VERSION_EU)
            if (joyGetControllerCount() != 4)
            {
                if (controlstyle_player[PLAYER_1] >= CONTROLLER_CONFIG_PLENTY)
                {
                    controlstyle_player[PLAYER_1] = CONTROLLER_CONFIG_HONEY;
                }

                if (controlstyle_player[PLAYER_2] >= CONTROLLER_CONFIG_PLENTY)
                {
                    controlstyle_player[PLAYER_2] = CONTROLLER_CONFIG_HONEY;
                }
            }
#endif

            if ((joyGetStickXInRange(i, -2, 1) == -1) || (joyGetStickXInRange(i, -2, 1) == 0))
            {
                dword_CODE_bss_80069760[i] = 1;
            }
            else
            {
                dword_CODE_bss_80069760[i] = 0;
            }
        }

        if (player_has_selected_char[i] != 0)
        {
            var_fp++;
        }
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    frontUpdateControlStickPosition();

    if (var_fp == sp44)
    {
        frontChangeMenu(MENU_MP_OPTIONS, 0);
    }

#undef MAYBE_OR_JOYCOUNT_NOT_4
#undef MAYBE_AND_JOYCOUNT_4
}



// Address 0x7F013980 NTSC
Gfx * constructor_menu11_mpcontrol(Gfx *DL)
{
    s32 spCC;
    s32 i; // spE0
    u8 *text;
    s32 var_s3;
    s32 var_s5;
    s32 var_v1;
    u8 *text2;
    s32 padding4;
    s32 padding1;
    s32 var_s2;
    s32 spA4;
    s32 spA0;
    s32 sp9C;
    s32 sp98;
    s32 padding2;
    s32 sp90;
    s32 sp8C;
    s32 sp88;
    s32 sp84;
    s32 padding5;

    spCC = get_selected_num_players();

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, 0x26, 0xA9, 0x184, 0xAB, 0x90);

    if (spCC >= 3)
    {
        DL = microcode_constructor_related_to_menus(DL, 0xD4, 0x1E, 0xD6, 0x136, 0x80);
    }

    for (i = 0; i < spCC; i++)
    {
        padding4 = player_has_selected_char[i];
        padding1 = controlstyle_player[i];

        var_s2 = 0;

        if (spCC == 2)
        {
            var_s3 = 0x26;
            var_s5 = 0x15E;
            var_v1 = (i > 0) ? 0x8C : 0;
            var_s2 = (var_v1) + 0x1E;
        }
        else
        {
            var_s5 = 0xAF;
            var_v1 = (i >= 2) ? 0x8C : 0;
            var_s2 = (var_v1) + 0x1E;
            var_v1 = (i & 1) ? 0xAF : 0;
            var_s3 = (var_v1) + 0x26;
        }

        gDPSetScissor(DL++, G_SC_NON_INTERLACE, (var_s3 + 6), var_s2 + 5, (var_s3 + var_s5 - 6), (var_s2 + 0x8C - 5));

        padding2 = ((var_s5 >> 1) + var_s3);
        padding5 = var_s2 + 0x46;

        if (player_has_selected_char[i] == 0)
        {
            text = langGet(getStringID(LTITLE, TITLE_STR_285_SELECTCONTROLSTYLE));
            textMeasure(&spA4, &spA0, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            sp9C = padding2 - (spA0 >> 1);
            sp98 = padding5 - (spA4 >> 1) - 0xf;

            DL = microcode_constructor(DL);
            DL = frontPrintText(DL, &sp9C, &sp98, (s8*)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }

        {
            text2 = langGet(MP_controller_configuration_table[controlstyle_player[i]].text_preset);
            textMeasure(&sp90, &sp8C, text2, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            sp88 = padding2 - (sp8C >> 1);
            sp84 = padding5 - (sp90 >> 1) + 0xf;

            DL = microcode_constructor(DL);
            DL = frontPrintText(DL, &sp88, &sp84, (s8*)text2, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = combiner_bayer_lod_perspective(DL);

    return DL;
}



//********************************************************************************************************
//MULTIPLAYER STAGE SELECT
//********************************************************************************************************
void init_menu12_mpstage(void)
{
  tab_start_selected = FALSE;
  tab_next_selected = FALSE;
  tab_prev_selected = FALSE;
  tab_prev_highlight = FALSE;
  tab_next_highlight = FALSE;
  tab_start_highlight = FALSE;
  current_mp_stage_highlighted = MP_STAGE_RANDOM;
  load_walletbond();
}

void update_menu12_mpstage(void) {
return;
}



void interface_menu12_mpstage(void)
{
    s32 row;
    s32 column;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);
    if (joyGetButtons(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON) == 0)
    {
        tab_prev_highlight = FALSE;
        tab_next_highlight = FALSE;
        tab_start_highlight = FALSE;
        if (frontCheckCursorOnPreviousTab())
        {
            tab_prev_highlight = TRUE;
        }
        else
        {
            if ((s32)cursor_v_pos >= 240)
            {
                row = 2;
            }
            else if ((s32)cursor_v_pos >= 170)
            {
              row = 1;
            } else
            {
                row = 0;
            }

            if ((s32) cursor_h_pos >= 292)
            {
                column = 3;
            }
            else if ((s32) cursor_h_pos >= 207)
            {
                column = 2;
            }
            else if ((s32) cursor_h_pos >= 122)
            {
                column = 1;
            }
            else
            {
                column = 0;
            }

            current_mp_stage_highlighted = (row * 4) + column;
            while (check_if_mp_stage_unlocked(current_mp_stage_highlighted) == 0)
            {
                current_mp_stage_highlighted = current_mp_stage_highlighted - 1;
            }
        }
    }
    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
    {
        if (tab_prev_highlight)
        {
            tab_prev_selected = TRUE;
        }
        else
        {
            if (current_mp_stage_highlighted >= MP_STAGE_RANDOM)
            {
                tab_next_selected = TRUE;
                MP_stage_selected = current_mp_stage_highlighted;
            }
        }
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS,  1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS,  1);
    frontUpdateControlStickPosition();
    if (tab_next_selected)
    {
        frontChangeMenu(MENU_MP_OPTIONS, FALSE);
        return;
    }
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MP_OPTIONS, FALSE);
    }
}


// Address 0x7F014050 NTSC
Gfx * constructor_menu12_mpstage(Gfx *DL)
{
    s32 padding5;
    s32 sp130;
    s32 sp12C;
    s32 sp128;
    s32 sp124;
    s32 padding2[7];
    struct coord2d sp100;
    struct coord2d spF8;
    s32 padding4[3];
    s32 i_3;
    s32 i_2;
    s32 i_1;
    struct coord2d spD8;
    struct coord2d spD0;
    s32 var_s6;
    s32 var_s2_2;
    struct sImageTableEntry *simage;
    s32 count;
    s32 count_2;
    s32 padding;
    s32 spB4;


    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    for (i_1 = 0; i_1 != 3; i_1++)
    {
        DL = microcode_constructor_related_to_menus(DL, 0x25, 0x6c + (i_1 * 0x46), 0x185, 0xa0 + (i_1 * 0x46), 0x101010FF);
    }

    DL = combiner_bayer_lod_perspective(DL);

    gDPSetTextureFilter(DL++, G_TF_POINT);

    simage = mainfolderimages + 5;
    texSelect(&DL, simage, 1, 0, 2); // IMAGE_DOT

    spF8.f[0] = 176.0f;
    spF8.f[1] = 4.0f;
    sp100.f[0] = spF8.f[0] + 37.0f;
    sp100.f[1] = spF8.f[1] + 100.0f;

    for (i_2 = 0; i_2 < 3; i_2++)
    {
        display_image_at_position(&DL, &sp100.f[0], &spF8.f[0], 0x2F0, 0x12, 0, 0, 1, 0x6B, 0x67, 0x53, 0xFF, simage->level > 0, 0);
        sp100.f[1] += 60.0f;
        display_image_at_position(&DL, &sp100.f[0], &spF8.f[0], 0x2F0, 0x12, 0, 0, 1, 0x6B, 0x67, 0x53, 0xFF, simage->level > 0, 0);
        sp100.f[1] -= 60.0f;
        sp100.f[1] += 70.0f;
    }

    spD0.f[0] = 34.0f;
    spD0.f[1] = 22.0f;
    spD8.f[1] = spD0.f[1] + 108.0f + 4.0f;

    count = 0;

    for (spB4 = 0; spB4 != 3; spB4++)
    {
        spD8.f[0] = 86.0f;

        for (i_3 = 0; i_3 < 4; i_3++)
        {
            if (count < 12)
            {
                simage = &mpstageselimages[multi_stage_setups[count].photo];

                texSelect(&DL, simage, 1, 0, 2);

                if (count == current_mp_stage_highlighted)
                {
                    gDPSetCycleType(DL++, G_CYC_2CYCLE);
                    gDPSetFogColor(DL++, 0xff, 0xff, 0xff, 0x0a);
                    gDPSetRenderMode(DL++, G_RM_FOG_PRIM_A, G_RM_AA_OPA_SURF2);

                    display_image_at_position(&DL, &spD8.f[0], &spD0.f[0], 0x44, 0x2C, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, simage->level > 0, 1);
                }
                else if (check_if_mp_stage_unlocked(count) != 0)
                {
                    display_image_at_position(&DL, &spD8.f[0], &spD0.f[0], 0x44, 0x2C, 0, 0, 1, 0x6E, 0x6E, 0x6E, 0xFF, simage->level > 0, 0);
                }
                else
                {
                    display_image_at_position(&DL, &spD8.f[0], &spD0.f[0], 0x44, 0x2C, 0, 0, 1, 0xF, 0xF, 0xF, 0xFF, simage->level > 0, 0);
                }
            }

            spD8.f[0] += 85.0f;
            count++;
        }

        spD8.f[1] += 70.0f;
    }

    DL = microcode_constructor(DL);

    count_2 = 0;

    // not sure what's going on here, but this is required to get the stack to match.
    if(1)
    {
        s32 i_4;
        s32 sp9C;
        s32 padding6;
        s32 padding7;
        s32 sp90;
        s32 padding8;

        sp90 = 0x97;

        for (sp9C = 0; sp9C != 3; sp9C++)
        {
            var_s6 = 0x56;

            for (i_4 = 0; i_4 < 4; i_4++)
            {
                if (count_2 < 12 && check_if_mp_stage_unlocked(count_2))
                {
                    var_s2_2 = 0x96969600;

                    if (count_2 == current_mp_stage_highlighted)
                    {
                        var_s2_2 = -0x100;
                    }

                    textMeasure(&sp128, &sp124, langGet(multi_stage_setups[count_2].select_screen_text_preset), ptrFontBankGothicChars, ptrFontBankGothic, 0);

                    sp130 = var_s6 - 0x1F;
                    sp12C = sp90 - sp128;

                    DL = microcode_constructor_related_to_menus(DL, sp130, sp12C, sp130 + sp124, sp12C + sp128, 0);

                    DL = textRender(DL, &sp130, &sp12C, langGet(multi_stage_setups[count_2].select_screen_text_preset), ptrFontBankGothicChars, ptrFontBankGothic, var_s2_2 | 0xFF, viGetX(), viGetY(), 0, 0);

                    sp130 = var_s6 - 0x1F;
                    sp12C = sp90 - sp128;

                    DL = textRender(DL, &sp130, &sp12C, langGet(multi_stage_setups[count_2].select_screen_text_preset), ptrFontBankGothicChars, ptrFontBankGothic, var_s2_2 | 0x64, viGetX(), viGetY(), 0, 0);
                }

                var_s6 += 0x55;
                count_2++;
            }

            sp90 += 0x46;
        }
    }

    DL = microcode_constructor(DL);
    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);

    return DL;
}




#ifdef GEVR
/*
 * The Select Stage photo grid in a match (online, mpmenu.c): the screen
 * above (the dark band behind each row of photos, the photos tinted grey,
 * the highlighted one lit, the names on them) for one match slot, inside
 * that player's own view and driven by their pad, while the others play
 * on. Online offers every gameplay stage (net_match.c), not the screen's
 * eleven: a stage the multiplayer screen has no photo of in its menu shows
 * its level's picture from the same set (the ROM keeps one for every
 * mission level, level/damicon, level/siloicon ..., all 68 x 44 like the
 * screen's), a "(Full)" stage its map's photo marked FULL, and a stage with
 * no picture at all (a texture the ROM lacks) a card of the same size with
 * its name.
 * It is the same texture set the screen's table (oddtextures.c
 * s_mpstageselimages) points into, so a Bean game shows XBLA's pictures
 * (gevr_bean_images.c "the stage pictures").
 *
 * The caller (mpmenu.c) fills the tiles each frame: the host's MAP grid
 * has a tile per stage, the NEXT MAP vote grid the screen's Random photo
 * first, as No vote. The state is the slot's cursor and scroll here.
 */
static const struct { u8 level; u16 image; } s_stageSelPhotos[] = {
    /* the eleven the screen's menu offers (multi_stage_setups' photos) */
    { LEVELID_TEMPLE, IMAGE_MP_TEMPLE },     { LEVELID_COMPLEX, IMAGE_MP_COMPLEX },
    { LEVELID_CAVES, IMAGE_MP_CAVES },       { LEVELID_LIBRARY, IMAGE_MP_BASEMENT },
    { LEVELID_BASEMENT, IMAGE_MP_BASEMENT }, { LEVELID_STACK, IMAGE_MP_BASEMENT },
    { LEVELID_FACILITY, IMAGE_MP_FACILITY }, { LEVELID_BUNKER2, IMAGE_MP_BUNKER2 },
    { LEVELID_ARCHIVES, IMAGE_MP_ARCHIVES }, { LEVELID_CAVERNS, IMAGE_MP_CAVERNS },
    { LEVELID_EGYPT, IMAGE_MP_EGYPT },
    /* in the screen's table, cut from its menu */
    { LEVELID_DAM, IMAGE_MP_DAM },           { LEVELID_RUNWAY, IMAGE_MP_RUNWAY },
    { LEVELID_FRIGATE, IMAGE_MP_FRIGATE },   { LEVELID_STATUE, IMAGE_MP_STATUE },
    { LEVELID_CRADLE, IMAGE_MP_CRADLE },     { LEVELID_AZTEC, IMAGE_MP_AZTEC },
    { LEVELID_DEPOT, IMAGE_MP_DEPOT },
    /* the other mission levels' pictures, never in the screen's table */
    { LEVELID_SURFACE, IMAGE_MP_SURFACE },   { LEVELID_SURFACE2, IMAGE_MP_SURFACE2 },
    { LEVELID_BUNKER1, IMAGE_MP_BUNKER },    { LEVELID_SILO, IMAGE_MP_SILO },
    { LEVELID_STREETS, IMAGE_MP_STREETS },   { LEVELID_TRAIN, IMAGE_MP_TRAIN },
    { LEVELID_JUNGLE, IMAGE_MP_JUNGLE },     { LEVELID_CONTROL, IMAGE_MP_CONTROL },
};

/* A stage's picture, a texture id; -1 none. The No vote tile (level -1) is the screen's Random. */
s32 frontStageSelectPhoto(s32 level)
{
    s32 i;

    if (level == -1) return IMAGE_MP_RANDOM;
    if (level < 0) return -1;   /* the folder's Your House (gevr_online.c): a name card */
    for (i = 0; i < (s32)(sizeof(s_stageSelPhotos) / sizeof(s_stageSelPhotos[0])); i++)
    {
        if (s_stageSelPhotos[i].level == level) return s_stageSelPhotos[i].image;
    }
    return -1;
}

/* The tile pitch and the dark band's height, in the screen's pixels at scale 1: GoldenEye's
 * Select Level screen's (constructor_menu12_mpstage: photos 0x55 apart across and 0x46 down,
 * the bands 0x34 high from 0x25, 6 past the first column's cell, to 0x185); its dotted lines
 * 4 outside each band, and each name 0x1F right of its photo's centre, 0x11 below it */
#define STAGESEL_PITCH_X 85
#define STAGESEL_PITCH_Y 70
#define STAGESEL_BAND    52
#define STAGESEL_BAND_PAD 6
#define STAGESEL_DOTS_OUT 4
#define STAGESEL_DOTS_ROOM 6   /* the room a split view keeps for them, above and below */
#define STAGESEL_NAME_X  31
#define STAGESEL_NAME_Y  17
/* on the folder (the front end's own screen): GoldenEye's Select Mission page, its film strips
 * (the wallet's SW_SLIDES, interface_menu07_missionsel) of five photos across, four strips down,
 * each photo at cursor_xpos/ypos_table_mission_select, the strip's frames 70 apart; the line
 * under the strips (the page's foot) */
#define STAGESEL_FOLDER_COLS 5
#define STAGESEL_FOLDER_ROWS 4
#define STAGESEL_FOLDER_CELL 70
#define STAGESEL_FOLDER_FOOT 304
#define STAGESEL_PHOTO_W 68
#define STAGESEL_PHOTO_H 44

/*
 * The grid for a view vw wide with gridh for its rows: four photos across as
 * the screen has them, at least two rows tall, at most twice the screen's
 * size; a view with width to spare (a wide half of a split screen) takes
 * more columns. The rows past those shown are further pages.
 */
void frontStageSelectLayout(s32 vw, s32 gridh, s32 count, f32 *scale, s32 *cols, s32 *rows)
{
    f32 s = (f32)(vw - 8) / (f32)(4 * STAGESEL_PITCH_X);
    f32 sh = (f32)gridh / (f32)(STAGESEL_PITCH_Y + STAGESEL_BAND);   /* two rows: a pitch and a band */
    s32 c;
    s32 r;
    s32 total;

    if (s > sh) s = sh;
    if (s > 2.0f) s = 2.0f;
    if (s < 0.25f) s = 0.25f;
    c = (s32)((f32)(vw - 8) / (STAGESEL_PITCH_X * s) + 0.001f);
    if (c > 8) c = 8;
    if (c < 1) c = 1;
    if (count > 0 && c > count) c = count;
    total = count > 0 ? (count + c - 1) / c : 1;
    r = 1 + (s32)(((f32)gridh - STAGESEL_BAND * s) / (STAGESEL_PITCH_Y * s) + 0.001f);
    if (r > total) r = total;
    if (r < 1) r = 1;
    *scale = s;
    *cols = c;
    *rows = r;
}

/*
 * The cursor moved dx along or dy rows down a grid cols wide, onto the next
 * tile that may be chosen that way; at an edge it stays. Down onto a short
 * last row it takes that row's last tile.
 */
s32 frontStageSelectStep(const FrontStageTile *tiles, s32 count, s32 cols, s32 cur, s32 dx, s32 dy)
{
    s32 next;

    if (count <= 0) return 0;
    if (cur < 0 || cur >= count) cur = 0;
    if (cols < 1) cols = 1;
    if (dx != 0)
    {
        for (next = cur + dx; next >= 0 && next < count; next += dx)
        {
            if (tiles[next].eligible) return next;
        }
        return cur;
    }
    if (dy != 0)
    {
        next = cur + dy * cols;
        if (dy > 0 && next >= count && cur / cols < (count - 1) / cols) next = count - 1;
        while (next >= 0 && next < count)
        {
            s32 k;

            if (tiles[next].eligible) return next;
            /* the nearest along that row, then the next row */
            for (k = 1; k < cols; k++)
            {
                if (next - k >= 0 && (next - k) / cols == next / cols && tiles[next - k].eligible) return next - k;
                if (next + k < count && (next + k) / cols == next / cols && tiles[next + k].eligible) return next + k;
            }
            next += dy * cols;
        }
    }
    return cur;
}

static s32 s_stageSelCursor[MAX_PLAYER_COUNT];
static s32 s_stageSelOnFolder;   /* the next draw is the front end's folder's: menu 12's place and paper */
static s32 s_stageSelScroll[MAX_PLAYER_COUNT];
static s32 s_stageSelCols[MAX_PLAYER_COUNT];
static s32 s_stageSelRows[MAX_PLAYER_COUNT];   /* the rows of photos the grid last showed: a page */
static s32 s_stageSelStick[MAX_PLAYER_COUNT];
static s32 s_stageSelHeld[MAX_PLAYER_COUNT];

void frontStageSelectBegin(s32 slot, const FrontStageTile *tiles, s32 count, s32 cursor)
{
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    /* the pictures now, not a stall at the first frame drawn */
    for (i = 0; i < count; i++)
    {
        s32 image = frontStageSelectPhoto(tiles[i].level);

        if (image >= 0 && image < gevrTextureCount()) texLoadFromTextureNum(image, 0);
    }
    s_stageSelCursor[slot] = cursor >= 0 && cursor < count ? cursor : 0;
    s_stageSelScroll[slot] = 0;
    s_stageSelCols[slot] = 4;
    s_stageSelStick[slot] = 0;
    s_stageSelHeld[slot] = 0;
}

s32 frontStageSelectShown(s32 slot)
{
    return slot >= 0 && slot < MAX_PLAYER_COUNT ? s_stageSelCursor[slot] : 0;
}

/*
 * A frame of the slot's grid: 1 chosen (frontStageSelectShown has the tile),
 * -1 B (leave it as it was), 0 still choosing. A, Z or START chooses, as on
 * the screen. The stick moves the highlight, repeating while held; the
 * d-pad and the C buttons step once a press: a flat pad's d-pad is its stick
 * in the menus too (input.c inputFlatPadSticks), and a press held stepped
 * as the button and again as the stick's repeat (front.c's Select
 * Character, 2026-11-24).
 */
s32 frontStageSelectTick(s32 slot, const FrontStageTile *tiles, s32 count)
{
    extern void mpwatchPlayBeep(void);
    const u16 pad = L_JPAD | R_JPAD | U_JPAD | D_JPAD | L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS;
    s32 cur;
    s32 next;
    s32 dx = 0;
    s32 dy = 0;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || count <= 0) return -1;
    cur = s_stageSelCursor[slot];
    if (cur < 0 || cur >= count) cur = 0;
    s_stageSelCursor[slot] = cur;

    if (joyGetButtonsPressedThisFrame(slot, B_BUTTON)) return -1;
    {
        /* the mouse wheel: a row of photos up or down, as the arrows' clicks */
        const s32 wheel = frontPanelWheel(slot);

        if (wheel != 0)
        {
            next = frontStageSelectStep(tiles, count, s_stageSelCols[slot], cur, 0, wheel);
            if (next != cur)
            {
                s_stageSelCursor[slot] = next;
                mpwatchPlayBeep();
                sysLogPrintf(LOG_NOTE, "stage select: wheel to tile %d", next);
            }
            return 0;
        }
    }
    {
        /* the pointer: over a photo it moves the highlight, a click there (or on A:) chooses */
        s32 id;
        s32 click;

        if (frontPanelPointer(slot, &id, &click))
        {
            if (id >= 0 && id < count && id != cur && tiles[id].eligible)
            {
                s_stageSelCursor[slot] = cur = id;
                mpwatchPlayBeep();
            }
            if (!click) return 0;
            if (id == FRONT_HIT_BACK) return -1;
            if (id == FRONT_HIT_UP || id == FRONT_HIT_DOWN)
            {
                /* a page arrow: a page of rows up or down, as far as the grid goes */
                s32 k;

                next = cur;
                for (k = 0; k < (s_stageSelRows[slot] > 0 ? s_stageSelRows[slot] : 1); k++)
                    next = frontStageSelectStep(tiles, count, s_stageSelCols[slot], next, 0, id == FRONT_HIT_UP ? -1 : 1);
                if (next != cur)
                {
                    s_stageSelCursor[slot] = next;
                    mpwatchPlayBeep();
                }
                return 0;
            }
            if (!((id >= 0 && id < count) || id == FRONT_HIT_OK) || !tiles[cur].eligible) return 0;   /* a click on nothing */
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            return 1;
        }
    }
    if (joyGetButtonsPressedThisFrame(slot, A_BUTTON | Z_TRIG | START_BUTTON))
    {
        if (!tiles[cur].eligible) return 0;
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        return 1;
    }

    if (joyGetButtons(slot, pad))
    {
        u16 pressed = joyGetButtonsPressedThisFrame(slot, pad);

        if (pressed & (L_JPAD | L_CBUTTONS)) dx = -1;
        else if (pressed & (R_JPAD | R_CBUTTONS)) dx = 1;
        else if (pressed & (U_JPAD | U_CBUTTONS)) dy = -1;
        else if (pressed & (D_JPAD | D_CBUTTONS)) dy = 1;
        s_stageSelStick[slot] = 0;
        s_stageSelHeld[slot] = 0;
    }
    else
    {
        s32 sx = joyGetStickX(slot);
        s32 sy = joyGetStickY(slot);
        s32 ax = sx < 0 ? -sx : sx;
        s32 ay = sy < 0 ? -sy : sy;
        s32 dir = 0;

        if (ax > 30 && ax >= ay) dir = sx > 0 ? 1 : -1;
        else if (ay > 30) dir = sy > 0 ? -2 : 2;   /* up the stick: a row up */
        if (dir != s_stageSelStick[slot])
        {
            s_stageSelStick[slot] = dir;
            s_stageSelHeld[slot] = 0;
        }
        else if (dir == 0 || ++s_stageSelHeld[slot] < 18 || (s_stageSelHeld[slot] - 18) % 6 != 0)
        {
            dir = 0;
        }
        if (dir == 1 || dir == -1) dx = dir;
        else if (dir) dy = dir / 2;
    }

    if (dx || dy)
    {
        next = frontStageSelectStep(tiles, count, s_stageSelCols[slot], cur, dx, dy);
        if (next != cur)
        {
            s_stageSelCursor[slot] = next;
            mpwatchPlayBeep();
        }
    }
    return 0;
}

/* tile i's picture loaded into entry (its decoded address); 0 none */
static s32 frontStageSelectTexture(const FrontStageTile *tile, struct sImageTableEntry *entry)
{
    s32 image = frontStageSelectPhoto(tile->level);

    if (image < 0 || image >= gevrTextureCount()) return 0;
    /* a copy each frame: the static tables' slots are reset at a stage load, this one is the frame's */
    entry->index = (uintptr_t)image;
    entry->width = STAGESEL_PHOTO_W;
    entry->height = STAGESEL_PHOTO_H;
    entry->level = 0;
    entry->format = G_IM_FMT_I;
    entry->depth = G_IM_SIZ_8b;
    entry->flagsS = G_TX_CLAMP;
    entry->flagsT = G_TX_CLAMP;
    entry->pad = 0;
    texLoad(&entry->index, NULL);
    return entry->index >= NUM_TEXTURES;
}

/* A font's line, as textRender spaces lines (textMeasure counts only the breaks) */
#define STAGESEL_LINE(chars) ((chars)['['].height + (chars)['['].baseline)

/* text in a black box, its top left at (x, y) */
static Gfx *frontStageSelectLabel(Gfx *DL, s32 x, s32 y, char *text, u32 colour)
{
    s32 h;
    s32 w;

    textMeasure(&h, &w, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    h = STAGESEL_LINE(ptrFontBankGothicChars);
    DL = microcode_constructor_related_to_menus(DL, x, y, x + w, y + h, 0x000000C0);
    DL = textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, colour, viGetX(), viGetY(), 0, 0);
    return DL;
}

/*
 * The next draw is the Multiplayer folder's (gevr_online.c, the whole screen): GoldenEye's own
 * Select Level screen as it stands, its photos in menu 12's places at its size on the
 * folder's own paper (front.c's wallet, its tabs: PREVIOUS), no sheet of paper drawn and no
 * title, as that screen has none. In a match's view (split screen, the pause window) the
 * same layout is drawn on a sheet, scaled to the view.
 */
void frontStageSelectOnFolder(void) { s_stageSelOnFolder = 1; }

/* the centre of the k-th photo in sight: on the folder the Select Mission page's frame, else the grid's */
static void frontStageSelectCell(s32 folder, s32 k, s32 cols, s32 gx, s32 gy, s32 pitchx, s32 pitchy, s32 band,
                                 s32 *cx, s32 *cy)
{
    if (folder)
    {
        *cx = gx + cursor_xpos_table_mission_select[k % STAGESEL_FOLDER_COLS];
        *cy = gy + cursor_ypos_table_mission_select[(k / STAGESEL_FOLDER_COLS) % STAGESEL_FOLDER_ROWS];
        return;
    }
    *cx = gx + (k % cols) * pitchx + pitchx / 2;
    *cy = gy + (k / cols) * pitchy + band / 2;
}
static Gfx *frontFolderTabsEnd(Gfx *DL, const char *start, s32 startlit, s32 startdim);

/*
 * A list's scroll arrow (owner, 2026-12-10: the folder's "^" and "v" were "tiny", they
 * "need to be much bigger and more noticeable"): a solid triangle of the paper's colour
 * in a dark box, FRONT_SCROLL_W x FRONT_SCROLL_H with its top middle at (cx, y), noted
 * for the pointer as FRONT_HIT_UP or FRONT_HIT_DOWN (a click turns a page: owner,
 * 2026-12-15, pages, not scrolling). Every list longer than its view draws these, with
 * its page between them (frontPageLabel): the folder's pages, the in-match folder, the
 * Select Level grid.
 */
#define FRONT_SCROLL_W 22
#define FRONT_SCROLL_H 14
static Gfx *frontScrollArrow(Gfx *DL, s32 cx, s32 y, s32 down)
{
    s32 k;

    DL = microcode_constructor_related_to_menus(DL, cx - FRONT_SCROLL_W / 2, y, cx + FRONT_SCROLL_W / 2, y + FRONT_SCROLL_H,
                                                0x181818E0);
    for (k = 0; k < 8; k++)
    {
        /* a line of the triangle: its tip one pixel either side, its base eight */
        const s32 half = 1 + k;
        const s32 ty = down ? y + 3 + (7 - k) : y + 3 + k;

        DL = microcode_constructor_related_to_menus(DL, cx - half, ty, cx + half, ty + 1, 0xF0E6C0FF);
    }
    frontPanelHit(down ? FRONT_HIT_DOWN : FRONT_HIT_UP, cx - FRONT_SCROLL_W / 2 - 3, y - 3, cx + FRONT_SCROLL_W / 2 + 3,
                  y + FRONT_SCROLL_H + 3);
    return DL;
}

/* the page a list longer than its view is on, "2/3" in the small font centred at cx,
 * between its page arrows (the arrows turn its pages: frontPanelScrollBy) */
static Gfx *frontPageLabel(Gfx *DL, s32 cx, s32 y, s32 page, s32 pages)
{
    char text[16];
    s32 th;
    s32 tw;
    s32 x;

    if (pages < 2) return DL;
    snprintf(text, sizeof(text), "%d/%d\n", page + 1, pages);
    textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    x = cx - tw / 2;
    return textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, 0x202020FF, viGetX(), viGetY(), 0, 0);
}

/* the mouse wheel over the menus this frame, as rows: -1 up, 1 down, 0 none (input.c
 * inputMenuWheel: the front end and the panels take it from the weapon change). The
 * pointer's player's only, over their own page: the window's mouse is this machine's
 * first player's */
s32 frontPanelWheel(s32 slot)
{
    extern s32 inputMenuWheel(void);
    const s32 wheel = inputMenuWheel();

    if (wheel == 0 || slot != frontPointerSlot() || frontPointerElsewhere()) return 0;
    return wheel > 0 ? -1 : wheel < 0 ? 1 : 0;
}

/*
 * The slot's grid over the view at (vx, vy), vw x vh screen pixels: a sheet
 * of the folder's paper as Select Character's, the title, the rows of
 * photos that fit, and under them the highlighted stage's name, its votes
 * and the buttons. The photo of the stage the player already has (their
 * vote, or the host's map) is framed in green; each photo with votes shows
 * how many in its corner. Only rectangles and text: the view's depth and
 * geometry are left as they were.
 */
Gfx *frontStageSelectDraw(Gfx *DL, s32 slot, const FrontStageTile *tiles, s32 count, const char *title,
                          const char *verb, s32 vx, s32 vy, s32 vw, s32 vh)
{
    struct sImageTableEntry entries[65];   /* No vote and the 64 stages a ballot holds (net_match.c) */
    u8 loaded[65];
    char text[80];
    f32 s;
    s32 cols;
    s32 rows;
    s32 total;
    s32 cur;
    s32 scroll;
    s32 th;
    s32 tw;
    s32 headh;
    s32 gridh;
    s32 gx;
    s32 gy;
    s32 top;
    s32 pitchx;
    s32 pitchy;
    s32 band;
    s32 frame;
    s32 i;
    s32 x;
    s32 y;
    f32 halfw;
    f32 halfh;

    const s32 folder = s_stageSelOnFolder;
    s32 bandl;
    s32 bandr;
    s32 dotroom;

    s_stageSelOnFolder = 0;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT || vw <= 0 || vh <= 0 || count <= 0) return DL;
    if (count > 65) count = 65;
    cur = s_stageSelCursor[slot];
    if (cur < 0 || cur >= count) cur = 0;

    headh = STAGESEL_LINE(ptrFontZurichBoldChars) + 2;
    if (folder)
    {
        /* the Select Mission page's strips: five across, four down, at its own size */
        s = 1.0f;
        cols = STAGESEL_FOLDER_COLS;
        rows = (count + cols - 1) / cols < STAGESEL_FOLDER_ROWS ? (count + cols - 1) / cols : STAGESEL_FOLDER_ROWS;
    }
    else frontStageSelectLayout(vw, vh - 2 * headh - 6 - 2 * STAGESEL_DOTS_ROOM, count, &s, &cols, &rows);
    s_stageSelCols[slot] = cols;
    total = (count + cols - 1) / cols;
    /* the cursor's page of rows (owner, 2026-12-15: pages, not scrolling) */
    scroll = rows > 0 ? (cur / cols) / rows * rows : 0;
    s_stageSelScroll[slot] = scroll;
    s_stageSelRows[slot] = rows;

    pitchx = (s32)(STAGESEL_PITCH_X * s);
    pitchy = (s32)(STAGESEL_PITCH_Y * s);
    band = (s32)(STAGESEL_BAND * s);
    halfw = STAGESEL_PHOTO_W * 0.5f * s;
    halfh = STAGESEL_PHOTO_H * 0.5f * s;
    frame = s >= 1.0f ? 2 : 1;
    gridh = (rows - 1) * pitchy + band;
    gx = vx + (vw - cols * pitchx) / 2;
    dotroom = (s32)(STAGESEL_DOTS_OUT * s) + 2;   /* the dotted lines' room above and below */
    top = vy + (vh - (2 * headh + gridh + 6 + 2 * dotroom)) / 2;
    if (top < vy) top = vy;
    gy = top + headh + 3 + dotroom;
    if (folder)
    {
        /* the strips' frames: each photo's centre is the page's (frontStageSelectCell) */
        pitchx = STAGESEL_FOLDER_CELL;
        pitchy = STAGESEL_FOLDER_CELL;
        gx = vx;
        gy = vy;
        top = gy;
        gridh = STAGESEL_FOLDER_FOOT - 3 - (STAGESEL_DOTS_OUT + 2);
    }
    /* the bands run past the photos as the screen's (0x25 to 0x185 for its four) */
    bandl = gx - (s32)(STAGESEL_BAND_PAD * s);
    bandr = gx + cols * pitchx + (s32)(STAGESEL_BAND_PAD * s);

    gDPPipeSync(DL++);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    DL = microcode_constructor(DL);
    if (!folder) DL = microcode_constructor_related_to_menus(DL, vx, vy, vx + vw, vy + vh, 0xC8B488F0);
    frontPanelHitsBegin(slot);
    for (i = scroll * cols; i < count && i < (scroll + rows) * cols; i++)
    {
        /* each photo in sight, where the pointer may choose it: its whole tile */
        s32 cx;
        s32 cy;

        frontStageSelectCell(folder, i - scroll * cols, cols, gx, gy, pitchx, pitchy, band, &cx, &cy);
        frontPanelHit(i, cx - pitchx / 2, cy - pitchy / 2, cx + pitchx / 2, cy + pitchy / 2);
    }

    /* the bands (each the whole row's, as the screen's), the frames, and the cards of stages
     * without a picture */
    for (i = 0; i < rows && !folder; i++)   /* the folder's are the page's strips */
    {
        y = gy + i * pitchy;
        DL = microcode_constructor_related_to_menus(DL, bandl, y, bandr, y + band, 0x101010FF);
    }
    for (i = scroll * cols; i < count && i < (scroll + rows) * cols; i++)
    {
        s32 cx;
        s32 cy;
        s32 l;
        s32 t;
        s32 r;
        s32 b;

        frontStageSelectCell(folder, i - scroll * cols, cols, gx, gy, pitchx, pitchy, band, &cx, &cy);
        l = cx - (s32)halfw;
        t = cy - (s32)halfh;
        r = cx + (s32)halfw;
        b = cy + (s32)halfh;
        loaded[i] = (u8)frontStageSelectTexture(&tiles[i], &entries[i]);
        if (folder)
        {
            /* the Select Mission page frames nothing: the photo lit is the one under the cursor */
        }
        else if (tiles[i].mine)
        {
            DL = microcode_constructor_related_to_menus(DL, l - frame - 1, t - frame - 1, r + frame + 1, b + frame + 1, 0x00E000FF);
        }
        else if (i == cur)
        {
            DL = microcode_constructor_related_to_menus(DL, l - frame, t - frame, r + frame, b + frame, 0xFFFFFFC0);
        }
        if (!loaded[i])
        {
            DL = microcode_constructor_related_to_menus(DL, l, t, r, b,
                                                        i == cur ? 0x707070FF : tiles[i].eligible ? 0x383838FF : 0x181818FF);
        }
    }

    /* the photos, as the screen draws them: first its dotted lines above and below each band */
    DL = combiner_bayer_lod_perspective(DL);
    gDPSetTextureFilter(DL++, s > 0.95f && s < 1.05f ? G_TF_POINT : G_TF_BILERP);
    {
        struct sImageTableEntry *dot = mainfolderimages + 5;   /* IMAGE_DOT */
        f32 pos[2];
        f32 size[2];

        texSelect(&DL, dot, 1, 0, 2);
        size[0] = (f32)(bandr - bandl) * 0.5f;
        size[1] = STAGESEL_DOTS_OUT * s;
        pos[0] = (f32)(bandl + bandr) * 0.5f;
        for (i = 0; i < rows && !folder; i++)
        {
            pos[1] = (f32)(gy + i * pitchy) - STAGESEL_DOTS_OUT * s;
            display_image_at_position(&DL, pos, size, 0x2F0, 0x12, 0, 0, 1, 0x6B, 0x67, 0x53, 0xFF, dot->level > 0, 0);
            pos[1] = (f32)(gy + i * pitchy + band) + STAGESEL_DOTS_OUT * s;
            display_image_at_position(&DL, pos, size, 0x2F0, 0x12, 0, 0, 1, 0x6B, 0x67, 0x53, 0xFF, dot->level > 0, 0);
        }
    }
    for (i = scroll * cols; i < count && i < (scroll + rows) * cols; i++)
    {
        f32 pos[2];
        f32 size[2];

        s32 cx;
        s32 cy;

        if (!loaded[i]) continue;
        frontStageSelectCell(folder, i - scroll * cols, cols, gx, gy, pitchx, pitchy, band, &cx, &cy);
        pos[0] = (f32)cx;
        pos[1] = (f32)cy;
        size[0] = halfw;
        size[1] = halfh;
        texSelect(&DL, &entries[i], 1, 0, 2);
        if (i == cur)
        {
            s_crossRest[0] = cx + (s32)(halfw * 0.6f);
            s_crossRest[1] = cy;
            gDPSetCycleType(DL++, G_CYC_2CYCLE);
            gDPSetFogColor(DL++, 0xff, 0xff, 0xff, 0x0a);
            gDPSetRenderMode(DL++, G_RM_FOG_PRIM_A, G_RM_AA_OPA_SURF2);
            display_image_at_position(&DL, pos, size, STAGESEL_PHOTO_W, STAGESEL_PHOTO_H, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0xFF, 0, 1);
        }
        else if (tiles[i].eligible)
        {
            display_image_at_position(&DL, pos, size, STAGESEL_PHOTO_W, STAGESEL_PHOTO_H, 0, 0, 1, 0x6E, 0x6E, 0x6E, 0xFF, 0, 0);
        }
        else
        {
            display_image_at_position(&DL, pos, size, STAGESEL_PHOTO_W, STAGESEL_PHOTO_H, 0, 0, 1, 0xF, 0xF, 0xF, 0xFF, 0, 0);
        }
    }

    /* on the photos: the name where it fits (a card always), FULL, the votes */
    DL = microcode_constructor(DL);
    for (i = scroll * cols; i < count && i < (scroll + rows) * cols; i++)
    {
        s32 cx;
        s32 cy;
        s32 l;
        s32 t;
        s32 r;
        s32 b;
        u32 colour = i == cur ? 0xFFFFFFFF : tiles[i].eligible ? 0x969696FF : 0x505050FF;

        frontStageSelectCell(folder, i - scroll * cols, cols, gx, gy, pitchx, pitchy, band, &cx, &cy);
        l = cx - (s32)halfw;
        t = cy - (s32)halfh;
        r = cx + (s32)halfw;
        b = cy + (s32)halfh;
        snprintf(text, sizeof(text), "%s", tiles[i].name);
        if (tiles[i].full)
        {
            char *paren = strstr(text, " (");

            if (paren != NULL) *paren = '\0';
        }
        if (folder)
        {
            /* the page's capitals (constructor_menu07_missionsel) */
            char *c;

            for (c = text; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 0x20;
        }
        textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        th = STAGESEL_LINE(ptrFontBankGothicChars);
        if (folder && loaded[i])
        {
            /* the Select Mission page's name: 0x1F left of the photo's centre, its foot 0x1D below
             * the centre less its height, lit or grey, drawn as the page does (a full pass, a faint one) */
            s32 h = 0;
            s32 w = 0;
            s32 nx = cx - 0x1F;
            s32 ny;
            u32 rgb = i == cur ? 0xFFFFFF00 : tiles[i].eligible ? 0x96969600 : 0x50505000;

            char line[84];

            snprintf(line, sizeof(line), "%s\n", text);   /* measured as the page measures, with its break */
            textMeasure(&h, &w, line, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            ny = cy - h + 0x1D;
            DL = microcode_constructor_related_to_menus(DL, nx, ny, nx + w, ny + h, 0);
            DL = textRender(DL, &nx, &ny, line, ptrFontBankGothicChars, ptrFontBankGothic, rgb | 0xFF, viGetX(), viGetY(), 0, 0);
            nx = cx - 0x1F;
            ny = cy - h + 0x1D;
            DL = textRender(DL, &nx, &ny, line, ptrFontBankGothicChars, ptrFontBankGothic, rgb | 0x64, viGetX(), viGetY(), 0, 0);
        }
        else if (!loaded[i] && tw > r - l - 2 && strchr(text, ' ') != NULL)
        {
            /* a card's long name (Your House): two lines, centred */
            char *gap = strrchr(text, ' ');
            s32 w2;

            *gap = ' ';
            textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            textMeasure(&th, &w2, gap + 1, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            th = STAGESEL_LINE(ptrFontBankGothicChars);
            if (tw <= r - l - 2 && w2 <= r - l - 2 && 2 * th <= b - t)
            {
                DL = frontStageSelectLabel(DL, cx - tw / 2, cy - th, text, colour);
                DL = frontStageSelectLabel(DL, cx - w2 / 2, cy, gap + 1, colour);
            }
        }
        else if (tw <= r - l - 2 && th <= (b - t) / 2 && (s >= 0.8f || !loaded[i]))
        {
            /* the screen's place: 0x1F left of the photo's centre, its foot 0x11 below it */
            DL = frontStageSelectLabel(DL, loaded[i] ? cx - (s32)(STAGESEL_NAME_X * s) : cx - tw / 2,
                                       loaded[i] ? cy + (s32)(STAGESEL_NAME_Y * s) - th : cy - th / 2, text, colour);
        }
        if (tiles[i].full)
        {
            snprintf(text, sizeof(text), "FULL");
            textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            if (folder)
            {
                /* in the page's own lettering, as the name under it */
                s32 fx = l + 2;
                s32 fy = t + 2;

                DL = textRender(DL, &fx, &fy, text, ptrFontBankGothicChars, ptrFontBankGothic, colour, viGetX(), viGetY(), 0, 0);
            }
            else if (tw <= r - l - 10) DL = frontStageSelectLabel(DL, l + 1, t + 1, text, 0xFFD040FF);
        }
        if (tiles[i].votes > 0)
        {
            snprintf(text, sizeof(text), "%d", tiles[i].votes);
            textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            DL = frontStageSelectLabel(DL, r - tw - 1, t + 1, text, 0x40FF40FF);
        }
    }

    /* the title (the screen has none on the folder), the scroll arrows, the highlighted stage
     * and the buttons */
    if (!folder)
    {
        snprintf(text, sizeof(text), "%s", title);
        textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = vx + (vw - tw) / 2;
        y = top;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }
    if (scroll > 0)
    {
        x = bandr + 1;   /* past the band; on the folder, the foot's left */
        y = gy;
        if (folder)
        {
            x = vx + cursor_xpos_table_mission_select[0] - 0x1F;   /* under the first photo's name */
            y = vy + STAGESEL_FOLDER_FOOT;
        }
        if (x > vx + vw - FRONT_SCROLL_W / 2 - 1) x = vx + vw - FRONT_SCROLL_W / 2 - 1;
        DL = frontScrollArrow(DL, x + 4, y - 2, 0);
    }
    if (scroll + rows < total)
    {
        th = STAGESEL_LINE(ptrFontBankGothicChars);
        x = bandr + 1;   /* past the band; on the folder, the foot's right */
        y = gy + gridh - th;
        if (folder)
        {
            x = vx + cursor_xpos_table_mission_select[STAGESEL_FOLDER_COLS - 1] + STAGESEL_FOLDER_CELL / 2 - 10;
            y = vy + STAGESEL_FOLDER_FOOT;
        }
        if (x > vx + vw - FRONT_SCROLL_W / 2 - 1) x = vx + vw - FRONT_SCROLL_W / 2 - 1;
        DL = frontScrollArrow(DL, x + 4, y + th - FRONT_SCROLL_H + 2, 1);
    }
    if (total > rows && rows > 0)
    {
        /* the page: on the folder midway along its foot, else midway down past the band */
        x = bandr + 1;
        y = gy + gridh / 2 - STAGESEL_LINE(ptrFontBankGothicChars) / 2;
        if (folder)
        {
            x = vx + (cursor_xpos_table_mission_select[0] + cursor_xpos_table_mission_select[STAGESEL_FOLDER_COLS - 1]) / 2;
            y = vy + STAGESEL_FOLDER_FOOT;
        }
        if (x > vx + vw - FRONT_SCROLL_W / 2 - 1) x = vx + vw - FRONT_SCROLL_W / 2 - 1;
        DL = frontPageLabel(DL, x + 4, y, scroll / rows, (total + rows - 1) / rows);
    }
    /* GoldenEye's Select Mission page has no foot line: the lit photo is the choice
     * (owner, 2026-12-07: the foot ran over the last strip on the headset) */
    if (!folder)
    {
        char name[48];

        if (tiles[cur].votes > 0) snprintf(name, sizeof(name), "%s - %d vote%s", tiles[cur].name, tiles[cur].votes, tiles[cur].votes == 1 ? "" : "s");
        else snprintf(name, sizeof(name), "%s", tiles[cur].name);
        snprintf(text, sizeof(text), "%s   A:%s  B:BACK", name, verb);
        textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (tw > vw - 4)
        {
            snprintf(text, sizeof(text), "%s", name);
            textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        }
        x = vx + (vw - tw) / 2;
        if (x < vx + 2) x = vx + 2;
        y = folder ? vy + STAGESEL_FOLDER_FOOT : gy + gridh + 3 + dotroom;
        frontPanelHitButtons(text, x, y, STAGESEL_LINE(ptrFontZurichBoldChars), ptrFontZurichBoldChars, ptrFontZurichBold);
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, tiles[cur].eligible ? 0xFF : 0x80,
                            viGetX(), viGetY(), 0, 0);
    }

    if (!folder) return frontPanelEnd(DL, vx, vy, vw, vh);
    DL = combiner_bayer_lod_perspective(DL);
    gDPPipeSync(DL++);
    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetTextureFilter(DL++, G_TF_BILERP);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    return frontFolderTabsEnd(DL, NULL, 0, 0);   /* the folder's PREVIOUS, the crosshair */
}
#endif


#ifdef GEVR
/*
 * The Handicap and Teams screens in a match (online, mpmenu.c): GoldenEye's
 * multiplayer Select Handicap and Select Teams screens above (the folder's
 * paper, the Zurich titles, "Health -1 (Veteran)" as the game words it, the
 * red and blue team names in their colours) for one match slot, inside that
 * player's own view and driven by their pad, while the others play on, as
 * Select Character and Select Stage are. Online each shows the whole match:
 * the original gave each of four players a quarter of the screen; here the
 * roster is a list under the one being changed, and the teams are columns
 * of names, so a player sees who is on which side. The caller (mpmenu.c)
 * keeps the choice and fills the entries each frame; these only draw, with
 * rectangles and text: the view's depth and geometry are left as they were.
 */

/* The pad in either panel: the stick moves, repeating while held; the d-pad
 * and the C buttons step once a press (a flat pad's d-pad is its stick in
 * the menus too, input.c inputFlatPadSticks). 1 A, Z or START; -1 B; 0 else. */
static s32 s_panelStick[MAX_PLAYER_COUNT];
static s32 s_panelHeld[MAX_PLAYER_COUNT];
static s32 s_panelBlink[MAX_PLAYER_COUNT];

void frontPanelPadReset(s32 slot)
{
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return;
    s_panelStick[slot] = 0;
    s_panelHeld[slot] = 0;
    s_panelBlink[slot] = 0;
    frontCrosshairRest(slot);
}

s32 frontPanelPad(s32 slot, s32 *dx, s32 *dy)
{
    const u16 pad = L_JPAD | R_JPAD | U_JPAD | D_JPAD | L_CBUTTONS | R_CBUTTONS | U_CBUTTONS | D_CBUTTONS;

    *dx = 0;
    *dy = 0;
    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return 0;
    if (joyGetButtonsPressedThisFrame(slot, B_BUTTON)) return -1;
    if (joyGetButtonsPressedThisFrame(slot, A_BUTTON | Z_TRIG | START_BUTTON)) return 1;
    if (joyGetButtons(slot, pad))
    {
        u16 pressed = joyGetButtonsPressedThisFrame(slot, pad);

        if (pressed & (L_JPAD | L_CBUTTONS)) *dx = -1;
        else if (pressed & (R_JPAD | R_CBUTTONS)) *dx = 1;
        else if (pressed & (U_JPAD | U_CBUTTONS)) *dy = -1;
        else if (pressed & (D_JPAD | D_CBUTTONS)) *dy = 1;
        s_panelStick[slot] = 0;
        s_panelHeld[slot] = 0;
    }
    else
    {
        s32 sx = joyGetStickX(slot);
        s32 sy = joyGetStickY(slot);
        s32 ax = sx < 0 ? -sx : sx;
        s32 ay = sy < 0 ? -sy : sy;
        s32 dir = 0;

        if (ax > 30 && ax >= ay) dir = sx > 0 ? 1 : -1;
        else if (ay > 30) dir = sy > 0 ? -2 : 2;   /* up the stick: a row up */
        if (dir != s_panelStick[slot])
        {
            s_panelStick[slot] = dir;
            s_panelHeld[slot] = 0;
        }
        else if (dir == 0 || ++s_panelHeld[slot] < 18 || (s_panelHeld[slot] - 18) % 6 != 0)
        {
            dir = 0;
        }
        if (dir == 1 || dir == -1) *dx = dir;
        else if (dir) *dy = dir / 2;
    }
    return 0;
}

/* the screens' choosing sound */
void frontPanelChosenSound(void)
{
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
}

/*
 * text cut to w pixels in font, a '.' where it was cut. A last "(...)" stays
 * whole, the name before it cut: a split screen's guests are all "Name (2)",
 * "Name (3)"..., and bots "Character (Bot)", told apart by it.
 */
static void frontPanelFit(char *out, s32 size, const char *text, s32 w, struct fontchar *chars, struct font *font)
{
    const char *src = text != NULL ? text : "";
    const char *tail = strrchr(src, '(');
    s32 th;
    s32 tw;
    s32 n;

    snprintf(out, size, "%s", src);
    textMeasure(&th, &tw, out, chars, font, 0);
    if (tw <= w) return;
    n = (s32)strlen(src);
    if (tail != NULL && tail > src && n > 0 && src[n - 1] == ')')
    {
        s32 keep = (s32)(tail - src);

        while (keep > 1)
        {
            keep--;
            if (keep > 1 && src[keep - 1] == ' ') continue;   /* "AGENT.(2)", not "AGENT .(2)" */
            snprintf(out, size, "%.*s.%s", (int)keep, src, tail);
            textMeasure(&th, &tw, out, chars, font, 0);
            if (tw <= w) return;
        }
        snprintf(out, size, "%s", src);   /* not even with the name cut: cut the end */
    }
    n = (s32)strlen(out);
    while (tw > w && n > 1)
    {
        n--;
        out[n - 1] = '.';
        out[n] = '\0';
        textMeasure(&th, &tw, out, chars, font, 0);
    }
    for (; n > 2 && out[n - 2] == ' '; n--)   /* cut at a space: the '.' at the word */
    {
        out[n - 2] = '.';
        out[n - 1] = '\0';
    }
}

/*
 * A screen's list of names cut alike (the Handicap and Teams screens): a
 * split screen's guests are "Name (2)", "Name (3)"... and cut one by one they
 * came out "AGENT 44." beside "AGENT 446.(2)" (owner, 2026-11-24). Here each
 * name's own part (before a last "(...)", less its space) is cut to the same
 * length, the longest every name of the list fits within w with, a '.' where
 * cut, the "(...)" kept whole; a name that fits as it is stays whole. Past
 * that (a view too narrow for "A.(2)"), each is cut as frontPanelFit cuts it.
 */
#define PANEL_NAME_LEN 48
static s32 frontPanelNameBase(const char *name, const char **tail)
{
    s32 n = (s32)strlen(name);
    const char *t = strrchr(name, '(');
    s32 base = n;

    *tail = "";
    if (t != NULL && t > name && n > 0 && name[n - 1] == ')')
    {
        *tail = t;
        base = (s32)(t - name);
        while (base > 0 && name[base - 1] == ' ') base--;
    }
    return base;
}
static void frontPanelNameCut(char *out, const char *name, s32 keep, struct fontchar *chars, struct font *font, s32 w)
{
    const char *tail;
    s32 base = frontPanelNameBase(name, &tail);
    s32 th;
    s32 tw;

    snprintf(out, PANEL_NAME_LEN, "%s", name);
    textMeasure(&th, &tw, out, chars, font, 0);
    if (tw <= w || keep >= base) return;
    while (keep > 1 && name[keep - 1] == ' ') keep--;   /* "AGENT.(2)", not "AGENT .(2)" */
    snprintf(out, PANEL_NAME_LEN, "%.*s.%s", (int)keep, name, tail);
}
static void frontPanelFitNames(char (*out)[PANEL_NAME_LEN], const char *const *names, s32 n, s32 w,
                               struct fontchar *chars, struct font *font)
{
    s32 keep = 0;
    s32 i;

    for (i = 0; i < n; i++)
    {
        const char *tail;
        s32 base = frontPanelNameBase(names[i] != NULL ? names[i] : "", &tail);
        if (base > keep) keep = base;
    }
    for (; keep >= 1; keep--)
    {
        s32 fits = 1;

        for (i = 0; i < n && fits; i++)
        {
            s32 th;
            s32 tw;

            frontPanelNameCut(out[i], names[i] != NULL ? names[i] : "", keep, chars, font, w);
            textMeasure(&th, &tw, out[i], chars, font, 0);
            fits = tw <= w;
        }
        if (fits) return;
    }
    for (i = 0; i < n; i++) frontPanelFit(out[i], PANEL_NAME_LEN, names[i] != NULL ? names[i] : "", w, chars, font);
}

/* the sheet and its title; the next line's top */
static Gfx *frontPanelSheet(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh, char *title, s32 *top)
{
    s32 th;
    s32 tw;
    s32 x;
    s32 y;

    gDPPipeSync(DL++);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, vx, vy, vx + vw, vy + vh, 0xC8B488F0);
    *top = vy + 2;
    if (title == NULL) return DL;   /* a view too short for it */
    textMeasure(&th, &tw, title, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = vx + (vw - tw) / 2;
    y = vy + 2;
    DL = frontPrintText(DL, &x, &y, (s8 *)title, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    *top = vy + 2 + STAGESEL_LINE(ptrFontZurichBoldChars) + 2;
    return DL;
}

/* the buttons (and the note before them, where both fit) along the bottom */
static Gfx *frontPanelFooter(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh, const char *note, const char *buttons)
{
    char text[96];
    s32 th;
    s32 tw;
    s32 x;
    s32 y;

    if (note != NULL && note[0]) snprintf(text, sizeof(text), "%s   %s", note, buttons);
    else snprintf(text, sizeof(text), "%s", buttons);
    textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    if (tw > vw - 4 && note != NULL && note[0])
    {
        /* the note a line above the buttons, in the small font */
        frontPanelFit(text, sizeof(text), note, vw - 4, ptrFontBankGothicChars, ptrFontBankGothic);
        textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        x = vx + (vw - tw) / 2;
        y = vy + vh - STAGESEL_LINE(ptrFontZurichBoldChars) - STAGESEL_LINE(ptrFontBankGothicChars) - 3;
        DL = textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, 0x000000FF, viGetX(), viGetY(), 0, 0);
        snprintf(text, sizeof(text), "%s", buttons);
        textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    }
    x = vx + (vw - tw) / 2;
    if (x < vx + 2) x = vx + 2;
    y = vy + vh - STAGESEL_LINE(ptrFontZurichBoldChars) - 2;
    frontPanelHitButtons(text, x, y, STAGESEL_LINE(ptrFontZurichBoldChars), ptrFontZurichBoldChars, ptrFontZurichBold);
    DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    return DL;
}

/* the state the frame's drawing leaves, as the Select Stage grid */
static Gfx *frontPanelEnd(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh)
{
    DL = frontCrosshairDraw(DL, s_panelHitSlot, vx, vy, vw, vh);
    s_panelHitSlot = -1;   /* the screen's places are noted */
    DL = combiner_bayer_lod_perspective(DL);
    gDPPipeSync(DL++);
    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetTextureFilter(DL++, G_TF_BILERP);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    return DL;
}

/* the footer's height: the buttons and, room permitting, a note line */
static s32 frontPanelFooterHeight(s32 vw, const char *note, const char *buttons)
{
    char text[96];
    s32 th;
    s32 tw;

    if (note == NULL || !note[0]) return STAGESEL_LINE(ptrFontZurichBoldChars) + 2;
    snprintf(text, sizeof(text), "%s   %s", note, buttons);
    textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    if (tw <= vw - 4) return STAGESEL_LINE(ptrFontZurichBoldChars) + 2;
    return STAGESEL_LINE(ptrFontZurichBoldChars) + STAGESEL_LINE(ptrFontBankGothicChars) + 5;
}
/* the title's height, where the view has room for it above need more */
static s32 frontPanelTitled(s32 vy, s32 bottom, s32 need)
{
    return bottom - (vy + 2 + STAGESEL_LINE(ptrFontZurichBoldChars) + 2) >= need;
}

/*
 * The Handicap screen over the view at (vx, vy), vw x vh screen pixels: the
 * title, the health of the player under the cursor in the screen's own words
 * ("Health -1" over "(Veteran)") between arrows where it may change, then
 * the match's players, each with their health, the cursor's row on a dark
 * band. The match's own health reads MATCH; one the host set is starred.
 */
Gfx *frontHandicapDraw(Gfx *DL, s32 slot, const FrontHandicapEntry *e, s32 count, s32 cursor, const char *note,
                       s32 vx, s32 vy, s32 vw, s32 vh)
{
    char text[80];
    char name[48];
    const FrontHandicapEntry *cur;
    const char *buttons;
    s32 bank = STAGESEL_LINE(ptrFontBankGothicChars);
    s32 zline = STAGESEL_LINE(ptrFontZurichBoldChars);
    s32 top;
    s32 bottom;
    s32 rows;
    s32 first;
    s32 big;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || vw <= 0 || vh <= 0 || count <= 0) return DL;
    if (cursor < 0 || cursor >= count) cursor = 0;
    cur = &e[cursor];
    buttons = cur->editable ? "A:OK  B:BACK" : "B:BACK";
    bottom = vy + vh - frontPanelFooterHeight(vw, note, buttons);
    frontPanelHitsBegin(slot);
    snprintf(text, sizeof(text), "%s", langGet(getStringID(LTITLE, TITLE_STR_86_SELECTHANDICAP)));
    DL = frontPanelSheet(DL, vx, vy, vw, vh, frontPanelTitled(vy, bottom, (count < 2 ? count : 2) * (bank + 1)) ? text : NULL, &top);

    /* the cursor's health, as the screen shows it, where every player's row (or four) still fits under it */
    big = bottom - top >= 2 * zline + 2 + bank + 3 + (count < 4 ? count : 4) * (bank + 1);
    if (big)
    {
        s32 index = cur->index >= 0 && cur->index < 11 ? cur->index : 5;
        u32 colour = cur->editable ? 0xFF : 0x80;

        snprintf(text, sizeof(text), "%s", langGet(MP_handicap_table[index].text_preset));
        textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = vx + (vw - tw) / 2;
        y = top;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, colour, viGetX(), viGetY(), 0, 0);
        if (cur->editable)
        {
            s32 aw;

            /* the arrows beside it, where a step that way is left */
            textMeasure(&th, &aw, "<", ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            if (index > 0)
            {
                x = vx + (vw - tw) / 2 - aw - 8;
                y = top + zline / 2;
                if (x < vx + 2) x = vx + 2;
                frontPanelHit(FRONT_HIT_LEFT, x - 8, top - 2, x + aw + 6, top + 2 * zline + 2);
                DL = frontPrintText(DL, &x, &y, (s8 *)"<", ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
            }
            if (index < 10)
            {
                x = vx + (vw + tw) / 2 + 8;
                y = top + zline / 2;
                if (x > vx + vw - aw - 2) x = vx + vw - aw - 2;
                frontPanelHit(FRONT_HIT_RIGHT, x - 6, top - 2, x + aw + 8, top + 2 * zline + 2);
                DL = frontPrintText(DL, &x, &y, (s8 *)">", ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
            }
        }
        top += 2 * zline + 2;
        /* whose, when not the player's own, and where it comes from */
        if (!cur->me) snprintf(name, sizeof(name), "%s: ", cur->name);
        else name[0] = '\0';
        snprintf(text, sizeof(text), "%s%s", name, cur->host ? "SET BY THE HOST" : cur->match ? "THE MATCH'S HEALTH" : "OWN PICK");
        frontPanelFit(name, sizeof(name), text, vw - 6, ptrFontBankGothicChars, ptrFontBankGothic);
        textMeasure(&th, &tw, name, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        x = vx + (vw - tw) / 2;
        y = top;
        DL = textRender(DL, &x, &y, name, ptrFontBankGothicChars, ptrFontBankGothic, 0x202020FF, viGetX(), viGetY(), 0, 0);
        top += bank + 3;
    }

    /* the players, a window of them around the cursor where they do not all fit */
    rows = (bottom - top) / (bank + 1);
    if (rows > count) rows = count;
    if (rows < 1) rows = 1;
    first = cursor - rows / 2;
    if (first > count - rows) first = count - rows;
    if (first < 0) first = 0;
    {
        /* every name cut alike, to the room the widest health shown leaves */
        static char names[MAX_PLAYER_COUNT][PANEL_NAME_LEN];
        const char *list[MAX_PLAYER_COUNT];
        s32 widest = 0;
        s32 lw;
        s32 n = 0;

        for (i = first; i < first + rows && i < count && n < MAX_PLAYER_COUNT; i++)
        {
            snprintf(text, sizeof(text), "%s%s%s%s", !big && i == cursor && e[i].editable ? "< " : "", e[i].match ? "MATCH" : e[i].label,
                     e[i].host ? " *" : "", !big && i == cursor && e[i].editable ? " >" : "");
            textMeasure(&th, &lw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            if (lw > widest) widest = lw;
            list[n++] = e[i].name;
        }
        frontPanelFitNames(names, list, n, vw - 8 - widest - 8, ptrFontBankGothicChars, ptrFontBankGothic);
        for (i = first; i < first + rows && i < count; i++)
        {
            s32 left = vx + 4;
            s32 right = vx + vw - 4;
            u32 colour = i == cursor ? 0xFFFFFFFF : 0x000000FF;

            y = top + (i - first) * (bank + 1);
            frontPanelHit(FRONT_HIT_ROW + i, left - 2, y, right + 2, y + bank + 1);
            if (i == cursor) DL = microcode_constructor_related_to_menus(DL, left - 2, y, right + 2, y + bank, 0x101010E0);
            else if (e[i].me) DL = microcode_constructor_related_to_menus(DL, left - 2, y, right + 2, y + bank, 0x00000030);
            snprintf(text, sizeof(text), "%s%s%s%s", !big && i == cursor && e[i].editable ? "< " : "", e[i].match ? "MATCH" : e[i].label,
                     e[i].host ? " *" : "", !big && i == cursor && e[i].editable ? " >" : "");
            textMeasure(&th, &lw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            x = right - lw;
            if (!big && i == cursor && e[i].editable)
            {
                /* the row's own arrows, on a view too short for the big ones (over the row's place, noted later) */
                s32 aw;

                textMeasure(&th, &aw, "< ", ptrFontBankGothicChars, ptrFontBankGothic, 0);
                frontPanelHit(FRONT_HIT_LEFT, x - 4, y, x + aw, y + bank + 1);
                frontPanelHit(FRONT_HIT_RIGHT, right - aw, y, right + 4, y + bank + 1);
            }
            DL = textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, colour, viGetX(), viGetY(), 0, 0);
            x = left;
            y = top + (i - first) * (bank + 1);
            DL = textRender(DL, &x, &y, names[i - first], ptrFontBankGothicChars, ptrFontBankGothic, colour, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = frontPanelFooter(DL, vx, vy, vw, vh, note, buttons);
    return frontPanelEnd(DL, vx, vy, vw, vh);
}

/*
 * The Teams screen over the view: the title, then Red Team and Blue Team in
 * their colours side by side, each over its players and its open places,
 * then the players on neither. The player at this screen is on a dark band
 * in the column they are choosing, blinking as the screen's changing team
 * does while it is not yet theirs; a player whose team changes at the next
 * round is starred.
 */
static char s_teamNames[MAX_PLAYER_COUNT][PANEL_NAME_LEN];   /* frontTeamSelectDraw's names, cut alike */

Gfx *frontTeamSelectDraw(Gfx *DL, s32 slot, const FrontTeamEntry *e, s32 count, s32 pick, s32 cap_red, s32 cap_blue,
                         const char *note, s32 vx, s32 vy, s32 vw, s32 vh)
{
    static const u32 colours[2] = { 0xFF0000FF, 0x0000FFFF };
    char text[80];
    char name[48];
    s32 bank = STAGESEL_LINE(ptrFontBankGothicChars);
    s32 zline = STAGESEL_LINE(ptrFontZurichBoldChars);
    s32 caps[2];
    s32 colw = (vw - 6) / 2;
    s32 top;
    s32 bottom;
    s32 room;
    s32 blink;
    s32 t;
    s32 i;
    s32 k;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || vw <= 0 || vh <= 0) return DL;
    caps[0] = cap_red;
    caps[1] = cap_blue;
    blink = (s_panelBlink[slot] = (s_panelBlink[slot] + 1) % 20) < 10;
    /* the two sides, each as many rows as its places, a line left under them for the unassigned;
     * the title where a short view has room for it too */
    room = caps[0] > caps[1] ? caps[0] : caps[1];
    if (room < 1) room = 1;
    bottom = vy + vh - frontPanelFooterHeight(vw, note, "A:OK  B:BACK");
    frontPanelHitsBegin(slot);
    snprintf(text, sizeof(text), "%s", langGet(getStringID(LTITLE, TITLE_STR_88_SELECTTEAMS)));
    DL = frontPanelSheet(DL, vx, vy, vw, vh, frontPanelTitled(vy, bottom, zline + 1 + room * (bank + 1) + bank + 2) ? text : NULL, &top);
    if (room > (bottom - top - zline - 1 - bank - 2) / (bank + 1)) room = (bottom - top - zline - 1 - bank - 2) / (bank + 1);
    if (room < 1) room = 1;
    {
        /* every name cut alike to a column's room, less the star a change gets where one shows */
        const char *list[MAX_PLAYER_COUNT];
        s32 n = count < MAX_PLAYER_COUNT ? count : MAX_PLAYER_COUNT;
        s32 star = 0;

        for (i = 0; i < n; i++)
        {
            list[i] = e[i].name;
            star |= e[i].next || (e[i].me && pick != e[i].team);
        }
        tw = 0;
        if (star) textMeasure(&th, &tw, "*", ptrFontBankGothicChars, ptrFontBankGothic, 0);
        frontPanelFitNames(s_teamNames, list, n, colw - 6 - tw, ptrFontBankGothicChars, ptrFontBankGothic);
    }
    for (t = 0; t < 2; t++)
    {
        s32 cx = vx + 3 + t * colw;
        s32 shown;
        s32 rows = room;

        /* the side's column, its name to its last place, where the pointer picks it */
        frontPanelHit(FRONT_HIT_TEAM + t, cx, top - 2, cx + colw - 1, top + zline + 1 + room * (bank + 1));

        snprintf(text, sizeof(text), "%s", langGet(getStringID(LTITLE, t == 0 ? TITLE_STR_89_RED : TITLE_STR_90_BLUE)));
        textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        x = cx + (colw - tw) / 2;
        y = top;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, colours[t], viGetX(), viGetY(), 0, 0);
        y = top + zline + 1;
        shown = 0;
        for (k = 0; k < 3 * count; k++)
        {
            /* the player at this screen, then the other players, then the bots: the player is never cut */
            s32 pass = k / count;
            s32 team;
            s32 band;

            i = k % count;
            if (pass != (e[i].me ? 0 : e[i].bot ? 2 : 1)) continue;
            team = e[i].me ? pick : e[i].team;
            if (team != t || shown >= rows) continue;
            band = e[i].me;
            x = cx + 2;
            if (band) DL = microcode_constructor_related_to_menus(DL, cx, y, cx + colw - 1, y + bank, 0x101010E0);
            if (!(e[i].me && pick != e[i].team && !blink))
            {
                snprintf(name, sizeof(name), "%s%s", e[i].next || (e[i].me && pick != e[i].team) ? "*" : "",
                         i < MAX_PLAYER_COUNT ? s_teamNames[i] : e[i].name);
                DL = textRender(DL, &x, &y, name, ptrFontBankGothicChars, ptrFontBankGothic, band ? 0xFFFFFFFF : 0x000000FF,
                                viGetX(), viGetY(), 0, 0);
            }
            y = top + zline + 1 + (++shown) * (bank + 1);
        }
        /* the open places */
        for (; shown < rows && shown < caps[t]; shown++)
        {
            x = cx + 2;
            y = top + zline + 1 + shown * (bank + 1);
            DL = textRender(DL, &x, &y, "- OPEN -", ptrFontBankGothicChars, ptrFontBankGothic, 0x00000090, viGetX(), viGetY(), 0, 0);
        }
    }

    /* the players on neither side, on a line (or as many as fit) */
    {
        s32 left = vx + 4;
        s32 none = 0;

        y = top + zline + 1 + room * (bank + 1) + 2;
        x = left;
        frontPanelHit(FRONT_HIT_TEAM + 2, vx + 3, y - 1, vx + vw - 3, bottom);   /* neither side */
        snprintf(text, sizeof(text), "%s:", "UNASSIGNED");
        textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        DL = textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, 0x000000A0, viGetX(), viGetY(), 0, 0);
        x = left + tw + 6;
        for (i = 0; i < count; i++)
        {
            s32 team = e[i].me ? pick : e[i].team;
            s32 nw;

            if (team == 0 || team == 1) continue;
            snprintf(text, sizeof(text), "%s%s", none ? ", " : "", e[i].name);
            textMeasure(&th, &nw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            if (x + nw > vx + vw - 4)
            {
                y += bank + 1;
                if (y + bank > bottom) break;
                x = left;
                snprintf(text, sizeof(text), "%s", e[i].name);
                textMeasure(&th, &nw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            }
            {
                s32 ty = y;
                s32 tx = x;

                if (e[i].me) DL = microcode_constructor_related_to_menus(DL, tx - 1, ty, tx + nw + 1, ty + bank, 0x101010E0);
                if (!(e[i].me && pick != e[i].team && !blink))
                {
                    DL = textRender(DL, &tx, &ty, text, ptrFontBankGothicChars, ptrFontBankGothic, e[i].me ? 0xFFFFFFFF : 0x000000FF,
                                    viGetX(), viGetY(), 0, 0);
                }
            }
            x += nw;
            none++;
        }
        if (none == 0)
        {
            DL = textRender(DL, &x, &y, "-", ptrFontBankGothicChars, ptrFontBankGothic, 0x00000060, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = frontPanelFooter(DL, vx, vy, vw, vh, note, "A:OK  B:BACK");
    return frontPanelEnd(DL, vx, vy, vw, vh);
}

/*
 * The Multiplayer Options folder in a match (online, mpmenu.c): GoldenEye's
 * menu0E (constructor_menu0E_mpoptions above: the Zurich title, the labels in
 * a column and their values in a second, the selected row on a band, a locked
 * row dimmed 0x70, START and PREVIOUS on tabs down the right edge) drawn on
 * the folder's paper inside one player's view, as the Handicap and Teams
 * screens are. The 3D folder model and the front end's single cursor are the
 * title stage's (front.c frontSetupMenuBackground, frontChangeMenu), so this
 * is rectangles and text, and the rows are whatever the caller fills each
 * frame; it changes nothing. Text keeps its size: a short or narrow view
 * scrolls the rows, and a quarter view puts each row's label and value on one
 * line in the small font.
 */
#define MPOPT_PITCH_MAX 0x14   /* the original's row pitch */

void frontMpOptionsLayout(s32 vw, s32 vh, s32 count, s32 zline, s32 bline, FrontOptionsLayout *out)
{
    s32 line;
    s32 avail;
    s32 head = zline + 4;

    out->compact = vw < 220;
    out->small = out->compact || vh < 150;
    line = out->small ? bline : zline;
    out->tabw = bline + 6;
    out->foot = bline + 4;
    avail = vh - out->foot - 2;
    /* the title where at least three rows still fit under it, or all of a short list */
    out->titled = (avail - head) / (line + 2) >= (count < 3 ? count : 3);
    if (out->titled) avail -= head;
    out->top = 2 + (out->titled ? head : 0);
    out->pitch = count > 0 ? avail / count : line + 2;
    if (out->pitch > MPOPT_PITCH_MAX) out->pitch = MPOPT_PITCH_MAX;
    if (out->pitch < line + 2) out->pitch = line + 2;
    out->shown = avail / out->pitch;
    if (out->shown > count) out->shown = count;
    if (out->shown < 1) out->shown = 1;
    out->line = line;
}

/* the first row shown: the cursor's page (a row, or count: the START tab, on the last
 * row's). A list longer than its view turns in pages of shown rows, the last one short
 * (owner, 2026-12-15: pages, not scrolling, as the Achievements page); scroll, the row
 * shown first before, no longer matters. */
s32 frontMpOptionsScroll(s32 scroll, s32 cursor, s32 count, s32 shown)
{
    (void)scroll;
    if (shown < 1) shown = 1;
    if (cursor >= count) cursor = count - 1;
    if (cursor < 0) cursor = 0;
    return (cursor / shown) * shown;
}

static s32 s_mpOptScroll[MAX_PLAYER_COUNT];
static s32 s_mpOptShown[MAX_PLAYER_COUNT];   /* the rows slot's list last showed: the wheel and the arrows scroll by them */

/* a tab's word down the right edge, BankGothic turned 90 degrees as the front end's tabs */
static Gfx *frontMpOptionsTab(Gfx *DL, const char *word, s32 x0, s32 y0, s32 x1, s32 y1, s32 lit, s32 dim)
{
    char text[32];
    s32 glyph;
    s32 len;
    s32 v;
    s32 h;

    if (lit) DL = microcode_constructor_related_to_menus(DL, x0 + 1, y0 + 1, x1 - 1, y1 - 1, 0x101010E0);
    setTextSpacingInverted(TRUE);
    /* sideways: the measured height is the word's length, the width its glyphs' height;
     * "LONG|SHORT": the first form that fits, the last cut */
    do
    {
        const char *bar = strchr(word, '|');
        s32 n = bar != NULL ? (s32)(bar - word) : (s32)strlen(word);

        snprintf(text, sizeof(text), "%.*s", (int)n, word);
        textMeasure(&glyph, &len, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        word = bar != NULL ? bar + 1 : NULL;
    } while (word != NULL && len > y1 - y0 - 4);
    while (len > y1 - y0 - 4 && strlen(text) > 1)
    {
        text[strlen(text) - 1] = '\0';
        textMeasure(&glyph, &len, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    }
    glyph = STAGESEL_LINE(ptrFontBankGothicChars);
    setTextOrientation(ROT_90CW);
    v = (y0 + y1) / 2 - len / 2;
    h = (x0 + x1) / 2 + glyph / 2;
    DL = textRender(DL, &v, &h, text, ptrFontBankGothicChars, ptrFontBankGothic,
                    lit ? (dim ? 0xFFFFFF90 : 0xFFFFFFFF) : (dim ? 0x00000070 : 0x000000FF), viGetY(), viGetX(), 0, 0);
    setTextOrientation(ROT_NORMAL);
    setTextSpacingInverted(FALSE);
    return DL;
}

/*
 * The folder over the view at (vx, vy), vw x vh screen pixels: title (the
 * game's "Multiplayer Options" unless given), rows, the cursor's row on a
 * band (cursor == count: the START tab), the START tab (start: its word, NULL
 * for none: a list has PREVIOUS only), and an info line along the bottom
 * (the match's state, the lobby code). A row that opens a screen reads as
 * the original's "Character..." (the caller's label).
 */
Gfx *frontMpOptionsDraw(Gfx *DL, s32 slot, const char *title, const FrontOptionRow *rows, s32 count, s32 cursor,
                        const char *start, s32 startdim, const char *info, s32 vx, s32 vy, s32 vw, s32 vh)
{
    FrontOptionsLayout lay;
    char text[96];
    char value[64];
    s32 zline = STAGESEL_LINE(ptrFontZurichBoldChars);
    s32 bline = STAGESEL_LINE(ptrFontBankGothicChars);
    struct fontchar *chars;
    struct font *font;
    s32 right;
    s32 textright;
    s32 valuex;
    s32 scroll;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || vw <= 0 || vh <= 0) return DL;
    if (cursor < 0 || cursor > count) cursor = 0;
    frontMpOptionsLayout(vw, vh, count, zline, bline, &lay);
    chars = lay.small ? ptrFontBankGothicChars : ptrFontZurichBoldChars;
    font = lay.small ? ptrFontBankGothic : ptrFontZurichBold;
    right = vx + vw - lay.tabw;
    scroll = frontMpOptionsScroll(s_mpOptScroll[slot], cursor, count, lay.shown);
    s_mpOptScroll[slot] = scroll;
    s_mpOptShown[slot] = lay.shown;
    frontPanelHitsBegin(slot);

    gDPPipeSync(DL++);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, vx, vy, vx + vw, vy + vh);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, vx, vy, vx + vw, vy + vh, 0xC8B488F0);
    if (lay.titled)
    {
        snprintf(text, sizeof(text), "%s", title != NULL ? title : (char *)langGet(getStringID(LTITLE, TITLE_STR_76_MPOPTIONS)));
        frontPanelFit(value, sizeof(value), text, right - vx - 8, ptrFontZurichBoldChars, ptrFontZurichBold);
        x = vx + 6;
        y = vy + 2;
        DL = frontPrintText(DL, &x, &y, (s8 *)value, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }

    /* the value column: past the longest label shown, up to half the sheet */
    valuex = 0;
    if (!lay.compact)
    {
        for (i = scroll; i < scroll + lay.shown && i < count; i++)
        {
            textMeasure(&th, &tw, (char *)rows[i].label, chars, font, 0);
            if (tw > valuex) valuex = tw;
        }
        valuex += 12;
        if (valuex > (right - vx) / 2) valuex = (right - vx) / 2;
    }

    /* the rows' text stops short of the scroll arrows (a list longer than the view) */
    textright = count > lay.shown ? right - FRONT_SCROLL_W - 4 : right;
    for (i = scroll; i < scroll + lay.shown && i < count; i++)
    {
        const FrontOptionRow *r = &rows[i];
        const s32 lit = i == cursor;
        const u32 colour = lit ? (r->dim ? 0xFFFFFF90 : 0xFFFFFFFF) : (r->dim ? 0x00000070 : 0x000000FF);
        const s32 left = vx + 6;
        const s32 ty = vy + lay.top + (i - scroll) * lay.pitch;
        s32 vw2;

        y = ty + (lay.pitch - lay.line) / 2;
        /* the row's target stops short of the scroll arrows' (frontScrollArrow: 3 past their box) */
        frontPanelHit(FRONT_HIT_ROW + i, left - 3, ty, count > lay.shown ? right - FRONT_SCROLL_W - 6 : right - 3, ty + lay.pitch);
        if (lit)
        {
            DL = microcode_constructor_related_to_menus(DL, left - 3, y - 1, right - 3, y + lay.line, 0x101010E0);
            s_crossRest[0] = textright - 10;
            s_crossRest[1] = ty + lay.pitch / 2;
        }
        if (lay.compact)
        {
            /* one line: the value against the right, the label cut before it */
            s32 lw;

            value[0] = '\0';
            if (r->value != NULL && r->value[0]) frontPanelFit(value, sizeof(value), r->value, (textright - left) / 2, chars, font);
            textMeasure(&th, &vw2, value, chars, font, 0);
            frontPanelFit(text, sizeof(text), r->label, textright - left - 6 - vw2 - (vw2 ? 6 : 0), chars, font);
            textMeasure(&th, &lw, text, chars, font, 0);
            x = left;
            DL = textRender(DL, &x, &y, text, chars, font, colour, viGetX(), viGetY(), 0, 0);
            if (value[0])
            {
                x = textright - 6 - vw2;
                y = ty + (lay.pitch - lay.line) / 2;
                DL = textRender(DL, &x, &y, value, chars, font, colour, viGetX(), viGetY(), 0, 0);
            }
            continue;
        }
        /* a row without a value (a screen's row, a list's) has the width */
        frontPanelFit(text, sizeof(text), r->label, r->value != NULL && r->value[0] ? valuex - 8 : textright - left - 6, chars, font);
        x = left;
        DL = textRender(DL, &x, &y, text, chars, font, colour, viGetX(), viGetY(), 0, 0);
        if (r->value != NULL && r->value[0])
        {
            frontPanelFit(value, sizeof(value), r->value, textright - left - valuex - 6, chars, font);
            x = left + valuex;
            y = ty + (lay.pitch - lay.line) / 2;
            DL = textRender(DL, &x, &y, value, chars, font, colour, viGetX(), viGetY(), 0, 0);
        }
    }
    /* rows out of view above or below: the arrows over the first and the last row's right end */
    if (scroll > 0) DL = frontScrollArrow(DL, right - FRONT_SCROLL_W / 2 - 3, vy + lay.top + (lay.pitch - FRONT_SCROLL_H) / 2, 0);
    if (scroll + lay.shown < count)
        DL = frontScrollArrow(DL, right - FRONT_SCROLL_W / 2 - 3,
                              vy + lay.top + (lay.shown - 1) * lay.pitch + (lay.pitch - FRONT_SCROLL_H) / 2, 1);
    if (count > lay.shown)
        DL = frontPageLabel(DL, right - FRONT_SCROLL_W / 2 - 3, vy + lay.top + (lay.shown - 1) * lay.pitch / 2 + (lay.pitch - bline) / 2,
                            scroll / lay.shown, (count + lay.shown - 1) / lay.shown);

    /* the tabs: START above PREVIOUS (a list: PREVIOUS alone), PREVIOUS as BACK where it is cut */
    DL = microcode_constructor_related_to_menus(DL, right, vy, right + 1, vy + vh, 0x00000060);
    snprintf(value, sizeof(value), "%s|BACK", (char *)langGet(getStringID(LTITLE, TITLE_STR_06_PREVIOUS)));
    if (start != NULL && cursor == count)
    {
        s_crossRest[0] = (right + vx + vw) / 2;
        s_crossRest[1] = vy + vh / 2 - 12;
    }
    if (start != NULL)
    {
        frontPanelHit(FRONT_HIT_OK, right, vy, vx + vw, vy + vh / 2);
        frontPanelHit(FRONT_HIT_BACK, right, vy + vh / 2, vx + vw, vy + vh);
        DL = frontMpOptionsTab(DL, start, right, vy, vx + vw, vy + vh / 2, cursor == count, startdim);
        DL = microcode_constructor_related_to_menus(DL, right, vy + vh / 2, vx + vw, vy + vh / 2 + 1, 0x00000060);
        DL = frontMpOptionsTab(DL, value, right, vy + vh / 2, vx + vw, vy + vh, 0, 0);
    }
    else
    {
        frontPanelHit(FRONT_HIT_BACK, right, vy, vx + vw, vy + vh);
        DL = frontMpOptionsTab(DL, value, right, vy, vx + vw, vy + vh, 0, 0);
    }

    /* the info line */
    if (info != NULL && info[0])
    {
        frontPanelFit(text, sizeof(text), info, right - vx - 6, ptrFontBankGothicChars, ptrFontBankGothic);
        textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        x = vx + (right - vx - tw) / 2;
        y = vy + vh - lay.foot + 1;
        DL = textRender(DL, &x, &y, text, ptrFontBankGothicChars, ptrFontBankGothic, 0x202020FF, viGetX(), viGetY(), 0, 0);
    }
    return frontPanelEnd(DL, vx, vy, vw, vh);
}

/*
 * The Scenario list (menu13, constructor_menu13_mpscenario above: the title
 * over the scenarios, one the party cannot play dimmed 0x70) on the same
 * sheet: every online scenario, 3v3 and 4v4 too; the match's own is marked.
 */
Gfx *frontScenarioSelectDraw(Gfx *DL, s32 slot, const char *const *names, const u8 *eligible, s32 count, s32 cursor,
                             s32 current, const char *info, s32 vx, s32 vy, s32 vw, s32 vh)
{
    FrontOptionRow rows[16];
    s32 i;

    if (count > 16) count = 16;
    for (i = 0; i < count; i++)
    {
        rows[i].label = names[i];
        rows[i].value = i == current ? "*" : NULL;
        rows[i].dim = !eligible[i];
        rows[i].more = 0;
    }
    return frontMpOptionsDraw(DL, slot, (char *)langGet(getStringID(LTITLE, TITLE_STR_87_SCENARIO2)), rows, count,
                              cursor, NULL, 0, info, vx, vy, vw, vh);
}

/*
 * The same rows on the title's folder (the Online folder, gevr_online.c),
 * written on its paper as the folder's own pages are (constructor_menu0E_
 * mpoptions: Zurich, black, a row not open now at 0x70, the values in a
 * column) and numbered as GE32's online folder is; no sheet of its own over
 * the paper. A sub-page has its title where menu0E has "Multiplayer Options".
 * The cursor's row has the folder's faint band (alpha 50, as its tabs'); the
 * START (start's word, none for a list) and PREVIOUS tabs are the folder's
 * own; the pointer is its red crosshair (frontDrawCursor). The info line runs
 * along the paper's foot. Slot 0's: the title stage is one player's.
 */
#define FOLDER_LEFT 0x37
#define FOLDER_RIGHT 0x172      /* the paper's edge before the tabs */
#define FOLDER_TITLE_Y 0x5f     /* menu0E's title */
#define FOLDER_ROWS_Y 0x79      /* menu0E's first row */
#define FOLDER_PITCH 0x14       /* menu0E's row pitch */
#define FOLDER_FOOT_Y 0x128     /* the info line */
#define FOLDER_ABOVE 0xE        /* a line above it (frontFolderInfoAbove) */
/* a list longer than the page at menu0E's place moves up into the room under the folder's
 * OHMSS (owner, 2026-12-15): its rows by FOLDER_LIFT (ten fit), its title a little less */
#define FOLDER_LIFT 0x1B
#define FOLDER_CLOSE 0x10       /* a list one or two rows too long for that closes up, and is one page still */
#define FOLDER_TITLE_LIFT 0x13
#define FOLDER_VALUE_X 0xa0     /* menu0E's value column */

static Gfx *frontFolderTabsEnd(Gfx *DL, const char *start, s32 startlit, s32 startdim);
/* the crosshair rests at the end of the lit line's band, clear of its words, on the paper */
static void frontFolderCrossRest(s32 bandright, s32 paperright, s32 y)
{
    s_crossRest[0] = bandright + 14 < paperright - 8 ? bandright + 14 : paperright - 8;
    s_crossRest[1] = y;
}
static s32 s_lookViewBox[4];   /* the FACE page's figure, where it was drawn (l t r b, the folder's pixels) */
static s32 s_lookViewHit;      /* drawn this frame: frontFolderTabsEnd notes the box as FRONT_HIT_VIEW */
/* the next folder page's info line ends here, on the left (0: across the paper, centred) */
static s32 s_folderInfoRight;
/* the next folder page's rows have no numbers (GE32's FACE page has none) */
static s32 s_folderUnnumbered;
/* the next folder page's rows end here (0: the paper's edge): a box beside them takes the pointer */
static s32 s_folderRowsRight;

void frontFolderRowsBefore(s32 right)
{
    s_folderRowsRight = right;
}

/* the rows above the last page's columns (frontFolderTableDraw): they stay as its list turns */
static s32 s_folderPinned[MAX_PLAYER_COUNT];
/* a line above the next page's info line, "" none */
static char s_folderAbove[96];

void frontFolderInfoAbove(const char *text)
{
    snprintf(s_folderAbove, sizeof(s_folderAbove), "%s", text != NULL ? text : "");
}

void frontFolderInfoBefore(s32 right)
{
    s_folderInfoRight = right;
}

void frontFolderUnnumbered(void)
{
    s_folderUnnumbered = 1;
}

/*
 * Slot's list turned a page (rows: its sign, from the wheel or a page arrow's click) as its
 * last draw showed it (frontMpOptionsDraw; the folder's pages are slot 0's,
 * frontFolderOptionsDraw). The cursor keeps its place on the page (the last row of a short
 * last page), so the draw shows the page turned to. From the START tab (count) a turn
 * takes the cursor to the new page's last row: the draw keeps the tab on the last row's
 * page, so the tab staying would turn straight back (2026-12-10).
 */
s32 frontPanelScrollBy(s32 slot, s32 rows, s32 cursor, s32 count)
{
    s32 shown;
    s32 pages;
    s32 page;
    s32 was;
    s32 last;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT) return cursor;
    shown = s_mpOptShown[slot] > 0 ? s_mpOptShown[slot] : 1;
    if (count <= shown) return cursor;   /* all in view: one page */
    pages = (count + shown - 1) / shown;
    was = s_mpOptScroll[slot] / shown;
    page = was + (rows < 0 ? -1 : rows > 0 ? 1 : 0);
    if (page > pages - 1) page = pages - 1;
    if (page < 0) page = 0;
    s_mpOptScroll[slot] = page * shown;
    last = (page * shown + shown < count ? page * shown + shown : count) - 1;
    if (cursor >= count) return page != was ? last : cursor;
    if (page != was) cursor = page * shown + (cursor - was * shown);
    if (cursor < page * shown) cursor = page * shown;
    if (cursor > last) cursor = last;
    return cursor;
}

s32 frontFolderScrollBy(s32 rows, s32 cursor, s32 count)
{
    const s32 pinned = s_folderPinned[s_folderSlot] < count ? s_folderPinned[s_folderSlot] : 0;
    const s32 was = cursor > pinned ? cursor - pinned : 0;
    const s32 now = frontPanelScrollBy(s_folderSlot, rows, was, count - pinned);

    return now == was ? cursor : pinned + now;   /* from a row above the columns, onto the page turned to */
}

/* text in Bank Gothic at y, centred between the paper's left edge and right, cut there */
static Gfx *frontFolderFootLine(Gfx *DL, const char *words, s32 y, s32 right)
{
    char text[96];
    s32 th;
    s32 tw;
    s32 x;

    frontPanelFit(text, sizeof(text), words, right - FOLDER_LEFT - 4, ptrFontBankGothicChars, ptrFontBankGothic);
    if (strcmp(text, words) != 0)
    {
        /* a hint nobody can read to its end: the tests look for this */
        static char said[96];

        if (strncmp(said, words, sizeof(said) - 1) != 0) sysLogPrintf(LOG_NOTE, "folder: a foot line does not fit: %s", words);
        snprintf(said, sizeof(said), "%s", words);
    }
    textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
    x = FOLDER_LEFT + (right - FOLDER_LEFT - tw) / 2;
    return frontPrintText(DL, &x, &y, (s8 *)text, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetX(), viGetY(), 0, 0);
}

Gfx *frontFolderOptionsDraw(Gfx *DL, const char *title, const FrontOptionRow *rows, s32 count, s32 cursor,
                            const char *start, s32 startdim, const char *info)
{
    char text[96];
    char value[64];
    char num[8];
    const s32 at = title != NULL ? FOLDER_ROWS_Y : FOLDER_TITLE_Y;   /* menu0E's first row */
    const s32 foot = s_folderAbove[0] ? FOLDER_FOOT_Y - FOLDER_ABOVE : FOLDER_FOOT_Y - 2;
    const s32 lifted = count > (foot - at) / FOLDER_PITCH;
    const s32 top = at - (lifted ? FOLDER_LIFT : 0);
    const s32 titley = FOLDER_TITLE_Y - (lifted ? FOLDER_TITLE_LIFT : 0);
    const s32 pitch = count > (foot - top) / FOLDER_PITCH && count * FOLDER_CLOSE <= foot - top ? (foot - top) / count : FOLDER_PITCH;
    const s32 shown = (foot - top) / pitch;
    const s32 arrowsx = (s_folderRowsRight > FOLDER_LEFT ? s_folderRowsRight : FOLDER_RIGHT) - FRONT_SCROLL_W / 2 - 2;
    /* a list longer than the page: its rows stop short of the scroll arrows */
    const s32 rowsright = (s_folderRowsRight > FOLDER_LEFT ? s_folderRowsRight : FOLDER_RIGHT) - (count > shown ? FRONT_SCROLL_W + 6 : 0);
    s32 numw;
    s32 labelx;
    s32 valuex;
    s32 valuew = 0;
    s32 cap;
    s32 scroll;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;

    if (cursor < 0 || cursor > count) cursor = 0;
    scroll = frontMpOptionsScroll(s_mpOptScroll[s_folderSlot], cursor, count, shown);
    s_mpOptScroll[s_folderSlot] = scroll;
    s_mpOptShown[s_folderSlot] = shown;
    frontPanelHitsBegin(s_folderSlot);

    if (title != NULL)
    {
        x = FOLDER_LEFT;
        y = titley;
        DL = frontPrintText(DL, &x, &y, (s8 *)title, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }

    /* the numbers' column, the labels', and the values' past the longest label */
    textMeasure(&th, &numw, count >= 10 ? "88." : "8.", ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    labelx = s_folderUnnumbered ? FOLDER_LEFT + 2 : FOLDER_LEFT + 2 + numw + 8;
    valuex = FOLDER_VALUE_X;
    for (i = scroll; i < scroll + shown && i < count; i++)
    {
        if (rows[i].value == NULL || !rows[i].value[0]) continue;
        textMeasure(&th, &tw, (char *)rows[i].label, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (labelx + tw + 12 > valuex) valuex = labelx + tw + 12;
        textMeasure(&th, &tw, (char *)rows[i].value, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (tw > valuew) valuew = tw;
    }
    /* the values keep at least half the line, or what the page's longest needs: the names have the
     * rest (Rules' "Host Equalization:" was cut beside an "On") */
    cap = (FOLDER_LEFT + rowsright) / 2;
    i = s_folderRowsRight > FOLDER_LEFT && valuew > 80 ? 80 : valuew;   /* (FACE, beside its figure: 80 is plenty) */
    if (rowsright - i - 4 > cap) cap = rowsright - i - 4;
    if (valuex > cap) valuex = cap;

    for (i = scroll; i < scroll + shown && i < count; i++)
    {
        const FrontOptionRow *r = &rows[i];
        const s32 alpha = r->dim ? 0x70 : 0xFF;
        const s32 ty = top + (i - scroll) * pitch;
        const s32 hasValue = r->value != NULL && r->value[0];

        frontPanelHit(FRONT_HIT_ROW + i, FOLDER_LEFT, ty - 3, rowsright, ty + pitch - 3);
        frontPanelFit(text, sizeof(text), r->label, (hasValue ? valuex - 8 : rowsright) - labelx,
                      ptrFontZurichBoldChars, ptrFontZurichBold);
        if (hasValue && strcmp(text, r->label) != 0)
        {
            static char said[96];   /* as a foot line's: a row's own name, cut */

            if (strncmp(said, r->label, sizeof(said) - 1) != 0) sysLogPrintf(LOG_NOTE, "folder: a row's name does not fit: %s", r->label);
            snprintf(said, sizeof(said), "%s", r->label);
        }
        value[0] = '\0';
        if (hasValue) frontPanelFit(value, sizeof(value), r->value, rowsright - valuex, ptrFontZurichBoldChars, ptrFontZurichBold);
        if (i == cursor)
        {
            /* menu0E's band: around what the row says, not the whole line */
            textMeasure(&th, &tw, hasValue ? value : text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            DL = microcode_constructor_related_to_menus(DL, FOLDER_LEFT, ty - 1, (hasValue ? valuex : labelx) + tw + 3, ty + 0xe, 50);
            frontFolderCrossRest((hasValue ? valuex : labelx) + tw + 3, rowsright, ty + 7);
        }
        if (!s_folderUnnumbered)
        {
            snprintf(num, sizeof(num), "%d.", i + 1);
            x = FOLDER_LEFT + 2;
            y = ty;
            DL = frontPrintText(DL, &x, &y, (s8 *)num, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
        }
        x = labelx;
        y = ty;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
        if (hasValue)
        {
            x = valuex;
            y = ty;
            DL = frontPrintText(DL, &x, &y, (s8 *)value, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
            if (value[0] == '<' && value[1] == ' ')
            {
                /* "< 88 >" (GE32's Size, Turn): a click on its left half steps it down, the right up */
                s32 vw;

                textMeasure(&th, &vw, value, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                frontPanelHit(FRONT_HIT_STEP + i * 2, valuex - 6, ty - 3, valuex + vw / 2, ty + pitch - 3);
                frontPanelHit(FRONT_HIT_STEP + i * 2 + 1, valuex + vw / 2, ty - 3, valuex + vw + 6, ty + pitch - 3);
            }
        }
    }
    /* rows out of view above or below: the arrows beside the first and the last row shown */
    if (scroll > 0) DL = frontScrollArrow(DL, arrowsx, top - 2, 0);
    if (scroll + shown < count) DL = frontScrollArrow(DL, arrowsx, top + (shown - 1) * pitch - 2, 1);
    if (count > shown) DL = frontPageLabel(DL, arrowsx, top + (shown - 1) * pitch / 2 + 3, scroll / shown, (count + shown - 1) / shown);
    {
        /* what the page shows of its list, once a change (test_folder_scroll.py) */
        static s32 s_scrollLogged[MAX_PLAYER_COUNT];
        const s32 now = count > shown ? scroll * 100 + count : -1 - count;

        if (now != s_scrollLogged[s_folderSlot] && now >= 0)
            sysLogPrintf(LOG_NOTE, "folder: rows %d to %d of %d, page %d of %d", scroll + 1,
                         scroll + shown < count ? scroll + shown : count, count, scroll / shown + 1, (count + shown - 1) / shown);
        else if (now != s_scrollLogged[s_folderSlot])
            sysLogPrintf(LOG_NOTE, "folder: all %d rows on one page", count);
        s_scrollLogged[s_folderSlot] = now;
    }

    /* the info line */
    if (info != NULL && info[0] && s_folderInfoRight > FOLDER_LEFT)
    {
        /* beside the FACE page's figure, which stands where the line goes: on the left,
         * a second line above when it does not fit one */
        const s32 w = s_folderInfoRight - FOLDER_LEFT;
        const char *rest = info;

        textMeasure(&th, &tw, info, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        if (tw > w)
        {
            const char *cut = NULL;
            const char *s;

            for (s = info; *s; s++)
            {
                if (*s != ' ') continue;
                snprintf(text, sizeof(text), "%.*s", (int)(s - info), info);
                textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
                if (tw > w) break;
                cut = s;
            }
            /* two sentences that each fit a line: the break between them */
            {
                const char *two = strstr(info, "  ");
                s32 tw2;

                if (two != NULL)
                {
                    snprintf(text, sizeof(text), "%.*s", (int)(two - info), info);
                    textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
                    textMeasure(&th, &tw2, (char *)two + 2, ptrFontBankGothicChars, ptrFontBankGothic, 0);
                    if (tw <= w && tw2 <= w) cut = two + 1;
                }
            }
            if (cut != NULL)
            {
                snprintf(text, sizeof(text), "%.*s", (int)(cut - info), info);
                x = FOLDER_LEFT;
                y = FOLDER_FOOT_Y - FOLDER_PITCH / 2 - 2;
                DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetX(), viGetY(), 0, 0);
                rest = cut + 1;
            }
        }
        frontPanelFit(text, sizeof(text), rest, w, ptrFontBankGothicChars, ptrFontBankGothic);
        x = FOLDER_LEFT;
        y = FOLDER_FOOT_Y;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontBankGothicChars, ptrFontBankGothic, 0xFF, viGetX(), viGetY(), 0, 0);
    }
    else if (info != NULL && info[0])
    {
        if (s_folderAbove[0]) DL = frontFolderFootLine(DL, s_folderAbove, FOLDER_FOOT_Y - FOLDER_ABOVE, FOLDER_RIGHT);
        DL = frontFolderFootLine(DL, info, FOLDER_FOOT_Y, FOLDER_RIGHT);
    }
    s_folderAbove[0] = '\0';
    s_folderPinned[s_folderSlot] = 0;
    s_folderInfoRight = 0;
    s_folderUnnumbered = 0;
    s_folderRowsRight = 0;

    /* the folder's tabs, then the pointer's crosshair on top */
    return frontFolderTabsEnd(DL, start, cursor == count, startdim);
}

/*
 * A list as a table: Open Games, LAN Games and the lobby's players (issue #447: the old
 * launcher's list was liked for its columns and rows; owner, 2026-12-28: "we could just
 * enhance the screens in native menus to be better", then "the tables should have a
 * background with better contrast and the header should have a background color"). The
 * title, then the page's own rows (Servers, Hide...) as any page's, then the table: a dark
 * band with the columns' names in cream over a light sheet, every other row a shade
 * darker. What each column needs is measured, and the first has the rest. A longer list
 * turns in pages under the rows above it, its arrows at the foot. No numbers: the columns
 * read across.
 */
#define FOLDER_TABLE_PITCH 0x10
#define FOLDER_TABLE_CLOSE 0xE      /* where that puts the whole list on the page: a lobby's eight players */
#define FOLDER_TABLE_LEFT  0x2c     /* wider than the other pages' lines: nearly the whole paper */
#define FOLDER_TABLE_RIGHT 0x17e
#define FOLDER_TABLE_GAP   6        /* between columns */
#define FOLDER_TABLE_NAME  0x4c     /* the least the first column has; another gives way */
#define FOLDER_TABLE_BAND  0x24221EF4   /* behind the columns' names */
#define FOLDER_TABLE_HEAD  0xF0E6C0FF   /* the names, as the page arrows' */
#define FOLDER_TABLE_SHEET 0xF8F3E2D8   /* behind the rows */
#define FOLDER_TABLE_SHADE 0x6A583018   /* every other row */
#define FOLDER_TABLE_LIT   0x00000048   /* the cursor's */

Gfx *frontFolderTableDraw(Gfx *DL, const char *title, const FrontTableHead *head, const FrontOptionRow *rows,
                          const FrontTableRow *cells, s32 count, s32 pinned, s32 cursor, const char *start, s32 startdim,
                          const char *info)
{
    char text[96];
    const s32 top = FOLDER_ROWS_Y - FOLDER_LIFT;
    const s32 foot = FOLDER_FOOT_Y - FOLDER_ABOVE;
    s32 pitch = FOLDER_TABLE_PITCH;
    s32 left[FRONT_TABLE_COLS];
    s32 wide[FRONT_TABLE_COLS];
    s32 most[FRONT_TABLE_COLS];   /* the widest cell */
    s32 col[FRONT_TABLE_COLS];    /* the columns drawn: which of head's */
    s32 cols = 0;
    s32 table = 0;                /* rows of cells on this page */
    s32 shown;
    s32 scroll;
    s32 turns;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;
    s32 c;

    if (cursor < 0 || cursor > count - (start == NULL)) cursor = 0;
    if (pinned > count) pinned = count;
    /* a line for the columns' names; a list a little too long for the page a little closer */
    if ((count + 1) * pitch > foot - 2 - top && (count + 1) * FOLDER_TABLE_CLOSE <= foot - 2 - top) pitch = FOLDER_TABLE_CLOSE;
    shown = (foot - 2 - top) / pitch - pinned - 1;
    scroll = frontMpOptionsScroll(s_mpOptScroll[s_folderSlot], cursor - pinned, count - pinned, shown);
    s_mpOptScroll[s_folderSlot] = scroll;
    s_mpOptShown[s_folderSlot] = shown;
    s_folderPinned[s_folderSlot] = pinned;
    turns = count - pinned > shown;
    frontPanelHitsBegin(s_folderSlot);

    x = FOLDER_LEFT;
    y = FOLDER_TITLE_Y - FOLDER_TITLE_LIFT;
    DL = frontPrintText(DL, &x, &y, (s8 *)title, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    /* every page's rows measured, so the columns stay put as the list turns */
    for (c = 0; c < head->cols; c++)
    {
        s32 said = c == 0;
        s32 widest = 0;

        for (i = pinned; i < count; i++)
        {
            if (cells[i].cell[0] == NULL) continue;
            table |= i >= pinned + scroll && i < pinned + scroll + shown;
            if (cells[i].cell[c] == NULL) continue;
            said = 1;
            textMeasure(&th, &tw, (char *)cells[i].cell[c], ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            if (tw > widest) widest = tw;
        }
        if (!said) continue;
        col[cols] = c;
        most[cols] = widest;
        textMeasure(&th, &wide[cols], (char *)head->head[c], ptrFontBankGothicChars, ptrFontBankGothic, 0);
        cols++;
    }
    /* the numbers are written from the right: the first one's name reaches over the end of the
     * column before it, whose own name is shorter than what it says */
    for (c = 1; c < cols; c++)
    {
        if (col[c] != head->numbers || wide[c] <= most[c]) continue;
        wide[c - 1] += wide[c] - most[c];
        wide[c] = most[c];
    }
    for (c = 0; c < cols; c++) if (most[c] > wide[c]) wide[c] = most[c];
    x = FOLDER_TABLE_RIGHT - 2;
    for (c = cols - 1; c > 0; c--) x -= wide[c] + FOLDER_TABLE_GAP;
    left[0] = FOLDER_TABLE_LEFT + 2;
    wide[0] = x - left[0];
    if (wide[0] < FOLDER_TABLE_NAME)
    {
        for (c = 1; c < cols; c++) if (col[c] == head->gives) wide[c] -= FOLDER_TABLE_NAME - wide[0];
        wide[0] = FOLDER_TABLE_NAME;
    }
    for (c = 1; c < cols; c++) left[c] = left[c - 1] + wide[c - 1] + FOLDER_TABLE_GAP;

    if (table)
    {
        /* the band the columns' names are in, over the rows' sheet */
        const s32 ty = top + pinned * pitch;

        DL = microcode_constructor_related_to_menus(DL, FOLDER_TABLE_LEFT, ty - 1, FOLDER_TABLE_RIGHT, ty + pitch - 1, FOLDER_TABLE_BAND);
        for (c = 0; c < cols; c++)
        {
            x = left[c];
            if (col[c] >= head->numbers)
            {
                textMeasure(&th, &tw, (char *)head->head[col[c]], ptrFontBankGothicChars, ptrFontBankGothic, 0);
                x += wide[c] - tw;
            }
            y = ty + (pitch - 12) / 2;
            DL = frontPrintText(DL, &x, &y, (s8 *)head->head[col[c]], ptrFontBankGothicChars, ptrFontBankGothic, FOLDER_TABLE_HEAD, viGetX(), viGetY(), 0, 0);
        }
    }
    for (i = 0; i < count; i++)
    {
        const FrontOptionRow *r = &rows[i];
        const s32 across = i >= pinned && cells[i].cell[0] != NULL;
        const s32 alpha = !r->dim ? 0xFF : across ? 0x90 : 0x70;   /* the sheet is lighter than the paper */
        s32 ty;

        if (i >= pinned && (i < pinned + scroll || i >= pinned + scroll + shown)) continue;
        ty = top + (i < pinned ? i : i - scroll + 1) * pitch;
        frontPanelHit(FRONT_HIT_ROW + i, FOLDER_TABLE_LEFT, ty - 1, FOLDER_TABLE_RIGHT, ty + pitch - 1);
        if (across)
        {
            DL = microcode_constructor_related_to_menus(DL, FOLDER_TABLE_LEFT, ty - 1, FOLDER_TABLE_RIGHT, ty + pitch - 1, FOLDER_TABLE_SHEET);
            if ((i - pinned) & 1)
                DL = microcode_constructor_related_to_menus(DL, FOLDER_TABLE_LEFT, ty - 1, FOLDER_TABLE_RIGHT, ty + pitch - 1, FOLDER_TABLE_SHADE);
            if (i == cursor)
            {
                DL = microcode_constructor_related_to_menus(DL, FOLDER_TABLE_LEFT, ty - 1, FOLDER_TABLE_RIGHT, ty + pitch - 1, FOLDER_TABLE_LIT);
                s_crossRest[0] = FOLDER_TABLE_LEFT - 14;   /* before the row: every part of it is read */
                s_crossRest[1] = ty + 7;
            }
            for (c = 0; c < cols; c++)
            {
                if (cells[i].cell[col[c]] == NULL) continue;
                frontPanelFit(text, sizeof(text), cells[i].cell[col[c]], wide[c], ptrFontZurichBoldChars, ptrFontZurichBold);
                x = left[c];
                if (col[c] >= head->numbers)
                {
                    textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                    x += wide[c] - tw;
                }
                if (i == cursor && text[0] == '<' && text[1] == ' ')
                {
                    /* "< -1 (Veteran) >": as on a page of options, its left half steps it down, the right up */
                    textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
                    frontPanelHit(FRONT_HIT_STEP + i * 2, x - 6, ty - 1, x + tw / 2, ty + pitch - 1);
                    frontPanelHit(FRONT_HIT_STEP + i * 2 + 1, x + tw / 2, ty - 1, x + tw + 6, ty + pitch - 1);
                }
                y = ty;
                DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
            }
            continue;
        }
        /* the page's own rows, and More: the words, the value beside them */
        char words[96];

        x = FOLDER_LEFT + 2;
        y = ty;
        snprintf(words, sizeof(words), "%s%s%s", r->label, r->value != NULL && r->value[0] ? "  " : "", r->value != NULL ? r->value : "");
        frontPanelFit(text, sizeof(text), words, FOLDER_RIGHT - x, ptrFontZurichBoldChars, ptrFontZurichBold);
        if (i == cursor)
        {
            textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            DL = microcode_constructor_related_to_menus(DL, FOLDER_LEFT, ty - 1, FOLDER_LEFT + 2 + tw + 3, ty + 0xe, 50);
            frontFolderCrossRest(FOLDER_LEFT + 2 + tw + 3, FOLDER_RIGHT, ty + 7);
        }
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
    }
    if (turns)
    {
        /* the page and its arrows, beside the line above the foot's */
        if (scroll > 0) DL = frontScrollArrow(DL, FOLDER_RIGHT - 0x3e, foot - 3, 0);
        if (scroll + shown < count - pinned) DL = frontScrollArrow(DL, FOLDER_RIGHT - 0xd, foot - 3, 1);
        DL = frontPageLabel(DL, FOLDER_RIGHT - 0x25, foot, scroll / shown, (count - pinned + shown - 1) / shown);
    }
    {
        /* the games shown, once a change (test_games_table.py) */
        static s32 s_loggedFor[MAX_PLAYER_COUNT][4];
        s32 *const s_logged = s_loggedFor[s_folderSlot];
        const s32 now[4] = { scroll, count - pinned, wide[0], shown };

        if (now[1] > 0 && (now[0] != s_logged[0] || now[1] != s_logged[1] || now[2] != s_logged[2] || now[3] != s_logged[3]))
        {
            s32 n = 0;

            for (c = 0; c < cols; c++) n += snprintf(text + n, sizeof(text) - n, " %d", left[c]);
            sysLogPrintf(LOG_NOTE, "folder: table rows %d to %d of %d, page %d of %d, under %d; columns at%s to %d", scroll + 1,
                         scroll + shown < count - pinned ? scroll + shown : count - pinned, count - pinned, scroll / shown + 1,
                         (count - pinned + shown - 1) / shown, pinned, text, left[cols - 1] + wide[cols - 1]);
        }
        for (c = 0; c < 4; c++) s_logged[c] = now[c];
    }
    if (s_folderAbove[0]) DL = frontFolderFootLine(DL, s_folderAbove, foot, turns ? FOLDER_RIGHT - 0x50 : FOLDER_RIGHT);
    if (info != NULL && info[0]) DL = frontFolderFootLine(DL, info, FOLDER_FOOT_Y, FOLDER_RIGHT);
    s_folderAbove[0] = '\0';
    s_folderInfoRight = 0;
    s_folderUnnumbered = 0;
    s_folderRowsRight = 0;
    return frontFolderTabsEnd(DL, start, start != NULL && cursor == count, startdim);
}

/*
 * Multiplayer's first page (gevr_online.c), as GE32's and the mode select's
 * (constructor_menu06_modesel): big numbered rows beside the folder's
 * paper-clipped Bond photo (the wallet's SW_PHOTOBOND, shown by
 * interface_menu0E_mpoptions), "1." at 0x96, the row's words at 0xAA, the
 * band around the words; a dim row at 0x70. The mode select's rows (0x20
 * apart from 0xDC) move up to 0x1C apart from 0xCC, under the photo, so the
 * info line keeps the folder's foot, as its other pages'. The pointer's hits
 * are the rows' (FRONT_HIT_ROW + i) and the PREVIOUS tab.
 */
#define FIRSTPAGE_NUM_X 0x96
#define FIRSTPAGE_TEXT_X 0xAA
#define FIRSTPAGE_TOP 0xCC
#define FIRSTPAGE_PITCH 0x1C
Gfx *frontFolderFirstPageDraw(Gfx *DL, const FrontOptionRow *rows, s32 count, s32 cursor, const char *info)
{
    char text[96];
    char num[8];
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;

    if (count > 3) count = 3;   /* the page holds three, as the mode select */
    frontPanelHitsBegin(0);
    for (i = 0; i < count; i++)
    {
        const s32 ty = FIRSTPAGE_TOP + i * FIRSTPAGE_PITCH;
        const s32 alpha = rows[i].dim ? 0x70 : 0xFF;

        frontPanelHit(FRONT_HIT_ROW + i, FIRSTPAGE_NUM_X - 4, ty - 6, FOLDER_RIGHT, ty + FIRSTPAGE_PITCH - 6);
        frontPanelFit(text, sizeof(text), rows[i].label, FOLDER_RIGHT - FIRSTPAGE_TEXT_X, ptrFontZurichBoldChars, ptrFontZurichBold);
        if (i == cursor)
        {
            /* the mode select's band: 0x94 to past the words, 0x10 high */
            textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
            DL = microcode_constructor_related_to_menus(DL, FIRSTPAGE_NUM_X - 2, ty - 2, FIRSTPAGE_TEXT_X + tw + 5, ty + 0xE, 0x32);
            frontFolderCrossRest(FIRSTPAGE_TEXT_X + tw + 5, FOLDER_RIGHT, ty + 6);
        }
        snprintf(num, sizeof(num), "%d.", i + 1);
        x = FIRSTPAGE_NUM_X;
        y = ty;
        DL = frontPrintText(DL, &x, &y, (s8 *)num, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
        x = FIRSTPAGE_TEXT_X;
        y = ty;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, alpha, viGetX(), viGetY(), 0, 0);
    }
    if (info != NULL && info[0])
    {
        /* the folder's foot, centred, as its other pages' */
        DL = frontFolderFootLine(DL, info, FOLDER_FOOT_Y, FOLDER_RIGHT);
    }
    s_folderInfoRight = 0;
    s_folderUnnumbered = 0;
    return frontFolderTabsEnd(DL, NULL, 0, 0);
}

/* the folder's tabs (START when start is given, PREVIOUS), then the pointer's crosshair on top */
static Gfx *frontFolderTabsEnd(Gfx *DL, const char *start, s32 startlit, s32 startdim)
{
    char word[32];
    const s32 slot = s_folderSlot;
    const s32 pointing = s_panelPointing[slot] && s_panelPointX[slot] > TABS_LEFT_EDGE && s_panelPointX[slot] < viGetX();

    if (s_lookViewHit)
    {
        /* the FACE page's figure: a press there turns it (frontLookPreviewInput), not the row's A */
        frontPanelHit(FRONT_HIT_VIEW, s_lookViewBox[0], s_lookViewBox[1], s_lookViewBox[2], s_lookViewBox[3]);
        s_lookViewHit = 0;
    }
    if (start != NULL)
    {
        /* "KEEP WATCHING|WATCH": the first form the tab has the length for, the last whatever it is */
        s32 long_;
        s32 th = 0;

        setTextSpacingInverted(TRUE);
        do
        {
            const char *bar = strchr(start, '|');

            snprintf(word, sizeof(word), "%.*s", bar != NULL ? (int)(bar - start) : (int)strlen(start), start);
            start = bar != NULL ? bar + 1 : NULL;
            long_ = 0;
            textMeasure(&th, &long_, word, ptrFontBankGothicChars, ptrFontBankGothic, 0);
        } while (start != NULL && long_ > STARTTAB_TEXT_BOTTOM - STARTTAB_TEXT_TOP + 8);
        setTextSpacingInverted(FALSE);
        frontPanelHit(FRONT_HIT_OK, (s32)TABS_LEFT_EDGE, (s32)STARTTAB_TAB_TOP, viGetX(), (s32)STARTTAB_TAB_BOTTOM);
        DL = frontTabWord(DL, word, STARTTAB_TEXT_TOP, STARTTAB_TEXT_BOTTOM,
                          startlit || (pointing && s_panelPointY[slot] <= STARTTAB_TAB_BOTTOM), startdim ? 0x70 : 0xFF);
    }
    frontPanelHit(FRONT_HIT_BACK, (s32)TABS_LEFT_EDGE, (s32)PREVTAB_TAB_TOP, viGetX(), viGetY());
    DL = frontTabWord(DL, (char *)langGet(getStringID(LTITLE, TITLE_STR_06_PREVIOUS)), PREVTAB_TEXT_TOP, PREVTAB_TEXT_BOTTOM,
                      pointing && s_panelPointY[slot] > PREVTAB_TAB_TOP, 0xFF);
    if (startlit)
    {
        s_crossRest[0] = (s32)NEXTTAB_CURSOR_HPOS;   /* as the folder's own pages rest it on their tab */
        s_crossRest[1] = (s32)STARTTAB_TAB_BOTTOM - 10;
    }
    s_panelHitSlot = -1;   /* the screen's places are noted */
    if (current_menu != MENU_MP_LOBBY && !gevrOnlineFolderPoints()) s_crossRest[0] = -1;   /* the photo's page: the stick moves the picture */
    return frontCrosshairDraw(DL, slot, 0, 0, viGetX(), viGetY());
}

/*
 * Select Handicap and Select Teams on the folder (a player's page of the pre-match lobby),
 * what frontHandicapDraw and frontTeamSelectDraw show in a match's view: the players and
 * their health in a table, the cursor's between its arrows; the two sides beside each
 * other as tables under their own colours, their open places, and those on neither below.
 * START is OK. The pointer's places have those screens' ids (FRONT_HIT_*).
 */
Gfx *frontFolderHandicapDraw(Gfx *DL, const FrontHandicapEntry *e, s32 count, s32 cursor, const char *note)
{
    static const FrontTableHead head = { { "Player", "Health", "Set by" }, 3, 3, 1 };
    static char health[MAX_PLAYER_COUNT][48];
    FrontOptionRow rows[MAX_PLAYER_COUNT];
    FrontTableRow cells[MAX_PLAYER_COUNT];
    s32 i;

    if (count > MAX_PLAYER_COUNT) count = MAX_PLAYER_COUNT;
    memset(cells, 0, sizeof(cells));
    for (i = 0; i < count; i++)
    {
        snprintf(health[i], sizeof(health[i]), i == cursor && e[i].editable ? "< %s >" : "%s", e[i].label);
        rows[i].label = e[i].name;
        rows[i].value = NULL;
        rows[i].dim = !e[i].editable;
        rows[i].more = 0;
        cells[i].cell[0] = e[i].name;
        cells[i].cell[1] = health[i];
        cells[i].cell[2] = e[i].match ? "The match" : e[i].host ? "The host" : e[i].me ? "You" : "The player";
    }
    return frontFolderTableDraw(DL, (char *)langGet(getStringID(LTITLE, TITLE_STR_86_SELECTHANDICAP)), &head, rows, cells, count, 0,
                                cursor, "OK", cursor < 0 || cursor >= count || !e[cursor].editable, note);
}

#define FOLDER_TEAM_GAP 8
Gfx *frontFolderTeamsDraw(Gfx *DL, const FrontTeamEntry *e, s32 count, s32 pick, s32 cap_red, s32 cap_blue, const char *note)
{
    /* red, blue, neither: the band over each side's names */
    static const u32 bands[3] = { 0x8C1A16F4, 0x1A2C80F4, FOLDER_TABLE_BAND };
    const s32 top = FOLDER_ROWS_Y - FOLDER_LIFT;
    const s32 colw = (FOLDER_TABLE_RIGHT - FOLDER_TABLE_LEFT - FOLDER_TEAM_GAP) / 2;
    const s32 blink = (s_panelBlink[s_folderSlot] = (s_panelBlink[s_folderSlot] + 1) % 20) < 10;
    const char *list[MAX_PLAYER_COUNT];
    char text[64];
    s32 caps[3];
    s32 on[3] = { 0, 0, 0 };
    s32 lines;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;
    s32 t;

    if (count > MAX_PLAYER_COUNT) count = MAX_PLAYER_COUNT;
    for (i = 0; i < count; i++)
    {
        const s32 team = e[i].me ? pick : e[i].team;

        list[i] = e[i].name;
        on[team == 0 || team == 1 ? team : 2]++;
    }
    caps[0] = cap_red;
    caps[1] = cap_blue;
    caps[2] = 0;
    frontPanelHitsBegin(s_folderSlot);
    x = FOLDER_LEFT;
    y = FOLDER_TITLE_Y - FOLDER_TITLE_LIFT;
    DL = frontPrintText(DL, &x, &y, (s8 *)langGet(getStringID(LTITLE, TITLE_STR_88_SELECTTEAMS)), ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF,
                        viGetX(), viGetY(), 0, 0);
    frontPanelFitNames(s_teamNames, list, count, colw - 14, ptrFontZurichBoldChars, ptrFontZurichBold);
    lines = caps[0] > caps[1] ? caps[0] : caps[1];
    for (t = 0; t < 2; t++) if (on[t] > lines) lines = on[t];
    if (lines > 5) lines = 5;
    for (t = 0; t < 3; t++)
    {
        /* the two sides at the top, an equal height; neither under them, across the paper, two to a line */
        const s32 across = t == 2;
        const s32 l = FOLDER_TABLE_LEFT + (t == 1 ? colw + FOLDER_TEAM_GAP : 0);
        const s32 r = across ? FOLDER_TABLE_RIGHT : l + colw;
        const s32 ty = across ? top + (lines + 1) * FOLDER_TABLE_PITCH + FOLDER_TEAM_GAP : top;
        const s32 rows = across ? (on[2] + 1) / 2 : lines;
        const s32 lit = t == (pick == 0 || pick == 1 ? pick : 2);
        s32 shown = 0;
        s32 pass;

        if (across && on[2] == 0 && pick != 2) continue;
        frontPanelHit(FRONT_HIT_TEAM + t, l, ty - 1, r, ty + (rows + 1) * FOLDER_TABLE_PITCH - 1);
        DL = microcode_constructor_related_to_menus(DL, l, ty - 1, r, ty + FOLDER_TABLE_PITCH - 1, bands[t]);
        if (across) snprintf(text, sizeof(text), "%s", "On neither side");
        else snprintf(text, sizeof(text), "%s", (char *)langGet(getStringID(LTITLE, t == 0 ? TITLE_STR_89_RED : TITLE_STR_90_BLUE)));
        x = l + 4;
        y = ty + 2;
        DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontBankGothicChars, ptrFontBankGothic, FOLDER_TABLE_HEAD, viGetX(), viGetY(), 0, 0);
        if (!across)
        {
            snprintf(text, sizeof(text), "%d/%d", (int)on[t], (int)caps[t]);
            textMeasure(&th, &tw, text, ptrFontBankGothicChars, ptrFontBankGothic, 0);
            x = r - 4 - tw;
            y = ty + 2;
            DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontBankGothicChars, ptrFontBankGothic, FOLDER_TABLE_HEAD, viGetX(), viGetY(), 0, 0);
        }
        if (rows > 0) DL = microcode_constructor_related_to_menus(DL, l, ty + FOLDER_TABLE_PITCH - 1, r, ty + (rows + 1) * FOLDER_TABLE_PITCH - 1, FOLDER_TABLE_SHEET);
        if (lit)
        {
            /* the crosshair rests on the side being chosen */
            s_crossRest[0] = r - 10;
            s_crossRest[1] = ty + 8;
        }
        /* the player at this screen, then the other players, then the bots: the player is never cut */
        for (pass = 0; pass < 3; pass++)
        {
            for (i = 0; i < count; i++)
            {
                const s32 team = e[i].me ? pick : e[i].team;
                const s32 moving = e[i].me && pick != e[i].team;

                if ((team == 0 || team == 1 ? team : 2) != t || pass != (e[i].me ? 0 : e[i].bot ? 2 : 1)) continue;
                if (shown >= (across ? rows * 2 : rows)) continue;
                x = l + 4 + (across ? (shown & 1) * (colw + FOLDER_TEAM_GAP) : 0);
                y = ty + (1 + (across ? shown / 2 : shown)) * FOLDER_TABLE_PITCH;
                if (e[i].me) DL = microcode_constructor_related_to_menus(DL, x - 4, y - 1, x - 4 + colw, y + FOLDER_TABLE_PITCH - 1, FOLDER_TABLE_LIT);
                shown++;
                if (moving && !blink) continue;   /* the choice blinks until it is theirs, as GoldenEye's changing team */
                snprintf(text, sizeof(text), "%s%s", s_teamNames[i], moving || e[i].next ? " *" : "");
                DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
            }
        }
        for (; !across && shown < rows && shown < caps[t]; shown++)
        {
            x = l + 4;
            y = ty + (1 + shown) * FOLDER_TABLE_PITCH;
            DL = frontPrintText(DL, &x, &y, (s8 *)"Open", ptrFontZurichBoldChars, ptrFontZurichBold, 0x60, viGetX(), viGetY(), 0, 0);
        }
    }
    if (note != NULL && note[0]) DL = frontFolderFootLine(DL, note, FOLDER_FOOT_Y, FOLDER_RIGHT);
    return frontFolderTabsEnd(DL, "OK", 0, 0);
}

/* every character's portrait into the texture cache (the four parts each, as
 * init_menu0f_mpcharsel loads them), and the "?" one: the FACE page's grids
 * draw any of them */
void frontFolderPortraitsLoad(void)
{
    s32 i;

    for (i = 0; i < (gevrMpCharRows + 1) * 4; i++)
    {
        const s32 photo = (i >> 2) < gevrMpCharRows ? mp_chr_setup[i >> 2].select_photo : IMG_MPC_RANDOM;
        const s32 image = photo * 4 + (i & 3);

        if (mpcharselimages[image].index < (u32)(MAX_TEXTURES - 1)) texLoadFromTextureNum(mpcharselimages[image].index, 0);
    }
}

void draw_textured_rectangle(Gfx **gdlptr, f32 *position, f32 *size, s32 width, s32 height, s32 flipXY, s32 flipX, s32 flipY);
/*
 * A picture gevr_photo.c keeps (which: 0..3 a seat's photos, the front on the
 * left half; GEVR_PHOTO_STANDIN_LINEUP the line-up's picture) over l..r x t..b,
 * screen pixels, its u0..u1 x v0..v1 (0..1; beyond them its edges), shade
 * 0..255. fast3d draws the picture in place of a 16x16 stand-in
 * (gevrPhotoPicture; a changed picture is a new upload there).
 */
Gfx *frontPhotoDraw(Gfx *DL, s32 which, s32 l, s32 t, s32 r, s32 b, f32 u0, f32 v0, f32 u1, f32 v1, s32 shade)
{
    const void *standin = gevrPhotoStandin(which);

    if (r <= l || b <= t || which < 0 || which > GEVR_PHOTO_STANDIN_LINEUP) return DL;
    gDPPipeSync(DL++);
    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetTexturePersp(DL++, G_TP_NONE);
    gDPSetTextureFilter(DL++, G_TF_BILERP);
    gDPSetTextureLUT(DL++, G_TT_NONE);
    gDPSetEnvColor(DL++, shade, shade, shade, 0xFF);
    gDPSetCombineLERP(DL++, TEXEL0, 0, ENVIRONMENT, 0, 0, 0, 0, ENVIRONMENT, TEXEL0, 0, ENVIRONMENT, 0, 0, 0, 0, ENVIRONMENT);
    gDPLoadTextureBlock(DL++, standin, G_IM_FMT_I, G_IM_SIZ_8b, 16, 16, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    /* s, t: 10.5 texels of the 16 the stand-in has; their steps 5.10 a pixel */
    gSPTextureRectangle(DL++, l << 2, t << 2, r << 2, b << 2, G_TX_RENDERTILE, (s32)(u0 * 16 * 32), (s32)(v0 * 16 * 32),
                        (s32)((u1 - u0) * 16 * 1024 / (r - l)), (s32)((v1 - v0) * 16 * 1024 / (b - t)));
    return microcode_constructor(DL);   /* the text's own combiner back */
}

/* chr's portrait (its four parts, top left first) over l..l+w x t..t+h, screen pixels, shade 0..255;
 * -1, GoldenEye's "?" one (IMG_MPC_RANDOM); -2 - seat, that seat's front photo
 * (its middle, a portrait's 3:4), or the "?" while it has none */
static Gfx *frontFolderPortrait(Gfx *DL, s32 chr, s32 l, s32 t, s32 w, s32 h, s32 shade)
{
    struct sImageTableEntry *simage;
    s32 q;

    if (chr >= gevrMpCharRows) return DL;
    if (chr <= -2)
    {
        const s32 seat = -2 - chr;

        if (gevrPhotoHas(seat, GEVR_PHOTO_FRONT))
            return frontPhotoDraw(DL, seat, l, t, l + w, t + h, 1.0f / 16, 0.0f, 7.0f / 16, 1.0f, shade);
        chr = -1;
    }
    simage = &mpcharselimages[(chr < 0 ? IMG_MPC_RANDOM : mp_chr_setup[chr].select_photo) * 4];
    for (q = 0; q < 4; q++)
    {
        f32 xy[2];
        f32 half[2];

        half[0] = w * 0.25f;
        half[1] = h * 0.25f;
        xy[0] = l + half[0] * ((q & 1) ? 3 : 1);
        xy[1] = t + half[1] * ((q & 2) ? 3 : 1);
        texSelect(&DL, simage + q, 4, 0, 0);
        /* the portraits are intensity textures: as display_image_at_position draws them their
         * darks are see-through (the texel is the alpha). The shade is the colour, opaque */
        gDPSetEnvColor(DL++, shade, shade, shade, 0xFF);
        gDPSetCombineLERP(DL++, TEXEL0, 0, ENVIRONMENT, 0, 0, 0, 0, ENVIRONMENT, TEXEL0, 0, ENVIRONMENT, 0, 0, 0, 0, ENVIRONMENT);
        draw_textured_rectangle(&DL, xy, half, simage[q].width, simage[q].height, 0, 0, 1);
    }
    return microcode_constructor(DL);   /* the text's own combiner back: the labels after the grid draw on clear paper */
}

/*
 * A page of portraits on the folder's paper, GE32's HEAD and OUTFIT pages: the
 * title, eight by three portraits a page (the cursor's page), the cursor's
 * bright with a band under the one chosen, then the pointed one's name and
 * "More 1/2" (pointed at: the next page) on the info line. chrs[i] is the
 * character whose portrait pictures entry i; one below 0 is GoldenEye's "?"
 * (the first, the player's Custom one, until a photo is theirs: 6b).
 */
#define FOLDER_GRID_COLS 8
#define FOLDER_GRID_ROWS 3
Gfx *frontFolderGridDraw(Gfx *DL, const char *title, const s16 *chrs, s32 count, s32 cursor, s32 chosen,
                         const char *label)
{
    const s32 per = FOLDER_GRID_COLS * FOLDER_GRID_ROWS;
    const s32 pitchx = (FOLDER_RIGHT - FOLDER_LEFT) / FOLDER_GRID_COLS;
    const s32 w = pitchx - 7;
    const s32 h = w * 4 / 3;
    const s32 pitchy = h + 9;
    char text[64];
    s32 page;
    s32 pages;
    s32 th;
    s32 tw;
    s32 x;
    s32 y;
    s32 i;

    if (count <= 0) count = 1;
    if (cursor < 0 || cursor >= count) cursor = 0;
    page = cursor / per;
    pages = (count + per - 1) / per;
    frontPanelHitsBegin(0);
    x = FOLDER_LEFT;
    y = FOLDER_TITLE_Y;
    DL = frontPrintText(DL, &x, &y, (s8 *)title, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    for (i = page * per; i < count && i < (page + 1) * per; i++)
    {
        const s32 col = (i - page * per) % FOLDER_GRID_COLS;
        const s32 row = (i - page * per) / FOLDER_GRID_COLS;
        const s32 l = FOLDER_LEFT + col * pitchx + 3;
        const s32 t = FOLDER_ROWS_Y + row * pitchy;

        frontPanelHit(FRONT_HIT_ROW + i, l - 3, t - 3, l + w + 3, t + h + 3);
        if (i == chosen) DL = microcode_constructor_related_to_menus(DL, l - 2, t + h + 2, l + w + 2, t + h + 5, 50);
        if (i == cursor)
        {
            s_crossRest[0] = l + w - 4;   /* the portrait's lower corner, off the face */
            s_crossRest[1] = t + h - 4;
        }
        DL = frontFolderPortrait(DL, chrs[i], l, t, w, h, i == cursor ? 0xFF : 0x90);
    }

    /* the pointed one's name; the pages */
    frontPanelFit(text, sizeof(text), label, (FOLDER_RIGHT - FOLDER_LEFT) * 2 / 3, ptrFontZurichBoldChars, ptrFontZurichBold);
    x = FOLDER_LEFT + 2;
    y = FOLDER_FOOT_Y - 4;
    DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    snprintf(text, sizeof(text), "More  %d/%d", page + 1, pages);
    textMeasure(&th, &tw, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = FOLDER_RIGHT - tw - 2;
    y = FOLDER_FOOT_Y - 4;
    if (pages > 1) frontPanelHit(FRONT_HIT_DOWN, x - 3, y - 3, FOLDER_RIGHT, y + 0x10);
    DL = frontPrintText(DL, &x, &y, (s8 *)text, ptrFontZurichBoldChars, ptrFontZurichBold, pages > 1 ? 0xFF : 0x70,
                        viGetX(), viGetY(), 0, 0);
    return frontFolderTabsEnd(DL, NULL, 0, 0);
}

/*
 * The FACE page's 3D preview: the look's body and head standing idle (unarmed) and
 * turning slowly in a box on the folder. The models load as the cast screen
 * loads its actor (init_menu18_displaycast), into their own buffer, and draw
 * as title.c's Bond does, joints sorted, on a depth of its own.
 */
void modelGetAxisExtents(Model *model, f32 *max, f32 *min, s32 axis);   /* chrprop.c */
#define LOOK_PREVIEW_TEXTURE_BYTES GEVR_CAST_TEXTURE_BYTES
#define LOOK_PREVIEW_MODEL_BYTES   0xC0000
#define LOOK_PREVIEW_EYE_Y         141.0f   /* the camera's height over the model's root (its feet): GE32's framing, */
#define LOOK_PREVIEW_DIST          176.0f   /* the head's top to the hips in the box's height (30 degrees) */
#define LOOK_PREVIEW_TOP_Y         186.0f   /* where those were set: Bond's bounding boxes' top (his hair's) over his feet, measured */
#define LOOK_PREVIEW_ROOM          3.0f     /* and over it, so no figure's hair touches the box's top (the boxes are rough) */
/* GE32's figure stands turned three quarters to the folder's right: the player's turn
 * (s_lookPreviewTurn, what the page logs) is from there */
#define LOOK_PREVIEW_POSE_TURN     (35.0f * (M_PI_F / 180.0f))
#define LOOK_PREVIEW_REST_FRAME    155.0f   /* ANIM_holster_one_handed_weapon_and_adjust_suit, 161 frames */
static u8 *s_lookPreviewBuf;
static Model *s_lookPreview;
static s32 s_lookPreviewKey = -1;
static f32 s_lookPreviewTurn;      /* the player's turn of it, radians: 0 faces them */
/* where the animation stands the root (its height), kept from draw to draw: the idle's
 * every loop blends the height in again from what the root had (model.c
 * sub_GAME_7F06D490's unk84), from the floor if the draw had put it there */
static f32 s_lookPreviewRootY;
static s32 s_lookPreviewDraws;     /* since the model was loaded: settled after a second */
static s32 s_lookDrag;             /* a press on the figure held: the pointer turns it */
static f32 s_lookDragX;
static s32 s_lookTurning;
/* the line-up's: held still at s_lookHoldTurn (degrees from facing the player), the head framed */
static s32 s_lookHold;
static f32 s_lookHoldTurn;
static s32 s_lookHoldLogged = -1000;
static f32 s_lookHeadY = 160.0f;   /* the highest joint's height (the head's), from the draw before */
#define LOOK_HOLD_DIST 110.0f      /* the camera from the head: the head and the shoulders in a narrow box */

/* the figure's turn as it is drawn */
static f32 frontLookPreviewYaw(void)
{
    return s_lookHold ? s_lookHoldTurn * (M_PI_F / 180.0f) : s_lookPreviewTurn + LOOK_PREVIEW_POSE_TURN;
}

void frontLookPreviewHold(s32 on, f32 degrees)
{
    s_lookHold = on;
    s_lookHoldTurn = degrees;
    if (!on) s_lookHoldLogged = -1000;
}

static void frontLookPreviewRelease(void)
{
    if (s_lookPreview != NULL) clear_aircraft_model_obj(s_lookPreview);
    s_lookPreview = NULL;
    s_lookPreviewKey = -1;
}

/* off the FACE pages: the model let go, and the next visit faces the player again */
void frontLookPreviewFree(void)
{
    frontLookPreviewRelease();
    s_lookPreviewTurn = 0.0f;
    s_lookDrag = 0;
    s_lookTurning = 0;
    frontLookPreviewHold(0, 0.0f);
}

/*
 * The FACE page's tick: the player turns the figure. It stands still facing
 * them; L and R (pads' shoulders, the keyboard's F and the right mouse
 * button, a headset's grip and trigger) turn it while held, and a press on it
 * dragged sideways turns it with the pointer (a mouse, a finger, the laser).
 * Neither does anything else on the page: the d-pad, the C buttons and the
 * stick step the rows, A chooses. A turn ends logged in degrees.
 */
void frontLookPreviewInput(void)
{
    const f32 was = s_lookPreviewTurn;
    const u16 held = joyGetButtons(PLAYER_1, L_TRIG | R_TRIG);
    s32 turning;

    if (held & R_TRIG) s_lookPreviewTurn += 0.06f;
    if (held & L_TRIG) s_lookPreviewTurn -= 0.06f;
    if (s_panelPointing[0] && joyGetButtons(PLAYER_1, A_BUTTON | Z_TRIG))
    {
        if (s_lookDrag) s_lookPreviewTurn += (s_panelPointX[0] - s_lookDragX) * 0.035f;
        else if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG)
                 && s_panelPointX[0] >= s_lookViewBox[0] && s_panelPointX[0] < s_lookViewBox[2]
                 && s_panelPointY[0] >= s_lookViewBox[1] && s_panelPointY[0] < s_lookViewBox[3])
        {
            s_lookDrag = 1;
        }
        s_lookDragX = s_panelPointX[0];
    }
    else s_lookDrag = 0;
    while (s_lookPreviewTurn >= M_TAU_F) s_lookPreviewTurn -= M_TAU_F;
    while (s_lookPreviewTurn < 0.0f) s_lookPreviewTurn += M_TAU_F;
    turning = s_lookPreviewTurn != was || s_lookDrag;
    if (s_lookTurning && !turning)
        sysLogPrintf(LOG_NOTE, "face: preview turned to %d degrees", (s32)(s_lookPreviewTurn * (180.0f / M_PI_F) + 0.5f));
    s_lookTurning = turning;
}

/*
 * The FACE page's line-up (GE32's LINE UP FRONT / LINE UP SIDE): the box shows the
 * cut as its fit takes it (gevrPhotoLineupLive's view: a dark checkerboard where
 * the picture is not), with the face's oval (what the head takes) and the points'
 * crosses: where the fit puts the eyes, nose and mouth (the ear, nose tip and chin),
 * or while marking, the ones placed and the cross for the next.
 *
 * Not marking, the stick, the d-pad and a drag inside the box move the picture; R
 * zooms in, L out (Size). Marking (Mark points), a click (a mouse, a finger, the
 * laser) on the box places the point there; a pad moves the white cross with the
 * stick or the d-pad and A places it.
 */
static s32 s_lineDrag;
static s32 s_lineDragX;
static s32 s_lineDragY;
static f32 s_markCursor[2] = { 0.5f, 0.5f };   /* the pad's cross, 0..1 of the box */
static s32 s_markBlink;

static s32 frontPhotoInBox(f32 x, f32 y)
{
    return x >= s_lookViewBox[0] && x < s_lookViewBox[2] && y >= s_lookViewBox[1] && y < s_lookViewBox[3];
}

s32 frontPhotoLineupInput(s32 marking, f32 *u, f32 *v)
{
    const s8 sx = joyGetStickX(PLAYER_1);
    const s8 sy = joyGetStickY(PLAYER_1);
    const u16 held = joyGetButtons(PLAYER_1, U_JPAD | D_JPAD | L_JPAD | R_JPAD | L_TRIG | R_TRIG);
    const f32 boxw = (f32)(s_lookViewBox[2] - s_lookViewBox[0] > 0 ? s_lookViewBox[2] - s_lookViewBox[0] : 1);
    const f32 boxh = (f32)(s_lookViewBox[3] - s_lookViewBox[1] > 0 ? s_lookViewBox[3] - s_lookViewBox[1] : 1);
    f32 dx = 0.0f;
    f32 dy = 0.0f;

    if (sx > 8 || sx < -8) dx += sx * (0.012f / 80.0f);
    if (sy > 8 || sy < -8) dy -= sy * (0.012f / 80.0f);   /* up is up */
    if (held & R_JPAD) dx += 0.006f;
    if (held & L_JPAD) dx -= 0.006f;
    if (held & D_JPAD) dy += 0.006f;
    if (held & U_JPAD) dy -= 0.006f;
    if (marking)
    {
        /* the cross: the pointer's place over the box, else the pad's */
        const s32 pointed = s_panelPointing[0] && frontPhotoInBox(s_panelPointX[0], s_panelPointY[0]);

        s_lineDrag = 0;
        if (pointed)
        {
            s_markCursor[0] = (s_panelPointX[0] - s_lookViewBox[0]) / boxw;
            s_markCursor[1] = (s_panelPointY[0] - s_lookViewBox[1]) / boxh;
        }
        else
        {
            s_markCursor[0] += dx;
            s_markCursor[1] += dy;
        }
        s_markCursor[0] = s_markCursor[0] < 0.0f ? 0.0f : s_markCursor[0] > 1.0f ? 1.0f : s_markCursor[0];
        s_markCursor[1] = s_markCursor[1] < 0.0f ? 0.0f : s_markCursor[1] > 1.0f ? 1.0f : s_markCursor[1];
        /* A (a click is A): placed where the cross is; a click off the box places nothing */
        if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG) && (pointed || !s_panelPointing[0]))
        {
            *u = s_markCursor[0];
            *v = s_markCursor[1];
            return 1;
        }
        return 0;
    }
    if (held & R_TRIG) gevrPhotoLineupZoom(1.015f);
    if (held & L_TRIG) gevrPhotoLineupZoom(1.0f / 1.015f);
    if (s_panelPointing[0] && joyGetButtons(PLAYER_1, A_BUTTON | Z_TRIG))
    {
        if (s_lineDrag)
        {
            dx += (s_panelPointX[0] - s_lineDragX) / boxw;
            dy += (s_panelPointY[0] - s_lineDragY) / boxh;
        }
        else if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON | Z_TRIG) && frontPhotoInBox(s_panelPointX[0], s_panelPointY[0]))
        {
            s_lineDrag = 1;
        }
        s_lineDragX = s_panelPointX[0];
        s_lineDragY = s_panelPointY[0];
    }
    else s_lineDrag = 0;
    if (dx != 0.0f || dy != 0.0f) gevrPhotoLineupMove(dx, dy);
    return 0;
}

/* a point's cross: a plus, its arms 4 pixels, kept inside the box */
static Gfx *frontPhotoCross(Gfx *DL, s32 l, s32 t, s32 r, s32 b, f32 cu, f32 cv, u32 rgba)
{
    const s32 x = l + (s32)((r - l) * cu);
    const s32 y = t + (s32)((b - t) * cv);

    if (x < l || x >= r || y < t || y >= b) return DL;
    DL = microcode_constructor_related_to_menus(DL, x - 4 < l ? l : x - 4, y, x + 5 > r ? r : x + 5, y + 1, rgba);
    return microcode_constructor_related_to_menus(DL, x, y - 4 < t ? t : y - 4, x + 1, y + 5 > b ? b : y + 5, rgba);
}

/* GE32's: the eyes cyan, the nose yellow, the mouth magenta; the side's ear cyan, nose tip yellow, chin magenta */
static u32 frontPhotoMarkColour(s32 side, s32 i)
{
    static const u32 front[GEVR_PHOTO_MARKS] = { 0x00FFFFFF, 0x00FFFFFF, 0xFFFF00FF, 0xFF00FFFF };
    static const u32 sideColours[GEVR_PHOTO_MARKS_SIDE] = { 0x00FFFFFF, 0xFFFF00FF, 0xFF00FFFF };

    if (i < 0 || i >= gevrPhotoMarkCount(side)) return 0xFFFFFFFF;
    return side ? sideColours[i] : front[i];
}

/* marking: the points before next placed, then the cross for it (-1: not marking) */
Gfx *frontPhotoLineupDraw(Gfx *DL, s32 l, s32 t, s32 r, s32 b, s32 side, s32 next)
{
    const s32 w = r - l;
    const s32 h = b - t;
    GevrPhotoFit fit;
    s32 i;

    if (!gevrPhotoLineupActive()) return DL;
    gevrPhotoLineupLive();   /* the box's view and the head's live photos, as the fit is now */
    s_lookViewBox[0] = l;
    s_lookViewBox[1] = t;
    s_lookViewBox[2] = r;
    s_lookViewBox[3] = b;
    s_lookViewHit = 1;   /* a press on it drags or marks, choosing no row (frontFolderTabsEnd) */
    DL = frontPhotoDraw(DL, GEVR_PHOTO_STANDIN_LINEUP, l, t, r, b, 0.0f, 0.0f, 1.0f, 1.0f, 0xFF);
    /* the frame */
    DL = microcode_constructor_related_to_menus(DL, l - 1, t - 1, r + 1, t, 0x202020FF);
    DL = microcode_constructor_related_to_menus(DL, l - 1, b, r + 1, b + 1, 0x202020FF);
    DL = microcode_constructor_related_to_menus(DL, l - 1, t, l, b, 0x202020FF);
    DL = microcode_constructor_related_to_menus(DL, r, t, r + 1, b, 0x202020FF);
    if (next < 0)
    {
        /* the face's oval in dots (what the head takes, gevr_photohead.c) */
        const f32 rx = side ? GEVR_PHOTO_OVAL_SIDE_RX : GEVR_PHOTO_OVAL_RX;
        const f32 ry = side ? GEVR_PHOTO_OVAL_SIDE_RY : GEVR_PHOTO_OVAL_RY;

        for (i = 0; i < 72; i++)
        {
            const f32 a = i * (M_TAU_F / 72.0f);
            const s32 x = l + (s32)(w * (0.5f + rx * cosf(a)));
            const s32 y = t + (s32)(h * (GEVR_PHOTO_OVAL_CY + ry * sinf(a)));

            DL = microcode_constructor_related_to_menus(DL, x, y, x + 1, y + 1, 0xFFFFFF90);
        }
        /* where the fit puts each point */
        for (i = 0; i < gevrPhotoMarkCount(side); i++)
        {
            f32 cu;
            f32 cv;

            gevrPhotoMarkTarget(side, i, &cu, &cv);
            DL = frontPhotoCross(DL, l, t, r, b, cu, cv, frontPhotoMarkColour(side, i));
        }
        return microcode_constructor(DL);
    }
    /* marking: the points placed, where they are on the picture, and the next one's cross */
    gevrPhotoLineupGetFit(&fit);
    for (i = 0; i < next && i < fit.marks; i++)
    {
        f32 cu;
        f32 cv;

        gevrPhotoLineupPictureToCut(fit.mark[i][0], fit.mark[i][1], &cu, &cv);
        DL = frontPhotoCross(DL, l, t, r, b, cu, cv, frontPhotoMarkColour(side, i));
    }
    /* the next one's: its colour and white by turns, so it reads on any picture */
    s_markBlink++;
    DL = frontPhotoCross(DL, l, t, r, b, s_markCursor[0], s_markCursor[1],
                         (s_markBlink & 16) ? 0xFFFFFFFF : frontPhotoMarkColour(side, next));
    return microcode_constructor(DL);
}

/* a new marking starts its cross in the middle of the box */
void frontPhotoLineupMarkStart(void)
{
    s_markCursor[0] = 0.5f;
    s_markCursor[1] = 0.5f;
}

static void frontLookPreviewLoad(s32 body, s32 head)
{
    struct texpool pool;
    struct coord3d zero = { 0.0f, 0.0f, 0.0f };
    ModelFileHeader *headheader = NULL;
    u8 *at;
    s32 left = LOOK_PREVIEW_MODEL_BYTES;
    s32 size;

    frontLookPreviewRelease();
    if (s_lookPreviewBuf == NULL) s_lookPreviewBuf = malloc(LOOK_PREVIEW_TEXTURE_BYTES + LOOK_PREVIEW_MODEL_BYTES + 64);
    if (s_lookPreviewBuf == NULL) return;
    at = (u8 *)ALIGN64_V1((uintptr_t)s_lookPreviewBuf);
    texInitPool(&pool, at, LOOK_PREVIEW_TEXTURE_BYTES);
    at += LOOK_PREVIEW_TEXTURE_BYTES;
    load_object_fill_header(c_item_entries[body].header, c_item_entries[body].filename, at, left, &pool);
    size = ALIGN64_V2(get_pc_buffer_remaining_value(c_item_entries[body].filename));
    at += size;
    left -= size;
    if (head >= 0 && !c_item_entries[body].hasHead)
    {
        headheader = c_item_entries[head].header;
        load_object_fill_header(headheader, c_item_entries[head].filename, at, left, &pool);
    }
    else head = -1;
    s_lookPreview = setup_chr_instance(body, head, c_item_entries[body].header, headheader, 0);
    if (s_lookPreview == NULL) return;
    s_lookPreviewRootY = 0.0f;
    s_lookPreviewDraws = 0;
    setsuboffset(s_lookPreview, &zero);
    setsubroty(s_lookPreview, frontLookPreviewYaw());
    modelSetAnimPlaySpeed(s_lookPreview, 0.5f, 0);
    /* standing still, arms hanging at the sides, as GE32's FACE figure: the frame where
     * GoldenEye's "adjust the suit" ends at rest, held (speed 0). The unarmed idle
     * held its fists up; the intro's listener keeps a hand at the waist */
    modelSetAnimation(s_lookPreview, animation_table_ptrs1[ANIM_holster_one_handed_weapon_and_adjust_suit], 0,
                      LOOK_PREVIEW_REST_FRAME, 0.0f, 0.0f);
    modelSetAnimLooping(s_lookPreview, 0.0f, 0.0f);
}

/* body and head (gevrLookModels) over l..r x t..b, screen pixels */
static s32 s_lookPreviewPhotos = -1;   /* the seat whose photos the preview wears (gevr_photohead.c), or -1 */

void frontLookPreviewPhotos(s32 seat)
{
    s_lookPreviewPhotos = seat;
}

Gfx *frontLookPreviewDraw(Gfx *DL, s32 body, s32 head, s32 l, s32 t, s32 r, s32 b)
{
    const s32 key = body | (c_item_entries[body].hasHead ? 0xFF : head & 0xFF) << 8;
    const f32 aspect = (f32)(r - l) / (f32)(b - t);
    const s32 boxed = portNativeAspect() > 1.3334f && (gevrLocalViewCount() < 2 || current_menu != MENU_MP_LOBBY) && !gevrBeanFolderStretched();
    ModelRenderData renderdata = cast_renderdata_default;
    ModelHitEntry *entry;
    struct coord3d stand;
    struct coord3d root;
    Light *light;
    Mtx lookatmtx;
    Mtx *proj;
    Mtx *ident;
    Vp *viewport;
    Mtxf view;
    Mtxf copy;
    f32 eyey;
    f32 dist;
    f32 top = 0.0f;
    u16 norm;
    s32 i;

    if (body < 0 || r <= l || b <= t) return DL;
    if (key != s_lookPreviewKey)
    {
        frontLookPreviewLoad(body, head);
        s_lookPreviewKey = key;
        sysLogPrintf(LOG_NOTE, "face: preview body %d, head %d", body, c_item_entries[body].hasHead ? -1 : head);
    }
    if (s_lookPreview == NULL) return DL;
    gevrPhotoHeadPreview(s_lookPreview, s_lookPreviewPhotos);

    if (!s_lookHold)
    {
        /* a drag on it turns it; held still on the line-up, whose box is the photo's */
        s_lookViewBox[0] = l;   /* the folder's pixels, before the pillarbox's mapping below */
        s_lookViewBox[1] = t;
        s_lookViewBox[2] = r;
        s_lookViewBox[3] = b;
        s_lookViewHit = 1;
    }
    /* in place (the idle's steps don't walk it off), at the height it stands */
    stand.x = 0.0f;
    stand.y = s_lookPreviewRootY;
    stand.z = 0.0f;
    setsuboffset(s_lookPreview, &stand);
    setsubroty(s_lookPreview, frontLookPreviewYaw());
    modelTickAnim(s_lookPreview, g_ClockTimer, 1);

    /* the box: its own viewport and projection. A front end pillarboxed on a wide
     * screen (menu_jump_constructor_handler's centre mode) squeezes its 2D draws
     * and vertices into the 4:3 middle, but not a viewport, which stretches over
     * the whole width: with the mode off, the box goes where the paper is drawn
     * (the projection's aspect is the box's own either way) */
    if (boxed)
    {
        const f32 k = (4.0f / 3.0f) / portNativeAspect();
        const f32 mid = viGetX() * 0.5f;

        l = (s32)(mid + (l - mid) * k);
        r = (s32)(mid + (r - mid) * k + 0.999f);
        gSPHudAspectEXT(DL++, GE_HUD_ASPECT_NONE);
    }
    viewport = dynAllocate(sizeof(Vp));
    viewport->vp.vscale[0] = (r - l) * 2;
    viewport->vp.vscale[1] = (b - t) * 2;
    viewport->vp.vscale[2] = G_MAXZ / 2;
    viewport->vp.vscale[3] = 0;
    viewport->vp.vtrans[0] = (l + r) * 2;
    viewport->vp.vtrans[1] = (t + b) * 2;
    viewport->vp.vtrans[2] = G_MAXZ / 2;
    viewport->vp.vtrans[3] = 0;
    proj = dynAllocate(sizeof(Mtx));
    ident = dynAllocate(sizeof(Mtx));
    /* near and far around the figure (the line-up's camera is 110 from the head): the
     * depth below is fine enough there for a Bean head's photos, a hundredth over it */
    guPerspective(proj, &norm, 30.0f, aspect, 40.0f, 1000.0f, 1.0f);
    guTranslate(ident, 0.0f, 0.0f, 0.0f);

    gDPPipeSync(DL++);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, l, t, r, b);
    gSPViewport(DL++, osVirtualToPhysical(viewport));
    gSPPerspNormalize(DL++, norm);
    gSPMatrix(DL++, osVirtualToPhysical(proj), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    gSPMatrix(DL++, osVirtualToPhysical(ident), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    /* on a depth of its own, as the watch's controllers (options.c): drawn with none, a
     * part's far side showed through its near one wherever the list drew it after (owner,
     * 2026-12-10: Baron Samedi's hat through his face, "see through"). The paper behind is
     * drawn without depth, so the clear costs it nothing */
    gDPParam(DL++, 0x7E /* G_CLEAR_DEPTH_EXT */, 0);
    gSPSetGeometryMode(DL++, G_ZBUFFER);
    DL = combiner_bayer_lod_perspective(DL);
    gDPSetCombineMode(DL++, G_CC_SHADE, G_CC_SHADE);
    gDPSetRenderMode(DL++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    light = dynAllocateLights(2);
    guLookAtReflect(&lookatmtx, (LookAt *)light, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
    gSPNumLights(DL++, 1);
    gSPLight(DL++, &gelogolight.l[0], 1);
    gSPLight(DL++, &gelogolight, 2);
    gSPLookAt(DL++, light);

    /* the camera: in front, level with the chest, the whole figure in the box */
    modelSetDistanceDisabled(1);
    sub_GAME_7F073FC8(0);
    subcalcpos(s_lookPreview);
    getsuboffset(s_lookPreview, &root);   /* where the animation stands the figure: the camera on it */
    if (s_lookPreviewDraws < 60) s_lookPreviewDraws++;
    else if (fabsf(root.y - s_lookPreviewRootY) > 4.0f)   /* settled, it doesn't bob (test_face_photo_bean) */
        sysLogPrintf(LOG_NOTE, "face: preview root jumped from %.1f to %.1f", s_lookPreviewRootY, root.y);
    s_lookPreviewRootY = root.y;
    /* the line-up's: level with the head, close (the photo on it is what it is for) */
    eyey = s_lookHold ? s_lookHeadY + 6.0f : LOOK_PREVIEW_EYE_Y;
    dist = s_lookHold ? LOOK_HOLD_DIST : LOOK_PREVIEW_DIST;
    matrix_4x4_set_lookat_target(&view, root.x, eyey, root.z + dist, root.x, eyey, root.z, 0.0f, 1.0f, 0.0f);
    renderdata.basemtx = &view;
    renderdata.mtxlist = dynAllocate(s_lookPreview->obj->numMatrices << 6);
    subcalcmatrices(&renderdata, s_lookPreview);
    /* framed on the figure's own height (owner, 2026-12-10: Jaws's head cut off): the camera
     * looks level, so a height is its y in the view plus the camera's, and raising the camera
     * lowers the figure by as much. The top of its bounding boxes (the hit boxes chrprop.c
     * measures a guard by, hair and hats in them) goes where Bond's stands at GE32's framing
     * (LOOK_PREVIEW_TOP_Y); the line-up's eye is level with the highest joint (the head's) */
    for (i = 0; i < s_lookPreview->obj->numMatrices; i++)
    {
        const f32 y = ((Mtxf *)s_lookPreview->render_pos)[i].m[3][1] + eyey;

        if (i == 0 || y > top) top = y;
    }
    if (s_lookPreview->obj->numMatrices > 0)
    {
        f32 boxtop = top - eyey;
        f32 boxlow = 0.0f;
        f32 want;

        modelGetAxisExtents(s_lookPreview, &boxtop, &boxlow, 1);
        boxtop = (boxtop > boxlow ? boxtop : boxlow) + eyey;
        want = s_lookHold ? top + 6.0f : boxtop + LOOK_PREVIEW_ROOM - (LOOK_PREVIEW_TOP_Y - LOOK_PREVIEW_EYE_Y);

        for (i = 0; i < s_lookPreview->obj->numMatrices; i++) ((Mtxf *)s_lookPreview->render_pos)[i].m[3][1] -= want - eyey;
        if (s_lookPreviewDraws == 2) sysLogPrintf(LOG_NOTE, "face: preview head at %d, its top at %d, the camera at %d", (s32)top, (s32)boxtop, (s32)want);
        s_lookHeadY = top;
        eyey = want;
    }
    entry = sub_GAME_7F06B120(NULL, s_lookPreview);
    sub_GAME_7F06B29C(entry);
    entry = sub_GAME_7F06BB28(entry);
    renderdata.PropType = 7;
    renderdata.zbufferenabled = TRUE;
    renderdata.gdl = DL;
    renderdata.flags = 1;
    drawjointlist(&renderdata, entry);
    renderdata.flags = 2;
    drawjointlist(&renderdata, entry);
    DL = renderdata.gdl;
    gSPClearGeometryMode(DL++, G_ZBUFFER);   /* the folder's text and tabs after it draw as before */
    modelSetDistanceDisabled(0);
    sub_GAME_7F06B248(entry);
    for (i = 0; i < s_lookPreview->obj->numMatrices; i++)
    {
        matrix_4x4_copy((Mtxf *)&((s8 *)s_lookPreview->render_pos)[i * sizeof(Mtxf)], &copy);
        matrix_4x4_f32_to_s32(&copy, &((Mtxf *)s_lookPreview->render_pos)[i]);
    }
    if (s_lookHold && (s32)s_lookHoldTurn != s_lookHoldLogged)
    {
        s_lookHoldLogged = (s32)s_lookHoldTurn;
        sysLogPrintf(LOG_NOTE, "face: preview held at %d degrees, the head framed at %d", s_lookHoldLogged, (s32)s_lookHeadY);
    }

    /* the screen's whole viewport back, and the text's state */
    viewport = dynAllocate(sizeof(Vp));
    viewport->vp.vscale[0] = viewport->vp.vtrans[0] = viGetX() * 2;
    viewport->vp.vscale[1] = viewport->vp.vtrans[1] = viGetY() * 2;
    viewport->vp.vscale[2] = viewport->vp.vtrans[2] = G_MAXZ / 2;
    viewport->vp.vscale[3] = viewport->vp.vtrans[3] = 0;
    gDPPipeSync(DL++);
    gSPViewport(DL++, osVirtualToPhysical(viewport));
    if (boxed) gSPHudAspectEXT(DL++, GE_HUD_ASPECT_CENTER);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, viGetX(), viGetY());
    return microcode_constructor(DL);
}
#endif


MPSCENARIOS get_scenario(void)
{
  return scenario;
}

//********************************************************************************************************
//MULTIPLAYER SCENARIO SELECT
//********************************************************************************************************
void init_menu13_mpscenariosel(void)
{
  tab_start_selected = FALSE;
  tab_next_selected = FALSE;
  tab_prev_selected = FALSE;
  tab_prev_highlight = FALSE;
  tab_next_highlight = FALSE;
  tab_start_highlight = FALSE;
  load_walletbond();
}

void update_menu13_mpscenario(void) {
    return;
}






// Address 0x7F0147B8 NTSC
void interface_menu13_mpscenario(void)
{
    s32 isTeam;
    s32 scenarioid;
    s32 i;

    isTeam = FALSE;
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);

    if (joyGetButtons(PLAYER_1, Z_TRIG|A_BUTTON) == 0) {
        tab_prev_highlight = FALSE;
        tab_next_highlight = FALSE;
        tab_start_highlight = FALSE;

        if (frontCheckCursorOnPreviousTab())
        {
            tab_prev_highlight = TRUE;
            dword_CODE_bss_80069780 = SCENARIO_NORMAL;
        }
        else
        {
            dword_CODE_bss_80069780 = SCENARIO_YOLT;

            for (i = 7; i != 0; i--)
            {
                if (
                    (s32)cursor_v_pos  >=  (0x83 + (-i * -0x16))
                    && (mp_player_counts[i].min <= get_selected_num_players())
                    && (get_selected_num_players() <= mp_player_counts[i].max))
                {
                    dword_CODE_bss_80069780 = i + 1;
                    break;
                }
            }
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
    {
        if (tab_prev_highlight)
        {
            tab_prev_selected = TRUE;
        }
        else
        {
            scenarioid = dword_CODE_bss_80069780 - 1;

            if ((scenarioid == SCENARIO_2v2) || (scenarioid == SCENARIO_3v1) || (scenarioid == SCENARIO_2v1))
            {
                reset_mp_options_for_scenario(scenarioid);
                isTeam = TRUE;
            }
            else
            {
                reset_mp_options_for_scenario(scenarioid);
                tab_prev_selected = TRUE;
            }
        }

        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();

    if (isTeam)
    {
        frontChangeMenu(MENU_MP_TEAMS, FALSE);
        return;
    }

    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MP_OPTIONS, FALSE);
    }
}


// Address 0x7F014A48 NTSC
Gfx * constructor_menu13_mpscenario(Gfx *DL)
{
    s32 padding1;
    s32 padding2;
    s32 padding3;
    s32 x; // sp88
    s32 y; // sp84
    s32 i;
    s32 sp7C;
    s32 sp78;

    u8 *text;
    s32 var_s3;


    DL = viSetFillColor(DL,0,0,0);
    DL = viFillScreen(DL);
#ifdef VERSION_EU
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
#endif
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    text = langGet(getStringID(LTITLE, TITLE_STR_87_SCENARIO2));

    x = 0x37;
    y = 0x66;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    for (i = 0; i < 8; i++)
    {
        var_s3 = 0xff;

        if (((s32) mp_player_counts[i].max < get_selected_num_players()) || (get_selected_num_players() < (s32) mp_player_counts[i].min))
        {
            var_s3 = 0x70;
        }

        text = langGet(mp_player_counts[i].stage);

        textMeasure(&sp7C, &sp78, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        x = 0x39;
        y = 0x83 + (i * 0x16);
        if ((i + 1) == dword_CODE_bss_80069780)
        {
            DL = microcode_constructor_related_to_menus(DL, 0x37, y - 1, sp78 + 0x3C, y + 0xE, 0x32);
        }

        DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, var_s3, viGetX(), viGetY(), 0, 0);
    }

    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);

    return DL;
}




s32 get_players_team_or_scenario_item_flag(int player)
{
  return g_playerPlayerData[player].have_token_or_goldengun;
}

void set_players_team_or_scenario_item_flag(int player,s32 flag)
{
  g_playerPlayerData[player].have_token_or_goldengun = flag;
}

#ifdef GEVR
/*
 * A couch match (offline split screen) of two or three loads all four players
 * so a pad can drop in mid-match (net_core.c gevrCouchLoadPlayers, input.c).
 * The seats nobody took yet get a character no seated player plays and the
 * normal handicap, so a newcomer has a body of their own from the load.
 */
/*
 * boss.c: a couch match keeps seats for drop-ins only when its scenario takes
 * more players than are seated (2 vs 1 is three, no more), and nobody seated
 * plays a two-controller style (2.x reads pad player + player count: with
 * four loaded that is no pad, and the second pads would look like drop-ins).
 */
s32 gevrCouchRoomForDropIns(s32 seated)
{
    s32 i;

    if (seated >= (s32)mp_player_counts[scenario].max) return FALSE;
    for (i = 0; i < seated && i < MAX_PLAYER_COUNT; i++)
    {
        if (controlstyle_player[i] >= CONTROLLER_CONFIG_PLENTY) return FALSE;
    }
    return TRUE;
}

void gevrCouchPrepareSeats(s32 seated)
{
    s32 slot;

    for (slot = seated; slot < 4; slot++)
    {
        s32 c;

        for (c = 0; c < num_chars_selectable_mp; c++)
        {
            s32 k;
            s32 used = FALSE;

            for (k = 0; k < slot; k++)
            {
                if (player_char[k] == c) used = TRUE;
            }
            if (!used) break;
        }
        player_char[slot] = c < num_chars_selectable_mp ? c : slot;
        player_handicap[slot] = 5;
        controlstyle_player[slot] = CONTROLLER_CONFIG_HONEY;   /* not the slot's last owner's 2.x */
    }
}

/*
 * A pad dropped in to a couch match (input.c): the next seat's player comes
 * into the world at a start pad, with no score yet, on the side with fewer
 * players in a team game. Returns its player number, or -1 (no seat left).
 */
s32 gevrCouchDropIn(void)
{
    extern int gevrCouchSeatAdd(void);
    extern int gevrCouchSeats(void);
    extern void mp_respawn_handler(void);   /* bondview2.c */
    extern s32 g_stopPlayFlag;
    extern s32 g_gameOverFlag;
    s32 slot;
    s32 prev;
    s32 i;
    char msg[32];

    if (g_gameOverFlag || g_stopPlayFlag) return -1;
    if (gevrCouchSeats() >= (s32)mp_player_counts[scenario].max) return -1;   /* the scenario's size */
    slot = gevrCouchSeatAdd();
    if (slot < 0) return -1;
    selected_num_players = gevrCouchSeats();   /* the next match keeps them */
    if (get_scenario() >= SCENARIO_2v2)
    {
        s32 side[2] = { 0, 0 };

        for (i = 0; i < slot; i++)
        {
            side[get_players_team_or_scenario_item_flag(i) ? 1 : 0]++;
        }
        set_players_team_or_scenario_item_flag(slot, side[1] < side[0] ? 1 : 0);
    }
    prev = get_cur_playernum();
    set_cur_player(slot);
    mp_respawn_handler();
    set_cur_player(prev);
    snprintf(msg, sizeof(msg), "PLAYER %d JOINS", slot + 1);
    for (i = 0; i <= slot; i++)
    {
        set_cur_player(i);
        HUDMESSAGEBOTTOM(msg);
    }
    set_cur_player(prev);
    sysLogPrintf(LOG_NOTE, "couch: player %d drops in (character %d)", slot + 1, player_char[slot]);
    return slot;
}
#endif



//********************************************************************************************************
//MULTIPLAYER TEAM SELECT
//********************************************************************************************************

void init_menu14_mpteamsel(void)
{
    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;

    if (scenario == SCENARIO_2v1) {
        teamsize = 2;
    }
    else {
        teamsize = 3;
    }

    D_8002B560 = 0;
    load_walletbond();
}

void update_menu14_mpteams(void) 
{
    return;
}


// Address 0x7F014D48 NTSC
void interface_menu14_mpteams(void)
{
    s32 i;
    s32 var_a1;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    D_8002B560 = (s32) (D_8002B560 + 1) % 20;

    // 0x101
    if ((joyGetButtonsPressedThisFrame(0, R_JPAD|R_CBUTTONS)) || (joyGetStickXInRange(0, -2, 1) > 0))
    {
        if (scenario == SCENARIO_2v1)
        {
            if (!(teamsize & 1))
            {
                teamsize = 1;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
        }
        else if (!(teamsize & 1))
        {
            teamsize += 1;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }
    // 0x808
    else if ((joyGetButtonsPressedThisFrame(0, U_JPAD|U_CBUTTONS)) || (joyGetStickYInRange(0, -2, 1) > 0))
    {
        if (scenario == SCENARIO_2v2)
        {
            if (teamsize & 2)
            {
                teamsize = 1;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
        }
        else if (teamsize & 2)
        {
            teamsize -= 2;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }
    // 0x202
    else if ((joyGetButtonsPressedThisFrame(0, L_JPAD|L_CBUTTONS)) || (joyGetStickXInRange(0, -2, 1) < -1))
    {
        if (scenario == SCENARIO_2v2)
        {
            if (teamsize & 1)
            {
                teamsize = 2;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
        }
        else if (teamsize & 1)
        {
            teamsize -= 1;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }
    // 0x404
    else if ((joyGetButtonsPressedThisFrame(0, D_JPAD|D_CBUTTONS)) || (joyGetStickYInRange(0, -2, 1) < -1))
    {
        if (scenario == SCENARIO_2v1)
        {
            if (!(teamsize & 2))
            {
                teamsize = 2;
                sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
            }
        }
        else if (!(teamsize & 2))
        {
            teamsize += 2;
            sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    frontUpdateControlStickPosition();

    if (joyGetButtonsPressedThisFrame(0, A_BUTTON|Z_TRIG|START_BUTTON)) // 0xb000
    {
        for (i = 0; i < 4; i++)
        {
            if (scenario == SCENARIO_2v2)
            {

                if (i == 0 || i == teamsize)
                {
                    var_a1 = 0;
                }
                else
                {
                    var_a1 = 1;
                }

                set_players_team_or_scenario_item_flag(i, var_a1);
            }
            else
            {
                if (i != teamsize)
                {
                    var_a1 = 0;
                }
                else
                {
                    var_a1 = 1;
                }

                set_players_team_or_scenario_item_flag(i, var_a1);
            }
        }

        frontChangeMenu(MENU_MP_OPTIONS, 0);
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
}


/**
 * Address: 7F015138
 */
Gfx *constructor_menu14_mpteams(Gfx *DL)
{
    s32 numPlayers;
    s32 playerIndex;
    s32 layoutOffset;
    s32 titleY;
    s32 rectRightScaled;
    s32 useFirstTeam;
    s32 centerX;
    s32 rowTop;
    char *text;
    s32 textColour;
    s32 titleHeight;
    s32 titleWidth;
    s32 titleX;
    s32 titleYPos;
    s32 padding1;
    s32 textHeight;
    s32 textWidth;
    s32 textX;
    s32 textY;
    char *titleText;

    numPlayers = get_selected_num_players();

    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);
    DL = microcode_constructor_related_to_menus(DL, 0x26, 0xA9, 0x184, 0xAB, 0x90);

    if (numPlayers >= 3)
    {
        DL = microcode_constructor_related_to_menus(DL, 0xD4, 0x1E, 0xD6, 0x136, 0x80);
    }

    for (playerIndex = 0; playerIndex < numPlayers; playerIndex++)
    {
        layoutOffset = (0, (playerIndex >= 2) ? 0x8C : 0);
        rowTop = layoutOffset + 0x1E;
        layoutOffset = ((playerIndex & 1) ? 0xAF : 0) + 0;

        gDPSetScissor(DL++, G_SC_NON_INTERLACE, layoutOffset + 0x2c, rowTop + 5, layoutOffset + 0xcf, rowTop + 0x87);

        centerX = layoutOffset + 0x7d;

        if (playerIndex == 0)
        {
            text = langGet(getStringID(LTITLE, TITLE_STR_88_SELECTTEAMS)); // "Select Teams"
            titleText = text;

            textMeasure(&titleHeight, &titleWidth, titleText, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            titleYPos = rowTop + 5;
            titleX = centerX - (titleWidth >> 1);

            DL = frontPrintText(DL, &titleX, &titleYPos, titleText, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        }

        if (scenario == SCENARIO_2v2)
        {
            useFirstTeam = (playerIndex == 0) || (playerIndex == teamsize);
        }
        else
        {
            useFirstTeam = playerIndex != teamsize;
        }

        if (useFirstTeam)
        {
            text = langGet(getStringID(LTITLE, TITLE_STR_89_RED)); // "Red Team"
        }
        else
        {
            text = langGet(getStringID(LTITLE, TITLE_STR_90_BLUE)); // "Blue Team"
        }

        if (useFirstTeam)
        {
            textColour = 0xFF0000FF;
        }
        else
        {
            textColour = 0x0000FFFF;
        }

        textMeasure(&textHeight, &textWidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        textX = centerX - (textWidth >> 1);
        textY = (rowTop - (textHeight >> 1)) + 0x46;

        if ((playerIndex != teamsize) || ((playerIndex == teamsize) && (((s32) D_8002B560) < 0xA)))
        {
            DL = frontPrintText(DL, &textX, &textY, text, ptrFontZurichBoldChars, ptrFontZurichBold, textColour, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = combiner_bayer_lod_perspective(DL);

    return DL;
}


void set_briefing_page(WATCH_BRIEFING_PAGE page)
{
    short new_var;

    // could be a dev typo
    if (current_menu_briefing_page = page)
    {
        // maybe previous code was optimized out
    }
}


#ifdef GEVR
/* A chapter row and an unset page have no stage. Indexing the folder with
   that page, then asking for its text bank, spun forever. */
static s32 gevrBriefingLevel(void)
{
    s32 count = 0;

    while (mission_folder_setup_entries[count].folder_text_preset)
    {
        count++;
    }
    if (briefingpage < 0 || briefingpage >= count)
    {
        return LEVELID_NONE;
    }
    return mission_folder_setup_entries[briefingpage].stage_id;
}
#endif

// Address 0x7F015520 NTSC
void load_briefing_text_for_stage(void)
{
    u8 *temp_s0;
    s32 argg;
#ifdef GEVR
    s32 stage = gevrBriefingLevel();

    if (stage < 0 || mission_folder_setup_entries[briefingpage].briefing_name_ptr == NULL)
    {
        return;
    }
#endif

    // what is this
    temp_s0 = ptr_logo_and_walletbond_DL + WALLETBOND_MODEL_BYTES;

    // alright
    argg = 0x200;
    ptrbriefingdata = _fileNameLoadToAddr(mission_folder_setup_entries[briefingpage].briefing_name_ptr, FILELOADMETHOD_DEFAULT, (u8 *) temp_s0, argg);

    // what is this
    temp_s0 += argg; /* Byte reservation, independent of host Gfx size. */

    // what is this
    argg *= 879;

#ifdef GEVR
    langLoadToBank(langGetLangBankIndexFromStagenum(stage), (u8 *)temp_s0, argg);
#else
    langLoadToBank(langGetLangBankIndexFromStagenum(mission_folder_setup_entries[briefingpage].stage_id), (u8 *)temp_s0, argg);
#endif

    // what is this
    for (argg = 0; argg < OBJECTIVES_MAX; argg++)
    {
        if (ptrbriefingdata->objective[argg].textid == 0)
        {
            break;
        }
    }
}

//********************************************************************************************************
//BRIEFING SCREEN
//********************************************************************************************************
void init_menu0A_briefing(void)
{
    tab_next_selected = 0;
    tab_prev_selected = 0;
    final_menu_briefing_page = 5;
    set_briefing_page(0);
    load_walletbond();
    load_briefing_text_for_stage();
}


void update_menu0A_briefing(void)
{
#ifdef GEVR
  s32 stage = gevrBriefingLevel();

  if (stage >= 0)
  {
      langClearBank(langGetLangBankIndexFromStagenum(stage));
  }
#else
  langClearBank(langGetLangBankIndexFromStagenum(mission_folder_setup_entries[briefingpage].stage_id));
#endif
  if (-1 < menu_update) {
    frontCleanUpWalletBond();
  }
}


void interface_menu0A_briefing(void)
{
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;
    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = TRUE;
    }
    else if ((frontCheckCursorOnNextTab()) && (current_menu_briefing_page < (final_menu_briefing_page - 1)))
    {
        tab_next_highlight = TRUE;
    }
    else if (frontCheckCursorOnStartTab())
    {
        tab_start_highlight = TRUE;
    }
    else if (current_menu_briefing_page < (final_menu_briefing_page - 1))
    {
        tab_next_highlight = TRUE;
    }
    else
    {
        tab_start_highlight = TRUE;
    }
    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON))
    {
        tab_next_selected = TRUE;
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, Z_TRIG|A_BUTTON))
    {
        if (tab_next_highlight)
        {
            set_briefing_page(current_menu_briefing_page + 1);
        }
        else if (tab_prev_highlight)
        {
            if (current_menu_briefing_page > BRIEFING_TITLE)
            {
                set_briefing_page(current_menu_briefing_page - 1);
            }
            else
            {
                tab_prev_selected = TRUE;
            }
        }
        else if (tab_start_highlight)
        {
            tab_next_selected = TRUE;
        }
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON) != 0)
    {
        if (current_menu_briefing_page > BRIEFING_TITLE)
        {
            set_briefing_page(current_menu_briefing_page - 1);
        }
        else
        {
            tab_prev_selected = TRUE;
        }
        sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_PHOTOBRIEF, current_menu_briefing_page == BRIEFING_TITLE);
    set_item_visibility_in_objinstance(walletinst[0], mission_folder_setup_entries[briefingpage].mission_num + 0x16, current_menu_briefing_page == BRIEFING_TITLE);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();
#ifdef GEVR
    {
        /* a ghost-race or speedrun run that won't count: asked first, in the panel
         * (vr_menus.cpp gevrUnrankedAsk; the launcher's START asked it before) */
        extern int gevrUnrankedAsk(void);
        extern int gevrUnrankedGo(void);
        if (gevrUnrankedGo()) tab_next_selected = TRUE;
        else if (tab_next_selected && gevrUnrankedAsk()) tab_next_selected = FALSE;
    }
#endif
    if (tab_next_selected)
    {
        frontChangeMenu(MENU_RUN_STAGE, TRUE);
        return;
    }
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MISSION_SELECT, FALSE);
        set_cursor_to_stage_solo(mission_folder_setup_entries[briefingpage].mission_num);
    }
}




// Address 0x7F015A08 NTSC
Gfx *print_objectives_and_status_to_menu(Gfx *DL, s32 arg1, u8 *arg2, s32 arg3)
{
    s32 i; // sp9C
    s32 sp98;
    s32 sp94;
    s32 sp90;
    s32 sp8C;
    s32 sp88;
    s32 var_s2;
    s32 var_fp;
    u8* text;
    s32 v1;

    sp98 = 0;
    var_fp = 0;
    i = 0;
    v1 = 0;

    for (i = 0; i < OBJECTIVES_MAX; i++)
    {
#ifdef GEVR
        /* Mario Characters shows an objective by its scripts' flag here, not in the pause list (0x80004EA4) */
        s32 gevrFrom = arg3 ? gevrFootstepsObjectiveDifficulty(i, ptrbriefingdata->objective[i].enabled_difficulty)
                            : ptrbriefingdata->objective[i].enabled_difficulty;

        if (ptrbriefingdata->objective[i].textid != 0 && selected_difficulty >= gevrFrom)
#else
        if (ptrbriefingdata->objective[i].textid != 0 && selected_difficulty >= ptrbriefingdata->objective[i].enabled_difficulty)
#endif
        {
            v1 = ptrbriefingdata->objective[i].textid;
            text = langGet(v1);
            strcpy((u8*)arg2, "a.\n");
            *arg2 = *arg2 + sp98;

            sp94 = 0;
            sp90 = 0;
            textMeasure(&sp94, &sp90, (u8*)arg2, ptrFontZurichBoldChars, ptrFontZurichBold, 0);


            sp8C = 0x37;
            sp88 = (sp94 * var_fp) + arg1 + (i*0);
            DL = frontPrintText(DL, &sp8C, &sp88, (s8*)arg2, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

            sp8C = 0x4B;
            sp88 = (sp94 * var_fp) + arg1 + (i*0);

            if (arg3 != 0)
            {
                setTextWordWrap(2);
                textWrap(0xDC, (s8*)text, (s8*)arg2, ptrFontZurichBoldChars, ptrFontZurichBold);
                setTextWordWrap(0);
            }
            else
            {
                textWrap(0x140, (s8*)text, (s8*)arg2, ptrFontZurichBoldChars, ptrFontZurichBold);
            }

            DL = frontPrintText(DL, &sp8C, &sp88, (s8*)arg2,  ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

            if (arg3)
            {
                switch (get_status_of_objective(i))
                {
                    case 1:
                        text   = langGet(getStringID(LTITLE, TITLE_STR_91_COMPLETED));
                        var_s2 = 0xFF;
                        break;
                    default:
                    case 0:
                    case 2:
                        text   = langGet(getStringID(LTITLE, TITLE_STR_92_FAILED));
                        var_s2 = 0x780000FF;
                        break;
                }

                sp8C = 0x136;
                sp88 = (sp94 * var_fp) + arg1 + (i*0);

                DL = frontPrintText(DL, &sp8C, &sp88, (s8*)text, ptrFontZurichBoldChars, ptrFontZurichBold, var_s2, viGetX(), viGetY(), 0, 0);
            }

            var_fp += sub_GAME_7F0AC0E8(arg2);
            sp98++;
        }
    }

    return DL;
}


// Address 0x7F015D74 NTSC
#ifndef VERSION_EU
const struct MatchHack_front_rodata_3000 asc_D_80050C54 = { "\n" };
#endif

Gfx *constructor_menu0A_briefing(Gfx *DL)
{
    u8 *spC0C;
    s32 spC08;
    s32 spC04;
    struct MatchHack_front_rodata_3000 sp4C;

    DL = viSetFillColor(DL,0,0,0);
    DL = viFillScreen(DL);
#ifdef VERSION_EU
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
#endif
    DL = frontSetupMenuBackground(DL);

#if !defined(VERSION_EU)
    sp4C = asc_D_80050C54;
#endif

    DL = microcode_constructor(DL);
    DL = print_current_solo_briefing_stage_name(DL, (char*)&sp4C);

    switch (current_menu_briefing_page)
    {
        case BRIEFING_TITLE:
            spC0C = langGet(getStringID(LTITLE, TITLE_STR_93_PRIMARYOBJECTIVES ));
            break;

        case BRIEFING_OVERVIEW:
            spC0C = langGet(getStringID(LTITLE, TITLE_STR_94_BACKGROUND));
            break;

        case BRIEFING_M:
            spC0C = langGet(getStringID(LTITLE, TITLE_STR_95_MBRIEFING));
            break;

        case BRIEFING_Q:
            spC0C = langGet(getStringID(LTITLE, TITLE_STR_96_QBRANCH));
            break;

        case BRIEFING_MONEYPENNY:
            spC0C = langGet(getStringID(LTITLE, TITLE_STR_97_MONEYPENNY));
            break;
    }

    spC08 = 0x37;
    spC04 = 0x8F;
    DL = frontPrintText(DL, &spC08, &spC04, (s8*)spC0C, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    if (current_menu_briefing_page == BRIEFING_TITLE)
    {
        DL = print_objectives_and_status_to_menu(DL, 0xA7, (char*)&sp4C, 0);
    }
    else
    {
        switch (current_menu_briefing_page)
        {
            case BRIEFING_OVERVIEW:
                spC0C = langGet(ptrbriefingdata->brief[0]);
            break;

            case BRIEFING_M:
                spC0C = langGet(ptrbriefingdata->brief[1]);
            break;

            case BRIEFING_Q:
                spC0C = langGet(ptrbriefingdata->brief[2]);
            break;

            case BRIEFING_MONEYPENNY:
                spC0C = langGet(ptrbriefingdata->brief[3]);
            break;
        }

        spC08 = 0x37;
        spC04 = 0xA7;
        textWrap(0x140, (s8*)spC0C, (s8*)&sp4C, ptrFontZurichBoldChars, ptrFontZurichBold);
        setTextOverlapCorrection(8);
        DL = frontPrintText(DL, &spC08, &spC04, (s8*)&sp4C, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        setTextOverlapCorrection(-1);
    }

    DL = frontAddStartTabText(DL);
    DL = frontAddPreviousTabText(DL);

    if (current_menu_briefing_page < BRIEFING_MONEYPENNY)
    {
        DL = frontAddNextTabText(DL);
    }

    DL = frontDrawCursor(DL);

    return DL;
}



//********************************************************************************************************
//RUN STAGE
//********************************************************************************************************
#ifdef GEVR
/*
 * The saved cheats (goldeneye-vr.ini Cheats, a CHEAT_IDS bitmask, ticked on the Cheat
 * Options page, gevrCheatRowsBuild): merged into
 * g_CheatActivated as the game's own cheat menu fills it, so lv.c switches
 * them on as the level starts. Cheats this code set before and the player
 * has since unticked are cleared again. g_AppendCheatSinglePlayer (lv.c only
 * applies cheats when it is set) follows any active cheat, as
 * update_menu15_cheat does; whether that blocks saving is decided in file.c
 * (gevrCheatsBlockProgress).
 */
extern unsigned long long VrCheatMask;
static void gevrApplyLauncherCheats(void)
{
    static unsigned long long applied;
    s32 i, any = FALSE;
    /*
     * Not in a hack campaign: the list names GoldenEye's guns, and the hack
     * puts its own models on those items. Its own Cheat Options still work.
     */
    const unsigned long long mask = gevrRomIsVariant() ? 0 : VrCheatMask;

    for (i = 1; i < CHEAT_INVALID && i < 64; i++)
    {
        if ((mask >> i) & 1ULL)
        {
            g_CheatActivated[i] = TRUE;
        }
        else if ((applied >> i) & 1ULL)
        {
            g_CheatActivated[i] = FALSE;
        }
    }
    applied = mask;
    for (i = 1; i < CHEAT_INVALID; i++)
    {
        if (g_CheatActivated[i])
        {
            any = TRUE;
        }
    }
    g_AppendCheatSinglePlayer = any;
}

/* the look-only cheats leave mission progress saving, as the user chose */
s32 gevrCheatsBlockProgress(void)
{
    s32 i;

    for (i = 1; i < CHEAT_INVALID; i++)
    {
        if (g_CheatActivated[i] && i != CHEAT_DK_MODE && i != CHEAT_PAINTBALL && i != CHEAT_LINEMODE)
        {
            return TRUE;
        }
    }
    return FALSE;
}
#endif

void init_menu0B_runstage(void)
{
#ifdef GEVR
    if (gamemode == GAMEMODE_SOLO)
    {
        gevrApplyLauncherCheats();
    }
    /*
     * Co-op (#94): the host's Start loads the mission on every headset
     * (net_core.c, a round reset); another headset never gets here, as it
     * follows the host's screens and takes no input of its own.
     */
    if (gevrCoopSession())
    {
        if (gevrCoopIsHost())
        {
            netCoopHostStartMission(selected_stage, selected_difficulty);
        }
        return;
    }
#endif
    bossSetLoadedStage(selected_stage);
    lvlSetSelectedDifficulty(selected_difficulty);
}


//********************************************************************************************************
//MISSION FAILED
//********************************************************************************************************
void init_menu0C_missionfailed(void)
{
  tab_next_selected = FALSE;
  tab_prev_selected = FALSE;
  load_walletbond();
  load_briefing_text_for_stage();
  frontSetCursorPositionToNextTab();
  if (maybe_is_in_menu != FALSE) {
    sndApplyVolumeAllSfxSlot(GEVR_MENU_SFX_VOL);
    musicTrack1ApplySeqpVol(GEVR_MENU_MUSIC_VOL);
    g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
    musicTrack1Play(M_FOLDERS);
    maybe_is_in_menu = FALSE;
  }
}

void update_menu0C_missionfailed(void) {
    return;
}


void interface_menu0C_missionfailed(void)
{
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(FALSE);
    tab_next_highlight = FALSE;
    tab_prev_highlight = FALSE;
    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = TRUE;
    }
    else
    {
        if (frontCheckCursorOnNextTab())
        {
            tab_next_highlight = TRUE;
        }
        else
        {
            tab_next_highlight = TRUE;
        }
    }
    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
    {
        if (tab_prev_highlight)
        {
            tab_prev_selected = TRUE;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, 0);
        }
        else
        {
            if (tab_next_highlight)
            {
                tab_next_selected = TRUE;
                sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, 0);
            }
        }
    }
    else
    {
        if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
        {
            tab_prev_selected = TRUE;
            sndPlaySfx(g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, 0);
        }
    }
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();
    if (tab_next_selected)
    {
        frontChangeMenu(MENU_MISSION_COMPLETE, FALSE);
        return;
    }
    if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MISSION_SELECT, FALSE);
        set_cursor_to_stage_solo(mission_folder_setup_entries[briefingpage].mission_num);
    }
}







s32 frontCompleteAllObjectivesAliveSuccess(void)
{
    s32 i;

    if (mission_failed_or_aborted || g_isBondKIA)
    {
        return 0;
    }

    for (i=0; i<10; i++)
    {
        if (ptrbriefingdata->objective[i].textid != 0
#ifdef GEVR
            /* a hidden Mario Characters objective counts once its scripts show it (0x80004E98) */
            && lvlGetSelectedDifficulty() >= gevrFootstepsObjectiveDifficulty(i, ptrbriefingdata->objective[i].enabled_difficulty)
#else
            && lvlGetSelectedDifficulty() >= ptrbriefingdata->objective[i].enabled_difficulty
#endif
            && get_status_of_objective(i) != OBJECTIVESTATUS_COMPLETE)
            {
                return 0;
            }
    }

    return 1;
}


Gfx * constructor_menu0C_missionfailed(Gfx *DL)
{
    s32 x;
    s32 y;

    char stagename[0xbb8];
    char *text;
    s32 phi_v1;

    s32 y2;
    s32 x2;


    DL = viSetFillColor(DL, 0, 0, 0);
    DL = viFillScreen(DL);
    #if defined(BUGFIX_R2)
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
    #endif
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);
    DL = print_current_solo_briefing_stage_name(DL, &stagename);

    text = langGet(getStringID(LTITLE, TITLE_STR_98_REPORT)); //REPORT:*
    x = 0x37;
    y = 0x8F;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    text = langGet(getStringID(LTITLE, TITLE_STR_99_MISSIONSTATUS)); //Mission status:*
    x2 = 0;
    y2 = 0;
    textMeasure(&y2, &x2, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = 0x37;
    y = 0xA7;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    if (g_isBondKIA)
    {
        text = langGet(getStringID(LTITLE, TITLE_STR_100_KIA)); // KILLED IN ACTION*
        phi_v1 = 0x78000000 | 0xFF;
    }
    else if (mission_failed_or_aborted)
    {
        text = langGet(getStringID(LTITLE, TITLE_STR_101_ABORTED)); // ABORTED*
        phi_v1 = 0x78000000 | 0xFF;
    }
    else if (frontCompleteAllObjectivesAliveSuccess())
    {

        text = langGet(getStringID(LTITLE, TITLE_STR_102_COMPLETED)); // Completed*
        phi_v1 = 0xFF;
    }
    else
    {
        text = langGet(getStringID(LTITLE, TITLE_STR_103_FAILED)); // FAILED*
        phi_v1 = 0x78000000 | 0xFF;
    }

    x = x2 + 0x37;
    y = 0xA7;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, phi_v1, viGetX(), viGetY(), 0, 0);

    DL = print_objectives_and_status_to_menu(DL, 0xBF, &stagename, 1);
    DL = frontAddNextTabText(DL);
    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);
    return DL;
}

//********************************************************************************************************
//MISSION COMPLETE
//********************************************************************************************************
void init_menu0D_missioncomplete(void)
{
    tab_next_selected = 0;
    tab_prev_selected = 0;
    load_walletbond();
    load_briefing_text_for_stage();
    if (g_NewCheatUnlocked)
    {
        (sndPlaySfx)(g_musicSfxBufferPtr, RARELOGO_SFX, 0);   /* the prize's: past Menu sounds */
    }
}

void update_menu0D_missioncomplete(void) {
    return;
}







void interface_menu0D_missioncomplete()
{
    int entry;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;

    if (frontCheckCursorOnPreviousTab())
    {
        tab_prev_highlight = 1;
    }
    else
    {
        if (frontCheckCursorOnNextTab())
        {
            tab_next_highlight = 1;
        }
        else
        {
            tab_next_highlight = 1;
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, START_BUTTON|Z_TRIG|A_BUTTON))
    {
        if (tab_next_highlight)
        {
            tab_next_selected = 1;
            sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
        else if (tab_prev_highlight != FALSE)
        {
            tab_prev_selected = 1;
            sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
        }
    }
    else if (joyGetButtonsPressedThisFrame(PLAYER_1, B_BUTTON))
    {
        tab_prev_selected = 1;
        sndPlaySfx((struct ALBankAlt_s *)g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();

    if (tab_next_selected)
    {
        if (frontCompleteAllObjectivesAliveSuccess() && (!g_AppendCheatSinglePlayer))
        {
            s32 gevrMissionNum = mission_folder_setup_entries[briefingpage].mission_num;
            if (gevrMissionNum == GEVR_SP_CRADLE)
            {
                frontChangeMenu(MENU_RUN_STAGE, TRUE);
                selected_stage = LEVELID_CUBA;
            }
            else if (gevrMissionNum >= GEVR_SP_ADVANCE_LIMIT)
            {
                frontChangeMenu(MENU_MISSION_SELECT, FALSE);
                set_cursor_to_stage_solo(gevrMissionNum);
            }
            else
            {
                entry = briefingpage + 1;
                while (mission_folder_setup_entries[entry].folder_text_preset)
                {
                    if (mission_folder_setup_entries[entry].stage_id >= 0)
                    {
                        break;
                    }

                    entry++;
                }

                if (mission_folder_setup_entries[entry].folder_text_preset)
                {
                    briefingpage = entry;
                    selected_stage = mission_folder_setup_entries[entry].stage_id;
                }

                frontChangeMenu(MENU_BRIEFING, FALSE);
            }
        }
        else
        {
            frontChangeMenu(MENU_BRIEFING, FALSE);
        }
    }
    else if (tab_prev_selected)
    {
        frontChangeMenu(MENU_MISSION_SELECT, FALSE);
        set_cursor_to_stage_solo((s32)mission_folder_setup_entries[briefingpage].mission_num);
    }

    return;
}

Gfx *constructor_menu0D_missioncomplete(Gfx *DL)
{
    s32 x;
    s32 y;
    u8 stagename[3000];
    char *text;
    s32 y2;
    s32 x2;
    s32 missiontimer;
    s32 killcount;
    s32 shotsfired;
    s32 headshots;
    s32 bodyshots;
    s32 limbshots;
    s32 reg4;
    s32 reg5;
    s32 reg6;
    s32 hitshots;
    s32 allhits;

    s32 missiontime;
    s32 temp;
    s32 besttime;
    s32 targettime;
    s32 difficulty;
    f32 hitPct;



    DL = viSetFillColor(DL, 0,0,0);
    DL = viFillScreen(DL);
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

    missiontimer = getMissiontimer();
    killcount = get_curplay_killcount();
    shotsfired = get_curplayer_shot_register(0);
    headshots = get_curplayer_shot_register(1);
    bodyshots = get_curplayer_shot_register(2);
    limbshots = get_curplayer_shot_register(3);
    reg4 = get_curplayer_shot_register(4);
    reg5 = get_curplayer_shot_register(5);
    reg6 = get_curplayer_shot_register(6);
    allhits = headshots + bodyshots + limbshots + reg4 + reg5;
    hitshots = allhits + reg6;
    if (allhits <= 0) {
        allhits = 1;
    }
    DL = print_current_solo_briefing_stage_name(DL, stagename);

    text = langGet(getStringID(LTITLE, TITLE_STR_104_STATS)); //STATISTICS:*
    x = 0x37;
    y = 0x8F;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    x2 = 0;
    y2 = 0;
    textMeasure(&y2, &x2, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

    text = langGet(getStringID(LTITLE, TITLE_STR_105_TIME)); //Time:*
    x = 0x37;
    y = 0xA7;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    besttime = fileGetSaveStageDifficultyTime( fileGetSaveForFoldernum(selected_folder_num), mission_folder_setup_entries[briefingpage].mission_num, selected_difficulty);
    if ((besttime == 0) || (!(besttime < 0x3FF))) {
        besttime = -1;
    }
    if (selected_difficulty >= DIFFICULTY_007) {
        difficulty = DIFFICULTY_00;
    }
    else {
        difficulty = selected_difficulty;
    }
    missiontime = missiontimer / 60;
    stagename[0] = '\0';
    targettime = solo_target_time_array[mission_folder_setup_entries[briefingpage].mission_num][difficulty];
    sprintf(stagename, "%02d:%02d", missiontime / 60, missiontime % 60);
    x = 0x82;
    y = 0xA7;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

    if (g_NewCheatUnlocked) {
        stagename[0] = '\0';
        sprintf(stagename, "     [%s]", langGet(getStringID(LTITLE, TITLE_STR_275_NEWCHEATAVAILABLE))); //New Cheat Available
        DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xA00000FF, viGetX(), viGetY(), 0, 0);
    }


    if ((targettime > 0) && (selected_difficulty != DIFFICULTY_007)) {
        text = langGet(getStringID(LTITLE, TITLE_STR_274_TARGET)); //Target:
        x = 0x37;
        y = y2 + 0xA9;
        DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        stagename[0] = '\0';
        sprintf(stagename, "%02d:%02d", targettime / 60, targettime % 60);
        x = 0x82;
        y = y2 + 0xA9;
        DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        if (besttime >= 0) {
            if (besttime < 0x3FF) {
                stagename[0] = '\0';
                if (besttime >= 0) {
                    sprintf(stagename, "     (%s  %02d:%02d)", langGet(getStringID(LTITLE, TITLE_STR_273_BESTTIME)), besttime / 60, besttime % 60); //Best Time:
                }
                else {
                    sprintf(stagename, "");
                }
                DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
            }
        }
    }
    else {
        if (besttime >= 0) {
            if (besttime < 0x3FF) {
                text = langGet(getStringID(LTITLE, TITLE_STR_273_BESTTIME)); //Best Time:
                x = 0x37;
                y = y2 + 0xA9;
                DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
                stagename[0] = '\0';
                sprintf(stagename, "%02d:%02d", besttime / 60, besttime % 60);
                x = 0x82;
                y = y2 + 0xA9;
                DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
            }
        }
    }


    text = langGet(getStringID(LTITLE, TITLE_STR_106_ACCURACY)); //Accuracy:*
    x = 0x37;
    y = 0xCC;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    if (shotsfired > 0) {
        hitPct = (hitshots * 100.0f) / shotsfired;
    }
    else {
        hitPct = 0.0f;
    }
    sprintf(stagename, "%.1f%%",  hitPct);
    x = 0x82;
    y = 0xCC;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_107_WEAPONOFCHOICE)); //Weapon of choice:*
    x = 0x37;
    y = 0xDC;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    strcpy(stagename, frontGetPlayersFavoriteWeaponInHand(0, 0));
    if ((array_favweapon[0][0] > 0) && (array_favweapon[0][1] == array_favweapon[0][0]))
    {
        temp = strlen(stagename)-1;
        sprintf(&stagename[temp], " x 2\n");
    }
    x = 0xBE;
    y = 0xDC;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_108_SHOTTOTAL)); //Shot total:*
    x = 0x37;
    y = 0xF4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d", shotsfired);
    x = 0x82;
    y = 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_109_HEADHITS)); //Head hits:*
    x = 0xB4;
    y = 0xF4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d (%d%%)", headshots, (s32)(floorFloat(((headshots * 100.0f) / allhits) + 0.5f)));
    x = 0x12C;
    y = 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_110_BODYHITS)); //Body hits:*
    x = 0xB4;
    y = y2 + 0xF4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d (%d%%)", bodyshots, (s32)floorFloat(((bodyshots * 100.0f) / allhits) + 0.5f));
    x = 0x12C;
    y = y2 + 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_111_LIMBHITS)); //Limb hits:*
    x = 0xB4;
    y = (y2 * 2) + 0xF4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d (%d%%)", limbshots, (s32)floorFloat(((limbshots * 100.0f) / allhits) + 0.5f));
    x = 0x12C;
    y = (y2 * 2) + 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_112_OTHER)); //Others:*
    x = 0xB4;
    y = (y2 * 3) + 0xF4;
    temp = reg5 + reg4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d (%d%%)", temp, (s32)floorFloat(((temp * 100.0f) / allhits) + 0.5f));
    x = 0x12C;
    y = (y2 * 3) + 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);


    text = langGet(getStringID(LTITLE, TITLE_STR_113_KILLTOTAL)); //Kill total:*
    x = 0x37;
    y = y2 + 0xF4;
    DL = frontPrintText(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    sprintf(stagename, "%d", killcount);
    x = 0x82;
    y = y2 + 0xF4;
    DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

#ifdef GEVR
    /* co-op (#94): the party's kills, as the host counted them */
    if (gevrCoopTallyCount() > 0)
    {
        s32 slot;
        s32 len = sprintf(stagename, "Team kills:");

        for (slot = 0; slot < gevrCoopTallyCount() && len < 200; slot++)
        {
            if (gevrCoopTallyPlayed(slot))
            {
                len += sprintf(&stagename[len], "  %.15s %d", gevrCoopTallyName(slot), gevrCoopTallyKills(slot));
            }
        }
        x = 0x37;
        y = (y2 * 4) + 0xF4;
        DL = frontPrintText(DL, &x, &y, stagename, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
    }
    /* the speedrun stamp (gevr_speedrun.c): what the run was played on, for a
     * moderator watching the video; only with the timer, the ghost race or
     * LiveSplit on, so the debrief is the original's otherwise */
    {
        extern Gfx *gevrSpeedrunStampDraw(Gfx *gdl, s32 rowy, s32 rowh, s32 coop);

        /* in the room under the kills (gevr_speedrun.c) */
        DL = gevrSpeedrunStampDraw(DL, 0xF4, y2, gevrCoopTallyCount() > 0);
    }
    /* the mission's achievements (gevr_achievements_game.c), below the stamp's room */
    {
        extern Gfx *gevrAchGameDebriefDraw(Gfx *gdl, s32 rowy, s32 rowh, s32 coop);

        DL = gevrAchGameDebriefDraw(DL, 0xF4, y2, gevrCoopTallyCount() > 0);
    }
#endif

    DL = frontAddNextTabText(DL);
    DL = frontAddPreviousTabText(DL);
    DL = frontDrawCursor(DL);
    return DL;
}


//********************************************************************************************************
//CHEAT SCREEN
//********************************************************************************************************

#ifdef GEVR
/*
 * The one cheat page (owner, 2026-12-15): GoldenEye's own Cheat Options, the only
 * place cheats are chosen. The launcher's Cheats tab and Multiplayer's own cheat
 * sheets are gone; their choices are this page's rows, by whose page it is:
 *   GEVR_CHEATS_SOLO      the mode select's Cheat Options. Unlock all and Gun size,
 *                         then the file's cheats. In GoldenEye's campaign they are the
 *                         saved settings (Cheats, a CHEAT_IDS bitmask; UnlockAll;
 *                         GunSizeCheat), switched on as each mission starts
 *                         (gevrApplyLauncherCheats), and the file select's "Starts
 *                         with" counts the same three. A hack campaign keeps the
 *                         game's own per-session ticks (its items differ).
 *   GEVR_CHEATS_HOST      Host Options' Cheats: the match's rules (MpFunFlags).
 *   GEVR_CHEATS_PRACTICE  Practice's Cheats (PracticeCheats).
 * gevr_online.c owns the two Multiplayer lists (gevrOnlineCheat*).
 */
enum { GEVR_CROW_CHEAT, GEVR_CROW_SESSION, GEVR_CROW_UNLOCK, GEVR_CROW_GUNSIZE, GEVR_CROW_RULE };
typedef struct { u8 kind; u8 id; } GevrCheatRow;
static GevrCheatRow gevrCheatRows[CHEAT_INVALID + 4];

extern unsigned long long VrCheatMask;
extern int VrUnlockAll, VrGunSizeCheat;
extern s32 gevrOnlineCheatCount(s32 practice);
extern const char *gevrOnlineCheatLabel(s32 practice, s32 i);
extern s32 gevrOnlineCheatOn(s32 practice, s32 i);
extern void gevrOnlineCheatToggle(s32 practice, s32 i);
#ifndef GEVR_HEADLESS
extern void vrSettingsSave(void);
#endif

/* cheat.c has these but GoldenEye's Cheat Options never listed them (no unlock, #95):
 * with Unlock all, or once ticked, they are rows too */
static s32 gevrCheatIsHidden(s32 cheat)
{
    switch (cheat)
    {
        case CHEAT_LINEMODE: case CHEAT_2X_HEALTH: case CHEAT_10X_HEALTH:
        case CHEAT_2X_ARMOR: case CHEAT_MAXAMMO: case CHEAT_EXTRA_WEAPONS:
            return TRUE;
        default:
            return FALSE;
    }
}

static s32 gevrCheatSaved(s32 cheat)
{
    return cheat < 64 && ((VrCheatMask >> cheat) & 1ULL);
}

/* Multiplayer opens its Cheats here (gevr_online.c, Host Options' and Practice's rows) */
void gevrCheatsOpenFor(s32 whose)
{
    gevrCheatsFor = whose;
    sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE_SFX, NULL);
    frontChangeMenu(MENU_CHEAT, FALSE);
}

static void gevrCheatRowsBuild(void)
{
    s32 i, n = 0;

    if (gevrCheatsFor != GEVR_CHEATS_SOLO)
    {
        const s32 practice = gevrCheatsFor == GEVR_CHEATS_PRACTICE;

        for (i = 0; i < gevrOnlineCheatCount(practice); i++)
        {
            gevrCheatRows[n].kind = GEVR_CROW_RULE;
            gevrCheatRows[n++].id = (u8)i;
        }
        totalunlockedcheats = n;
        return;
    }
    gevrCheatRows[n++].kind = GEVR_CROW_UNLOCK;
    gevrCheatRows[n++].kind = GEVR_CROW_GUNSIZE;
    for (i = 1; i < CHEAT_INVALID; i++)
    {
        if (gevrRomIsVariant())
        {
            /* the hack's own list, as the game had it */
            if (!frontCheckIfCheatIsUnlocked(i)) continue;
            gevrCheatRows[n].kind = GEVR_CROW_SESSION;
        }
        else
        {
            /* what the file has earned (or Unlock all lists), and anything already on; the
             * setting's mask has 64 bits */
            if (i >= 64) continue;
            if (!frontCheckIfCheatIsUnlocked(i) && !gevrCheatSaved(i) && !(VrUnlockAll && gevrCheatIsHidden(i))) continue;
            gevrCheatRows[n].kind = GEVR_CROW_CHEAT;
        }
        gevrCheatRows[n++].id = (u8)i;
    }
    totalunlockedcheats = n;
}

/* the page's rows to a column: the game's twelve (Mario's fourteen), more for a longer list */
static s32 gevrCheatPageRows(void)
{
    const s32 base = gevrFootstepsCheatRows();
    const s32 half = ((s32)totalunlockedcheats + 1) / 2;

    return half > base ? half : base;
}

/* closer set when there are more rows: the last stays above the folder's foot (y 314) */
static s32 gevrCheatPagePitch(void)
{
    const s32 rows = gevrCheatPageRows();
    const s32 fit = (314 - gevrFootstepsCheatTop()) / rows;

    return fit < 0x14 ? fit : 0x14;
}

static char *gevrCheatRowName(const GevrCheatRow *r)
{
    switch (r->kind)
    {
        case GEVR_CROW_UNLOCK: return "Unlock All\n";
        case GEVR_CROW_GUNSIZE: return "Gun Size\n";
        case GEVR_CROW_RULE:
        {
            static char label[40];

            snprintf(label, sizeof(label), "%s\n", gevrOnlineCheatLabel(gevrCheatsFor == GEVR_CHEATS_PRACTICE, r->id));
            return label;
        }
        default:
            switch (r->id)
            {
                /* the hidden ones have no name in the ROM's text */
                case CHEAT_2X_HEALTH: return "2x Health\n";
                case CHEAT_10X_HEALTH: return "10x Health\n";
                case CHEAT_2X_ARMOR: return "2x Armor\n";
                case CHEAT_MAXAMMO: return "Max Ammo\n";
                case CHEAT_EXTRA_WEAPONS: return "Extra Weapons\n";
                default: return (char *)cheatGetMenuTextPointer(r->id);
            }
    }
}

static s32 gevrCheatRowOn(const GevrCheatRow *r)
{
    switch (r->kind)
    {
        case GEVR_CROW_UNLOCK: return VrUnlockAll != 0;
        case GEVR_CROW_GUNSIZE: return VrGunSizeCheat != 0;
        case GEVR_CROW_RULE: return gevrOnlineCheatOn(gevrCheatsFor == GEVR_CHEATS_PRACTICE, r->id);
        case GEVR_CROW_SESSION: return g_CheatActivated[r->id];
        default: return gevrCheatSaved(r->id);
    }
}

static char *gevrCheatRowValue(const GevrCheatRow *r)
{
    if (r->kind == GEVR_CROW_GUNSIZE && VrGunSizeCheat)
    {
        return VrGunSizeCheat == 1 ? "Tiny\n" : "Big\n";
    }
    return (char *)langGet(gevrCheatRowOn(r) ? getStringID(LTITLE, TITLE_STR_115_ON) : getStringID(LTITLE, TITLE_STR_116_OFF));
}

static void gevrCheatRowToggle(s32 row)
{
    const GevrCheatRow r = gevrCheatRows[row];

    switch (r.kind)
    {
        case GEVR_CROW_UNLOCK:
            /* the mission and 007 gates read it live (debugmenu_handler.c), the list too */
            VrUnlockAll = !VrUnlockAll;
            break;
        case GEVR_CROW_GUNSIZE:
            VrGunSizeCheat = (VrGunSizeCheat + 1) % 3;
            break;
        case GEVR_CROW_RULE:
            gevrOnlineCheatToggle(gevrCheatsFor == GEVR_CHEATS_PRACTICE, r.id);
            break;
        case GEVR_CROW_SESSION:
            g_CheatActivated[r.id] = 1 - g_CheatActivated[r.id];
            break;
        default:
            VrCheatMask ^= 1ULL << r.id;
            /* 2x and 10x Health both set the health ceiling; cheat.c applies only the first */
            if (gevrCheatSaved(r.id) && r.id == CHEAT_2X_HEALTH) VrCheatMask &= ~(1ULL << CHEAT_10X_HEALTH);
            if (gevrCheatSaved(r.id) && r.id == CHEAT_10X_HEALTH) VrCheatMask &= ~(1ULL << CHEAT_2X_HEALTH);
            break;
    }
    gevrCheatRowsBuild();
#ifndef GEVR_HEADLESS
    vrSettingsSave();
#endif
#ifdef GEVR_PC
    sysLogPrintf(LOG_NOTE, "cheats: page %d row %d %s, %d rows, Cheats=%llx UnlockAll=%d GunSizeCheat=%d",
                 (int)gevrCheatsFor, (int)row, gevrCheatRowOn(&r) ? "on" : "off", (int)totalunlockedcheats,
                 (unsigned long long)VrCheatMask, VrUnlockAll, VrGunSizeCheat);
#endif
}

/* the page as the game draws it (constructor_menu15_cheat), from the rows above */
static Gfx *gevrCheatPageDraw(Gfx *DL)
{
    const s32 rows = gevrCheatPageRows(), top = gevrFootstepsCheatTop(), pitch = gevrCheatPagePitch();
    s32 k;

    for (k = 0; k < (s32)totalunlockedcheats; k++)
    {
        const GevrCheatRow *r = &gevrCheatRows[k];
        const s32 col = k >= rows;
        const s32 y = ((k - (col ? rows : 0)) * pitch) + top;
        s32 x = col ? 0xDC : 0x37, yy = y, w, h;
        u8 *text = (u8 *)gevrCheatRowName(r);

        textMeasure(&h, &w, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
        if (k == cheathighlighted && frontCheckCursorOnPreviousTab() == 0)
        {
            DL = microcode_constructor_related_to_menus(DL, x - 2, y - 1, x + w + 5, y + 0xE, 0x32);
        }
        DL = frontPrintText(DL, &x, &yy, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);
        x = col ? 0x158 : 0xB3;
        yy = y;
        DL = frontPrintText(DL, &x, &yy, (u8 *)gevrCheatRowValue(r), ptrFontZurichBoldChars, ptrFontZurichBold,
                            gevrCheatRowOn(r) ? 0xA00000FF : 0xFF, viGetX(), viGetY(), 0, 0);
    }
    DL = frontAddPreviousTabText(DL);
    return frontDrawCursor(DL);
}
#endif

void init_menu15_cheat(void)
{
    int i;

    tab_start_selected = FALSE;
    tab_next_selected = FALSE;
    tab_prev_selected = FALSE;
    tab_prev_highlight = FALSE;
    tab_next_highlight = FALSE;
    tab_start_highlight = FALSE;
    totalunlockedcheats = 0x0;

#ifdef GEVR
    gevrCheatRowsBuild();
#ifdef GEVR_PC
    sysLogPrintf(LOG_NOTE, "cheats: page %d open, %d rows", (int)gevrCheatsFor, (int)totalunlockedcheats);
#endif
    /* the cursor on the first row, as Multiplayer's pages open (a pad's A takes it) */
    cursor_h_pos = 0x37 + 0x20;
    cursor_v_pos = gevrFootstepsCheatTop() + 7;
    frontPointerRelease();
    if (0)
#endif
    for (i = 1; i != CHEAT_INVALID; i++) {
        if (cheat_available[i]) {
          arrayUnlockedCheats[totalunlockedcheats] = i;
          totalunlockedcheats++;
        }
    };
    load_walletbond();
}


void update_menu15_cheat(void)
{
  int i;
  u32 appendsp;
  u32 appendmp;

  appendsp = FALSE;
  appendmp = FALSE;

  for (i = 1; i != CHEAT_INVALID; i++) {
    if (g_CheatActivated[i]) {
        appendsp = TRUE;
        if (cheatCheckIfMPCheat(i)) {
            appendmp = TRUE;
        }
    }
  };

  g_AppendCheatSinglePlayer = appendsp;
  g_AppendCheatMultiPlayer = appendmp;
}


// Address 0x7F017C88 NTSC
void interface_menu15_cheat(void)
{
    s32 i;

    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);

    MP_menu_selected_option = 0;

    if (joyGetButtons(PLAYER_1, A_BUTTON|Z_TRIG) == 0)
    {
        tab_prev_highlight = 0;
        tab_next_highlight = 0;
        tab_start_highlight = 0;
        cheathighlighted = 0;

        if (frontCheckCursorOnPreviousTab())
        {
            tab_prev_highlight = 1;
        }
        else
        {
#ifdef GEVR
            /* Mario Characters' list is fourteen to a column from higher up (gevr_footsteps.c);
             * a longer list takes more rows, closer set */
            const s32 rows = gevrCheatPageRows(), top = gevrFootstepsCheatTop(), pitch = gevrCheatPagePitch();
#else
            const s32 rows = 0xC, top = 0x35, pitch = 0x14;
#endif

            if (totalunlockedcheats >= rows + 1)
            {
                i = totalunlockedcheats - (rows + 1);
                if ((s32) cursor_h_pos >= 0xDC)
                {
                    for (; i >= 0; i--)
                    {
                        if ((s32) cursor_v_pos >= (i * pitch) + top)
                        {
                            cheathighlighted = i + rows;
                            break;
                        }
                    }
                }
            }

            if (cheathighlighted == 0)
            {
                i = (totalunlockedcheats >= rows + 1)
                    ? rows - 1
                    : totalunlockedcheats - 1;

                for (; i >= 0; i--)
                {
                    if ((s32) cursor_v_pos >= (i * pitch) + top)
                    {
                        cheathighlighted = i;
                        break;
                    }
                }
            }
        }
    }

    if (joyGetButtonsPressedThisFrame(PLAYER_1, A_BUTTON|Z_TRIG))
    {
        if (tab_prev_highlight != 0)
        {
            tab_prev_selected = 1;
        }
        else
        {
            MP_menu_selected_option = 1;
        }

        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }
    else if (joyGetButtonsPressedThisFrame(0, 0x4000U) != 0)
    {
        tab_prev_selected = 1;
        sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, DOOR_METAL_CLOSE2_SFX, NULL);
    }

    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    set_item_visibility_in_objinstance(walletinst[0], SW_CLASSIFIED, 1);
    frontUpdateControlStickPosition();

    if (tab_prev_selected)
    {
#ifdef GEVR
        if (gevrCheatsFor != GEVR_CHEATS_SOLO)
        {
            /* back to Multiplayer's folder, on the page the Cheats row is on */
            frontChangeMenu(MENU_MP_OPTIONS, 0);
            return;
        }
#endif
        frontChangeMenu(MENU_MODE_SELECT, 0);
        setCursorPOSforMode(gamemode);
        return;
    }

    if (MP_menu_selected_option)
    {
#ifdef GEVR
        if (cheathighlighted < totalunlockedcheats) gevrCheatRowToggle(cheathighlighted);
        return;
#endif
    i = arrayUnlockedCheats[cheathighlighted];
        g_CheatActivated[i] = 1 - g_CheatActivated[i];
    }
}



// Address 0x7F017F5C NTSC
// Address 0x7F017EB8 PAL
Gfx * constructor_menu15_cheat(Gfx *DL)
{
    s32 padding;
    s32 strID;
    s32 var_fp;
    s32 sp88;
    s32 sp84;
    s32 sp80;
    s32 sp7C;
    u8 *temp_v0;
    s32 var_s5;

    DL = viSetFillColor(DL,0,0,0);
    DL = viFillScreen(DL);
#ifdef VERSION_EU
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
    DL = viFillScreen(DL);
#endif
    DL = frontSetupMenuBackground(DL);
    DL = microcode_constructor(DL);

#ifdef GEVR
    return gevrCheatPageDraw(DL);
#endif
#ifdef GEVR
    /* Mario Characters' list is fourteen to a column from higher up (gevr_footsteps.c) */
    const s32 rows = gevrFootstepsCheatRows(), top = gevrFootstepsCheatTop();
#else
    const s32 rows = 0xC, top = 0x35;
#endif

    for (var_fp = 0; var_fp < ((totalunlockedcheats >= rows + 1) ? rows : totalunlockedcheats); var_fp++)
    {
        temp_v0 = cheatGetMenuTextPointer(arrayUnlockedCheats[var_fp]);
        textMeasure(&sp80, &sp7C, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        sp88 = 0x37;
        sp84 = (var_fp * 0x14) + top;
        if ((var_fp == cheathighlighted) && (frontCheckCursorOnPreviousTab() == 0))
        {
            DL = microcode_constructor_related_to_menus(DL, sp88 - 2, sp84 - 1, sp88 + sp7C + 5, sp84 + 0xE, 0x32);
        }

        DL = frontPrintText(DL, &sp88, &sp84, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

        strID  = (g_CheatActivated[arrayUnlockedCheats[var_fp]]) ? getStringID(LTITLE, TITLE_STR_115_ON) : getStringID(LTITLE, TITLE_STR_116_OFF);
        temp_v0 = langGet(strID);
        textMeasure(&sp80, &sp7C, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

        sp88 = 0xB3;
        sp84 = (var_fp * 0x14) + top;

        DL = frontPrintText(DL, &sp88, &sp84, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, (g_CheatActivated[arrayUnlockedCheats[var_fp]]) ? 0xA00000FF : 0xFF, viGetX(), viGetY(), 0, 0);
    }

    if (totalunlockedcheats >= rows + 1)
    {
        for (var_fp = 0; var_fp < (totalunlockedcheats - rows); var_fp++)
        {
            temp_v0 = cheatGetMenuTextPointer(arrayUnlockedCheats[var_fp + rows]);
            textMeasure(&sp80, &sp7C, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            sp88 = 0xDC;
            sp84 = (var_fp * 0x14) + top;
            if ((var_fp + rows == cheathighlighted) && (frontCheckCursorOnPreviousTab() == 0))
            {
                DL = microcode_constructor_related_to_menus(DL, sp88 - 2, sp84 - 1, sp88 + sp7C + 5, sp84 + 0xE, 0x32);
            }

            DL = frontPrintText(DL, &sp88, &sp84, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0xFF, viGetX(), viGetY(), 0, 0);

            strID  = (g_CheatActivated[arrayUnlockedCheats[var_fp + rows]]) ? getStringID(LTITLE, TITLE_STR_115_ON) : getStringID(LTITLE, TITLE_STR_116_OFF);
            temp_v0 = langGet(strID);
            textMeasure(&sp80, &sp7C, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, 0);

            sp88 = 0x158;
            sp84 = (var_fp * 0x14) + top;
            strID = (g_CheatActivated[arrayUnlockedCheats[var_fp + rows]]) ? 0xA00000FF : 0xFF;

            DL = frontPrintText(DL, &sp88, &sp84, temp_v0, ptrFontZurichBoldChars, ptrFontZurichBold, strID, viGetX(), viGetY(), 0, 0);
        }
    }

    DL = frontAddPreviousTabText(DL);

    DL = frontDrawCursor(DL);

    return DL;
}


//********************************************************************************************************
//NO CONTROLLER SCREEN
//********************************************************************************************************
void init_menu16_nocontroller(void) {
    return;
}


void update_menu16_nocontrollers(void) {
    return;
}


void interface_menu16_nocontrollers(void) {
    return;
}


Gfx *constructor_menu16_nocontrollers(Gfx *DL)
{
    s32 y2;
    s32 x2;
    s32 x;
    s32 y;
    char *text;
    s32 conConnected = joyGetConnectedControllers();
    s32 numContCon = 0;

    if ((conConnected & 8)) {
        numContCon++;
    }
    if ((conConnected & 4)) {
        numContCon++;
    }
    if ((conConnected & 2)) {
        numContCon++;
    }
    DL = microcode_constructor(clear_framebuffer_black(DL));


    if ((numContCon == 0) || (numContCon == 1) || (numContCon == 2) || (numContCon == 3)) {
        text = langGet(getStringID(LTITLE, TITLE_STR_118_NOCONT)); //NO CONTROLLER IN CONTROLLER SOCKET 1
    }
    textMeasure(&y2, &x2, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = 0xDC - (x2 >> 1);
    y = 0x99 - (y2 >> 1);
#ifdef BUGFIX_R1
    if (j_text_trigger) {
        DL = textRenderOutlined(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, 0x8000FF, viGetX(), viGetY(), 0, 0);
    }
    else {
#endif
        DL = textRender(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
#ifdef BUGFIX_R1
    }
#endif


    if ((numContCon == 0) || (numContCon == 1) || (numContCon == 2) || (numContCon == 3)) {
        text = langGet(getStringID(LTITLE, TITLE_STR_119_ATTACHCONT)); //PLEASE POWER OFF AND ATTACH A CONTROLLER
    }
    textMeasure(&y2, &x2, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
    x = 0xDC - (x2 >> 1);
    y = 0xB1 - (y2 >> 1);
#ifdef BUGFIX_R1
    if (j_text_trigger) {
        DL = textRenderOutlined(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, 0x8000FF, viGetX(), viGetY(), 0, 0);
    }
    else {
#endif
        DL = textRender(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, -1, viGetX(), viGetY(), 0, 0);
#ifdef BUGFIX_R1
    }
#endif

    return DL;
}


void do_extended_cast_display(bool doExtended)
{
    full_actor_intro = doExtended;
    if (doExtended)
    {
        intro_character_index = 0;
        return;
    }
    intro_character_index = 1;
}


//********************************************************************************************************
//CAST SCREEN
//********************************************************************************************************
void init_menu18_displaycast(void)
{
    u8 *bufferPtr;
    s32 bufferRemaining;
    s32 allocSize;
    struct coord3d subOffset;
    struct texpool texPool;
    enum BODIES body;
    enum HEADS head;
    s32 weaponProp;
    ModelFileHeader *bodyHeader;
    ModelFileHeader *headHeader;
    ModelFileHeader *weaponHeader;
    s32 padding;
    bool flip;
    s32 cameraPreset;
    struct intro_random_rifles rifles;
    struct intro_random_pistols pistols;
    
    bufferPtr = ptr_logo_and_walletbond_DL;
    subOffset = zeroCoord;
    headHeader = NULL;
    flip = randomGetNext() & 1;

    if ((full_actor_intro != 0) && (intro_character_index == 0))
    {
        musicTrack1ApplySeqpVol(GEVR_MENU_MUSIC_VOL);
        g_musicXTrack1Fade = 0;
        musicTrack1Play(M_INTRO);
    }

    for (intro_animation_count = 0; intro_animation_table[intro_animation_count].animID >= 0; intro_animation_count++)
    {
        // empty
    }

    randomly_selected_intro_animation = randomGetNext() % ((u32) intro_animation_count);
    body = gevrCastTable()[intro_character_index].body;
    head = gevrCastTable()[intro_character_index].head;
    cameraPreset = intro_animation_table[randomly_selected_intro_animation].camera_preset;
    
    if (!gevrRomCastTable() && body == BODY_Special_Operations_Uniform)
    {
        // Keep the multiple assignments on the same line for matching.
        switch (randomGetNext() % 5U) 
        { 
            case 0: 
                break; 
            case 1: 
                body = BODY_Formal_Wear; head = HEAD_Male_Brosnan_Default; 
                break; 
            case 2: 
                body = BODY_Jungle_Fatigues; head = HEAD_Male_Brosnan_Default; 
                break; 
            case 3: 
                body = BODY_Parka; head = HEAD_Male_Brosnan_Default;
                break; 
            case 4: 
                body = BODY_Brosnan_Tuxedo; head = HEAD_Male_Brosnan_Tuxedo; 
            break; 
        } 
    } 
    else if (!gevrRomCastTable() && body == BODY_Natalya_Skirt)
    { 
        if (randomGetNext() & 1) 
        { 
            body = BODY_Natalya_Jungle_Fatigues; 
        } 
    } 
    else if (!gevrRomCastTable() && (body == BODY_Trevelyan_006) && (randomGetNext() & 1))
    { 
        body = BODY_Trevelyan_Janus; 
    } 

#ifdef GEVR
    /*
     * Mario Characters' cast keeps GoldenEye's draws on its own slots
     * (7F0187C4-7F0188B8): Mario (0x7A) in one of his outfits 0x16-0x19 with
     * the invisible head, Peach's slot (0x7C) now and then as 0x2D, Luigi's
     * (0x7B) as 8.
     */
    if (gevrRomFootsteps() && body == 0x7a)
    {
        const u32 pick = randomGetNext() % 5U;

        if (pick != 0)
        {
            body = 0x15 + (s32)pick;
            head = 0x4e;
        }
    }
    else if (gevrRomFootsteps() && body == 0x7c)
    {
        if (randomGetNext() & 1)
        {
            body = 0x2d;
        }
    }
    else if (gevrRomFootsteps() && body == 0x7b && (randomGetNext() & 1))
    {
        body = 8;
    }
#endif

    if (head == HEAD_RANDOM) 
    { 
        head = get_random_head(body); 
    } 

    allocSize = GEVR_CAST_TEXTURE_BYTES;
    bufferRemaining = GEVR_CAST_MODEL_BYTES;

    if (1);

    bufferRemaining = bufferRemaining + allocSize; 

    zbufSetBuffer(ALIGN64_V1((uintptr_t)bufferPtr + bufferRemaining), Z_BUFFER_4_3_WIDTH, Z_BUFFER_4_3_HEIGHT);
    texInitPool(&texPool, bufferPtr, allocSize);

    bufferRemaining -= allocSize;
    bufferPtr += allocSize;
    bodyHeader = c_item_entries[body].header;

    load_object_fill_header(c_item_entries[body].header, c_item_entries[body].filename, bufferPtr, bufferRemaining, &texPool);
    allocSize = ALIGN64_V2(get_pc_buffer_remaining_value(c_item_entries[body].filename));
    bufferRemaining -= allocSize;
    bufferPtr += allocSize;

    if (head >= 0)
    {
        headHeader = c_item_entries[head].header;
        load_object_fill_header(c_item_entries[head].header, c_item_entries[head].filename, bufferPtr, bufferRemaining, &texPool);
        allocSize = ALIGN64_V2(get_pc_buffer_remaining_value(c_item_entries[head].filename));
        bufferRemaining -= allocSize;
        bufferPtr += allocSize;
    }

    cast_model = setup_chr_instance(body, head, bodyHeader, headHeader, 0);
    modelSetScale((Model *) cast_model, 0.1f);

    if (cameraPreset != INTRO_WEAPON_TYPE_NONE)
    {
        if (cameraPreset == INTRO_WEAPON_TYPE_RIFLE)
        {
            rifles = random_rifles_in_intro;
            weaponProp = rifles.props[randomGetNext() % 6];
        }
        else
        {
            pistols = random_pistols_in_intro;
            weaponProp = pistols.props[randomGetNext() % 10];
        }

        // Replace Cougar Magnum with PP7 if Cradle has not been completed on any folder.
        if (!gevrRomCastTable() && weaponProp == PROP_CHRRUGER)
        {
            if (fileIsCradleCompletedAnyFolder() == FALSE)
            {
                weaponProp = PROP_CHRWPPK;
            }
        }

        // Replace Laser with PP7 if Aztec has not been completed on Secret Agent or 00 Agent on any folder.
        if (!gevrRomCastTable() && weaponProp == PROP_CHRLASER)
        {
            if (check_aztec_completed_any_folder_secret_00() == FALSE)
            {
                weaponProp = PROP_CHRWPPK;
            }
        }

        // Replace Golden Gun with PP7 if Egyptian has not been completed on 00 Agent on any folder.
        if (!gevrRomCastTable() && weaponProp == PROP_CHRGOLDEN)
        {
            if (fileIsEgyptCompletedOn00AnyFolder() == FALSE)
            {
                weaponProp = PROP_CHRWPPK;
            }
        }

        weaponHeader = PitemZ_entries[weaponProp].header;
        load_object_fill_header(weaponHeader, PitemZ_entries[weaponProp].filename, bufferPtr, bufferRemaining, &texPool);
        allocSize = ALIGN64_V2(get_pc_buffer_remaining_value(PitemZ_entries[weaponProp].filename));
        bufferRemaining -= allocSize;
        bufferPtr += allocSize;

        modelCalculateRwDataLen(weaponHeader);
        cast_model_weapon = modelmgrInstantiateModel(weaponHeader);
        modelSetScale(cast_model_weapon, 0.1f);
        cast_model_weapon->attachedto = cast_model;
        cast_model_weapon->attachedto_objinst = cast_model->obj->Switches[(flip != FALSE) ? (5) : (3)];
    }
    else
    {
        cast_model_weapon = NULL;
    }

    modelSetAnimTranslationScale(cast_model, 0.1f);
    setsuboffset(cast_model, &subOffset);
    setsubroty(cast_model, 0.0f);

#if defined VERSION_EU
    modelSetAnimPlaySpeed(cast_model, 0.6f, 0);
#else
    modelSetAnimPlaySpeed(cast_model, 0.5f, 0);
#endif
    modelSetAnimation(cast_model, animation_table_ptrs1[intro_animation_table[randomly_selected_intro_animation].animID], flip, intro_animation_table[randomly_selected_intro_animation].startframeoffset, intro_animation_table[randomly_selected_intro_animation].playback_speed, 0.0f);

    g_MenuTimer = 0;
    cast_camera_dist_start = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) * 80.0f) + 70.0f;
    cast_camera_dist_end = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) * 80.0f) + 70.0f;
    cast_camera_angle_start = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) - 0.5f) * M_TAU_F;
    cast_camera_angle_end = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) - 0.5f) * 2.5132742f;
    cast_camera_height_start = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) * 200.0f) + (-100.0f);
    cast_camera_height_end = ((((f32) ((u32) randomGetNext())) * (1.0f / U32_MAX)) * 200.0f) + (-100.0f);
    cast_camera_dist = cast_camera_dist_start;
    cast_camera_angle = cast_camera_angle_start;
    cast_camera_height = cast_camera_height_start;
    cast_camera_reset = TRUE;
    cast_rootpos_smoothed.f[0] = 0.0f;
    cast_rootpos_smoothed.f[1] = 0.0f;
    cast_rootpos_smoothed.f[2] = 0.0f;
}


void update_menu18_displaycast(void) {
    if (cast_model != 0) {
        clear_aircraft_model_obj(cast_model);
    }
    if (cast_model_weapon != 0) {
        clear_model_obj(cast_model_weapon);
        return;
    }
}


// Address 0x7F018F60 NTSC

void interface_menu18_displaycast(void)
{
    s32 f;

    // Unlike all other menu functions, this one uses a FOV of 46.0 degrees instead of 60.0 degrees.
    viSetFovY(46.0f);
    viSetZRange(10.0f, 2000.0f);
    viSetUseZBuf(TRUE);
    viSetAspect(ASPECT_RATIO_SD);
    set_cur_player_screen_size(440, 330);
    viSetViewSize(440, 330);
    set_cur_player_viewport_size(0, 0);
    viSetViewPosition(0, 0);

    g_MenuTimer += g_ClockTimer;

#if defined(REFRESH_PAL)
#define INTERFACE_MENU18_TIMER 151
#else
#define INTERFACE_MENU18_TIMER 181
#endif

    if (g_MenuTimer >= INTERFACE_MENU18_TIMER)
    {
#undef INTERFACE_MENU18_TIMER
        intro_character_index++;

        while (1)
        {
            if (gevrCastTable()[intro_character_index].flag && full_actor_intro == 0 && 1)
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Moonraker_Elite_1_Male) && (check_aztec_completed_any_folder_secret_00()) == 0)
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Moonraker_Elite_2_Female) && (check_aztec_completed_any_folder_secret_00() == 0))
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Mayday) && (check_aztec_completed_any_folder_secret_00() == 0 && (randomGetNext() % 0x2710U)))
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Jaws) && (check_aztec_completed_any_folder_secret_00() == 0 && (randomGetNext() % 0x2710U)))
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Oddjob) && (fileIsEgyptCompletedOn00AnyFolder() == 0 && (randomGetNext() % 0x2710U)))
            {
                intro_character_index++;
                continue;
            }

            if (!gevrRomCastTable() && (gevrCastTable()[intro_character_index].body == BODY_Baron_Samedi) && (fileIsEgyptCompletedOn00AnyFolder() == 0 && (randomGetNext() % 0x2710U) ))
            {
                intro_character_index++;
                continue;
            }

            break;
        }

        f = intro_character_index;

        if (gevrCastTable()[f].body < 0)
        {
            intro_character_index = 0;
            f = 0;
        }

        if (intro_character_index > 0)
        {
            frontChangeMenu(MENU_DISPLAY_CAST, 1);
        }
        else if (full_actor_intro != 0)
        {
            frontChangeMenu(MENU_MISSION_SELECT, 1);
            set_cursor_to_stage_solo(GEVR_SP_CRADLE);
            full_actor_intro = 0;
        }
        else
        {
            select_ramrom_to_play();
        }
    }

    else if ((joyGetButtonsPressedThisFrame(PLAYER_1, 0xFFFF) != 0) && (!full_actor_intro))
    {
        frontChangeMenu(MENU_FILE_SELECT, TRUE);
    }
}


Gfx *constructor_menu18_displaycast(Gfx *DL)
{
    coord3d campos = cast_camera_pos;
    coord3d tarpos = cast_camera_target;
    coord3d up = cast_camera_up;
    Light *light;
    Mtxf mtx;
    ModelRenderData renderdata = cast_renderdata_default;
    s32 pad1A4;
    s32 pad1A0;
    Mtxf mtx2;
    s32 x;
    s32 y;
    s32 textwidth;
    s32 textheight;
    s32 i;
    f32 menufrac = (f32)g_MenuTimer / CAST_INTRO_LEN_F;
    f32 fade;
    char *text;
    coord3d vec = cast_camera_offset;
    coord3d suboffset;
    s32 pad120;
    s32 pad124;
    Mtx lookatmtx;
    s32 padDC;
 
    if (g_MenuTimer < 0 || g_MenuTimer >= CAST_INTRO_LEN)
    {
        fade = 0.0f;
    }
    else if (g_MenuTimer < CAST_INTRO_FADE)
    {
        fade = (f32)g_MenuTimer / CAST_INTRO_FADE_F;
    }
    else if (g_MenuTimer >= CAST_INTRO_FADEOUT)
    {
        fade = (f32)(CAST_INTRO_LEN - g_MenuTimer) / CAST_INTRO_FADE_F;
    }
    else
    {
        fade = 1.0f;
    }
 
    DL = viFillScreen(viSetFillColor(DL, 0, 0, 0));
 
    cast_camera_dist = (cast_camera_dist_end - cast_camera_dist_start) * menufrac + cast_camera_dist_start;
    cast_camera_angle = (cast_camera_angle_end - cast_camera_angle_start) * menufrac + cast_camera_angle_start;
    cast_camera_height = (cast_camera_height_end - cast_camera_height_start) * menufrac + cast_camera_height_start;
 
    if (cast_camera_angle < 0.0f)
    {
        cast_camera_angle += M_TAU_F;
    }
 
    campos.x = cast_camera_dist * sinf(cast_camera_angle) + cosf(cast_camera_angle) * 0.2f * cast_camera_dist;
    campos.y = cast_camera_height;
    campos.z = cast_camera_dist * cosf(cast_camera_angle) - sinf(cast_camera_angle) * 0.2f * cast_camera_dist;
 
    tarpos.x += cosf(cast_camera_angle) * 0.2f * cast_camera_dist;
    tarpos.z += -sinf(cast_camera_angle) * 0.2f * cast_camera_dist;
 
    light = dynAllocateLights(2);
 
    guLookAtReflect(&lookatmtx, (LookAt *)light, 0.0f, 0.0f, 4000.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
 
    gSPNumLights(DL++, 1); \
    gSPLight(DL++, &gelogolight.l[0], 1); \
    gSPLight(DL++, &gelogolight, 2);
 
    gSPLookAt(DL++, light);
 
    modelTickAnim(cast_model, g_ClockTimer, 1);
    modelSetDistanceDisabled(1);
    sub_GAME_7F073FC8(0);
    subcalcpos(cast_model);
 
    if (cast_model_weapon != NULL && cast_model_weapon->obj->Switches[0] != NULL)
    {
        modelGetNodeRwData( cast_model_weapon, cast_model_weapon->obj->Switches[0])->Gunfire.visible = 0;
    }
 
    if (cast_model_weapon != NULL && cast_model_weapon->obj->Switches[2] != NULL)
    {
        modelGetNodeRwData(cast_model_weapon, cast_model_weapon->obj->Switches[2])->Switch.visible = 0;
    }
 
    renderdata.mtxlist = (Mtxf *)dynAllocate(cast_model->obj->numMatrices << 6);
 
    matrix_4x4_set_identity(&mtx);
 
    renderdata.basemtx = &mtx;
 
    subcalcmatrices(&renderdata, cast_model);
    getsuboffset(cast_model, &suboffset);
 
    if (cast_camera_reset)
    {
        cast_rootpos_smoothed.y = suboffset.y;
    }
 
    vec.f[0] = (suboffset.x - cast_rootpos_smoothed.x) / g_GlobalTimerDelta;
    vec.f[1] = (suboffset.y - cast_rootpos_smoothed.y) / g_GlobalTimerDelta;
    vec.f[2] = (suboffset.z - cast_rootpos_smoothed.z) / g_GlobalTimerDelta;
 
    if (cast_camera_reset)
    {
        cast_rootvel_accumulator.x = vec.f[0] / CAST_DAMP_COMP;
        cast_rootvel_accumulator.y = vec.f[1] / CAST_DAMP_COMP;
        cast_rootvel_accumulator.z = vec.f[2] / CAST_DAMP_COMP;
    }
 
    for (i = 0; i < g_ClockTimer; i++)
    {
        cast_rootvel_accumulator.x = vec.f[0] + CAST_DAMP * cast_rootvel_accumulator.x;
        cast_rootvel_accumulator.y = vec.f[1] + CAST_DAMP * cast_rootvel_accumulator.y;
        cast_rootvel_accumulator.z = vec.f[2] + CAST_DAMP * cast_rootvel_accumulator.z;
    }
 
    cast_rootvel_smoothed.x = cast_rootvel_accumulator.x * CAST_DAMP_COMP;
    cast_rootvel_smoothed.y = cast_rootvel_accumulator.y * CAST_DAMP_COMP;
    cast_rootvel_smoothed.z = cast_rootvel_accumulator.z * CAST_DAMP_COMP;
 
    cast_rootpos_smoothed.x += cast_rootvel_smoothed.x * g_GlobalTimerDelta;
    cast_rootpos_smoothed.y += cast_rootvel_smoothed.y * g_GlobalTimerDelta;
    cast_rootpos_smoothed.z += cast_rootvel_smoothed.z * g_GlobalTimerDelta;
 
    mtx4TransformVecInPlace(cast_model->render_pos, &vec);
 
    vec.f[0] -= cast_rootpos_smoothed.x;
    vec.f[1] -= cast_rootpos_smoothed.y;
    vec.f[2] -= cast_rootpos_smoothed.z;
 
    if (cast_camera_reset)
    {
        cast_camera_reset = FALSE;

        cast_target_accumulator.x = vec.f[0] / CAST_DAMP_COMP;
        cast_target_accumulator.y = vec.f[1] / CAST_DAMP_COMP;
        cast_target_accumulator.z = vec.f[2] / CAST_DAMP_COMP;
    }
 
    for (i = 0; i < g_ClockTimer; i++)
    {
        cast_target_accumulator.x = vec.f[0] + CAST_DAMP * cast_target_accumulator.x;
        cast_target_accumulator.y = vec.f[1] + CAST_DAMP * cast_target_accumulator.y;
        cast_target_accumulator.z = vec.f[2] + CAST_DAMP * cast_target_accumulator.z;
    }
 
    cast_target_smoothed.x = cast_target_accumulator.x * CAST_DAMP_COMP;
    cast_target_smoothed.y = cast_target_accumulator.y * CAST_DAMP_COMP;
    cast_target_smoothed.z = cast_target_accumulator.z * CAST_DAMP_COMP;
 
    vec.f[0] = cast_rootpos_smoothed.x + cast_target_smoothed.x;
    vec.f[1] = (cast_rootpos_smoothed.y + cast_target_smoothed.y) - 10.0f;
    vec.f[2] = cast_rootpos_smoothed.z + cast_target_smoothed.z;
 
    tarpos.x += vec.f[0];
    tarpos.y += vec.f[1];
    tarpos.z += vec.f[2];
 
    campos.x += cast_rootpos_smoothed.x;
    campos.y += cast_rootpos_smoothed.y + 52.5f;
    campos.z += cast_rootpos_smoothed.z;
 
    matrix_4x4_set_lookat_target(&mtx, campos.x, campos.y, campos.z, tarpos.x, tarpos.y, tarpos.z, up.x, up.y, up.z);
 
    renderdata.basemtx = &mtx;
    renderdata.mtxlist = (Mtxf *)dynAllocate(cast_model->obj->numMatrices << 6);
 
    subcalcmatrices(&renderdata, cast_model);
 
    if (cast_model_weapon != NULL)
    {
        renderdata.basemtx = modelFindNodeMtx(cast_model, cast_model_weapon->attachedto_objinst, 0);
 
        if (cast_model_weapon->attachedto_objinst == cast_model->obj->Switches[5])
        {
            matrix_4x4_set_rotation_around_z(M_PI_F, &mtx2);
            matrix_4x4_multiply_in_place(renderdata.basemtx, &mtx2);
 
            renderdata.basemtx = &mtx2;
        }
 
        renderdata.mtxlist = (Mtxf *)dynAllocate(cast_model_weapon->obj->numMatrices << 6);
 
        instcalcmatrices(&renderdata, cast_model_weapon);
    }
 
    renderdata.PropType = PROP_TYPE_EXPLOSION;
    renderdata.zbufferenabled = TRUE;
    renderdata.gdl = DL;
    renderdata.flags = 3;
 
    subdraw(&renderdata, cast_model);
 
    if (cast_model_weapon != NULL)
    {
        subdraw(&renderdata, cast_model_weapon);
    }
 
    DL = renderdata.gdl;
 
    modelSetDistanceDisabled(0);
 
    for (i = 0; i < cast_model->obj->numMatrices; i++)
    {
        matrix_4x4_copy(&((s8 *)cast_model->render_pos)[i * sizeof(Mtxf)], &mtx2);
        matrix_4x4_f32_to_s32(&mtx2, &((Mtxf *)cast_model->render_pos)[i]);
    }
 
    if (cast_model_weapon != NULL)
    {
        for (i = 0; i < cast_model_weapon->obj->numMatrices; i++)
        {
            matrix_4x4_copy(&((s8 *)cast_model_weapon->render_pos)[i * sizeof(Mtxf)], &mtx2);
 
            matrix_4x4_f32_to_s32(&mtx2, &((Mtxf *)cast_model_weapon->render_pos)[i]);
        }
    }
 
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, 440, 330);
    gDPPipeSync(DL++);
    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetColorDither(DL++, G_CD_DISABLE);
    gDPSetTexturePersp(DL++, G_TP_NONE);
    gDPSetAlphaCompare(DL++, G_AC_NONE);
    gDPSetTextureLOD(DL++, G_TL_TILE);
    gDPSetTextureFilter(DL++, G_TF_BILERP);
    gDPSetTextureConvert(DL++, G_TC_FILT);
    gDPSetTextureLUT(DL++, G_TT_NONE);
    gDPSetRenderMode(DL++, G_RM_CLD_SURF, G_RM_CLD_SURF2);
    gDPSetCombineMode(DL++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(DL++, 0, 0, 0, 0, 0, 0xFF - (s32)(255.0f * fade));
    gDPFillRectangle(DL++, 0, 0, 440, 330);
    gDPPipeSync(DL++);
    gDPSetColorDither(DL++, G_CD_BAYER);
    gDPSetTexturePersp(DL++, G_TP_PERSP);
    gDPSetTextureLOD(DL++, G_TL_LOD);
 
    DL = microcode_constructor(DL);
 
    if (full_actor_intro == FALSE)
    {
        text = langGet( (u16)gevrCastTable()[intro_character_index].text1);
 
        textMeasure(&textheight, &textwidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
 
        x = 315 - textwidth / 2;
        y = 108;
 
        DL = microcode_constructor_related_to_menus(DL, x, 108, x + textwidth + 1, textheight + 109, 0);
 
        DL = textRender(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, (u32)(255.0f * fade) | 0xFFFFFF00, viGetX(), viGetY(), 0, 0);
    }
 
    text = langGet((u16)gevrCastTable()[intro_character_index].text2);
 
    textMeasure(&textheight, &textwidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
 
    x = 315 - textwidth / 2;
    y = 152;
 
    DL = microcode_constructor_related_to_menus(DL, x, 152, x + textwidth + 1, textheight + 153, 0);
 
    DL = textRender(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, (u32)(255.0f * fade) | 0xFFFFFF00, viGetX(), viGetY(), 0, 0);
 
    text = langGet((u16)gevrCastTable()[intro_character_index].text3);
 
    textMeasure(&textheight, &textwidth, text, ptrFontZurichBoldChars, ptrFontZurichBold, 0);
 
    x = 315 - textwidth / 2;
    y = 174;
 
    DL = microcode_constructor_related_to_menus(DL, x, 174, x + textwidth + 1, textheight + 175, 0);
 
    return textRender(DL, &x, &y, text, ptrFontZurichBoldChars, ptrFontZurichBold, (u32)(255.0f * fade) | 0xFFFFFF00, viGetX(), viGetY(), 0, 0);
}


//********************************************************************************************************
//SPECTRUM EMULATOR
//********************************************************************************************************
void init_menu19_spectrum(void)
{
    #if defined(LEFTOVERSPECTRUM)
    SPECTRUMROMS rom = ROM_SABRE;

    if (!joyGetButtons(2, L_CBUTTONS))
    {
        if (joyGetButtons(2, R_CBUTTONS))
        {
            rom = ROM_ATIC;
        }
        else if (joyGetButtons(2, U_CBUTTONS))
        {
            rom = ROM_JETPAC;
        }
        else if (joyGetButtons(2, D_CBUTTONS))
        {
            rom = ROM_JETMAN;
        }
        else if (joyGetButtons(2, L_JPAD))
        {
            rom = ROM_ALIEN8;
        }
        else if (joyGetButtons(2, R_JPAD))
        {
            rom = ROM_GUNFRIGHT;
        }
        else if (joyGetButtons(2, U_JPAD))
        {
            rom = ROM_UNDER;
        }
        else
        {
            rom = ROM_SABRE;
            if (joyGetButtons(2, D_JPAD))
            {
                rom = ROM_KNIGHTLORE;
            }
        }
    }
    init_spectrum_game(rom);
    #endif
}


void update_menu19_spectrum(void) 
{
    return;
}


void interface_menu19_spectrum(void)
{
    #if defined(LEFTOVERSPECTRUM)
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
    run_spectrum_game();
    #endif
}


#if !defined(LEFTOVERSPECTRUM)
Gfx* constructor_menu19_spectrum(Gfx* DL)
{
    return DL;
}
#else
// Address 0x7F01A4E0 NTSC
Gfx * constructor_menu19_spectrum(Gfx * DL)
{
    DL = clear_framebuffer_black(DL);

    gDPSetCycleType(DL++, G_CYC_1CYCLE);
    gDPSetRenderMode(DL++, G_RM_AA_OPA_SURF, G_RM_AA_OPA_SURF2);
    gSPClearGeometryMode(DL++, G_SHADE | G_SHADING_SMOOTH);
    gDPSetCombineMode(DL++, G_CC_DECALRGB, G_CC_DECALRGB);
    gDPSetTextureFilter(DL++, G_TF_POINT);
    gDPSetTextureImage(DL++, G_IM_FMT_CI, G_IM_SIZ_16b, 1, color_palette_entries_50_percent);
    gDPSetTile(DL++, G_IM_FMT_RGBA, G_IM_SIZ_4b, 1, 0x100, G_TX_LOADTILE, 0, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOMIRROR | G_TX_WRAP, G_TX_NOMASK, G_TX_NOLOD);
    gDPLoadSync(DL++);
    gDPLoadTLUTCmd2(DL++, G_TX_LOADTILE, 7);
    gDPPipeSync(DL++);
    gDPSetTextureLUT(DL++, G_TT_RGBA16);

    DL = spectrum_draw_screen(DL);

    return DL;
}
#endif


#ifdef GEVR
/*
 * The pre-match lobby (docs/match-lobby.md): an online deathmatch party
 * gathers on the title stage, no map loaded, each local player's Multiplayer
 * Options folder up in their part of the screen (mpmenu.c gevrLobbyStage*),
 * the file select's music quietly under it, until the host's START loads the
 * map. Like the original's multiplayer setup, in the front end.
 */
extern s32 gevrInMatchLobby(void);
extern void gevrLobbyStageReset(void);
extern void gevrLobbyStageTick(void);
extern Gfx *gevrLobbyStageDraw(Gfx *DL);
#define GEVR_LOBBY_MUSIC_VOL ((u16)((u32)GEVR_MENU_MUSIC_VOL * 2 / 5))   /* the file select's music, quietly */

/* net_core.c netApplyMatchConfig, before the lobby's title stage loads */
void gevrMatchLobbyArrive(void)
{
    menu_update = MENU_MP_LOBBY;
}

/*
 * A folder page of slot's own (the pre-match lobby: each local player has one). box: its part of
 * the screen, GE_PAGE_BOX_UNITS to the width and the height (gevr_mpoptions.c gevrLobbyPageBox),
 * NULL the whole of it. The folder is drawn as for every other page, its paper (FRONT_PAPER_*)
 * the one the page is written on, and what follows until frontFolderPageEnd is on it.
 */
Gfx *frontFolderPageBegin(Gfx *DL, s32 slot, const s32 *box, s32 paper)
{
    s32 i;

    frontFolderFor(slot);
    for (i = 0; i < 4; i++) s_folderBox[s_folderSlot][i] = box != NULL ? box[i] / (f32)GE_PAGE_BOX_UNITS : 0.0f;
    if (box != NULL) gSPPageBoxEXT(DL++, box[0], box[1], box[2], box[3]);
    /*
     * Every page from the state the frame gives the first (lv.c does it for each player's view
     * of a split screen): the page before may have left its own, and its camera (Select
     * Character's strip).
     */
    gSPDisplayList(DL++, &dlFastPipelineSetup);
    gSPDisplayList(DL++, &dlZBufferGeometry);
    DL = viSetupCurrentPlayerView(DL);
    gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, viGetX(), viGetY());
    disable_all_switches(walletinst[0]);
    set_item_visibility_in_objinstance(walletinst[0], SW_TABS, 1);
    if (paper == FRONT_PAPER_PHOTOS) set_item_visibility_in_objinstance(walletinst[0], SW_SLIDES, 1);
    else if (paper == FRONT_PAPER_BLANK) set_item_visibility_in_objinstance(walletinst[0], SW_BLANK, 1);
    else
    {
        set_item_visibility_in_objinstance(walletinst[0], SW_OHMSS, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_PAPER, 1);
        set_item_visibility_in_objinstance(walletinst[0], SW_CONFIDENTIAL2, 1);
    }
    return microcode_constructor(frontSetupMenuBackground(DL));
}

Gfx *frontFolderPageEnd(Gfx *DL)
{
    if (s_folderBox[s_folderSlot][2] > 0.0f) gSPPageBoxEXT(DL++, 0, 0, 0, 0);
    frontFolderFor(0);
    return DL;
}

static void init_menu_mplobby(void)
{
    fileValidateSaves();   /* the folder's music and effects volumes, as the legal screen reads them */
    load_walletbond();
    screen_size = SCREEN_SIZE_440x330;
    gevrLobbyStageReset();
    sndApplyVolumeAllSfxSlot(GEVR_MENU_SFX_VOL);
    musicTrack1ApplySeqpVol(GEVR_LOBBY_MUSIC_VOL);
    g_musicXTrack1Fade = MUSIC_FADESTATE_UNSET;
    musicTrack1Play(M_FOLDERS);
    maybe_is_in_menu = FALSE;
    g_MenuTimer = 0;
}

static void interface_menu_mplobby(void)
{
    /* the folder's camera, as its other pages' (interface_menu0E_mpoptions) */
    viSetFovY(FOV_Y_F);
    viSetAspect(ASPECT_RATIO_SD);
    viSetZRange(100.0f, 10000.0f);
    viSetUseZBuf(0);
    g_MenuTimer++;
    gevrLobbyStageTick();
}

static Gfx *constructor_menu_mplobby(Gfx *DL)
{
    DL = clear_framebuffer_black(DL);
    return gevrLobbyStageDraw(DL);
}
#endif

void frontChangeMenu(MENU menu, s32 reload)
{
#ifdef GEVR
    /* the folders with a co-op party live lead back into it (a folder chosen: the host's
     * Hosting page, the party's mission select), a loop with no way out (owner
     * 2026-12-20). Every way there ends the party first (gevrCoopPartyEnd); the party's
     * own first visit is net_core.c's menu_update, not this. test_coop_back.py */
    if (menu == MENU_FILE_SELECT && gevrCoopSession())
    {
        sysLogPrintf(LOG_ERROR, "menu: to the folders with a co-op party live");
    }
#endif
    if ((menu == MENU_RUN_STAGE) || (menu == MENU_SPECTRUM_EMU))
    {
        is_emulating_spectrum = TRUE;
    }

    if (reload)
    {
        menu_update = menu;
        return;
    }

    maybe_prev_menu = menu;
}


MENU get_currentmenu(void)
{
  return current_menu;
}


void menu_init(void)
{
    s32 var_v0;

    if (current_menu == MENU_SWITCH_SCREENS)
    {
        if (spectrum_related_flag != 0)
        {
            if (viGetFrameBuf2() == (cfb_16[1]))
            {
                screen_size = SCREEN_SIZE_440x330;
                spectrum_related_flag = 0;
            }
        }
        else if ((is_emulating_spectrum != 0) && (viGetFrameBuf2() == cfb_16[0]))
        {
            screen_size = SCREEN_SIZE_320x240;
            is_emulating_spectrum = 0;
        }
    }

#if defined(VERSION_EU)
#define MENU_INIT_ASPECT_440 ASPECT_RATIO_EU_400_330
#define MENU_INIT_ASPECT_320 ASPECT_RATIO_EU_320_272
#else
#define MENU_INIT_ASPECT_440 ASPECT_RATIO
#define MENU_INIT_ASPECT_320 ASPECT_RATIO
#endif

    if (screen_size != SCREEN_SIZE_320x240)
    {
        if (viGetFrameBuf2() == (cfb_16[1]))
        {
            viSetFrameBuf2((u8 *)ptr_menu_videobuffer);
        }

        viSetAspect(MENU_INIT_ASPECT_440);
        viSetXY(440, 330);
        viSetBuf(440, 330);
        set_cur_player_screen_size(440, 330);
        viSetViewSize(440, 330);
        set_cur_player_viewport_size(0, 0);
        viSetViewPosition(0, 0);
    }
    else
    {
        viSetAspect(MENU_INIT_ASPECT_320);
        viSetXY(320, SCREEN_HEIGHT);
        viSetBuf(320, SCREEN_HEIGHT);
        set_cur_player_screen_size(320, SCREEN_HEIGHT);
        viSetViewSize(320, SCREEN_HEIGHT);
        set_cur_player_viewport_size(0, 0);
        viSetViewPosition(0, 0);
    }

#undef MENU_INIT_ASPECT_440
#undef MENU_INIT_ASPECT_320

#ifdef GEVR
    gevrLevelJumpProbe();
    gevrCoopMenuTick();   /* co-op (#94): the host's screen out, the others' in */
    /* Restart Game (port/include/gevr_resume.h): straight to the file select, Options open */
    {
        static s32 s_resumeDone;

        if (!s_resumeDone)
        {
            s_resumeDone = 1;
            if (gevrResumeIs(GEVR_RESUME_OPTIONS) && current_menu != MENU_FILE_SELECT)
            {
                fileValidateSaves();
                menu_update = MENU_FILE_SELECT;
                gevrNativePauseOpenPanel();
            }
            else if (gevrResumeIs(GEVR_RESUME_ONLINE))
            {
                gevrToOnline = TRUE;   /* a match left: Multiplayer's Online folder */
            }
        }
    }
    /* Multiplayer's page left: the session has its own screens now. It stayed on for the whole
     * party, and the page opened again (a joined player hosting after the host left: B on
     * mission select, Hosting) drew its rows and read no input: B and Cancel did nothing and
     * only quitting the game got out (owner 2026-12-26) */
    if (current_menu != MENU_MP_OPTIONS) gevrOnlineEntering = FALSE;
    /* the Online folder, on Multiplayer's page: for the resume above, or for a join
     * the online engine began at the title (an invite, a link); open before the
     * page's first frame, which sends a lone pad back to the mode select */
    if (gevrOnlineShowPending() && !gevrOnlineFolderIsOpen() && !gevrOnlineEntering)
    {
        gevrToOnline = TRUE;
    }
    if (gevrToOnline && !gevrInMatchLobby())
    {
        gevrToOnline = FALSE;
        gevrOnlineFolderOpen();
        if (current_menu != MENU_MP_OPTIONS) menu_update = MENU_MP_OPTIONS;
    }
    /* the pre-match lobby: its screen, whatever the title stage started on (the legal screen at boot) */
    if (gevrInMatchLobby() && current_menu != MENU_MP_LOBBY && menu_update != MENU_MP_LOBBY &&
        maybe_prev_menu != MENU_MP_LOBBY)
    {
        menu_update = MENU_MP_LOBBY;
    }
#endif
    if (
        ((menu_update > MENU_INVALID) || (maybe_prev_menu > MENU_INVALID))
        && (current_menu != MENU_SWITCH_SCREENS))
    {
        switch(current_menu) {
            case MENU_LEGAL_SCREEN:           update_menu00_legalscreen();          break;
            case MENU_NINTENDO_LOGO:          update_menu01_nintendo();             break;
            case MENU_RAREWARE_LOGO:          update_menu02_rareware();             break;
            case MENU_EYE_INTRO:              update_menu_03_gunbarrel();                 break;
            case MENU_GOLDENEYE_LOGO:         update_menu04_goldeneye();            break;
            case MENU_FILE_SELECT:            update_menu05_filesel();              break;
            case MENU_MODE_SELECT:            update_menu06_modesel();              break;
            case MENU_MISSION_SELECT:         update_menu07_missionsel();           break;
            case MENU_DIFFICULTY:             update_menu08_difficulty();           break;
            case MENU_007_OPTIONS:            update_menu09_007options();           break;
            case MENU_BRIEFING:               update_menu0A_briefing();             break;
            case MENU_MISSION_FAILED:         update_menu0C_missionfailed();        break;
            case MENU_MISSION_COMPLETE:       update_menu0D_missioncomplete();      break;
            case MENU_MP_OPTIONS:             update_menu0E_mpoptions();            break;
            case MENU_MP_SCENARIO_SELECT:     update_menu13_mpscenario();           break;
            case MENU_MP_CHAR_SELECT:         update_menu0F_mpcharsel();            break;
            case MENU_MP_TEAMS:               update_menu14_mpteams();              break;
            case MENU_MP_HANDICAP:            update_menu10_mphandicap();           break;
            case MENU_MP_CONTROL_STYLE:       update_menu11_mpcontrols();           break;
            case MENU_MP_STAGE_SELECT:        update_menu12_mpstage();              break;
            case MENU_CHEAT:                  update_menu15_cheat();                break;
            case MENU_NO_CONTROLLERS:         update_menu16_nocontrollers();        break;
            case MENU_DISPLAY_CAST:           update_menu18_displaycast();          break;
            case MENU_SPECTRUM_EMU:           update_menu19_spectrum();             break;
        }

        if (menu_update > MENU_INVALID)
        {
            current_menu = MENU_SWITCH_SCREENS;
            reset_menutimer();
        }
    }

    if (maybe_prev_menu > MENU_INVALID)
    {
        current_menu = maybe_prev_menu;
        maybe_prev_menu = MENU_INVALID;

        switch(current_menu) {
            case MENU_LEGAL_SCREEN:           init_menu00_legalscreen();            break;
            case MENU_NINTENDO_LOGO:          init_menu01_nintendo();               break;
            case MENU_RAREWARE_LOGO:          init_menu02_rarelogo();               break;
            case MENU_EYE_INTRO:              init_menu03_gunbarrel();               break;
            case MENU_GOLDENEYE_LOGO:         init_menu04_goldeneyelogo();          break;
            case MENU_FILE_SELECT:            init_menu05_fileselect();             break;
            case MENU_MODE_SELECT:            init_menu06_modeselect();             break;
            case MENU_MISSION_SELECT:         init_menu07_missionselect();          break;
            case MENU_DIFFICULTY:             init_menu08_difficultyselect();       break;
            case MENU_007_OPTIONS:            init_menu09_007difficultyselect();    break;
            case MENU_BRIEFING:               init_menu0A_briefing();               break;
            case MENU_RUN_STAGE:              init_menu0B_runstage();               break;
            case MENU_MISSION_FAILED:         init_menu0C_missionfailed();          break;
            case MENU_MISSION_COMPLETE:       init_menu0D_missioncomplete();        break;
            case MENU_MP_OPTIONS:             init_menu0E_mpoptions();              break;
            case MENU_MP_SCENARIO_SELECT:     init_menu13_mpscenariosel();          break;
            case MENU_MP_CHAR_SELECT:         init_menu0f_mpcharsel();              break;
            case MENU_MP_TEAMS:               init_menu14_mpteamsel();              break;
            case MENU_MP_HANDICAP:            init_menu10_mphandicap();             break;
            case MENU_MP_CONTROL_STYLE:       init_menu11_mpcontrol();              break;
            case MENU_MP_STAGE_SELECT:        init_menu12_mpstage();                break;
            case MENU_CHEAT:                  init_menu15_cheat();                  break;
            case MENU_NO_CONTROLLERS:         init_menu16_nocontroller();           break;
            case MENU_DISPLAY_CAST:           init_menu18_displaycast();            break;
            case MENU_SPECTRUM_EMU:           init_menu19_spectrum();               break;
#ifdef GEVR
            case MENU_MP_LOBBY:               init_menu_mplobby();                  break;
            case MENU_ACHIEVEMENTS:           init_menu_achievements();             break;
#endif
        }
    }

    switch(current_menu) {
        case MENU_LEGAL_SCREEN:           interface_menu00_legalscreen();           break;
        case MENU_SWITCH_SCREENS:         interface_menu17_switchscreens();         break;
        case MENU_NINTENDO_LOGO:          interface_menu01_nintendo();              break;
        case MENU_RAREWARE_LOGO:          interface_menu02_rareware();              break;
        case MENU_EYE_INTRO:              interface_menu03_eye();                   break;
        case MENU_GOLDENEYE_LOGO:         interface_menu04_goldeneyelogo();         break;
        case MENU_FILE_SELECT:            interface_menu05_fileselect();            break;
        case MENU_MODE_SELECT:            interface_menu06_modesel();               break;
        case MENU_MISSION_SELECT:         interface_menu07_missionsel();            break;
        case MENU_DIFFICULTY:             interface_menu08_difficulty();            break;
        case MENU_007_OPTIONS:            interface_menu09_007options();            break;
        case MENU_BRIEFING:               interface_menu0A_briefing();              break;
        case MENU_MISSION_FAILED:         interface_menu0C_missionfailed();         break;
        case MENU_MISSION_COMPLETE:       interface_menu0D_missioncomplete();       break;
        case MENU_MP_OPTIONS:             interface_menu0E_mpoptions();             break;
        case MENU_MP_SCENARIO_SELECT:     interface_menu13_mpscenario();            break;
        case MENU_MP_CHAR_SELECT:         interface_menu0F_mpcharsel();             break;
        case MENU_MP_TEAMS:               interface_menu14_mpteams();               break;
        case MENU_MP_HANDICAP:            interface_menu10_mphandicap();            break;
        case MENU_MP_CONTROL_STYLE:       interface_menu11_mpcontrols();            break;
        case MENU_MP_STAGE_SELECT:        interface_menu12_mpstage();               break;
        case MENU_CHEAT:                  interface_menu15_cheat();                 break;
        case MENU_NO_CONTROLLERS:         interface_menu16_nocontrollers();         break;
        case MENU_DISPLAY_CAST:           interface_menu18_displaycast();           break;
        case MENU_SPECTRUM_EMU:           interface_menu19_spectrum();              break;
#ifdef GEVR
        case MENU_MP_LOBBY:               interface_menu_mplobby();                 break;
        case MENU_ACHIEVEMENTS:           interface_menu_achievements();            break;
#endif
        case MENU_RUN_STAGE:
            if (interface_menu0B_runstage())
            {
                frontChangeMenu(MENU_LEGAL_SCREEN, 1);
            }
            else if (gamemode == GAMEMODE_MULTI)
            {
                frontChangeMenu(MENU_MP_OPTIONS, 1);
            }
            /**
             * The intro roster only shows main characters. The credits roster shows minor characters like guards.
             */
            else if (selected_stage == LEVELID_CUBA)
            {
                do_extended_cast_display(TRUE);
                frontChangeMenu(MENU_DISPLAY_CAST, 1);
            }
            else
            {
                frontChangeMenu(MENU_MISSION_FAILED, 1);
            }
    }

}


Gfx * menu_jump_constructor_handler(Gfx *DL)
{
#ifdef GEVR
    /* Screen shape 16:9 (gepc-ref D335/D335a): the front end is 4:3, so it is
     * pillarboxed (centred, undistorted), with a canvas scissor so that what
     * slides in from off the canvas (the gun barrel) stops at its edge.
     * With several local players too (a co-op party's menus are one screen,
     * not split): only the pre-match lobby gives each player a page, in a
     * part of the screen of its own (frontFolderPageBegin). */
    if (portNativeAspect() > 1.3334f && !frontFolderSplit() && !gevrBeanFolderStretched())
    {
        gSPHudAspectEXT(DL++, GE_HUD_ASPECT_CENTER);
    }
    if (portNativeAspect() > 1.3334f) {
        gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, viGetX(), viGetY());
    }
#endif
    switch(current_menu) {
        case MENU_LEGAL_SCREEN:
            DL = constructor_menu00_legalscreen(DL);
            break;
        case MENU_SWITCH_SCREENS:
            DL = constructor_menu17_switchscreens(DL);
            break;
        case MENU_NINTENDO_LOGO:
            DL = constructor_menu01_nintendo(DL);
            break;
        case MENU_RAREWARE_LOGO:
            DL = constructor_menu02_rareware(DL);
            break;
        case MENU_EYE_INTRO:
            DL = constructor_menu03_eye(DL);
            break;
        case MENU_GOLDENEYE_LOGO:
            DL = constructor_menu04_goldeneyelogo(DL);
            break;
        case MENU_FILE_SELECT:
            DL = constructor_menu05_fileselect(DL);
            break;
        case MENU_MODE_SELECT:
            DL = constructor_menu06_modesel(DL);
            break;
        case MENU_MISSION_SELECT:
            DL = constructor_menu07_missionsel(DL);
            break;
        case MENU_DIFFICULTY:
            DL = constructor_menu08_difficulty(DL);
            break;
        case MENU_007_OPTIONS:
            DL = constructor_menu09_007options(DL);
            break;
        case MENU_BRIEFING:
            DL = constructor_menu0A_briefing(DL);
            break;
        case MENU_MISSION_FAILED:
            DL = constructor_menu0C_missionfailed(DL);
            break;
        case MENU_MISSION_COMPLETE:
            DL = constructor_menu0D_missioncomplete(DL);
            break;
        case MENU_MP_OPTIONS:
            DL = constructor_menu0E_mpoptions(DL);
            break;
        case MENU_MP_SCENARIO_SELECT:
            DL = constructor_menu13_mpscenario(DL);
            break;
        case MENU_MP_CHAR_SELECT:
            DL = constructor_menu0F_mpcharsel(DL);
            break;
        case MENU_MP_TEAMS:
            DL = constructor_menu14_mpteams(DL);
            break;
        case MENU_MP_HANDICAP:
            DL = constructor_menu10_mphandicap(DL);
            break;
        case MENU_MP_CONTROL_STYLE:
            DL = constructor_menu11_mpcontrol(DL);
            break;
        case MENU_MP_STAGE_SELECT:
            DL = constructor_menu12_mpstage(DL);
            break;
        case MENU_CHEAT:
            DL = constructor_menu15_cheat(DL);
            break;
        case MENU_NO_CONTROLLERS:
            DL = constructor_menu16_nocontrollers(DL);
            break;
        case MENU_DISPLAY_CAST:
            DL = constructor_menu18_displaycast(DL);
            break;
        case MENU_SPECTRUM_EMU:
            DL = constructor_menu19_spectrum(DL);
#ifdef GEVR
            break;
        case MENU_MP_LOBBY:
            DL = constructor_menu_mplobby(DL);
            break;
        case MENU_ACHIEVEMENTS:
            DL = constructor_menu_achievements(DL);
#endif
    }

#ifdef GEVR
    /* fast3d keeps a scissor as it was mapped when set: set the full canvas
     * again with the mode off, or the stage's first frames stay clipped to the
     * pillarbox (gepc-ref D335a follow-up). */
    PORT_HUD_ASPECT(DL, GE_HUD_ASPECT_NONE);
    if (portNativeAspect() > 1.3334f) {
        gDPSetScissor(DL++, G_SC_NON_INTERLACE, 0, 0, viGetX(), viGetY());
    }
#endif
    return DL;
}

#ifdef GEVR
/*
 * A co-op party's whereabouts for the friends list, the pause menu and the
 * launcher (net_match.c netCoopStageName names GoldenEye's missions). In a
 * hack campaign its missions sit in GoldenEye's stage slots under its own
 * names: they are named as its mission select names them, from the folder the
 * binder installed and its title bank (the mission select's icon or folder
 * text). Before the game has loaded that text, "a mission".
 */
const char *gevrCoopStageLabel(u8 stage)
{
    extern void *g_LangBanks[45];   /* language.c */
    extern const char *netCoopStageName(u8 level_id);   /* net_match.c */
    static char name[48];
    s32 i;

    if (!gevrRomIsVariant() || stage == 90 /* NET_COOP_FRONT_STAGE */)
    {
        return netCoopStageName(stage);
    }
    for (i = 0; mission_folder_setup_entries[i].folder_text_preset; i++)
    {
        const struct mission_folder_setup *e = &mission_folder_setup_entries[i];
        const u16 id = e->icon_text_preset ? e->icon_text_preset : e->folder_text_preset;
        const char *text;
        size_t n;

        if (e->type != MISSION_PART || e->stage_id != stage)
        {
            continue;
        }
        text = g_LangBanks[id >> 10] ? (const char *)langGet(id) : NULL;
        if (langIsNone((const u8 *) text))   /* NULL, or a hack's stand-in (language.c) */
        {
            break;
        }
        /* titles end in a newline */
        n = strcspn(text, "\n");
        if (n >= sizeof(name))
        {
            n = sizeof(name) - 1;
        }
        memcpy(name, text, n);
        name[n] = '\0';
        return name;
    }
    return "a mission";
}
#endif
