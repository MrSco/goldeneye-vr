"""Drop weapon on a headset (#409): Grip+B/Y and the weapon wheel's B, played from the game's code.

The owner (2026-12-20, the Quest joined a PC host's co-op): "I couldn't drop a weapon in co-op
in VR no matter how much I tried (grip + B/Y or holding B with the wheel open)"; and on the PC,
after picking its dropped gun back up, it could not drop it again. Both were one mistake:
gevrCanDropWeapon refused while the hand's weapon_animation_trigger was set, as if a switch were
under way. The game sets that flag on every switch request (gun.c gunRequestHandWeaponChange) and
never clears it after the switch (only an equip, currentPlayerEquipWeaponWrapper, does), so after
a hand's first switch - an A/X cycle, the wheel, a body slot, a pickup, or a drop's own switch to
the next gun - it could never drop again. The play test never saw it: its "hold" cheat equips
(clearing the flag) right before every drop.

Cut out of the sources and built with a small harness, as the game runs them each frame:
  - port/src/input.c's headset drop block (both gestures) and inputConsumeVrDropWeapon,
  - src/game/bondview2.c's drop consumer (bondviewProcessInput),
  - src/game/gevr_weapondrop.c's gevrHandSwitching + gevrCanDropWeapon,
  - src/game/gun.c's gunRequestHandWeaponChange + get_next_weapon_in_cycle_for_hand (the real
    request), with gunfire.c's switch life cycle (queued -> lower -> swap -> raise -> idle) as the
    hand tick: it never clears the flag, as the game does not (checked below by a source scan).

Played on a co-op client (local slot 1) with the host's copy (slot 0) ticked too, before and
after the local player (online every machine ticks every player): a remote copy's tick never
takes a press. Mutation: gate gevrCanDropWeapon on weapon_animation_trigger again, or make the
VR press one global flag again, and it fails.

The class: every read of weapon_animation_trigger in the game's code takes weapon_next_weapon
with it (the flag means "next_weapon was asked for", never "switching"), and nothing clears it
but an equip.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(name)


def read(rel):
    return (ROOT / rel).read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')


def func(text, signature):
    """the function starting at signature (its definition, not a declaration), to its closing brace in column 0"""
    for m in re.finditer(re.escape(signature), text):
        eol = text.index('\n', m.start())
        if text.startswith('{', eol + 1):
            return text[m.start():text.index('\n}\n', m.start()) + 3]
    raise ValueError(f'no definition of {signature}')


def between(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


inputc = read('port/src/input.c')
gunc = read('src/game/gun.c')
dropc = read('src/game/gevr_weapondrop.c')
bv2 = read('src/game/bondview2.c')

vr_block = between(inputc, "        /* Co-op & Horde Drop Weapon (#409), the headset's two ways:", '        const bool lclick')
consume = func(inputc, 's32 inputConsumeVrDropWeapon(')
pending = re.search(r'static u8 s_vrDropPending\[[^\n]*\n', inputc).group(0)
consumer = between(bv2, '            extern s32 inputConsumeDropWeapon(s32 player);', '\n#endif\n    }\n\n    if (moveData.canSwivelGun)')
consumer = consumer.rstrip()
assert consumer.endswith('}'), 'the consumer block ends its own brace'
consumer = consumer[:-1]   # the harness's frame() opens that block
game = '\n'.join((
    func(gunc, 'ITEM_IDS get_next_weapon_in_cycle_for_hand(GUNHAND hand, s32 direction)'),
    func(gunc, 'void gunRequestHandWeaponChange(enum GUNHAND hand, s32 nextWeapon, s32 cycleDirection)'),
    func(dropc, 'static s32 gevrHandSwitching(const struct hand *h)'),
    func(dropc, 'static s32 gevrDropPlayerIdle(const struct player *pl)'),
    func(dropc, 's32 gevrCanDropWeapon(struct player *pl, s32 hand)'),
))

HARNESS = r'''
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "gevr_drop.h"
typedef int s32; typedef unsigned int u32; typedef unsigned char u8;
typedef enum GUNHAND { GUNRIGHT, GUNLEFT } GUNHAND;
typedef s32 ITEM_IDS;
enum { ITEM_UNARMED = 0, ITEM_FIST = 1, ITEM_WPPK = 4, ITEM_KF7 = 8, ITEM_WATCHLASER = 23 };
enum { GUN_ANIM_STATE_IDLE, GUN_ANIM_STATE_TRIGGER_PRESS, GUN_ANIM_STATE_FIRE, GUN_ANIM_STATE_RECOIL1,
       GUN_ANIM_STATE_RECOIL2, GUN_ANIM_STATE_SWITCH_LOWER, GUN_ANIM_STATE_SWITCH_SWAP,
       GUN_ANIM_STATE_SWITCH_HOLD, GUN_ANIM_STATE_SWITCH_RAISE };
#define MAX_PLAYER_COUNT 8
#define INPUT_MAX_SLOT_PADS 8
#define B_BUTTON 0x4000u
#define GEVR_ITEM_AS(i) (i)
#define LOGI(...) ((void) 0)
struct hand { s32 weaponnum, weapon_next_weapon, weapon_animation_trigger, weapon_action_state,
              weapon_current_animation, field_890, field_8B0, field_8B8; };
struct player { s32 bonddead, mpmenuon, watch_animation_state; struct hand hands[2]; };
static struct player players[MAX_PLAYER_COUNT];
struct player *g_playerPointers[MAX_PLAYER_COUNT], *g_CurrentPlayer;
s32 g_gevrStereo = 1;
static s32 s_cur;
static s32 get_cur_playernum(void) { return s_cur; }
static s32 getPlayerCount(void) { return 2; }
static s32 getCurrentPlayerWeaponId(s32 hand) { return g_CurrentPlayer->hands[hand].weaponnum; }
s32 gevrMissionItemClaimed(s32 hand, s32 item) { (void)hand; (void)item; return 0; }
static int gevrDropWeaponEnabled(void) { return 1; }
static s32 lvlGetControlsLockedFlag(void) { return 0; }
static int gevrNativePauseOpen(void) { return 0; }
static s32 getPropForHeldItem(ITEM_IDS item) { return item > ITEM_FIST ? 100 + item : -1; }
static int gevrSpectating(void) { return 0; }
static int s_down = -1, s_watcher = -1;   /* a downed player, and one who watches */
static int gevrCoopDowned(int slot) { return slot == s_down; }
static int netPlayerIsSpectator(int slot) { return slot == s_watcher; }
static int gevrSlotSpectating(int slot) { return slot == s_watcher; }
static int inputFirstSpectates(void) { return s_watcher == 1; }
enum { CAMERAMODE_NONE, CAMERAMODE_INTRO, CAMERAMODE_FADESWIRL, CAMERAMODE_SWIRL };
static s32 g_CameraMode;
static int vr_haptics_ready(void) { return 0; }
static void trigger_haptic_vibration_freq_c(int c, float a, float d, float f) { (void)c; (void)a; (void)d; (void)f; }
/* the controllers (logical hands: 0 the off hand, 1 the gun hand) and the clock */
static int s_btn[2], s_grip[2];
static u32 s_now = 1000;
static u32 SDL_GetTicks(void) { return s_now; }
static bool get_button_state(int hand, const char *name)
{
    if (!strcmp(name, "grip")) return s_grip[hand];
    if (!strcmp(name, "y")) return hand == 0 && s_btn[0];
    if (!strcmp(name, "b")) return hand == 1 && s_btn[1];
    return false;
}
static int VrLeftHandedMode;
static bool s_menuHeld, s_vrWheelDropped;
static s32 gevrWeaponPanelOpen, gevrWeaponPanelLeft;
static unsigned s_vrDropHeldHide, s_vrDropTapReplay;
static int s_diorama, s_figure;   /* play in the Diorama; the gun hand's grip holds a figure */
int vr_mr_diorama_active(void) { return s_diorama; }
int vr_mr_hand_holding(int hand) { return hand == 1 && s_figure; }
static s32 s_local = 1;   /* a co-op client: the host's player is slot 0 */
@PENDING@
@GAME@
@CONSUME@
/* gevr_weapondrop.c gevrDropActiveWeapon, its first checks and its switch to the next gun */
static s32 s_drops, s_dropPlayer[16], s_dropHand[16];
s32 gevrDropActiveWeapon(s32 playernum, s32 hand)
{
    struct player *pl = g_playerPointers[playernum];
    if (playernum != s_local || !gevrCanDropWeapon(pl, hand)) return 0;   /* this machine's own players only */
    s_dropPlayer[s_drops] = playernum;
    s_dropHand[s_drops++] = hand;
    gunRequestHandWeaponChange(hand, hand == GUNLEFT ? ITEM_UNARMED : ITEM_WPPK, 1);
    return 1;
}
static s32 inputConsumeDropWeapon(s32 player) { (void)player; return 0; }
/* input.c inputReadController's headset part, for the local slot */
static u32 inputTick(void)
{
    const bool stereoplay = !s_diorama, fitting = false, menu = false;
    const int localSlot = s_local;
    const bool leftGrip = s_grip[0], rightGrip = s_grip[1];
    struct { u32 button; } pad = { (s_btn[1] || s_btn[0]) ? B_BUTTON : 0 }, *npad = &pad;
@VRBLOCK@
    return pad.button;
}
/* gunfire.c's switch life cycle for a hand: a queued request starts from idle, then lowers,
 * swaps (the hand takes weapon_next_weapon), raises and goes idle. weapon_animation_trigger is
 * left as the request set it, as in the game. */
static void handTick(struct hand *h)
{
    switch (h->weapon_action_state) {
    case GUN_ANIM_STATE_IDLE:
        if (h->weapon_current_animation) h->weapon_action_state = h->weapon_current_animation;
        h->weapon_current_animation = 0;
        break;
    case GUN_ANIM_STATE_SWITCH_LOWER: h->weapon_action_state = GUN_ANIM_STATE_SWITCH_SWAP; break;
    case GUN_ANIM_STATE_SWITCH_SWAP:
        h->weaponnum = h->weapon_next_weapon;
        h->weapon_action_state = GUN_ANIM_STATE_SWITCH_RAISE;
        break;
    default: h->weapon_action_state = GUN_ANIM_STATE_IDLE; break;
    }
}
struct { s32 detonating; } moveData;
/* one frame: input for the local slot, then every player's tick (bondviewProcessInput's drop
 * consumer) in the order given, as boss.c runs them */
static void frame(const int *order, int n)
{
    inputTick();
    for (int i = 0; i < n; i++) {
        s_cur = order[i];
        g_CurrentPlayer = g_playerPointers[s_cur];
        handTick(&g_CurrentPlayer->hands[GUNRIGHT]);
        handTick(&g_CurrentPlayer->hands[GUNLEFT]);
        {
@CONSUMER@
        }
    }
    s_now += 16;
}
static const int LOCAL_FIRST[2] = { 1, 0 }, REMOTE_FIRST[2] = { 0, 1 };
static void frames(int n, const int *order) { while (n-- > 0) frame(order, 2); }
static void equip(int p, int hand, int item)   /* the level's start: currentPlayerEquipWeaponWrapper */
{
    struct hand *h = &players[p].hands[hand];
    memset(h, 0, sizeof(*h));
    h->weaponnum = h->weapon_next_weapon = item;
}
static void cycleTo(int p, int hand, int item, const int *order)   /* an A/X tap: the real request */
{
    s32 prev = s_cur;
    s_cur = p; g_CurrentPlayer = g_playerPointers[p];
    gunRequestHandWeaponChange(hand, item, 1);
    s_cur = prev;
    frames(8, order);
}
static int failures;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }
static void reset(void)
{
    memset(players, 0, sizeof(players));
    for (int i = 0; i < MAX_PLAYER_COUNT; i++) g_playerPointers[i] = &players[i];
    equip(0, GUNRIGHT, ITEM_KF7);   /* the host's copy holds a droppable gun too */
    equip(1, GUNRIGHT, ITEM_KF7);
    memset(s_btn, 0, sizeof(s_btn)); memset(s_grip, 0, sizeof(s_grip));
    gevrWeaponPanelOpen = gevrWeaponPanelLeft = 0;
    s_drops = 0;
    frames(4, LOCAL_FIRST);
}
static void chord(int ctrl, u32 holdMs, const int *order)   /* Grip + B/Y held holdMs, then both let go */
{
    s_grip[ctrl] = 1; frame(order, 2);
    s_btn[ctrl] = 1;
    for (u32 t = 0; t <= holdMs; t += 16) frame(order, 2);
    s_btn[ctrl] = 0; s_grip[ctrl] = 0;
    frames(10, order);
}
static int dropped(int n, int player, int hand)
{
    return s_drops == n && s_dropPlayer[n - 1] == player && s_dropHand[n - 1] == hand;
}
int main(void)
{
    /* 1. the start weapon, never switched: Grip+B held 0.45 s drops it */
    reset();
    chord(1, 500, LOCAL_FIRST);
    check(dropped(1, 1, GUNRIGHT), "1. Grip+B held: the gun hand's start weapon drops");
    /* 2. after A cycles (PP7, then back to the KF7): Grip+B still drops - the owner's report */
    reset();
    players[1].hands[GUNRIGHT].weaponnum = ITEM_KF7;
    cycleTo(1, GUNRIGHT, ITEM_WPPK, LOCAL_FIRST);
    cycleTo(1, GUNRIGHT, ITEM_KF7, LOCAL_FIRST);
    check(players[1].hands[GUNRIGHT].weaponnum == ITEM_KF7 && players[1].hands[GUNRIGHT].weapon_animation_trigger == 1,
          "2. the switch is over: the KF7 in hand, the game's flag still set");
    chord(1, 500, LOCAL_FIRST);
    check(dropped(1, 1, GUNRIGHT), "2. after a weapon switch, Grip+B held drops the gun");
    /* 3. again: the drop's own switch to the next gun, then that gun drops too */
    frames(10, LOCAL_FIRST);
    check(players[1].hands[GUNRIGHT].weaponnum == ITEM_WPPK, "3. the drop switched to the PP7");
    chord(1, 500, LOCAL_FIRST);
    check(dropped(2, 1, GUNRIGHT), "3. the next gun drops as well (drop, drop again)");
    /* 4. the weapon wheel's B, after switches: the wheel's hand's weapon drops, the wheel closes */
    reset();
    cycleTo(1, GUNRIGHT, ITEM_WPPK, LOCAL_FIRST);
    gevrWeaponPanelOpen = 1; gevrWeaponPanelLeft = 0;
    s_btn[1] = 1; frame(LOCAL_FIRST, 2); s_btn[1] = 0; frames(10, LOCAL_FIRST);
    check(dropped(1, 1, GUNRIGHT) && !gevrWeaponPanelOpen && s_vrWheelDropped, "4. the wheel's B drops after a switch, the wheel closes");
    /* 5. the off hand: an X cycle gave it a gun, Grip+Y held drops it */
    reset();
    equip(1, GUNLEFT, ITEM_UNARMED);
    cycleTo(1, GUNLEFT, ITEM_WPPK, LOCAL_FIRST);
    chord(0, 500, LOCAL_FIRST);
    check(dropped(1, 1, GUNLEFT), "5. Grip+Y held drops the off hand's gun after a switch");
    /* 6. the host's copy ticks first (any order online): the press is still the local player's */
    reset();
    cycleTo(1, GUNRIGHT, ITEM_WPPK, REMOTE_FIRST);
    chord(1, 500, REMOTE_FIRST);
    check(dropped(1, 1, GUNRIGHT), "6. a remote copy ticked first never takes the press; the local player drops");
    gevrWeaponPanelOpen = 1; gevrWeaponPanelLeft = 0; frames(10, REMOTE_FIRST);
    s_btn[1] = 1; frame(REMOTE_FIRST, 2); s_btn[1] = 0; frames(10, REMOTE_FIRST);
    check(dropped(2, 1, GUNRIGHT), "6. the wheel's B too");
    /* 7. a short Grip+B is the B tap it was, and drops nothing */
    reset();
    s_grip[1] = 1; frame(LOCAL_FIRST, 2); s_btn[1] = 1; frames(5, LOCAL_FIRST); s_btn[1] = 0;
    {
        u32 b = inputTick();
        check(s_drops == 0 && (b & B_BUTTON), "7. Grip+B let go before 0.45 s: no drop, the B tap goes in");
    }
    s_grip[1] = 0; frames(10, LOCAL_FIRST);
    /* 8. while a switch is still under way the drop waits: no chord starts */
    reset();
    {
        s32 prev = s_cur; s_cur = 1; g_CurrentPlayer = g_playerPointers[1];
        gunRequestHandWeaponChange(GUNRIGHT, ITEM_WPPK, 1);
        s_cur = prev;
        check(gevrCanDropWeapon(&players[1], GUNRIGHT) == 0, "8. a queued switch: not droppable yet");
        handTick(&players[1].hands[GUNRIGHT]);
        check(gevrCanDropWeapon(&players[1], GUNRIGHT) == 0, "8. lowering: not droppable yet");
        frames(8, LOCAL_FIRST);
        check(gevrCanDropWeapon(&players[1], GUNRIGHT) == 1, "8. the switch over: droppable");
    }
    /* 9. the Diorama (owner, 2026-12-23: no way to drop there): the gun hand's chord alone. Both grips
     * hold the table, the off hand's grip and Y set it back, and a grip on a figure is his */
    s_diorama = 1;
    reset();
    chord(1, 500, LOCAL_FIRST);
    check(dropped(1, 1, GUNRIGHT), "9. in the Diorama Grip+B held drops the gun");
    reset();
    s_grip[0] = 1; chord(1, 500, LOCAL_FIRST); s_grip[0] = 0;
    check(s_drops == 0, "9. ...not with both grips on the table");
    reset();
    equip(1, GUNLEFT, ITEM_KF7);
    chord(0, 500, LOCAL_FIRST);
    check(s_drops == 0, "9. ...nor the off hand's grip and Y, the table's reset");
    reset();
    s_figure = 1; chord(1, 500, LOCAL_FIRST); s_figure = 0;
    check(s_drops == 0, "9. ...nor while that grip holds a figure");
    s_diorama = 0;
    /* 10. down, and watching (their hands show the gun of whoever they follow): neither way */
    for (int k = 0; k < 2; k++) {
        reset();
        *(k ? &s_watcher : &s_down) = 1;
        chord(1, 500, LOCAL_FIRST);
        gevrWeaponPanelOpen = 1; gevrWeaponPanelLeft = 0;
        s_btn[1] = 1; frame(LOCAL_FIRST, 2); s_btn[1] = 0; frames(10, LOCAL_FIRST);
        s_down = s_watcher = -1;
        check(s_drops == 0, k ? "10. a spectator's chord and wheel drop nothing" : "10. a downed player's chord and wheel drop nothing");
    }
    return failures != 0;
}
'''

src = (HARNESS.replace('@PENDING@', pending).replace('@GAME@', game).replace('@CONSUME@', consume)
       .replace('@VRBLOCK@', vr_block).replace('@CONSUMER@', consumer))

cc = shutil.which('gcc') or shutil.which('cc') or 'cc'
with tempfile.TemporaryDirectory(prefix='gevr-drop-vr-') as tmp:
    c = Path(tmp) / 'drop_vr.c'
    c.write_text(src, encoding='utf-8')
    exe = Path(tmp) / ('drop_vr.exe' if sys.platform == 'win32' else 'drop_vr')
    res = subprocess.run([cc, '-std=gnu11', '-O1', '-Wall', '-Wno-unused-function', '-Wno-unused-variable',
                          '-I', str(ROOT / 'port/include'), str(c), '-o', str(exe)], capture_output=True, text=True)
    if res.returncode:
        check('the harness builds', False, res.stderr.strip()[:3000])
    else:
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end='', flush=True)
        check('the harness', run.returncode == 0, run.stderr.strip())

# The class: weapon_animation_trigger means "weapon_next_weapon was asked for", never "switching".
# Every read takes weapon_next_weapon with it (in its statement), but the cartridge's own swap
# timing in gunfire.c; nothing clears it but an equip (so the harness's hand tick is the game's).
reads, clears = [], []
for path in repo_files('src/**/*.c', 'port/src/**/*.c'):
    lines = path.read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n').split('\n')
    rel = path.relative_to(ROOT).as_posix()
    for i, line in enumerate(lines):
        if 'weapon_animation_trigger' not in line or line.lstrip().startswith(('//', '/*', '*')):
            continue
        if re.search(r'weapon_animation_trigger\s*=\s*0\s*;', line):
            clears.append(f'{rel}:{i + 1}')
            continue
        if re.search(r'weapon_animation_trigger\s*=\s*1\s*;', line) or re.search(r'^\s*0,\s*(//|/\*)', line):
            continue   # the request's set, an initializer's row
        near = ' '.join(lines[i:i + 4])   # the statement it is in
        if 'weapon_next_weapon' in near or 'field_8B0' in near:
            continue
        reads.append(f'{rel}:{i + 1}: {line.strip()}')
check('class: every read of weapon_animation_trigger takes weapon_next_weapon with it', not reads, '; '.join(reads))
check('class: only an equip (currentPlayerEquipWeaponWrapper) clears it',
      len(clears) == 1 and 'gun.c' in clears[0] and 'currentPlayerEquipWeaponWrapper' in between(
          gunc, 's32 currentPlayerEquipWeaponWrapper(', '\n}\n'), ', '.join(clears))
check('the drop asks gevrHandSwitching, the hand\'s switch states',
      'gevrHandSwitching(&pl->hands[hand])' in func(dropc, 's32 gevrCanDropWeapon(struct player *pl, s32 hand)'))
check('gevrDropActiveWeapon refuses a teammate\'s copy here',
      'netSlotIsLocalHuman(playernum)' in func(dropc, 's32 gevrDropActiveWeapon(s32 playernum, s32 hand)'))

if failed:
    print(f'{len(failed)} failed: ' + ', '.join(failed))
    sys.exit(1)
print('all passed')
