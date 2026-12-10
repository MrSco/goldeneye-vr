"""Every folder row of more than two values opens a page of them all (owner, 2026-12-10: "any
option with more then two options should have a screen to see all the choices... like the game
servers option"; src/game/gevr_online.c onlineListOpenRow), played on the hidden PC build with a
player's pad and pointer:

  a. Open Games' Servers (three values; its first row): A opens "Servers" with all three, the
     current marked; down and A choose the second (Dedicated): logged, saved (MpServerFilter=1),
     the page is Open Games again;
  b. Practice's Bot Skill (six): A opens its list, read from the row's first (Meat), on the current
     one; down and A choose the next: saved. Opening it stepped nothing (its values are read off the row and back): the one chosen
     is the next after the one it had, and it is what is saved;
  c. Practice's Length: A opens its list too;
  d. a row of two keeps its A: Open Games' Hide Button Reload turns over, no list.
  e. the class (source): each row onlineStep steps through a cycle (onlineCycle, a net_*Step) is
     either listed by onlineListSteps or has its own page or is named as stepping on, so a new
     row of the kind cannot keep cycling unnoticed.

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, a fake lobby service, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_mpfolder_restored import TO_LIST, fake_lobby, game, start
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
ROWS = [387 + 61 * k for k in range(8)]   # a sub-page's rows by the pointer (test_folder_lists.py)


def point(at, y):
    # the pointer puts the band on the row, then leaves before A (over the list it opens, it
    # would move the list's cursor)
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 600} mouse 30 960', f'{at + 800} pad a 100']


# a, d. Open Games: Servers (the first row), A; down, A; then Hide Button Reload (the second), A
SERVERS = TO_LIST + point(25000, ROWS[0]) + ['26500 shot servers', '27200 pad dpdown 100',
                                              '27800 pad a 100', '29000 shot list'] + point(29500, ROWS[1]) + ['31500 quit']
# b, c. Practice: Bot Skill (the fifth row), A; down, A; Length (the seventh), A
PRACTICE = TO_PRACTICE + point(21000, ROWS[4]) + ['22500 shot skills', '23200 pad dpdown 100',
                                                   '23800 pad a 100'] + point(25000, ROWS[6]) + ['26500 shot lengths',
                                                                                                 '27500 quit']
INI = '[VR]\nFrameRate=60\nMpServerFilter=0\nMpHideButton=0\nPracticeMode=0\n'
SKILLS = ['Meat', 'Easy', 'Normal', 'Hard', 'Perfect', 'Dark']   # net_match.c netBotDifficultyName


def text_of(folder, log):
    vr = folder / 'vr_debug.txt'
    return log + (vr.read_text(errors='replace') if vr.exists() else '')


def ini_of(folder):
    p = folder / 'goldeneye-vr.ini'
    return p.read_text(errors='replace') if p.exists() else ''


def class_guard():
    """the rows onlineStep cycles, each accounted for"""
    source = (ROOT / 'src/game/gevr_online.c').read_text(encoding='utf-8')
    step = source[source.index('static s32 onlineStep(const OnlineRow *r, s32 dir)\n{'):]
    step = step[:step.index('\n}\n')]
    listed = source[source.index('static s32 onlineListSteps(s32 id)'):]
    listed = listed[:listed.index('\n}\n')]
    # their own pages (onlineChoose opens them) or stepping on, each with its reason in the source
    own = {'ROW_MODE', 'ROW_HORDE_LEVEL', 'ROW_FACE_CHR', 'ROW_FACE_HEAD', 'ROW_FACE_OUTFIT', 'ROW_FACE_FACE',
           'ROW_BOT_FACE', 'ROW_BOT_ALLPERS', 'ROW_PRACTICE_MODE',
           'ROW_EDIT_LOOK'}   # a bot's Look: its portrait page (onlineBotLookOpen)
    missing = []
    for m in re.finditer(r'case (ROW_\w+):((?:(?!\n        case ROW_)[\s\S])*)', step.split('default:')[0]):
        name, body = m.group(1), m.group(2)
        if not re.search(r'onlineCycle\(|net\w*Step\(', body):
            continue
        if name not in own and name not in listed:
            missing.append(name)
    for family in ('ROW_HOSTOPT', 'ROW_PRACTICE'):
        if family not in listed:
            missing.append(family)
    return missing


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-folder-choices-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    server, lobby = fake_lobby()
    try:
        start([game('CHOICE01')])
        folder = root / 'servers'
        code, log = run(build, rom, folder, script(SERVERS), {'goldeneye-vr.ini': INI}, env_extra=lobby)
    finally:
        server.shutdown()
    text = text_of(folder, log)
    check('a. A on Servers opens all three', 'folder: Servers list, 3 choices' in text,
          f'exit {code}; ' + ' | '.join(l for l in text.splitlines() if 'folder: ' in l and 'list' in l)[:300])
    check('a. down and A choose Dedicated', 'folder: Servers is Dedicated' in text)
    check('a. saved', re.search(r'^MpServerFilter=1$', ini_of(folder), re.M) is not None,
          ' '.join(re.findall(r'^MpServerFilter=\d+', ini_of(folder), re.M)))
    check('d. Hide Button Reload (two values) turns over, no list',
          'online: hide games with button reload on' in text and 'Hide Button Reload list' not in text)

    folder = root / 'practice'
    code, log = run(build, rom, folder, script(PRACTICE), {'goldeneye-vr.ini': INI})
    text = text_of(folder, log)
    opened = re.search(r'folder: Bot Skill list, 6 choices from (\w+), on (\w+)', text)
    check('b. A on Bot Skill opens its six', opened is not None and opened.group(2) in SKILLS,
          f'exit {code}; ' + ' | '.join(l for l in text.splitlines() if 'list,' in l))
    check("b. they read in the row's own order, from its first", opened is not None and opened.group(1) == SKILLS[0],
          opened.group(0) if opened else '')
    # its rows as the page draws them (gevr_online.c onlineListLogRows): each name once, the one it had marked
    shows = re.findall(r'folder: list shows ([^\r\n]+)', text)
    want_rows = ', '.join(s + (' (current)' if opened and s == opened.group(2) else '') for s in SKILLS)
    check('b. the page shows them so, the current marked', shows[:1] == [want_rows], f'{shows[:1]}, {want_rows} wanted')
    chosen = sorted(set(re.findall(r'folder: Bot Skill is (\w+)', text)))
    want = SKILLS[(SKILLS.index(opened.group(2)) + 1) % 6] if opened and opened.group(2) in SKILLS else None
    check('b. down and A choose the next after the one it had', chosen == [want], f'{chosen}, {want} wanted')
    saved = re.findall(r'^MpBotDifficulty=(\d+)$', ini_of(folder), re.M)
    check('b. saved', want is not None and saved == [str(SKILLS.index(want))], f'{saved}')
    check('c. A on Length opens its list', re.search(r'folder: Length list, \d+ choices', text) is not None)

    missing = class_guard()
    check('e. every cycling row is listed, has its own page or is named as stepping on', not missing, f'{missing}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
