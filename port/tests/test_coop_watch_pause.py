"""Unit tests for Discussion #409 Part 1:
- WATCH_INDEX_GAME_OPTIONS row count, vertical spacing, navigation, and selection for GEVR MENU
  (solo & co-op, with/without Mic, seat 0 vs split-screen guests 1-3)
- Panel round-trip state (gevrNativePauseOpenPanel clears s_gevrPanelPaused; release block on close)
- UCMD_PAUSED protocol bit, local/remote pause sync, and third-person ANIM_bond_watch selection
  (couch & online co-op, hold at frame 20 without wrapping, VR live avatar tracking skip, ghost/downed/dead skip)
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def extract_func(text: str, signature: str) -> str:
    pos = 0
    while True:
        start = text.index(signature, pos)
        close_paren = text.index(")", start)
        rest = text[close_paren + 1:].lstrip()
        if rest.startswith("{"):
            break
        pos = close_paren + 1
    brace = text.index("{", close_paren)
    depth, end = 1, brace + 1
    while depth:
        ch = text[end]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
        end += 1
    return text[start:end]


def pick_cc() -> str:
    for name in ("clang", "gcc", "cc"):
        path = shutil.which(name)
        if path:
            return path
    local_app = Path.home() / "AppData/Local/gevr-tools"
    if local_app.is_dir():
        for exe in local_app.rglob("clang.exe"):
            return str(exe)
    raise RuntimeError("No C compiler found")


def test_options_watch_menu(cc: str) -> None:
    options_h = (ROOT / "src/game/options.h").read_text(encoding="utf-8")
    options_c = (ROOT / "src/game/options.c").read_text(encoding="utf-8")

    assert "GAME_OPTIONS_INDEX_GEVR_MENU" in options_h, "missing GAME_OPTIONS_INDEX_GEVR_MENU in options.h"

    enum_start = options_h.index("typedef enum WATCH_GAME_OPTIONS_INDEX {")
    enum_end = options_h.index("} WATCH_GAME_OPTIONS_INDEX;", enum_start) + len("} WATCH_GAME_OPTIONS_INDEX;")
    enum_src = options_h[enum_start:enum_end]

    helpers_start = options_c.index("#define GEVR_MIC_YINC")
    helpers_end = options_c.index("#endif", helpers_start)
    helpers_src = options_c[helpers_start:helpers_end]

    nav_src = extract_func(options_c, "void sub_GAME_7F0A5998(void)")
    music_nav_src = extract_func(options_c, "void game_options_music_volume_navigation(void)")
    menu_input_src = extract_func(options_c, "static void gevrMenuOptionInput(void)")

    # Verify draw_watch_current_page skips watch_play_beep_sound when selecting GEVR MENU
    draw_page_src = extract_func(options_c, "Gfx *draw_watch_current_page(")
    assert "GAME_OPTIONS_INDEX_GEVR_MENU" in draw_page_src, "draw_watch_current_page must not latch watch_item_is_actively_selected on GEVR MENU"

    # Verify draw_watch_game_options_page draws GEVR MENU with dynamic row index
    draw_opts_src = extract_func(options_c, "Gfx *draw_watch_game_options_page(")
    assert "gevrDrawMenuOption(gdl, YOFFSET_1 + row * yinc)" in draw_opts_src

    harness = f"""
#include <stdio.h>
#include <stdlib.h>

typedef int s32;
typedef unsigned int u32;
typedef int bool;
#define GEVR 1
#define TRUE 1
#define FALSE 0
#define U_CBUTTONS 0x0008
#define D_CBUTTONS 0x0004
#define U_JPAD     0x0800
#define D_JPAD     0x0400
#define Z_TRIG     0x2000
#define A_BUTTON   0x8000
#define CAMERA_BEEP1_SFX 1
#define PLAYER_1 0

static s32 s_yinc_base = 15;
static s32 s_yoffset1 = 80;
#define YINC s_yinc_base
#define YOFFSET_1 s_yoffset1

{enum_src}

static int s_net_active, s_cur_player, s_local_slot;
static u32 s_pressed_buttons;
static int s_panel_opens, s_beeps;
static u32 game_options_index;
static s32 watch_item_is_actively_selected;
static void *g_musicSfxBufferPtr;

static bool netIsActive(void) {{ return s_net_active; }}
static int netGetLocalSlot(void) {{ return s_local_slot; }}
static s32 get_cur_playernum(void) {{ return s_cur_player; }}
static u32 joyGetButtonsPressedThisFrame(s32 pad, u32 mask) {{ (void)pad; return s_pressed_buttons & mask; }}
static s32 sub_GAME_7F0A5088(void) {{ return 0; }}
static s32 sub_GAME_7F0A50C4(void) {{ return 0; }}
static void disable_watch_stick_y_nav_ready(void) {{}}
static void reset_watch_item_is_actively_selected(void) {{ watch_item_is_actively_selected = 0; }}
static void sndPlaySfx(void *buf, s32 sfx, void *arg) {{ (void)buf; (void)sfx; (void)arg; s_beeps++; }}
static void gevrNativePauseOpenPanel(void) {{ s_panel_opens++; }}

{helpers_src}
{nav_src}
{music_nav_src}
{menu_input_src}

static void check(int cond, const char *msg) {{
    if (!cond) {{
        fprintf(stderr, "FAIL: %s\\n", msg);
        exit(1);
    }}
}}

int main(void) {{
    /* 1. Solo (seat 0): Mic hidden, GEVR MENU visible -> 9 rows below sliders */
    s_net_active = 0; s_cur_player = 0; s_local_slot = 0;
    check(gevrWatchShowsMenuOption() == 1, "solo seat 0 shows GEVR MENU");
    check(gevrWatchOptionVisible(GAME_OPTIONS_INDEX_MIC) == 0, "solo hides Mic");
    check(gevrWatchOptionVisible(GAME_OPTIONS_INDEX_GEVR_MENU) == 1, "solo shows GEVR MENU");
    check(gevrWatchOptionRowCount() == 9, "solo has 9 rows (8 retail + GEVR MENU)");
    check(GEVR_LAST_OPTION == GAME_OPTIONS_INDEX_GEVR_MENU, "solo last option is GEVR MENU");

    /* US spacing: 9 rows -> YINC-2 = 13px (>= 10px font height, zero overlap, fits watch) */
    s_yinc_base = 15; s_yoffset1 = 80;
    check(GEVR_OPTIONS_YINC == 13, "solo US row pitch is 13");
    check(GEVR_OPTIONS_YINC >= 12, "solo US row pitch has clear gap over 10px font");
    check(YOFFSET_1 + (gevrWatchOptionRowCount() - 1) * GEVR_OPTIONS_YINC + 10 <= 203, "solo US rows fit above bottom margin");

    /* Navigation in solo skips hidden Mic */
    game_options_index = GAME_OPTIONS_INDEX_RATIO;
    s_pressed_buttons = D_JPAD;
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_GEVR_MENU, "solo down from RATIO skips MIC to GEVR MENU");
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_MUSIC, "solo down from GEVR MENU wraps to MUSIC");
    s_pressed_buttons = U_JPAD;
    game_options_music_volume_navigation();
    check(game_options_index == GAME_OPTIONS_INDEX_GEVR_MENU, "solo up from MUSIC wraps to GEVR MENU");
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_RATIO, "solo up from GEVR MENU skips MIC to RATIO");

    /* Selecting GEVR MENU with A or Z opens panel immediately and clears active latch */
    game_options_index = GAME_OPTIONS_INDEX_GEVR_MENU;
    watch_item_is_actively_selected = 0;
    s_panel_opens = 0; s_beeps = 0;
    s_pressed_buttons = A_BUTTON;
    gevrMenuOptionInput();
    check(s_panel_opens == 1 && watch_item_is_actively_selected == 0 && s_beeps == 1, "solo A on GEVR MENU opens panel and leaves latch 0");
    s_pressed_buttons = Z_TRIG;
    gevrMenuOptionInput();
    check(s_panel_opens == 2 && watch_item_is_actively_selected == 0, "solo Z on GEVR MENU opens panel and leaves latch 0");

    /* 2. Co-op primary local player (online client in slot 2): Mic + GEVR MENU -> 10 rows */
    s_net_active = 1; s_cur_player = 2; s_local_slot = 2;
    check(gevrWatchShowsMenuOption() == 1, "co-op local headset slot 2 shows GEVR MENU");
    check(gevrWatchOptionVisible(GAME_OPTIONS_INDEX_MIC) == 1, "co-op shows Mic");
    check(gevrWatchOptionVisible(GAME_OPTIONS_INDEX_GEVR_MENU) == 1, "co-op local headset shows GEVR MENU");
    check(gevrWatchOptionRowCount() == 10, "co-op local player has 10 rows (8 retail + Mic + GEVR MENU)");
    check(GEVR_LAST_OPTION == GAME_OPTIONS_INDEX_GEVR_MENU, "co-op local last option is GEVR MENU");

    /* US 10 rows -> 12px pitch (> 10px font height -> 2px clear gap; last bottom 80 + 9*12 + 10 = 198 <= 203) */
    s_yinc_base = 15; s_yoffset1 = 80;
    check(GEVR_OPTIONS_YINC == 12, "co-op US 10-row pitch is 12");
    check(YOFFSET_1 + (gevrWatchOptionRowCount() - 1) * GEVR_OPTIONS_YINC + 10 <= 203, "co-op US 10 rows fit above bottom margin");

    /* EU 10 rows -> 14px pitch (last bottom 90 + 9*14 + 10 = 226 <= 235) */
    s_yinc_base = 17; s_yoffset1 = 90;
    check(GEVR_OPTIONS_YINC == 14, "co-op EU 10-row pitch is 14");
    check(YOFFSET_1 + (gevrWatchOptionRowCount() - 1) * GEVR_OPTIONS_YINC + 10 <= 235, "co-op EU 10 rows fit above bottom margin");

    /* Navigation in co-op seat 0 visits RATIO -> MIC -> GEVR MENU -> MUSIC */
    game_options_index = GAME_OPTIONS_INDEX_RATIO;
    s_pressed_buttons = D_JPAD;
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_MIC, "co-op down from RATIO goes to MIC");
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_GEVR_MENU, "co-op down from MIC goes to GEVR MENU");
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_MUSIC, "co-op down from GEVR MENU wraps to MUSIC");
    s_pressed_buttons = U_JPAD;
    game_options_music_volume_navigation();
    check(game_options_index == GAME_OPTIONS_INDEX_GEVR_MENU, "co-op up from MUSIC wraps to GEVR MENU");
    sub_GAME_7F0A5998();
    check(game_options_index == GAME_OPTIONS_INDEX_MIC, "co-op up from GEVR MENU goes to MIC");

    /* 3. Split-screen guest (seat 1..3 in couch/online co-op): Mic visible, GEVR MENU hidden -> 9 rows */
    for (int guest = 1; guest <= 3; guest++) {{
        s_net_active = 1; s_cur_player = guest; s_local_slot = 0;
        check(gevrWatchShowsMenuOption() == 0, "split-screen guest hides GEVR MENU");
        check(gevrWatchOptionVisible(GAME_OPTIONS_INDEX_MIC) == 1, "split-screen guest still shows Mic");
        check(gevrWatchOptionRowCount() == 9, "split-screen guest has 9 rows");
        check(GEVR_LAST_OPTION == GAME_OPTIONS_INDEX_MIC, "split-screen guest last option is MIC");
        s_yinc_base = 15; s_yoffset1 = 80;
        check(GEVR_OPTIONS_YINC == 13, "split-screen guest US pitch is 13");
        game_options_index = GAME_OPTIONS_INDEX_MIC;
        s_pressed_buttons = D_JPAD;
        sub_GAME_7F0A5998();
        check(game_options_index == GAME_OPTIONS_INDEX_MUSIC, "guest down from MIC wraps to MUSIC");
        s_pressed_buttons = U_JPAD;
        game_options_music_volume_navigation();
        check(game_options_index == GAME_OPTIONS_INDEX_MIC, "guest up from MUSIC wraps to MIC");
        /* Even if forced, guest cannot open seat 0's panel */
        s_panel_opens = 0;
        s_pressed_buttons = A_BUTTON;
        gevrMenuOptionInput();
        check(s_panel_opens == 0, "guest cannot trigger gevrNativePauseOpenPanel");
    }}

    puts("PASS: watch GEVR MENU row count, spacing, navigation, and selection (solo, co-op, guests)");
    return 0;
}}
"""
    with tempfile.TemporaryDirectory(prefix="gevr-watch-opt-") as temp:
        c_file = Path(temp) / "watch_opt.c"
        exe = Path(temp) / "watch_opt.exe"
        c_file.write_text(harness, encoding="utf-8")
        subprocess.run([cc, "-std=c99", "-Wall", "-Werror", str(c_file), "-o", str(exe)], check=True)
        res = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
        print(res.stdout, end="")


def test_panel_roundtrip_guards() -> None:
    input_c = (ROOT / "port/src/input.c").read_text(encoding="utf-8")
    open_panel = extract_func(input_c, "void gevrNativePauseOpenPanel(void)")
    assert "s_gevrPanel = 1;" in open_panel
    assert "s_gevrPanelPaused = 0;" in open_panel, "gevrNativePauseOpenPanel must clear s_gevrPanelPaused so closing does not synthesize START"
    assert input_c.count("panelReleaseBlock = npad->button & (A_BUTTON | B_BUTTON | Z_TRIG);") == 2, \
        "both flat and VR panel paths must block held A/B/Z until release after closing panel"
    print("PASS: panel round-trip guards verified in port/src/input.c")


def test_ucmd_paused_and_watch_anim(cc: str) -> None:
    proto_h = (ROOT / "port/src/net/net_protocol.h").read_text(encoding="utf-8")
    assert re.search(r"#define\s+GEVR_NET_VERSION\s+36\b", proto_h), "GEVR_NET_VERSION must remain 36 in this branch"
    assert re.search(r"#define\s+UCMD_PAUSED\s+\(1\s*<<\s*6\)", proto_h), "UCMD_PAUSED must be (1 << 6)"

    sync_c = (ROOT / "port/src/net/net_player_sync.c").read_text(encoding="utf-8")
    assert "move.ucmd |= UCMD_PAUSED;" in sync_c
    assert "s_remote_paused[playernum] = (m->ucmd & UCMD_PAUSED) != 0;" in sync_c

    local_paused_fn = extract_func(sync_c, "static int netLocalPlayerPaused(")
    net_paused_fn = extract_func(sync_c, "int gevrNetPlayerPaused(")

    bondview2_c = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
    idx_fn = extract_func(bondview2_c, "static s32 gevrPlayerIndexOf(")
    wants_fn = extract_func(bondview2_c, "static s32 gevrPlayerBodyWantsWatchAnim(")
    active_fn = extract_func(bondview2_c, "s32 gevrPlayerBodyWatchAnimActive(")
    choose_fn = extract_func(bondview2_c, "struct weapon_firing_animation_table *gevrPlayerBodyChooseAnim(")

    model_c = (ROOT / "src/game/model.c").read_text(encoding="utf-8")
    constrain_fn = extract_func(model_c, "s32 modelConstrainOrWrapAnimFrame(")
    endframe_fn = extract_func(model_c, "void modelSetAnimEndFrame(")

    propobj_c = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8")
    held_fn = extract_func(propobj_c, "void chrRenderHeldWeapon(")
    assert "hand == GUNLEFT && chr != NULL && gevrPlayerBodyWatchAnimActive(chr->prop)" in held_fn

    harness = f"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int s32;
typedef unsigned int u32;
typedef unsigned char u8;
typedef float f32;
typedef int bool;
#define TRUE 1
#define FALSE 0
#define GEVR 1
#define MAX_PLAYER_COUNT 8
#define GEVR_MAX_PLAYERS 8
#define WATCH_ANIMATION_0x0 0
#define PTR_ANIM_bond_watch 0x42C8
#define GUNLEFT 1
#define GUNRIGHT 0
#define PROP_TYPE_VIEWER 1
#define CHRHIDDEN_0400 0x0400
#define WEAPONSTATBITFLAG_HOLD_AS_GUN 1
#define WEAPONSTATBITFLAG_ONLY_1_HANDED 2

typedef struct ModelAnimation {{
    u8 pad[4];
    u8 unk04;
    u8 unk05;
    u8 unk06;
    u8 unk07;
}} ModelAnimation;

typedef struct Model {{
    ModelAnimation *anim;
    ModelAnimation *anim2;
    s32 animlooping;
    f32 animloopframe;
    f32 endframe;
    f32 animframe1;
    f32 speed;
}} Model;

typedef struct WeaponObjRecord {{
    s32 weaponnum;
}} WeaponObjRecord;

typedef struct PropRecord {{
    s32 type;
    WeaponObjRecord *weapon;
    s32 player_idx;
}} PropRecord;

typedef struct ChrRecord {{
    PropRecord *prop;
    f32 aimendrshoulder;
    f32 aimendlshoulder;
    f32 aimendback;
    f32 aimendsideback;
    s32 aimendcount;
    u32 hidden;
}} ChrRecord;

struct weapon_firing_animation_table {{
    struct {{ void *anim; }} anim;
}};

struct firing_anim_struct {{
    struct weapon_firing_animation_table *pointer;
    s32 anim;
    f32 x, y, z;
}};

struct player {{
    s32 bonddead;
    s32 watch_animation_state;
    s32 mpmenuon;
    s32 players_cur_animation;
    s32 headanim;
    f32 speedforwards;
    f32 speedsideways;
    f32 speedtheta;
    f32 field_1280;
    f32 field_1288;
    f32 field_2A08;
    f32 field_2A0C;
    Model *bodyModel;
}};

static u8 s_anim_seg[0x8000];
static void *ptr_animation_table = s_anim_seg;
static struct player s_players[MAX_PLAYER_COUNT];
static struct player *g_playerPointers[MAX_PLAYER_COUNT];
static Model s_models[MAX_PLAYER_COUNT];
static PropRecord s_props[MAX_PLAYER_COUNT];
static ChrRecord s_chrs[MAX_PLAYER_COUNT];
static s32 g_bondviewBondDeathAnimations[] = {{ 0x100 }};
static s32 g_bondviewBondDeathAnimationsCount = 1;
static struct firing_anim_struct firing_animation_groups[4][6];
static s32 g_gevrExtraPass = 0;

static int s_net_active = 1;
static int s_coop_active = 1;
static int s_player_count = 4;
static int s_local_slot = 0;
static int s_native_pause_open = 0;
static int s_local_human[GEVR_MAX_PLAYERS];
static int s_remote_active[GEVR_MAX_PLAYERS];
static bool s_remote_paused[GEVR_MAX_PLAYERS];
static int s_downed[GEVR_MAX_PLAYERS];
static int s_vr_tracking[GEVR_MAX_PLAYERS];
static int s_set_anim_calls = 0;
static int s_set_speed_calls = 0;

static bool netIsActive(void) {{ return s_net_active; }}
static int gevrCoopActive(void) {{ return s_coop_active; }}
static s32 getPlayerCount(void) {{ return s_player_count; }}
static int netGetLocalSlot(void) {{ return s_local_slot; }}
static bool netSlotIsLocalHuman(int slot) {{ return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_local_human[slot]; }}
static bool netIsRemotePlayerActive(int slot) {{ return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_remote_active[slot]; }}
static int gevrCoopDowned(int slot) {{ return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_downed[slot]; }}
int gevrNativePauseOpen(void) {{ return s_native_pause_open; }}
int gevrAvatarTrackingActive(int slot) {{ return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_vr_tracking[slot]; }}
static s32 getPlayerPointerIndex(PropRecord *prop) {{ return prop ? prop->player_idx : -1; }}
static PropRecord *chrGetEquippedWeaponProp(ChrRecord *chr, s32 hand) {{ (void)chr; (void)hand; return NULL; }}
static s32 bondwalkItemCheckBitflags(s32 w, s32 f) {{ (void)w; (void)f; return 0; }}
static u32 randomGetNext(void) {{ return 0; }}
static void chrlvUpdateAimendbackShoulders(ChrRecord *c, struct weapon_firing_animation_table *t, s32 a, s32 b, f32 x) {{
    (void)c; (void)t; (void)a; (void)b; (void)x;
}}
static s32 ceilFloatToInt(f32 x) {{ return (s32)ceilf(x); }}

{constrain_fn}
{endframe_fn}

static void modelSetAnimation(Model *m, ModelAnimation *anim, s32 flip, f32 startframe, f32 speed, f32 merge) {{
    (void)flip; (void)merge;
    m->anim = anim;
    m->animlooping = 0;
    m->endframe = -1.0f;
    m->animframe1 = startframe;
    m->speed = speed;
    s_set_anim_calls++;
}}
static void modelSetAnimLooping(Model *m, f32 loopframe, f32 merge) {{
    (void)merge;
    m->animlooping = 1;
    m->animloopframe = loopframe;
}}
static void modelSetAnimSpeed(Model *m, f32 speed, f32 time) {{
    (void)time;
    m->speed = speed;
    s_set_speed_calls++;
}}

{local_paused_fn}
{net_paused_fn}
{idx_fn}
{wants_fn}
{active_fn}
{choose_fn}

static void check(int cond, const char *msg) {{
    if (!cond) {{
        fprintf(stderr, "FAIL: %s\\n", msg);
        exit(1);
    }}
}}

int main(void) {{
    ModelAnimation *watchAnim = (ModelAnimation *)(s_anim_seg + PTR_ANIM_bond_watch);
    /* Idle anim in group 2, sub 0 */
    firing_animation_groups[2][0].anim = 0x200;
    firing_animation_groups[2][0].x = 1.0f;
    firing_animation_groups[2][0].y = -1.0f;
    firing_animation_groups[2][0].z = -1.0f;

    for (int i = 0; i < MAX_PLAYER_COUNT; i++) {{
        g_playerPointers[i] = &s_players[i];
        s_players[i].bodyModel = &s_models[i];
        s_props[i].type = PROP_TYPE_VIEWER;
        s_props[i].player_idx = i;
        s_chrs[i].prop = &s_props[i];
    }}

    /* Test 1: Couch co-op local seat 0 vs guest seat 1 pause detection */
    s_local_human[0] = 1; s_local_human[1] = 1;
    s_local_slot = 0;
    s_native_pause_open = 1;
    check(gevrNetPlayerPaused(0) == 1, "seat 0 paused when gevrNativePauseOpen() is true");
    check(gevrNetPlayerPaused(1) == 0, "guest seat 1 NOT paused by seat 0 ImGui panel");
    s_native_pause_open = 0;
    s_players[1].watch_animation_state = 5;
    check(gevrNetPlayerPaused(1) == 1, "guest seat 1 paused when its own watch is open");
    s_players[1].watch_animation_state = 0;
    check(gevrNetPlayerPaused(1) == 0, "guest seat 1 unpaused when watch closes");

    /* Test 2: Remote online player paused via UCMD_PAUSED (s_remote_paused) */
    s_remote_active[2] = 1;
    s_remote_paused[2] = 1;
    check(gevrNetPlayerPaused(2) == 1, "remote player paused when UCMD_PAUSED mirrored");

    /* Test 3: ANIM_bond_watch playback & hold at frame 20 without wrapping (even if unk04==21 and wrap bit set!) */
    watchAnim->unk04 = 21;
    watchAnim->unk07 = 1; /* worst-case wrap bit set */
    s_players[2].field_1280 = 30.0f;
    s_players[2].players_cur_animation = 0x200;
    s_set_anim_calls = 0;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == PTR_ANIM_bond_watch, "remote paused flat co-op player switches to ANIM_bond_watch");
    check(s_models[2].animlooping == 0, "ANIM_bond_watch is non-looping");
    check(s_models[2].animframe1 == 0.0f && s_models[2].speed == 0.5f, "ANIM_bond_watch raises smoothly from 0 at 0.5x");
    check(s_models[2].endframe == 19.5f, "endframe clamps cleanly below unk04-1");
    check(modelConstrainOrWrapAnimFrame(19, watchAnim, s_models[2].endframe) == 19, "frame 19 stays 19");
    check(modelConstrainOrWrapAnimFrame(20, watchAnim, s_models[2].endframe) == 20, "frame 20 stays 20");
    check(modelConstrainOrWrapAnimFrame(21, watchAnim, s_models[2].endframe) == 20, "frame 21 clamps to 20 (never wraps to 0)");
    check(modelConstrainOrWrapAnimFrame(50, watchAnim, s_models[2].endframe) == 20, "frame 50 clamps to 20");
    check(s_players[2].field_1280 == 15.0f, "strafe twist decays toward 0 while paused");
    check(gevrPlayerBodyWatchAnimActive(&s_props[2]) == 1, "left-hand weapon hide active during ANIM_bond_watch");

    /* Advance to frame 20 -> speed drops to 0.0f to hold cleanly */
    s_models[2].animframe1 = 20.0f;
    s_set_speed_calls = 0;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_models[2].speed == 0.0f && s_set_speed_calls == 1, "ANIM_bond_watch holds at speed 0 once frame 20 reached");

    /* Also test multi-phase animation length (unk04 == 41) */
    watchAnim->unk04 = 41;
    watchAnim->unk07 = 1;
    s_players[2].players_cur_animation = 0x200;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_models[2].endframe == 20.0f, "endframe is 20.0f when unk04 > 21");
    check(modelConstrainOrWrapAnimFrame(20, watchAnim, s_models[2].endframe) == 20, "frame 20 stays 20 for 41-frame anim");
    check(modelConstrainOrWrapAnimFrame(25, watchAnim, s_models[2].endframe) == 20, "frame 25 clamps to 20 for 41-frame anim");

    /* Unpause -> cleanly transitions back to normal idle animation */
    s_remote_paused[2] = 0;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == 0x200, "unpausing returns to normal idle animation");
    check(gevrPlayerBodyWatchAnimActive(&s_props[2]) == 0, "left-hand weapon reappears when unpaused");

    /* Test 4: Live VR avatar tracking skips ANIM_bond_watch while paused */
    s_remote_paused[2] = 1;
    s_vr_tracking[2] = 1;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == 0x200, "live VR tracked player skips ANIM_bond_watch while paused");
    s_vr_tracking[2] = 0;

    /* Test 5: Downed co-op player skips ANIM_bond_watch */
    s_downed[2] = 1;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == 0x200, "downed player skips ANIM_bond_watch");
    s_downed[2] = 0;

    /* Test 6: Dead player plays death animation instead of ANIM_bond_watch */
    s_players[2].bonddead = 1;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == 0x100, "dead player plays death animation");
    check(gevrPlayerBodyWatchAnimActive(&s_props[2]) == 0, "dead player does not report watch anim active");
    s_players[2].bonddead = 0;
    s_players[2].players_cur_animation = 0x200;

    /* Test 7: Deathmatch (non-co-op) skips ANIM_bond_watch */
    s_coop_active = 0;
    gevrPlayerBodyChooseAnim(&s_players[2], &s_chrs[2], 2);
    check(s_players[2].players_cur_animation == 0x200, "deathmatch skips ANIM_bond_watch");
    s_coop_active = 1;

    /* Test 8: Speedrun ghost (not in g_playerPointers) skips ANIM_bond_watch */
    struct player ghost;
    Model ghostModel;
    ChrRecord ghostChr;
    memset(&ghost, 0, sizeof(ghost));
    memset(&ghostModel, 0, sizeof(ghostModel));
    memset(&ghostChr, 0, sizeof(ghostChr));
    ghost.bodyModel = &ghostModel;
    ghost.players_cur_animation = 0x200;
    gevrPlayerBodyChooseAnim(&ghost, &ghostChr, 2);
    check(ghost.players_cur_animation == 0x200, "speedrun ghost skips ANIM_bond_watch");

    puts("PASS: UCMD_PAUSED sync + ANIM_bond_watch hold/clamp + VR/downed/dead/ghost exclusions");
    return 0;
}}
"""
    with tempfile.TemporaryDirectory(prefix="gevr-coop-watch-anim-") as temp:
        c_file = Path(temp) / "watch_anim.c"
        exe = Path(temp) / "watch_anim.exe"
        c_file.write_text(harness, encoding="utf-8")
        subprocess.run([cc, "-std=c99", "-Wall", "-Werror", str(c_file), "-o", str(exe), "-lm"], check=True)
        res = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
        print(res.stdout, end="")


def main() -> None:
    cc = pick_cc()
    test_options_watch_menu(cc)
    test_panel_roundtrip_guards()
    test_ucmd_paused_and_watch_anim(cc)


if __name__ == "__main__":
    main()
