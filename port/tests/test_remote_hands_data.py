"""Floating VR hands (#423): the hands have no data of their own.

A remote VR player's floating hands are first person's own: this machine's
stereo first-person draw run for that player (gunfire.c gevrRemoteHandsRender),
its controllers the player's tracked grips (bondview2.c gevrRemoteGripBegin), its
models the ones this machine loads for the player's hands. The composites
before it (a fit table laying every hand on the PP7's, a shared sleeve squashed
onto each, a Bean cut plane, private loads of the fist, taser, PP7, pointing and
GE-X hands) drew hands no headset ever showed: doubled sleeves, an arm on a hand,
a gap at the wrist (owner, 2026-12-20). From the source, so none comes back:

  a. gevr_remote_arms.c loads no model, makes no texture pool, draws no model
     (subdraw) and has no fit table: its hands come from gevrRemoteHandsRender;
  b. the fit table, its tool and the Bean cut are gone (gevr_remote_hands_data.h,
     tools/gevr_remote_hands.py, gevr_remote_arms_cut.h, gevrBeanSetArmCut);
  c. gevrRemoteHandsRender draws with gunRenderFirstPersonGunModels, poses with
     the helpers gunUpdateAndFire itself calls (gunViewmodelItemTurn,
     gevrViewmodelStereoMtx, gunViewmodelShownTest, gunViewmodelMirrorScale,
     gunViewmodelParts), and places by gevrStereoGunMatrix's grip axes
     (gevrGripAxesRaw reads the remote grips while g_gevrRemoteHands is set);
  d. a copy's hand loads the model of what it holds (gunTickGameplay: its weapon
     comes over the network, not through a switch, so its fist stayed);
  e. the held gun of a floating hand is not drawn as well (propobj.c
     gevrFloatingGun), and what the draw leaves for the local hands is put back
     (gun.c gevrGexRemoteBegin/End, bondview2.c gevrRemoteGripBegin/End);
  f. no local-only part of the draw is drawn for another player: the reload
     guide and labels, the magazine taken out, the rocket, the watch laser's
     beam (gunfire.c, under g_gevrRemoteHands).

test_remote_hands_match_play.py renders the floating hands against the player's
own first-person hands.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
failed = []


def check(label, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(label)


def read(rel):
    return (ROOT / rel).read_text(encoding='utf-8', errors='replace')


def function(text, signature):
    """a C function's body, by its signature's start"""
    start = text.index(signature)
    end = text.index('{', start) + 1
    depth = 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


def code(text):
    """without comments and strings"""
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    text = re.sub(r'//[^\n]*', '', text)
    return re.sub(r'"(?:\\.|[^"\\])*"', '""', text)


arms = code(read('port/src/gevr_remote_arms.c'))
fire = read('src/game/gunfire.c')
view = read('src/game/bondview2.c')
gun = read('src/game/gun.c')
prop = read('src/game/propobj.c')
bean = read('port/src/gevr_bean.c')

# a.
for word in ('load_object_fill_header', 'texInitPool', 'subdraw', 'modelInit', 's_raHandFit', 's_raGunFit',
             'gevr_remote_hands_data', 'raFitMtx', 'Sleeve'):
    check(f'a. gevr_remote_arms.c has no {word}', word not in arms)
check('a. gevr_remote_arms.c draws its hands with gevrRemoteHandsRender', 'gevrRemoteHandsRender(' in arms)

# b.
for rel in ('port/src/gevr_remote_hands_data.h', 'tools/gevr_remote_hands.py', 'port/src/gevr_remote_arms_cut.h'):
    check(f'b. {rel} is gone', not (ROOT / rel).exists())
check('b. Bean has no arm cut', 'ArmCut' not in bean and 'armCut' not in bean)

# c.
render = function(fire, 'Gfx *gevrRemoteHandsRender(')
still = function(fire, 'static void gevrViewmodelPoseStill(')
update = function(fire, 'void gunUpdateAndFire(')
check('c. the remote hands are drawn by gunRenderFirstPersonGunModels', 'gunRenderFirstPersonGunModels(&gdl)' in render)
for helper in ('gunViewmodelItemTurn(', 'gevrViewmodelStereoMtx(', 'gunViewmodelShownTest(',
               'gunViewmodelMirrorScale(', 'gunViewmodelParts('):
    check(f'c. {helper[:-1]} poses both the local hands and the remote', helper in still and helper in update)
stereo = function(fire, 'static s32 gevrViewmodelStereoMtx(')
check('c. placed by gevrStereoGunMatrix', 'gevrStereoGunMatrix(' in stereo)
raw = function(view, 'static s32 gevrGripAxesRaw(')
check('c. gevrGripAxesRaw reads the remote grips while drawing them', 'g_gevrRemoteHands' in raw
      and 's_gevrRemoteGrip' in raw)
check('c. set up and put back round the draw', all(s in render for s in (
    'set_cur_player(slot)', 'gevrRemoteGripBegin(', 'gevrRemoteGripEnd()', 'set_cur_player(prev)',
    'gevrGexRemoteBegin(', 'gevrGexRemoteEnd()')))

# d.
tick = function(fire, 'void gunTickGameplay(')
follow = tick[tick.index('#423 Floating arms'):tick.index('used_to_load_1st_person_model_on_demand(0)')]
check("d. a copy's hand loads what it holds", 'field_2A44[h] = want' in follow and 'gevrNetOwnsSlot' in follow)

# e.
check('e. the held gun of a floating hand is not drawn too',
      re.search(r'if \(!gevrFloatingGun && !gevrHeldGunCompute\(', prop) is not None)
begin = function(gun, 'void gevrGexRemoteBegin(')
end = function(gun, 'void gevrGexRemoteEnd(')
saved = set(re.findall(r'memcpy\(&s_gevrGexRemoteSaved\.(\w+)', begin))
restored = set(re.findall(r'memcpy\(&s_(\w+), &s_gevrGexRemoteSaved', end))
check('e. every GE-X/Bean state the draw writes is put back', saved and saved == restored,
      f'{len(saved)} kept, {len(restored)} restored')
# every file-static the draw path writes in gun.c, by the "as drawn" names the draw uses
drawn = set(re.findall(r'^static (?!const)[^(;=]*?\bs_(gevr(?:GexLast\w*|GexMag\w*At|GexMagPoints\w*|GexSaddle\w*|'
                       r'GexFore\w*|GexOff(?:Held\w*|R2|Chain|Stale|Hdr|From)|GexRestPose|GexBat\w*|BeanMag\w*|'
                       r'BeanWellAt|BeanTipAt|BeanBat\w*|GexWatch|GexClench\w*|GexOffEmpty|GexFall|GexPayloadOn|'
                       r'GexScreenRoot\w*|GexDetonate))\b', gun, re.M))
drawn -= {'gevrBeanMagKnown', 'gevrBeanMagState'}   # a per-item cache, and a function
check('e. none of them left out', drawn <= saved | {'gevrGexClenchGun'}, f'missing {sorted(drawn - saved)}')

# f.
first = function(fire, 'void gunRenderFirstPersonGunModels(')
for what, pattern in (('the watch laser\'s beam', r'GEVR_ITEM_AS\(item\) != ITEM_WATCHLASER && !g_gevrRemoteHands'),
                      ('the rocket', r'ITEM_ROCKETLAUNCH && handptr->rocket != NULL && !g_gevrRemoteHands'),
                      ('the reload guide', r'if \(!g_gevrRemoteHands\)\s*\{\s*renderdata\.gdl = gevrGexDrawReloadGuide'),
                      ('the magazine taken out', r'!gevrStereoWatchItem\(item\) && !g_gevrRemoteHands')):
    check(f'f. {what} is the local player\'s only', re.search(pattern, first) is not None)

print('PASS' if not failed else f'FAIL: {len(failed)} check(s)')
sys.exit(1 if failed else 0)
