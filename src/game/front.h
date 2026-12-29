#ifndef _MAINMENU_H_
#define _MAINMENU_H_
#include <ultra64.h>
#include <bondgame.h>
#include <bondconstants.h>


/* One reusable menu allocation: textures, host cast models, then 440x330 Z. */
#define GEVR_CAST_TEXTURE_BYTES 0x19000
#define GEVR_CAST_MODEL_BYTES   0x100000
#define GEVR_CAST_DEPTH_BYTES   (440 * 330 * 2)
#define GEVR_MENU_BUFFER_BYTES (GEVR_CAST_TEXTURE_BYTES + GEVR_CAST_MODEL_BYTES + GEVR_CAST_DEPTH_BYTES + 64)

#define TABS_LEFT_EDGE 390.0f
#define TABS_RIGHT_EDGE 411

#define NEXTTAB_CURSOR_HPOS 399.0f
#define NEXTTAB_CURSOR_VPOS 144.0f

#define STARTTAB_TAB_TOP 40.0f
#define STARTTAB_TEXT_TOP 51
//#define STARTTAB_TEXT_HALF 84
#define STARTTAB_TEXT_HALF (STARTTAB_TEXT_TOP + ((STARTTAB_TEXT_BOTTOM-STARTTAB_TEXT_TOP)/2))
#define STARTTAB_TEXT_BOTTOM 117
#define STARTTAB_TAB_BOTTOM 130.5f

#define NEXTTAB_TAB_TOP 130.5f
#define NEXTTAB_TEXT_TOP 144
//#define NEXTTAB_TEXT_HALF 177
#define NEXTTAB_TEXT_HALF (NEXTTAB_TEXT_TOP + ((NEXTTAB_TEXT_BOTTOM-NEXTTAB_TEXT_TOP)/2))
#define NEXTTAB_TEXT_BOTTOM 210
#define NEXTTAB_TAB_BOTTOM 223.0f

#define PREVTAB_TAB_TOP 223.0f
#define PREVTAB_TEXT_TOP 236
//#define PREVTAB_TEXT_HALF 269
#define PREVTAB_TEXT_HALF (PREVTAB_TEXT_TOP + ((PREVTAB_TEXT_BOTTOM-PREVTAB_TEXT_TOP)/2))
#define PREVTAB_TEXT_BOTTOM 302
#define PREVTAB_TAB_BOTTOM 315.0f


struct legal_screen_text {
    s32 h_pos;
    s32 v_pos;
    s32 halign;
    s32 valign;
    u16 txtID;
    u16 anonymous_5;
};

struct mission_folder_setup {
    void * string_ptr;
    u16 folder_text_preset;
    u16 icon_text_preset;
    s32 stage_id;
    s32 unknown; 
    s32 type;
    s32 mission_num;
    void * briefing_name_ptr;
};

struct MP_game_length_settings {
    u16 text_preset;
    u16 padding;
    s32 time;
    s32 points;
};

struct mp_stage_playercount {
    u16 stage;
    u8 min;
    u8 max;
};

struct mp_stage_setup {
    u16 folder_text_preset;
    u16 select_screen_text_preset;
    s32 photo;
    s32 stage_id;
    s32 unlock_after;
    s32 min_player;
    s32 max_player;
};

struct MP_selectable_chars {
    u16 text_preset;
    u8 gender;
    u8 select_photo;
    s16 body;
    s16 head;
    f32 pov;
};

struct MP_handicap_menu {
    u16 text_preset;
    u16 padding;
    f32 damage_modifier;
};

struct MP_controller_configuration_menu {
    u16 text_preset;
    //char field_1;
    u8 field_2;
    u8 field_3;
};

struct MP_sight_aim_settings {
    u16 anonymous_0;
    u8 sight;
    u8 autoaim;
};

struct intro_char {
    enum BODIES body;
    enum HEADS head;
    s16 text1;
    s16 text2;
    s16 text3;
    s16 RESERVED;
    s32 flag;
};

struct intro_animation {
    s32 animID;
    f32 startframeoffset;
    f32 playback_speed;
    s32 camera_preset;
};

struct solo_target_times {
    u16 agent_time;
    u16 secret_agent_time;
    u16 OO_agent_time;
};



extern f32 cast_camera_dist;
//CODE.bss:800695A4
extern f32 cast_camera_dist_start;
//CODE.bss:800695A8
extern f32 cast_camera_dist_end;
//CODE.bss:800695AC
extern f32 cast_camera_angle;
//CODE.bss:800695B0
extern f32 cast_camera_angle_start;
//CODE.bss:800695B4
extern f32 cast_camera_angle_end;
//CODE.bss:800695B8
extern f32 cast_camera_height;
//CODE.bss:800695BC
extern f32 cast_camera_height_start;
//CODE.bss:800695C0
extern f32 cast_camera_height_end;
//CODE.bss:800695C4                     .align 3
//CODE.bss:800695C8
extern struct coord3d cast_target_smoothed;
//CODE.bss:800695D4                     .align 3
//CODE.bss:800695D8
extern struct coord3d cast_target_accumulator;

//CODE.bss:800695E4
extern s32 cast_camera_reset;

//CODE.bss:800695E8
extern struct coord3d cast_rootpos_smoothed;

//CODE.bss:800695F4                     .align 3
//CODE.bss:800695F8
extern struct coord3d cast_rootvel_smoothed;
//CODE.bss:80069604                     .align 3
//CODE.bss:80069608
extern struct coord3d cast_rootvel_accumulator;

//CODE.bss:80069614
extern f32 ninLogoRotRate;
//CODE.bss:80069618
extern f32 ninLogoScale;
//CODE.bss:80069620
extern coord3d folderpositions_camspace[MAX_FOLDER_COUNT];

//CODE.bss:80069650
extern u8 cheat_available[];

//CODE.bss:800696A0
extern u8 g_CheatActivated[];


//CODE.bss:800696F0
extern s32 array_favweapon[MAX_PLAYER_COUNT][2];
//CODE.bss:80069710
extern s32 mp_char_cur_select_player[MAX_PLAYER_COUNT];

//CODE.bss:80069720
extern s32 mp_char_prev_select_player[MAX_PLAYER_COUNT];

//CODE.bss:80069730
extern s32 mp_char_select_scroll_offset[MAX_PLAYER_COUNT];

//CODE.bss:80069740
extern s32 player_has_selected_char[];
//CODE.bss:80069750
extern s32 size_mp_select_image_player[];
//CODE.bss:80069760
extern s32 player_handicap[];
//CODE.bss:80069770
extern char* g_textPtrTAB1;
//CODE.bss:80069774
extern char* g_textPtrTAB2;
//CODE.bss:80069778
extern char* g_textPtrTAB3;
//CODE.bss:8006977C
extern s32 current_mp_stage_highlighted;
//CODE.bss:80069780
extern s32 dword_CODE_bss_80069780;
//CODE.bss:80069784
extern s32 mission_difficulty_highlighted;
//CODE.bss:80069788
extern s32 teamsize;
//CODE.bss:80069790
extern s32 g_NewCheatUnlocked;
//CODE.bss:80069794
extern s32 highlight_enemy_reaction;
//CODE.bss:80069798
extern s32 highlight_enemy_health;
//CODE.bss:8006979C
extern s32 highlight_enemy_damage;
//CODE.bss:800697A0
extern s32 highlight_enemy_accuracy;

//CODE.bss:800697A4                     .align 3

//CODE.bss:800697A8
extern s32 player_handicap[];
//CODE.bss:800697B8
extern s32 controlstyle_player[];


//CODE.bss:800697C8
extern s32 highlight_players;
//CODE.bss:800697CC
extern s32 highlight_scenario;
//CODE.bss:800697D0
extern s32 highlight_gameselect;
//CODE.bss:800697D4
extern s32 highlight_gamelength;
//CODE.bss:800697D8
extern s32 highlight_character;
//CODE.bss:800697DC
extern s32 highlight_weaponselect;
//CODE.bss:800697E0
extern s32 highlight_health;
//CODE.bss:800697E4
extern s32 highlight_controlstyle;
//CODE.bss:800697E8
extern s32 highlight_aimadjustment;
//CODE.bss:800697EC                     .align 4
/*
CODE.bss:800697F0     dword_CODE_bss_800697F0:.space 0x130
*/

extern MENU current_menu;
extern MENU menu_update;
extern MENU maybe_prev_menu;
extern s32 g_MenuTimer;
extern s32 tab_start_selected;
extern s32 tab_next_selected;
extern s32 tab_prev_selected;
extern s32 tab_start_highlight;
extern s32 tab_next_highlight;
extern s32 tab_prev_highlight;

extern f32 tab2_first_x_coord;
extern f32 tab1_max_x_coord;
extern f32 tab2_bottom_y_coord;

extern s32 selected_folder_num;
extern s32 selected_folder_num_copy;
extern GAMEMODE gamemode;
extern s32 selected_stage;
extern s32 briefingpage;
extern DIFFICULTY selected_difficulty;
extern s32 g_AppendCheatSinglePlayer;
extern s32 g_AppendCheatMultiPlayer;
extern f32 cursor_h_pos;
extern f32 cursor_v_pos;
extern s32 final_menu_briefing_page;
extern s32 current_menu_briefing_page;
extern s32 folder_selection_screen_option_icon;
extern s32 folder_selected_for_deletion;
extern s32 folder_selected_for_deletion_choice;
extern s32 mission_failed_or_aborted;
extern s32 g_isBondKIA;
extern s32 is_first_time_on_legal_screen;
extern s32 is_first_time_on_main_menu;
extern s32 prev_keypresses;
extern s32 dword_ge_logo_bool;
extern s32 maybe_is_in_menu;
extern s32 screen_size;
extern s32 spectrum_related_flag;
extern s32 is_emulating_spectrum;
extern s32 is_cheat_menu_available;
extern u8 * ptr_logo_and_walletbond_DL;
extern uintptr_t ptr_menu_videobuffer;
extern  Model * walletinst[];
extern Lights1 gelogolight;
extern Lights1 ninlogolight;

extern f32 slider_007_mode_reaction;
extern f32 slider_007_mode_health;
extern f32 slider_007_mode_accuracy;
extern f32 slider_007_mode_damage;


extern struct mission_folder_setup mission_folder_setup_entries[48];

extern s32 selected_num_players;
extern s32 player_char[];
extern s32 MP_stage_selected;
extern s32 game_length;
extern s32 aim_sight_adjustment;
extern s32 scenario;
extern s32 unlock_stage_select;
extern s32 unlock_game_length;
extern s32 unlock_chars;
extern s32 unlock_weapon_select;
extern s32 unlock_handicap;
extern s32 unlock_control_style;
extern s32 unlock_aim_sight;
extern s16 solo_target_time_array[20][3];

extern s32 intro_character_index;
extern u32 randomly_selected_intro_animation;
extern u32 intro_animation_count;
extern struct Model *cast_model;
extern struct Model *cast_model_weapon;
extern u32 full_actor_intro;

void frontChangeMenu(MENU menu, s32 reload);
s32 get_selected_num_players(void);
void do_extended_cast_display(bool doExtended);
MPSCENARIOS get_scenario(void);
f32 get_player_mp_handicap(int player);
f32 get_player_mp_char_height(int player);
s32 get_mp_timelimit(void);
s32 get_mp_pointlimit(void);
void reset_mp_options_for_scenario(MPSCENARIOS scenarioid);
void copy_aim_settings_to_playerdata(void);
void menu_init(void);
Gfx * menu_jump_constructor_handler(Gfx *DL);
void unlock_all_mp_chars(void);
u8 get_player_mp_char_gender(int player);
s32 pull_and_display_text_for_folder_a0(s32 arg0);
void set_players_team_or_scenario_item_flag(int player, s32 flag);
#ifdef GEVR
/* The player did something the cartridge's idle check can't see (a VR
 * controller's laser, button or movement, the mouse, a key, a finger): the
 * file select's 30-second attract timeout starts again (front.c). */
void gevrMenuActivity(void);
/* The Select Character panel for one match slot (online, mpmenu.c) */
void frontCharSelectBegin(s32 slot, s32 chr, s32 count);
s32 frontCharSelectTick(s32 slot, s32 count);
s32 frontCharSelectShown(s32 slot);
void frontCharSelectSetWhose(s32 slot, const char *whose, s32 steps);
/* whose photo the slot's screen shows on the character they have (6b): a local seat 0..3, -1 none */
void frontCharSelectSetPhotoSeat(s32 slot, s32 seat);
void frontCharSelectSetFaces(s32 slot, s32 n, const s32 *faces, s32 worn);
s32 frontCharSelectFaceAt(s32 slot, s32 tile);
s32 frontCharSelectChoosing(s32 slot);
Gfx *frontCharSelectDraw(Gfx *DL, s32 slot, s32 count, s32 vx, s32 vy, s32 vw, s32 vh);
void frontCharSelectOnFolder(void);   /* the next draw: on the front end's folder, its blank paper */
/* The Select Stage photo grid for one match slot (online, mpmenu.c): a tile
 * per stage the caller offers, filled each frame. level: the LEVELID, -1 the
 * No vote tile (the screen's Random photo); full: a "(Full)" stage; mine: the
 * player's own (their vote, the host's map); votes: how many vote for it. */
typedef struct {
    s32 level;
    const char *name;
    u8 eligible;
    u8 full;
    u8 mine;
    u8 votes;
    s16 index;   /* its place in the stage list (net_match.c), -1 the No vote tile and Your House */
} FrontStageTile;
s32 frontStageSelectPhoto(s32 level);
void frontStageSelectLayout(s32 vw, s32 gridh, s32 count, f32 *scale, s32 *cols, s32 *rows);
s32 frontStageSelectStep(const FrontStageTile *tiles, s32 count, s32 cols, s32 cur, s32 dx, s32 dy);
void frontStageSelectBegin(s32 slot, const FrontStageTile *tiles, s32 count, s32 cursor);
s32 frontStageSelectTick(s32 slot, const FrontStageTile *tiles, s32 count);
s32 frontStageSelectShown(s32 slot);
void frontStageSelectOnFolder(void);   /* the next draw: the front end folder's, menu 12's place */
Gfx *frontStageSelectDraw(Gfx *DL, s32 slot, const FrontStageTile *tiles, s32 count, const char *title,
                          const char *verb, s32 vx, s32 vy, s32 vw, s32 vh);
/* The Handicap and Teams screens for one match slot (online, mpmenu.c): the
 * pad (1 A, -1 B, 0 else; the steps in dx, dy), the chosen sound, and each
 * screen's drawing from the entries the caller fills each frame. */
void frontPanelPadReset(s32 slot);
s32 frontPanelPad(s32 slot, s32 *dx, s32 *dy);
void frontPanelChosenSound(void);
/* The pointer (the headset's laser, a flat window's mouse) on the game's screens: what each
 * screen noted as it drew (front.c frontPanelHit), by these ids past its own items (0..999) */
#define FRONT_HIT_OK    1000   /* a footer's A word */
#define FRONT_HIT_BACK  1001   /* its B word */
#define FRONT_HIT_LEFT  1002   /* Handicap's < */
#define FRONT_HIT_RIGHT 1003   /* and > */
#define FRONT_HIT_UP    1004   /* a list's scroll arrows (the folder's pages, the Select Stage grid) */
#define FRONT_HIT_DOWN  1005
#define FRONT_HIT_VIEW  1006   /* the FACE page's figure (a press there turns it) */
#define FRONT_HIT_ROW   2000   /* + a Handicap entry */
#define FRONT_HIT_TEAM  3000   /* + 0 Red, 1 Blue, 2 neither */
#define FRONT_HIT_STEP  4000   /* + 2 * a folder row: its "< 88 >" value's left half; + 1 its right */
s32 frontPanelPointer(s32 slot, s32 *id, s32 *click);
/* What a page's rows are, a number each (key: 0 or the page's, then the row's): the draw keeps
 * them for slot (frontRowsBegin, then each), and the tick asks about the row it is to choose. A
 * player left or a list was refreshed between the two: the row under the click (row: which, of
 * those drawn), or the lit one (row -1: anywhere on the page), is one that was not seen there,
 * and nothing is chosen until it has been. The rest of the page may come and go */
#define FRONT_ROWS_MAX 40
u32 frontRowsKey(u32 key, s32 id, const char *label);
void frontRowsBegin(s32 slot);
void frontRowDrawn(s32 slot, u32 key);
s32 frontRowUnseen(s32 slot, s32 row, u32 key);
/* the crosshair on these pages (front.c frontCrosshairDraw): the stick moved it last; a page is
 * up, one the stick left somewhere rests on its first line again; the pointer of this machine
 * is on one (no other is drawn) */
s32 frontCrosshairOnStick(s32 slot);
void frontCrosshairRest(s32 slot);
s32 frontCrosshairIsPointer(void);
/* it is over another player's part of the screen: a click there is nobody's (input.c) */
s32 frontPointerElsewhere(void);
/* slot's page came up under the pointer as it is; and whether it has not moved since (nor been
 * clicked: the caller's) */
void frontPointerHold(s32 slot);
s32 frontPointerStill(s32 slot);
/* the mouse wheel over slot's screen this frame, as rows: -1 up, 1 down, 0 none */
s32 frontPanelWheel(s32 slot);
/* the folder's page scrolled by rows (the wheel, its arrows); the cursor (a row, or count:
 * the START tab) kept on a row in view, returned */
s32 frontFolderScrollBy(s32 rows, s32 cursor, s32 count);
/* the same for slot's in-match list (front.c frontMpOptionsDraw: the folder, the Scenario list) */
s32 frontPanelScrollBy(s32 slot, s32 rows, s32 cursor, s32 count);
/* a screen drawn outside front.c (mpmenu.c's pause page): slot's notes begin, then each one */
void frontPanelNoteBegin(s32 slot);
void frontPanelNote(s32 id, s32 l, s32 t, s32 r, s32 b);
typedef struct {
    const char *name;
    const char *label;   /* the health's short name ("-1 (Veteran)") */
    s8 index;            /* MP_handicap_table: the health shown */
    u8 match;            /* no pick of their own: the match's health */
    u8 host;             /* the host set it */
    u8 editable;         /* the player at this screen may change it */
    u8 me;               /* the player at this screen */
} FrontHandicapEntry;
Gfx *frontHandicapDraw(Gfx *DL, s32 slot, const FrontHandicapEntry *e, s32 count, s32 cursor, const char *note,
                       s32 vx, s32 vy, s32 vw, s32 vh);
typedef struct {
    const char *name;
    s8 team;             /* the team chosen for the next round: 0 red, 1 blue, else none */
    u8 next;             /* not the team played now: it changes at the next round */
    u8 bot;              /* listed after the players */
    u8 me;               /* the player at this screen (drawn in the column of their pick, first) */
} FrontTeamEntry;
Gfx *frontTeamSelectDraw(Gfx *DL, s32 slot, const FrontTeamEntry *e, s32 count, s32 pick, s32 cap_red, s32 cap_blue,
                         const char *note, s32 vx, s32 vy, s32 vw, s32 vh);
/* The Multiplayer Options folder for one match slot (online, mpmenu.c): the
 * rows the caller fills each frame, drawn in menu0E's look in any view. */
typedef struct {
    const char *label;   /* the folder's words: "Scenario:", "Character..." */
    const char *value;   /* NULL or "": none */
    u8 dim;              /* read-only at this seat: the original's 0x70 locked row */
    u8 more;             /* opens another screen */
} FrontOptionRow;
typedef struct {
    s32 compact;   /* a narrow (quarter) view: label and value on one line */
    s32 small;     /* rows in the small font (compact, or a short view) */
    s32 titled;    /* the title fits above the rows */
    s32 tabw;      /* the START / PREVIOUS strip down the right edge */
    s32 foot;      /* the info line along the bottom */
    s32 top;       /* the first row, from the view's top */
    s32 pitch;     /* row to row */
    s32 line;      /* a row's text height */
    s32 shown;     /* the rows that fit; the rest scroll */
} FrontOptionsLayout;
void frontMpOptionsLayout(s32 vw, s32 vh, s32 count, s32 zline, s32 bline, FrontOptionsLayout *out);
s32 frontMpOptionsScroll(s32 scroll, s32 cursor, s32 count, s32 shown);
Gfx *frontMpOptionsDraw(Gfx *DL, s32 slot, const char *title, const FrontOptionRow *rows, s32 count, s32 cursor,
                        const char *start, s32 startdim, const char *info, s32 vx, s32 vy, s32 vw, s32 vh);
Gfx *frontScenarioSelectDraw(Gfx *DL, s32 slot, const char *const *names, const u8 *eligible, s32 count, s32 cursor,
                             s32 current, const char *info, s32 vx, s32 vy, s32 vw, s32 vh);
/* the rows on the title's folder, written as its own pages are (the Online folder);
 * title NULL: the folder's first page */
Gfx *frontFolderOptionsDraw(Gfx *DL, const char *title, const FrontOptionRow *rows, s32 count, s32 cursor,
                            const char *start, s32 startdim, const char *info);
/* a list as a table on the same paper: rows[pinned] on have cells (a NULL first one: a plain
 * row, More), in columns under their names; the rows before stay above the columns as the
 * list turns its pages. The first column has the room the others leave */
#define FRONT_TABLE_COLS 6
typedef struct { const char *cell[FRONT_TABLE_COLS]; } FrontTableRow;
typedef struct {
    const char *head[FRONT_TABLE_COLS];   /* a column no row says anything in is left out */
    s8 cols;
    s8 numbers;   /* from this column on written from the right */
    s8 gives;     /* the column that gives way when the first has too little */
} FrontTableHead;
Gfx *frontFolderTableDraw(Gfx *DL, const char *title, const FrontTableHead *head, const FrontOptionRow *rows,
                          const FrontTableRow *cells, s32 count, s32 pinned, s32 cursor, const char *start, s32 startdim,
                          const char *info);
/* a line above the next page's info line */
void frontFolderInfoAbove(const char *text);
/* the players of a lobby in that table, and a player's page: the pre-match lobby's and a co-op
 * party's (gevr_lobby.inc.h) */
extern const FrontTableHead g_LobbyTableHead;
void gevrLobbyPlayerCells(s32 slot, FrontTableRow *row, char *ping, s32 size);
enum { GEVR_PLAYER_SAYS, GEVR_PLAYER_FRIEND, GEVR_PLAYER_BOT_CHARACTER, GEVR_PLAYER_KICK };   /* what A does on a line */
#define GEVR_PLAYER_LINES 10
typedef struct {
    const char *label;
    char value[48];
    const char *hint;   /* NULL: the keys' usual */
    s8 does;
    s8 usable;
} GevrPlayerLine;
/* mine: who asks has this machine's friends list; host: they are the host. The count; *first the
 * first line that does something (those above it are read) */
s32 gevrLobbyPlayerLines(s32 who, s32 mine, s32 host, GevrPlayerLine *out, s32 *first);
/* what A on slot's row of the table is for, NULL to look only */
const char *gevrLobbyPlayerHint(s32 slot, s32 mine, s32 host);
/* the folder's pages below are slot's from here on (0: the title's one player) */
void frontFolderFor(s32 slot);
/* a folder page of slot's own, in box of the screen (NULL: all of it) on one of its papers, and
 * its end: the pre-match lobby's (mpmenu.c), one a local player */
enum { FRONT_PAPER_PAGE, FRONT_PAPER_PHOTOS, FRONT_PAPER_BLANK };
Gfx *frontFolderPageBegin(Gfx *DL, s32 slot, const s32 *box, s32 paper);
Gfx *frontFolderPageEnd(Gfx *DL);
/* Select Handicap and Select Teams on such a page */
Gfx *frontFolderHandicapDraw(Gfx *DL, const FrontHandicapEntry *e, s32 count, s32 cursor, const char *note);
Gfx *frontFolderTeamsDraw(Gfx *DL, const FrontTeamEntry *e, s32 count, s32 pick, s32 cap_red, s32 cap_blue, const char *note);
/* Multiplayer's first page: up to three big numbered rows, the mode select's, beside
 * Bond's photo (GE32's Coop Campaign, Online and Local Multiplayer) */
Gfx *frontFolderFirstPageDraw(Gfx *DL, const FrontOptionRow *rows, s32 count, s32 cursor, const char *info);
/* the next page's info line on the left, ending at right, in up to two lines (the FACE
 * page's figure stands where it goes) */
void frontFolderInfoBefore(s32 right);
void frontFolderUnnumbered(void);
/* the next page's rows end at right (their pointer's hits too): a box beside them */
void frontFolderRowsBefore(s32 right);
/* a hint line's keys named for the input in use: {A} {B} {START} {LR} {STICK}
 * (port/src/input.c; docs/in-game-launcher.md step 9). gevrHint: the menus' (player 1's
 * last device); gevrHintKeys: a match's player slot's */
const char *gevrHint(const char *fmt);
const char *gevrHintKeys(s32 slot, const char *fmt);
/* a page of portraits on the folder (GE32's HEAD and OUTFIT pages): chrs[i] pictures entry i,
 * chosen has the band under it, label is the info line's; the pointer's hits FRONT_HIT_ROW + i,
 * FRONT_HIT_DOWN on "More" */
Gfx *frontFolderGridDraw(Gfx *DL, const char *title, const s16 *chrs, s32 count, s32 cursor, s32 chosen,
                         const char *label);
void frontFolderPortraitsLoad(void);
Gfx *frontLookPreviewDraw(Gfx *DL, s32 body, s32 head, s32 l, s32 t, s32 r, s32 b);
void frontLookPreviewFree(void);
void frontLookPreviewInput(void);
void frontLookPreviewPhotos(s32 seat);   /* the preview wears seat's photos (-1: none) */
/* the line-up's: the preview held still, turned degrees from facing the player, its head framed (on 0) */
void frontLookPreviewHold(s32 on, f32 degrees);
/* the FACE page's photos (6b): a kept picture drawn (gevr_photo.h's stand-ins), the line-up page */
Gfx *frontPhotoDraw(Gfx *DL, s32 which, s32 l, s32 t, s32 r, s32 b, f32 u0, f32 v0, f32 u1, f32 v1, s32 shade);
/* the line-up's tick: marking, 1 when a point is placed (u, v: 0..1 of the box); else the
 * stick, a drag and L, R move and size the picture (0) */
s32 frontPhotoLineupInput(s32 marking, f32 *u, f32 *v);
/* its box: the cut's view and the points' crosses; next: the point being marked, -1 none */
Gfx *frontPhotoLineupDraw(Gfx *DL, s32 l, s32 t, s32 r, s32 b, s32 side, s32 next);
void frontPhotoLineupMarkStart(void);
/* The Multiplayer folder (gevr_online.c): what its tick hands front.c */
enum {
    GEVR_MPFOLDER_OUT = -1,   /* PREVIOUS out of Multiplayer: the mode select */
    GEVR_MPFOLDER_STAY = 0,
    GEVR_MPFOLDER_MATCH = 1,  /* hosted or joined: the lobby, the match or the party's menus next */
    GEVR_MPFOLDER_LOCAL = 2,  /* Local Multiplayer: the join page, versus */
    GEVR_MPFOLDER_COUCH = 3,  /* Coop Campaign on this screen: the join page, co-op */
    GEVR_MPFOLDER_MISSIONS = 4    /* hosting co-op, START: the party's mission select */
};
/* whose cheats GoldenEye's Cheat Options page shows (front.c gevrCheatRowsBuild) */
enum { GEVR_CHEATS_SOLO, GEVR_CHEATS_HOST, GEVR_CHEATS_PRACTICE };
void gevrCheatsOpenFor(s32 whose);
void gevrMpFolderOpen(void);
void gevrMpFolderOpenCoop(void);
/* hosting online co-op: its page (the code, the players, voice, stop), before the missions */
void gevrMpFolderOpenHosting(void);
/* once, after a co-op game hosted from the folder: the party's first file select goes to it */
s32 gevrMpFolderTakeHosting(void);
/* A co-op party ended from its menus (Back or Stop Hosting on the Hosting page, Back on
 * the party's mission select): the others' goodbye, the session torn down, and the
 * menus go on here: no restart, no title reload. The folders are never PREVIOUS's
 * way out of a live party: choosing one there leads back into it */
void gevrCoopPartyEnd(void);
#endif

#endif
