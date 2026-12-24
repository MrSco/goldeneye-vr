"""The Diorama's figures get up, and its copies fight, in the real game (hidden, silent).

Owner, 2026-12-22: "if they ragdoll to fall down, unless they're dead, they will eventually get back
up and they should use their regular animation, their getup animation", and of the figures plucked
online "it should just work just like solo... just copy his same AI and everything over too". On the
PC rig of test_house_figures.py (GEVR_HOUSE_FIGURES: the room and its figures without a headset;
GEVR_FIGURE_DROP "~0.5": let go half a metre up, a ragdoll), Facility with a scanned house's room:

a. a guard let go in the air falls, lies, gets up with the game's own animation (ANIM_standing_up,
   frame 34 of 199) and is then himself in the room, where he fell, on his own AI;
b. so does Bond;
c. copies (gevr_toys.c) of two guards and of Bond: they hunt and shoot one another on the game's own
   AI, the one let go in the air joins once he is up, and they fight until one side is dead; the
   real Bond is not hurt, and the living guards of the level are as many as before.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
ATTACK = {8, 9, 10, 11, 12, 13}


def play(build, rom, folder, drop, copy, seconds):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('ThirdPerson=1\n')   # Bond needs his body
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_DROP=drop, SDL_AUDIODRIVER='dummy')
    if copy:
        env['GEVR_FIGURE_COPY'] = '1'
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(Path(folder) / 'out.txt', 'wb') as out:
        code = subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                              timeout=seconds + 60).returncode
    return code, logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-figure-copies-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    for part, who, name in (('a', 0, 'guard'), ('b', -1, 'Bond')):
        code, log = play(build, rom, temp / name, f'{who} 2.5 2.5 0 ~0.5', False, 40)
        up = re.search(r'ragdoll: figure \d+ gets up from his (?:back|front) \(frame (\d+) of (\d+)\)', log)
        check(f"{part}. {name} let go in the air gets up with the game's animation", up is not None and up.group(2) == '199',
              up.group(0) if up else 'he never got up')
        land = re.search(rf'figures: {name} \d+ lands in the room at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)
        check(f'{part}. then he is himself there, where he fell', land is not None and up is not None
              and log.index(land.group(0)) > log.index(up.group(0))
              and abs(float(land.group(1)) - 2.5) < 0.6 and abs(float(land.group(3)) - 2.5) < 0.6, land.group(0) if land else '')
        check(f'{part}. the game ran to its end', code == 0, f'exit code {code}')

    code, log = play(build, rom, temp / 'copies', '0 1.2 1.2;0 2.5 2.5 0 ~0.5;-1 6.2 2.6', True, 120)
    made = re.findall(r"toys: figure (\d+)'s copy is (\d+) \(body \d+, head \d+, (\w+), (.*?) side\)", log)
    check("c. copies of two guards and of Bond, armed", len(dict.fromkeys(made)) == 3 and all(m[2] == 'armed' for m in made)
          and [m[3] for m in dict.fromkeys(made)] == ["the guards'", "the guards'", "Bond's"], str(list(dict.fromkeys(made))))
    up, joins = log.find('gets up from his'), log.find('toys: copy 801 plays in the room')
    check('c. the one let go in the air joins once he is up', 0 <= up < joins)
    acts = {int(a) for a in re.findall(r'figures: copy \d+ at house [^,]*, action (\d+)', log)}
    check("c. they fight on the game's own AI", bool(acts & ATTACK), f'actions {sorted(acts)}')
    inside = [(float(x), float(z)) for x, z in re.findall(r'figures: copy \d+ at house (-?[\d.]+) -?[\d.]+ (-?[\d.]+)', log)]
    check("c. on the room's floor", bool(inside) and all(-0.1 <= x <= 8.1 and -0.1 <= z <= 4.1 for x, z in inside), f'{len(inside)} poses')
    dead = set(re.findall(r'toys: copy (\d+) is killed by \d+', log))
    check('c. until one side is dead', dead >= {'800', '801'} or '802' in dead, f'dead: {sorted(dead)}')
    health = {float(h) for h in re.findall(r"figures: copy .*Bond's health (-?[\d.]+)", log)}
    check('c. the real Bond is not hurt', health == {1.0}, str(sorted(health)))
    check('c. the game ran to its end', code == 0, f'exit code {code}')

    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the figures get up, and their copies fight')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
