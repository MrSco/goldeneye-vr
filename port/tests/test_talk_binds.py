"""Talk's default bindings collide with nothing (a data check over every platform's tables).

Talk (push to talk / toggle, net_voice.c) is read while playing and while watching a
match, so its defaults must be free in the play table and the spectator's both, and
of every key or button the game reads by itself:

  a. the flat games' table (PC, Linux, the web, Android and iPhone with a keyboard or
     pad, Apple TV's pads; input.c, GEVR_PC || GEVR_MOBILE): T and the pad's left
     stick click, each bound to nothing else, read nowhere else by name (the headset's
     pad-as-Touch map and the launcher's both-sticks are the only other left stick
     reads, and neither is a flat game's play);
  b. the headset build's keyboard table (a Quest's keyboard, PC VR): T, free there too;
     a headset build never reads Talk from a pad (its pad is the Touch pair's sticks);
  c. the touch screen (flat_touch.cpp kButtons): TALK overlaps no other button's
     reach, with the fingers' slop, on a phone, a 16:9 screen, a tablet and a 21:9
     window, and keeps out of the move stick's half and the layout editor's bar;
  d. the headset (Touch controllers): every button, stick and grip is play's, so the
     default is a hand held at the mouth (VrTalkGesture 0, the off hand), which the
     watch's raise can never start at the same time (each blocks the other);
  e. the Siri Remote has no free button: it never talks (a pad on an Apple TV does).

Mutation: give Talk Q, Pad X, a touch spot on FIRE, or drop the watch's block, and it
fails.
"""
import math
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(name)


def read(rel):
    return (ROOT / rel).read_text(encoding='utf-8', errors='replace')


def body(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def kb_rows(block):
    return [(ck, [k for k in (a, b) if k != '0']) for ck, a, b in
            re.findall(r'\{\s*(CK_\w+),\s*(\w+),\s*(\w+)\s*\}', block)]


def pad_rows(block):
    return re.findall(r'\{\s*(CK_\w+),\s*([\w ]+?)\s*,?\s*\}', block)


inputc = read('port/src/input.c')
defaults = body(inputc, 'void inputSetDefaultKeyBinds(s32 cidx, s32 n64mode)', 'static const u32 n64kbbinds')
flat = body(defaults, '#if defined(GEVR_PC) || defined(GEVR_MOBILE)', '#else')
headset = body(defaults, '#else', '#endif')

# a. the flat games' tables
kb = kb_rows(body(flat, 'pckbbinds', 'pcjoybinds'))
pad = pad_rows(body(flat, 'pcjoybinds', '};'))
talk_kb = [k for ck, ks in kb if ck == 'CK_TALK' for k in ks]
talk_pad = [b for ck, b in pad if ck == 'CK_TALK']
check('a. Talk has a keyboard default: T', talk_kb == ['SDL_SCANCODE_T'], f'{talk_kb}')
check('a. Talk has a pad default: the left stick click', talk_pad == ['SDL_CONTROLLER_BUTTON_LEFTSTICK'], f'{talk_pad}')
others_kb = {k: ck for ck, ks in kb if ck != 'CK_TALK' for k in ks}
others_pad = {b: ck for ck, b in pad if ck != 'CK_TALK'}
check('a. T is bound to nothing else (play or watching)', all(k not in others_kb for k in talk_kb),
      ', '.join(f'{k}: {others_kb[k]}' for k in talk_kb if k in others_kb))
check('a. the left stick click is bound to nothing else', all(b not in others_pad for b in talk_pad),
      ', '.join(f'{b}: {others_pad[b]}' for b in talk_pad if b in others_pad))

# keys and buttons the game reads by name, outside the default tables
sources = {p: read(p) for p in ('port/src/input.c', 'port/flat/window/flat_launcher.cpp', 'port/flat/window/flat_window.cpp',
                                'port/flat/window/flat_render.cpp', 'port/pc/pc_testinput.c', 'port/src/gevr_spectator.c')
           if (ROOT / p).exists()}
sources['port/src/input.c'] = inputc.replace(defaults, '')
hard_keys = {m for t in sources.values() for m in re.findall(r'SDL_SCANCODE_\w+', t)}
check('a. no key the game reads by itself is T', 'SDL_SCANCODE_T' not in hard_keys)
# the left stick click by name: the headset's pad-as-Touch map (headset builds only, where Talk
# reads no pad), the launcher's both-sticks gesture (both at once) and the pad's hold with both grips
# (inputStickHolds: a restart, which only a solo mission takes, where nobody talks) are the known three
# (a button's name for the binds pages, `case ...: return "L3";`, reads nothing)
reads = {p: re.sub(r'case SDL_CONTROLLER_BUTTON_\w+:\s*return "[^"]*";', '', t) for p, t in sources.items()}
stick_reads = [(p, t.count('SDL_CONTROLLER_BUTTON_LEFTSTICK')) for p, t in reads.items() if 'SDL_CONTROLLER_BUTTON_LEFTSTICK' in t]
check('a. the left stick click is read by name only by the headset pad map and the launcher\'s both-sticks',
      sorted(stick_reads) == [('port/flat/window/flat_launcher.cpp', 1), ('port/src/input.c', 2)], f'{stick_reads}')
check('a. ... the second in input.c being the pad\'s hold', 'inputPadClickHold(k == 0 ? devSlot : k, SDL_CONTROLLER_BUTTON_LEFTSTICK)' in inputc)
check('a. ... and the headset pad map is the input.c one', 'SDL_CONTROLLER_BUTTON_LEFTSTICK, INPUT_VRPAD_LS' in inputc)
tick = body(inputc, 'static void inputTalkTick(void)', '\n}\n')
# the skip is input.c's inputBindIsHeadsetPad, which Drop weapon shares (test_drop_weapon_binds.py)
headset_pad = body(inputc, 'static inline s32 inputBindIsHeadsetPad(const u32 vk)', '\n}\n')
check('b. a headset build reads no pad for Talk',
      re.search(r'if \(!vk \|\| inputBindIsHeadsetPad\(vk\)\) continue;', tick) is not None
      and re.search(r'GEVR_PCVR\)[^\n]*\n\s*return vk >= VK_JOY_BEGIN && vk < VK_VR_BEGIN;', headset_pad) is not None)

# b. the headset build's keyboard
hkb = kb_rows(body(headset, 'pckbbinds', 'pcjoybinds'))
htalk = [k for ck, ks in hkb if ck == 'CK_TALK' for k in ks]
hothers = {k: ck for ck, ks in hkb if ck != 'CK_TALK' for k in ks}
check('b. the headset build\'s keyboard: T', htalk == ['SDL_SCANCODE_T'], f'{htalk}')
check('b. T is free there', all(k not in hothers for k in htalk))
check('b. the headset build has no pad default for Talk', 'CK_TALK' not in body(headset, 'pcjoybinds', '};'))

# c. the touch screen
touch = read('port/flat/window/flat_touch.cpp')
buttons = [(n, float(x), float(y), float(r)) for n, x, y, r in
           re.findall(r'\{\s*"(\w+)",\s*TOUCH_\w+,\s*([\d.]+)f,\s*([\d.]+)f,\s*([\d.]+)f,', body(touch, 'kButtons[] = {', '};'))]
slop = float(re.search(r'kHitSlop = ([\d.]+)f', touch).group(1))
stick = float(re.search(r'kStickRegionFrac = ([\d.]+)f', touch).group(1))
bar = re.search(r'bw = ([\d.]+)f \* s_ptPx, bh = ([\d.]+)f \* s_ptPx, gap = ([\d.]+)f \* s_ptPx', touch)
bw, gap = float(bar.group(1)), float(bar.group(3))
names = [b[0] for b in buttons]
check('c. the touch screen has TALK', 'TALK' in names, f'{names}')
if 'TALK' in names:
    t = buttons[names.index('TALK')]
    fire = buttons[names.index('FIRE')]
    spots = [b for b in buttons if b[0] != 'TALK'] + [('FIRE_L', 1.0 - fire[1], fire[2], fire[3])]
    # a phone held sideways is about 390 points tall (flat_touch.cpp touchMeasure)
    for label, aspect in (('a phone (19.5:9)', 19.5 / 9), ('16:9', 16 / 9), ('a tablet (4:3)', 4 / 3), ('21:9', 21 / 9)):
        h = 390.0
        w = h * aspect
        clash = []
        for o in spots:
            d = math.hypot((t[1] - o[1]) * w, (t[2] - o[2]) * h)
            if d <= (t[3] + o[3]) * slop:
                clash.append(f'{o[0]} {d:.0f} pt apart')
        check(f'c. TALK reaches no other button on {label}', not clash, ', '.join(clash))
        check(f'c. TALK is on the screen on {label}', t[3] * slop <= t[1] * w <= w - t[3] and t[3] <= t[2] * h <= h - t[3])
        # the layout editor's bar (Reset, Cancel, Done: 3 x 120 pt and 16 pt gaps, centred, 12 pt down,
        # 40 pt tall) and its hint under it (to about 80 pt): TALK is never under them while being moved
        bar_l, bar_r = (w - (3 * bw + 2 * gap)) / 2, (w + (3 * bw + 2 * gap)) / 2
        near_x = max(bar_l - t[1] * w, 0, t[1] * w - bar_r)
        near_y = max(t[2] * h - 80.0, 0)
        check(f"c. TALK is clear of the layout editor's bar on {label}", math.hypot(near_x, near_y) > t[3] * slop,
              f'{math.hypot(near_x, near_y):.0f} pt')
    check('c. TALK keeps out of the move stick\'s half', t[1] - t[3] * slop / (390 * 4 / 3) > stick, f'x {t[1]}, the stick to {stick}')

# d. the headset
vrdefaults = read('port/vr/vr_settings_defaults.c')
check('d. the headset\'s default is the off hand at the mouth', re.search(r'int\s+VrTalkGesture\s*=\s*0;', vrdefaults) is not None)
vrinput = read('port/vr/vr_input.cpp')
gesture = body(vrinput, 'extern "C" int gevrVrTalkGesture(int which)', '\n}\n')
check('d. the gesture reads no button, trigger, grip or stick',
      not re.search(r'button_|trigger|grip_|thumbstick|select|menu', gesture.replace('controller_pose', '')))
watch = body(inputc, 'const bool reading = gevrVrWatchGesture() != 0;', 'if (gevrWatchGestureTick(')
check('d. the watch\'s raise waits while talking', re.search(r'blocked = [^;]*s_talkVr', watch) is not None)
check('d. a hand at the mouth never talks while the watch is read', 'gevrVrTalkGesture(reading ? 3 : VrTalkGesture)' in watch)

# e. the Siri Remote
check('e. the Siri Remote\'s click and Play/Pause stay its own (a remote has no stick to click)',
      'SDL_CONTROLLER_BUTTON_LEFTSTICK' not in body(inputc, '#ifdef GEVR_TVOS\n        /* the Siri Remote', '#endif'))

print('PASS' if not failed else 'FAIL: ' + ', '.join(failed))
sys.exit(1 if failed else 0)
