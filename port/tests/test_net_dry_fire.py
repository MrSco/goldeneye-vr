"""A dry trigger is not a shot on the others' screens (net_player_sync.c netSyncItemTakesAmmo):
two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-09, his Quest hosting Horde with a PC spectating: "as the PC was spectating, they
saw me shooting the gun even though I was out of bullets. I was just pulling the trigger on an
empty magazine". A player's move carries a fire bit; another copy's stand-in fires from a full
magazine (netSyncCopyHand), so the bit alone decides what the others see. The empty-magazine
rule let every CLICKY gun through, and almost every gun is CLICKY (gunWeaponStats.inc.c).

Copy A hosts Horde, copy B joins and plays; once the wave is on, A fires its PP7 five times
(the copy on B fires: the log line "net: copy 0 right hand fires"), then its magazine is emptied
(the gevr_cheat.txt hook "drymag") and held empty, as the owner's headset holds it under hand
reload until the reload (the flat game reloads by itself); A pulls the trigger five more times.
Checked:

  a. A's shots with rounds in the magazine show on B, every one of them: A runs at 120 fps and B
     at 30, as a PC host and a slower guest do. B gets several moves a frame and kept only the
     newest, so four of five single shots were seen and heard by nobody (2026-12-23);
  b. its dry pulls show on B as none;
  c. both copies ran to the end.

First the send rule alone (port/tests/net_fire_rule_native.c, net_fire_rule.h): the headset sends
its controller's trigger as pulled, a path the flat copies never take (their fire is the game's
firing status, which a dry pull leaves off), so only the rule's own test sees the old fault.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC
build and the ROM.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
DRY = r'cheathook: drymag: item 4, magazine 0, pool (\d+)'
SLOT = r'Connected! Assigned local slot: (\d+)'
FIRES = 'net: copy 0 right hand fires'
SHOT = 'trigger: hand 0 fires item 4 '
PULLS = ''.join(f'{t} click 80\n' for t in (0, 600, 1200, 1800, 2400))   # of a dry gun
LAST = ''.join(f'{t} click 80\n' for t in range(0, 4900, 700))   # a whole magazine and more


def rule_native():
    """net_fire_rule.h on its own: the headset's raw trigger path, which the flat copies here never
    take (their fire is the game's firing status, which a dry pull leaves off)"""
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / 'net_fire_rule.exe'
        build = subprocess.run([shutil.which('gcc') or 'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                                '-I' + str(ROOT / 'port/src/net'), str(ROOT / 'port/tests/net_fire_rule_native.c'),
                                '-o', str(exe)], capture_output=True, text=True)
        if build.returncode != 0:
            return False, build.stderr.strip()
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        return run.returncode == 0, run.stdout.strip()


def main():
    ok, out = rule_native()
    print(('PASS ' if ok else 'FAIL ') + 'the send rule: an empty gun\'s pull is dry (net_fire_rule_native.c)', flush=True)
    if not ok:
        print(out)
        return 1
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-dry-fire-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.replace('FrameRate=60', 'FrameRate=120' if c is host else 'FrameRate=30'))
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host horde')
        check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        check('the player joins', bool(wait(lambda: re.search(SLOT, player.log()), 60, both)))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        loaded = wait(lambda: re.search(r'horde: \d+ reachable station pads', host.log()), 120, both)
        check('the run loads', bool(loaded))
        if loaded:
            # the trigger works once a wave is on (the setup break holds it); invincible: the run goes on
            time.sleep(8)
            (host.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
            time.sleep(1)
            host.net('wave')
            wait(lambda: 'coop: spawn tx' in host.log(), 60, both)
            # the host's setup window stays up over the wave: its Resume
            (host.folder / 'gevr_script.txt').write_text(RESUME)
            time.sleep(4)
            # a. five shots with rounds in the magazine
            # (one pull after the other's shot: of five on the clock a busy computer lost one, 2026-12-27)
            mark, mine = len(player.log()), len(host.log())
            for pull in range(5):
                (host.folder / 'gevr_script.txt').write_text('0 click 80\n')
                wait(lambda: host.log()[mine:].count(SHOT) > pull, 10, both)
                time.sleep(0.5)
            (host.folder / 'gevr_script.txt').write_text('0 shot pulls\n')
            time.sleep(3)
            shots, fired = player.log()[mark:].count(FIRES), host.log()[mine:].count(SHOT)
            check("a. the host's shots show on the joiner", shots == fired == 5,
                  f'5 pulls, {fired} shots on the host, {shots} on the joiner')
            # a2. and the last round of a magazine: it has emptied it by the time the move goes out
            # (2026-12-23: every seventh shot of a PP7 was heard and seen by nobody else)
            mark, mine = len(player.log()), len(host.log())
            (host.folder / 'gevr_script.txt').write_text(LAST)
            time.sleep(8)
            fired = host.log()[mine:].count(SHOT)
            last = re.search(r'trigger: hand 0 fires item 4 \(shot \d+; 0 in', host.log()[mine:]) is not None
            shots = player.log()[mark:].count(FIRES)
            check('a2. every shot shows, the last of the magazine too', last and shots == fired,
                  f'{fired} fired, the last round among them: {last}; {shots} seen')
            # b. the magazine emptied and held empty (no reload by itself): the trigger only clicks
            (host.folder / 'gevr_cheat.txt').write_bytes(b'drymag\n')
            dry = wait(lambda: re.findall(DRY, host.log()), 10, both)
            check('b. the host is dry, its PP7 in hand', bool(dry))
            time.sleep(2)
            mark = len(player.log())
            (host.folder / 'gevr_script.txt').write_text(PULLS + '3000 shot dry\n')
            time.sleep(6)
            ghost = player.log()[mark:].count(FIRES)
            check("b. its dry pulls show on the joiner as none", ghost == 0, f'{ghost} pulls fired there')
            held = re.findall(r'net: pose local .*? wep (\d+)/', host.log()[-20000:])
            check('b. the PP7 stayed in hand (no switch to the fists)', bool(held) and held[-1] == '4', f'{held[-1:]}')
            # the pulls were dry: no reload took rounds from the pool
            (host.folder / 'gevr_cheat.txt').write_bytes(b'drymag\n')
            wait(lambda: len(re.findall(DRY, host.log())) >= 2, 10, both)
            pools = re.findall(DRY, host.log())
            check('b. no reload took rounds (the pulls were dry)', len(pools) >= 2 and pools[-1] == pools[0], f'pool {pools}')
        check('c. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: a dry trigger is no shot on the others' screens")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
