"""Each local player's own watch in a split screen (#399), the class guard.

Couch co-op's players shared what GoldenEye kept once, for its one player: the
watch's globals (one cursor, one page: player 2's watch moved player 1's, and both
open stepped its animations twice a frame), the watch music's saved state (the last
watch to close put the watch's music back for good), and the render state a view
left behind (the watch's dial turned the depth test off for the next view: player
2's level drew through its walls). The watch's text, laid out for the whole screen,
was twice too big in a half view; a d-pad press stepped its lists twice on a flat
pad; and a weapon equipped from the watch left the player's body unarmed.

The real code, built: options.c's per-player swap of the watch's globals and
mp_music.c's count of open watches. And the source: every global the watch keeps is
swapped (a new one must be added to s_gevrWatchVars), set_cur_player swaps them,
each split view starts with depth on, the watch's pages draw in its view's box,
every list steps once a press, and the body takes the hand's weapon back.
tools/gevr_split_playtest.py plays all of it (test_split_playtest.py).
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
failures = []


def check(name, ok, detail=''):
    print(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')
    if not ok:
        failures.append(name)


def function(source, signature):
    i = source.index(signature)
    j = source.index('{', i) + 1
    depth = 1
    while depth:
        depth += (source[j] == '{') - (source[j] == '}')
        j += 1
    return source[i:j]


options = (ROOT / 'src/game/options.c').read_text(encoding='utf-8')
music = (ROOT / 'src/game/mp_music.c').read_text(encoding='utf-8')
player = (ROOT / 'src/game/player.c').read_text(encoding='utf-8')
lv = (ROOT / 'src/game/lv.c').read_text(encoding='utf-8')
bondview = (ROOT / 'src/game/bondview2.c').read_text(encoding='utf-8')
gunfire = (ROOT / 'src/game/gunfire.c').read_text(encoding='utf-8')
gfx = (ROOT / 'port/fast3d/gfx_pc.cpp').read_text(encoding='utf-8')

# ---- the source ---------------------------------------------------------------------

# every global options.c keeps is a player's watch, but the music volume (a setting)
# and the swap's own bookkeeping
DECL = r'^(?:static )?(?:u8|u16|u32|s8|s16|s32|f32|bool|int) (\w+)(?:\s*=[^;]*)?;'
decls = re.findall(DECL, options, re.M)
table = set(re.findall(r'GEVR_WATCH_VAR\((\w+)\)', options)) - {'v'}
not_watch = {'mTrack2Vol', 's_gevrWatchLive', 's_gevrWatchStarted'}
missing = sorted(set(decls) - table - not_watch)
check('every watch global is swapped per player (s_gevrWatchVars)', not missing and len(table) > 40,
      f'not swapped: {", ".join(missing)}' if missing else f'{len(table)} swapped')
init = function(options, 'void init_watch_at_start_of_stage(')
check('the stage start sets every player\'s watch', 'gevrWatchStateStageStart();' in init
      and init.index('gevrWatchStateStageStart();') > init.index('D_80040B54 = 0x32;'))

body = function(player, 'void set_cur_player(')
check('set_cur_player swaps the watch before it changes the player',
      'gevrWatchStateSwitchPlayer(playernum);' in body
      and body.index('gevrWatchStateSwitchPlayer(playernum);') < body.index('player_num = playernum;'))

# a list that steps on the button and again on the stick's latch steps once a press
latched = [l.strip() for l in options.splitlines()
           if re.search(r'watch_stick_y_pressed_(up|down)\(\)', l) and not re.match(r'\s*(s32|return)', l)]
ungated = [l for l in latched if 'GEVR_WATCH_NO_BUTTON_STEP()' not in l and 'joyGetButtonsPressedThisFrame' not in l]
check('a watch list steps once a d-pad press (the stick latch waits for no button)', latched and not ungated,
      '; '.join(ungated))

render = function(lv, 'Gfx* lvlRender(')
at = render.index('g_gevrInterpDrawView = (u32)playernum;')
view = render[at:render.index('viClearZBufCurrentPlayer(DL)', at)]
check('each split view starts with depth on (lvlRender)', 'dlZBufferGeometry' in view and 'dlFastPipelineSetup' in view)

watch = function(bondview, 'Gfx *bondviewRenderWatch(')
box = watch[watch.index('0x566A0000'):] if '0x566A0000' in watch else ''
check('the watch\'s pages draw in its view\'s box (bondviewRenderWatch)',
      'draw_watch_current_page(' in box[:box.index('0x566A0001')] if '0x566A0001' in box else False)
check('fast3d maps the box (gfx_pc.cpp)', 'case VR_SCREEN_BOX_BEGIN' in gfx and 'case VR_SCREEN_BOX_END' in gfx
      and gfx.count('gfx_screen_box_map(') >= 3)

tick = function(gunfire, 'void gunTickHandState(')
sync = tick[tick.rindex('#ifdef GEVR'):]
check('the body takes the hand\'s weapon back (gunTickHandState)',
      'weapons_held[hand] == NULL' in sync and 'sub_GAME_7F09B398(hand);' in sync and 'bonddead' in sync)

# ---- the code, built ----------------------------------------------------------------

start = options.index('#define GEVR_WATCH_VAR(v)')
end = options.index('\n', options.index('typedef char gevr_watch_state_fits'))
swap = options[start:end]
globals_ = '\n'.join(m.group(0) for m in re.finditer(DECL, options, re.M)
                     if m.group(1) in table)
counting = music[music.index('static u32 s_gevrWatchMusicOpen;'):music.index('#endif', music.index('static u32 s_gevrWatchMusicOpen;'))]
opens = function(music, 'void sub_GAME_7F0C1310(')
closes = function(music, 'void sub_GAME_7F0C1340(')

fixture = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef float f32;
typedef int bool;
#define TRUE 1
#define FALSE 0
#define GEVR 1
#define MAX_PLAYER_COUNT 8
#define BRIEF_INDEX_OBJECTIVES 0
static s32 cur;
s32 get_cur_playernum(void) { return cur; }
/* GLOBALS */
/* SWAP */
static void switch_to(s32 p) { gevrWatchStateSwitchPlayer(p); cur = p; }

static s32 mission_state = 1, dword_CODE_bss_8008C604, changes;
#define MISSION_STATE_3 3
static void set_missionstate(s32 s) { mission_state = s; changes++; }
/* COUNTING */
/* OPENS */
/* CLOSES */
static void open_as(s32 p) { cur = p; sub_GAME_7F0C1310(); }
static void close_as(s32 p) { cur = p; sub_GAME_7F0C1340(); }

static int fails;
#define EXPECT(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void)
{
    /* the stage start, as player 0: every watch starts from it */
    watch_screen_index = 0; g_curWatchItemIndex = 0; watch_inventory_cursor_pos = 0.0f; g_WatchStaticScanlineY = 0;
    gevrWatchStateStageStart();
    EXPECT(gevrWatchStateBytes() <= 256);

    /* player 0 turns to the inventory and moves down one */
    watch_screen_index = 1; g_curWatchItemIndex = 1; watch_inventory_cursor_pos = 1.5f; g_WatchStaticScanlineY = -40;
    switch_to(1);   /* player 1's watch: the stage start's */
    EXPECT(watch_screen_index == 0 && g_curWatchItemIndex == 0 && watch_inventory_cursor_pos == 0.0f && g_WatchStaticScanlineY == 0);
    watch_screen_index = 3; g_WatchStaticScanlineY = -8;   /* player 1's own */
    switch_to(0);
    EXPECT(watch_screen_index == 1 && g_curWatchItemIndex == 1 && watch_inventory_cursor_pos == 1.5f && g_WatchStaticScanlineY == -40);
    switch_to(0);   /* the same player: nothing moves */
    EXPECT(watch_screen_index == 1);
    switch_to(1);
    EXPECT(watch_screen_index == 3 && g_WatchStaticScanlineY == -8);
    /* a new stage: every watch starts again */
    watch_screen_index = 0; g_WatchStaticScanlineY = 0;
    gevrWatchStateStageStart();
    switch_to(0);
    EXPECT(watch_screen_index == 0 && g_WatchStaticScanlineY == 0);

    /* the watch's music: the first watch to open starts it, the last to close ends it */
    open_as(0);  EXPECT(mission_state == 3);
    open_as(1);  EXPECT(mission_state == 3);
    close_as(0); EXPECT(mission_state == 3);
    close_as(1); EXPECT(mission_state == 1);
    open_as(1);  open_as(0);  close_as(1); EXPECT(mission_state == 3);
    close_as(0); EXPECT(mission_state == 1);
    /* one player alone, as the cartridge */
    mission_state = 4;
    open_as(0);  EXPECT(mission_state == 3);
    close_as(0); EXPECT(mission_state == 4);
    if (fails == 0) printf("PASS each player's watch, built: swap and music\n");
    return fails != 0;
}
'''
fixture = (fixture.replace('/* GLOBALS */', globals_).replace('/* SWAP */', swap)
           .replace('/* COUNTING */', counting).replace('/* OPENS */', opens).replace('/* CLOSES */', closes))
gcc = shutil.which('gcc') or shutil.which('cc')
if not gcc:
    check('built', False, 'no C compiler')
else:
    with tempfile.TemporaryDirectory(prefix='gevr-split-watch-') as tmp:
        src, exe = Path(tmp) / 'test.c', Path(tmp) / 'test'
        src.write_text(fixture)
        r = subprocess.run([gcc, '-std=c11', '-O1', '-Wall', '-Wno-unused-function', str(src), '-o', str(exe)],
                           capture_output=True, text=True)
        if r.returncode:
            check('built', False, r.stderr[-2000:])
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            print(r.stdout.strip())
            check('each player\'s watch, built', r.returncode == 0)

print('FAILED: ' + ', '.join(failures) if failures else 'all checks passed')
sys.exit(1 if failures else 0)
