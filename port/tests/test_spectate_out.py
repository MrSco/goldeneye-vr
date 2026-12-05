"""Out of the round, watching (GE32's: the dead and the out of lives spectate), on the hidden PC build.

Two Practice copies side by side on Bunker II (Practice hosts on a port of its own):

a. Search and destroy, seven bots: in round 1 the host dies (the cheat hook's "die",
   bondview2.c gevrCheatProbe) and waits for the next round (gevr_snd.c). Out of the
   round (bondview2.c gevrSlotOut) it watches as a spectator does (docs/spectator.md):
   from the Diorama, its own side shown and the other side hidden (net_player_sync.c
   netSpectatorHides); the spectator's keys (E, Q) step through its own side's players
   only (netCanFollow); Space goes into their eyes and back; a shot of each view. At
   round 2 it is back in play.
b. You Only Live Twice, three bots: the host dies twice; out of lives it watches,
   from the Diorama, nobody hidden, and steps through anyone (no sides).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

FOLLOW_RX = r'spectator \(seat 0 slot 0\): following slot (\d+)'
OUT_RX = r'spectator: out of the round \(([A-Z ]+)\): shows slots([\d ]*), hides slots( none|[\d ]+)'
STEPS = ['0 key E 120', '900 key E 120', '1800 key E 120', '2700 key Q 120', '3600 key E 120']


def play_script(quit_ms):
    return script(TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                                    '19500 pad a 100', '22500 pad start 100', f'{quit_ms} quit'])


def ini(scenario, bots, difficulty):
    return (f'[VR]\nFrameRate=60\nMpScenario={scenario}\nMpBotCount={bots}\nMpBotDifficulty={difficulty}\n'
            'MpStage=27\nMpLength=1\n')


def own_log(folder):
    f = Path(folder) / 'gevr.log'
    return f.read_text(errors='replace') if f.exists() else ''


def run(build, rom, folder, conf, quit_ms, play):
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, play_script(quit_ms), {'goldeneye-vr.ini': conf})
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            def wait(rx, secs, since=0):
                end = time.time() + secs
                while time.time() < end and p.poll() is None:
                    m = re.search(rx, own_log(folder)[since:])
                    if m:
                        return m
                    time.sleep(0.25)
                return None

            def hook(name, text):
                (folder / name).write_text(text + '\n')

            play(wait, hook)
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    return logs(folder)


def snd_play(notes):
    def play(wait, hook):
        if not wait(r'net: snd: event \d+: round 1 begins', 150):
            notes.append('snd: no round 1')
            return
        time.sleep(3.0)
        hook('gevr_cheat.txt', 'die')
        if not wait(OUT_RX, 20):
            notes.append('snd: never out')
            return
        time.sleep(2.0)
        hook('gevr_script.txt', '0 shot snd_diorama')
        time.sleep(1.0)
        hook('gevr_script.txt', '\n'.join(STEPS))
        time.sleep(5.0)
        hook('gevr_script.txt', '0 key Space 120\n1500 shot snd_eyes\n2500 key Space 120\n4000 shot snd_back')
        time.sleep(5.0)
        wait(r'snd: slot 0 \(side \d\) round 2 respawn', 150)
        time.sleep(3.0)
    return play


def yolt_play(notes):
    def play(wait, hook):
        if not wait(r'round: loaded, into play', 150):
            notes.append('yolt: never in play')
            return
        time.sleep(4.0)
        hook('gevr_cheat.txt', 'die')
        time.sleep(9.0)   # the fall, the fade, the respawn (net-owned: by itself)
        hook('gevr_cheat.txt', 'die')
        if not wait(OUT_RX, 25):
            notes.append('yolt: never out')
            return
        time.sleep(2.0)
        hook('gevr_script.txt', '0 shot yolt_diorama')
        time.sleep(1.0)
        hook('gevr_script.txt', '\n'.join(STEPS))
        time.sleep(6.0)
    return play


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-spec-out-'))
    notes = []
    threads = [threading.Thread(target=run, args=(build, rom, root / 'snd', ini(14, 7, 1), 260000, snd_play(notes))),
               threading.Thread(target=run, args=(build, rom, root / 'yolt', ini(1, 3, 0), 120000, yolt_play(notes)))]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    check('nothing stopped short', not notes, str(notes))

    # a. Search and destroy
    own = own_log(root / 'snd')
    side_of = {int(s): int(t) for s, t in re.findall(r'snd: slot (\d) \(side (\d)\) starts at pad', own)}
    mine = side_of.get(0)
    check('snd: eight players on two sides', len(side_of) == 8 and sorted(side_of.values()) == [0] * 4 + [1] * 4, str(side_of))
    out = re.search(OUT_RX, own)
    check('snd: dead, the host is out of the round till the next', out and out.group(1) == 'BACK NEXT ROUND', out.group(0) if out else 'no')
    at = out.start() if out else len(own)
    after = own[at:]
    check('snd: it watches from the Diorama', 'spectator: watching, from the Diorama (flat screen)' in after)
    if out:
        shown = sorted(int(s) for s in out.group(2).split())
        hidden = sorted(int(s) for s in out.group(3).split() if s.isdigit())
        check('snd: its own side shown, the other hidden', shown == sorted(s for s, t in side_of.items() if t == mine)
              and hidden == sorted(s for s, t in side_of.items() if t != mine), f'shown {shown}, hidden {hidden}')
    end = re.search(r'snd: slot 0 \(side \d\) round 2 respawn', after)
    watched = [int(s) for s in re.findall(FOLLOW_RX, after[:end.start() if end else len(after)])]
    check('snd: it steps through players', len(watched) >= 2, str(watched))
    check('snd: only its own side', watched and all(side_of.get(s) == mine for s in watched), f'{watched}, sides {side_of}')
    eyes = re.search(r"spectator: into slot (\d+)'s eyes", after)
    check("snd: into a teammate's eyes and back", eyes and side_of.get(int(eyes.group(1))) == mine
          and 'spectator: back to the Diorama' in after[eyes.end():], eyes.group(0) if eyes else 'no')
    check('snd: back in play at round 2', end and 'spectator: left the match' in after, end.group(0) if end else 'no round 2')
    shots = [root / 'snd' / 'shots' / f'{n}.bmp' for n in ('snd_diorama', 'snd_eyes', 'snd_back')]
    check('snd: a shot of each view', all(s.exists() for s in shots), str([s.name for s in shots if not s.exists()]))

    # b. You Only Live Twice
    own = own_log(root / 'yolt')
    check('yolt: You Only Live Twice applied', re.search(r'config applied: stage 27 scenario 1 ', own))
    out = re.search(OUT_RX, own)
    check('yolt: twice dead, the host is out of lives', out and out.group(1) == 'OUT OF LIVES', out.group(0) if out else 'no')
    after = own[out.start():] if out else ''
    check('yolt: from the Diorama, nobody hidden', 'spectator: watching, from the Diorama (flat screen)' in after
          and out and 'none' in out.group(3), out.group(0) if out else '')
    watched = set(int(s) for s in re.findall(FOLLOW_RX, after))
    check('yolt: it steps through anyone', len(watched) >= 2 and 0 not in watched, str(sorted(watched)))
    check('yolt: a shot of it', (root / 'yolt' / 'shots' / 'yolt_diorama.bmp').exists())
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
