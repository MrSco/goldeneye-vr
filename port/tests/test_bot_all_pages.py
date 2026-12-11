"""BOTS' All looks and All personalities open a page of their choices (owner, 2026-12-10:
"we just want to make it user friendly if there are lots of options ... cycling through them
without knowing what the choices are sucks"; src/game/gevr_online.c onlineBotLookOpen(-1),
onlineListOpenRow's ROW_BOT_ALLPERS). The pages are built from what the rows step through,
never by stepping (a step sets every bot: each one's own would be lost); a pick sets every
bot, B changes nothing, and while bots have their own the page's first is Mixed, the one it
is on. Played on the hidden PC build with a player's pad and pointer: Practice, four bots,
two saved faces (Tester, Other), bot 1 in Jaws (MpBot1Look=109) and bot 2 a Sniper
(MpBot2Personality=3), so both rows are mixed:

  a. A on All personalities lists Mixed and the five, on Mixed; B: nothing changed;
  b. A on All looks opens its portraits (Mixed, their own characters, Tester, Other), on
     Mixed; B: nothing changed; again, and A on Mixed: nothing changes either (bot 1 keeps
     Jaws, bot 2 Sniper: both pages open on Mixed after it);
  c. All personalities: down twice (Camper) and A: every bot a Camper; opened again it is
     no longer mixed (the five, on Camper);
  d. All looks: right twice (Tester) and A: every bot in Tester, bot 1's own Jaws given way;
  e. right on All personalities still steps it (Camper to Sniper);
  f. the ini: MpBotPersonality=2 (Sniper), MpBot2Personality=0, MpBotFace=1, MpBot1Look=0.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_online_folder import ROW, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# Practice's Bots row; the BOTS page's rows by the pointer (387 + 61 k): Bot 1..4, All looks, All personalities
EDIT_BOTS, ALL_LOOKS, ALL_PERS = ROW['bots'], 387 + 61 * 4, 387 + 61 * 5


def point(at, y):
    # the pointer puts the band on the row, then leaves before A (over the page it opens, it
    # would move the page's cursor)
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 600} mouse 30 960', f'{at + 800} pad a 100']


STEPS = (TO_PRACTICE + point(21000, EDIT_BOTS)
         + point(23500, ALL_PERS) + ['25300 shot pers', '25800 pad b 100']                       # a
         + point(27000, ALL_LOOKS) + ['28800 shot looks', '29300 pad b 100']                     # b
         + point(30500, ALL_LOOKS) + ['32300 pad a 100']
         + point(33500, ALL_PERS) + ['35000 pad dpdown 100', '35400 pad dpdown 100', '36000 pad a 100']   # c
         + point(37500, ALL_PERS) + ['39300 shot pers2', '39800 pad b 100']
         + point(41000, ALL_LOOKS) + ['42500 pad dpright 100', '42900 pad dpright 100', '43500 shot looks2',
                                      '44000 pad a 100']                                         # d
         + ['45500 mouse 300 %d' % ALL_PERS, '45800 mouse 301 %d' % (ALL_PERS + 1), '46100 mouse 30 960',
            '46500 pad dpright 100', '48000 shot bots', '49000 quit'])                           # e
INI = ('[VR]\nFrameRate=60\nMpScenario=0\nPracticeCheats=512\nMpBotCount=4\nMpBotDifficulty=3\n'
       'MpBotFace=0\nMpBotPersonality=0\nMpBot1Look=109\nMpBot2Personality=3\n'
       'Face0Name=Tester\nFace0Chr=9\nFace0Outfit=0\nFace0Head=0\n'
       'Face1Name=Other\nFace1Chr=10\nFace1Outfit=0\nFace1Head=0\n')
GRID = (110, 95, 530, 300)   # the portraits' rows, 640 x 360 window pixels (front.c frontFolderGridDraw)
MIXED = 'Mixed'


def dark(path, box):
    im = Image.open(path).convert('L').crop(box)
    px = im.load()
    w, h = im.size
    return sum(px[x, y] < 70 for x in range(w) for y in range(h)) / float(w * h)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-bot-all-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, folder, script(STEPS), {'goldeneye-vr.ini': INI})
    vr = (folder / 'vr_debug.txt').read_text(errors='replace') if (folder / 'vr_debug.txt').exists() else ''
    text = vr or log   # the folder's lines are in both: once each
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 5, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    pers = re.findall(r'folder: All personalities list, (\d+) choices from ([^,]+), on ([^\r\n]+)', text)
    looks = re.findall(r'bots: all looks page, (\d+) looks, on ([^\r\n]+)', text)
    sets = re.findall(r'bots: all (?:looks|personalities) (?!page)([^\r\n]+)', text)
    check('a. All personalities lists Mixed and the five, on Mixed',
          pers[:1] == [('6', MIXED, MIXED)], f'{pers}')
    shows = re.findall(r'folder: list shows ([^\r\n]+)', text)
    check('a. as the page shows them', shows[:1] == ['Mixed (current), Normal, Camper, Sniper, Rusher, Vengeful'],
          f'{shows[:1]}')
    check('b. All looks opens its portraits (Mixed, their own, Tester, Other), on Mixed',
          looks[:2] == [('4', 'Mixed'), ('4', 'Mixed')], f'{looks}')
    if 'looks' in shots:
        check('b. the portraits drawn', dark(shots['looks'], GRID) > 0.01, f'{dark(shots["looks"], GRID):.3f} dark')
    check('a, b. backed out of, or Mixed picked, nothing changes: both still Mixed after',
          len(pers) >= 2 and pers[1] == ('6', MIXED, MIXED) and len(looks) >= 3 and looks[2] == ('4', 'Mixed')
          and sets[:1] == ['left mixed'], f'pers {pers}, looks {looks}, sets {sets}')
    check('c. Camper picked: every bot; opened again, the five on Camper',
          sets[1:2] == ['Camper'] and pers[2:3] == [('5', 'Normal', 'Camper')], f'pers {pers}, sets {sets}')
    check('d. Tester picked for every bot', sets[2:3] == ['Tester'], f'{sets}')
    check('e. right on All personalities still steps it', sets[3:] == ['Sniper'], f'{sets}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace') if (folder / 'goldeneye-vr.ini').exists() else ''
    want = {'MpBotPersonality': '2', 'MpBot2Personality': '0', 'MpBotFace': '1', 'MpBot1Look': '0'}
    got = {k: (re.findall(rf'^{k}=(\d+)', ini, re.M) or [''])[0] for k in want}
    check('f. saved', got == want, f'{got}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
