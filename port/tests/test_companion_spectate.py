"""The Apple Watch while its player spectates (owner 2026-12-07: test the
modes the watch has not been played in). A spectator has no arcs, radar or
weapons of its own (docs/spectator.md): the game sends mode spectate, the
map's name and nothing of a player's (gevr_companion_game.c
gevrCompanionGather), and the watch shows Bond's Watch with the mode, and no
Weapons page (CompanionLink pages(for:)).

The hidden, muted PC game in Practice with Watch bots saved (PracticeCheats
0x200, net_rules.h NET_PRACTICE_WATCH: the host's own seat watches from the
first round; hosted on 127.0.0.1 at an ephemeral port), the test playing the
iPhone and the watch on loopback (companion_rig.py):

1. The watch hears a spectator: mode spectate, the map's name, no difficulty,
   no objectives or briefing, steady.
2. Nothing of a player's: no radar or blips, no hand, health 0, never dead,
   no inventory sent.
3. The Action Button: the press reaches the game ("watch: press -> START" or
   refused, either way logged) and the watch still hears a spectator, never
   a player's state, for the rest of the round.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import tempfile
import time
from pathlib import Path

from companion_rig import CMD_WATCH, DEAD, MODE_SPECTATE, RADAR, Rig
from test_boot_straight import logs
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nWatchCompanion=1\nMpScenario=0\nMpStage=27\nMpLength=1\nMpFunFlags=0\n'
       'PracticeCheats=512\nMpBotCount=3\nMpBotDifficulty=3\n')
PLAY = TO_PRACTICE + ['22500 pad start 100', '200000 quit']

build, rom = find_build(), find_rom()
if build is None or rom is None:
    print('FAIL: no PC build or no ROM')
    raise SystemExit(1)
rig = Rig(build, rom, Path(tempfile.mkdtemp(prefix='gevr-companion-spectate-')), script(PLAY), INI)
try:
    # ---- 1. a spectator, as the watch hears it
    watching = rig.steady(lambda s: s['mode'] == MODE_SPECTATE, 3, 90)
    if watching is None:
        rig.fail(f'no steady spectator states (mode, flags seen: {rig.modes()})')
    if not rig.log_has('the host watches', 1):
        rig.fail('Practice did not seat the host as a watcher')
    print(f'1. mode {watching["mode"]}, "{watching["name"]}", difficulty {watching["difficulty"]:#x}')
    if watching['name'] != 'Bunker II':
        rig.fail(f'the map\'s name is "{watching["name"]}", not Bunker II')
    if watching['difficulty'] != 0xFF or watching['objectives']:
        rig.fail(f'a spectator carries difficulty {watching["difficulty"]}, {watching["objectives"]} objectives')

    # ---- 2. nothing of a player's
    seen = rig.since(0, MODE_SPECTATE)
    wrong = [s for s in seen if s['flags'] & (RADAR | DEAD) or s['blipCount'] or s['hand'] or s['health']]
    if wrong:
        s = wrong[0]
        rig.fail(f'a spectator\'s state with a player\'s: flags {s["flags"]:#x}, {s["blipCount"]} blips, '
                 f'hand {s["hand"]}, health {s["health"]}')
    with rig.lock:
        if rig.inventory or rig.objectives or rig.briefings:
            rig.fail(f'a spectator was sent an inventory {rig.inventory}, objectives {rig.objectives} '
                     f'or {rig.briefings} briefings')
    print(f'2. {len(seen)} spectator states, none with a player\'s radar, hand, health or inventory')

    # ---- 3. the Action Button
    t = rig.send(CMD_WATCH)
    if not rig.log_has('watch: press', 6):
        rig.fail('the Action Button\'s press never reached the game')
    time.sleep(6)
    after = rig.since(t)
    if not after or any(s['mode'] != MODE_SPECTATE for s in after):
        rig.fail(f'after the press the watch heard {rig.modes(t)}, not a spectator')
    press = [l for l in logs(rig.folder).splitlines() if 'watch: press' in l]
    print(f'3. {press[-1].split("watch: ")[-1] if press else "?"}; still a spectator ({len(after)} states)')
finally:
    rig.close()
print(f'logs in {rig.folder}')
print('PASS')
