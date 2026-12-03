"""The online engine's hold on a session (port/vr/vr_launcher.cpp): whatever makes the
Online folder show a join under way (gevrOnlineJoining) is let go by one step,
gevrMpForgetSession, and every way a session ends comes through it: a disconnect,
Cancel, and a session stopped (a match left, a host migration given up). A migration
given up left the lobby's join id, and the folder stayed "joining" (found in review);
a cancelled address lookup still connected when it finished.

Source checks, as the engine needs the whole launcher to run; test_online_folder.py
plays the cancels in the game.
"""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
src = (root / 'port/vr/vr_launcher.cpp').read_text(encoding='utf-8')


def function(signature):
    start = src.index(signature)
    end = src.index('{', start) + 1
    depth = 1
    while depth:
        depth += (src[end] == '{') - (src[end] == '}')
        end += 1
    return src[start:end]


def main():
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(name)

    forget = function('static void gevrMpForgetSession()')
    joining = function('extern "C" int gevrOnlineJoining(void)')
    # every piece of the engine's own state the folder's "joining" reads (net state aside)
    state = set(re.findall(r'\bs_onlineLookingUp\b', joining)) | set(re.findall(r's_mp\.(\w+)', joining))
    state.discard('resolving')   # a lookup's future: counted only while resolveWanted, which is let go
    missing = [s for s in sorted(state)
               if not re.search(rf'(s_mp\.)?\b{s}\b\s*(=\s*false|\.clear\(\))', forget)]
    check('gevrMpForgetSession lets go of all gevrOnlineJoining reads', not missing and state, f'missing {missing}')
    check('a lookup counts as joining only while wanted', 's_mp.resolving.valid() && s_mp.resolveWanted' in joining)
    for name, sig in (('a disconnect', 'static void gevrMpDisconnect()'),
                      ('a session stopped (a match left, a migration given up)', 'extern "C" void gevrLobbySessionStopped(void)\n{')):
        check(f'{name}: the engine lets go', 'gevrMpForgetSession();' in function(sig))
    check('Cancel: a disconnect', 'gevrMpDisconnect();' in function('extern "C" void gevrOnlineCancel(void)'))
    tick = function('static void gevrJoinAddressTick()')
    wanted = tick.find('if (!s_mp.resolveWanted)')
    check('a lookup finished after a cancel joins nothing',
          0 <= wanted < tick.find('netConnect('), 'the resolveWanted check before netConnect')
    print('FAIL' if failed else 'PASS: every way a session ends lets go of the online engine\'s join')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
