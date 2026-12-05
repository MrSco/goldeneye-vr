"""A lobby JOINED for a join that is not the one out now is dropped (found in review).

Join room A, Cancel, join room B before A's answer comes: A's JOINED came while B's
join was out, the game (port/vr/vr_menus.cpp gevrOnlineTick) took it for B's, and B's
own answer was dropped. The lobby clients now name the code last
(JOINED|id|user|pass|transport|CODE: the browser's app.js and the PC's pc_lobby.cpp;
the Quest's LobbyClient.java still sends 5 fields, taken as before) and the game takes
only its own join's.

gevrJoinedIsStale is compiled with g++ against stubs and played; then the class: every
join the online tick sends remembers its code, and both clients that name it do.
tools/webtest/page_test.mjs (test_web_page, step e) plays the browser's side: one
command at a time, a cancelled join's late answer never pushed.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
menus = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
pc_lobby = (root / 'port/pc/pc_lobby.cpp').read_text(encoding='utf-8')
app = (root / 'port/web/shell/app.js').read_text(encoding='utf-8')


def function(name):
    a = menus.index('static bool ' + name + '(')
    opening = menus.index('{', a)
    end = opening + 1
    depth = 1
    while depth:
        depth += (menus[end] == '{') - (menus[end] == '}')
        end += 1
    return menus[a:end]


FIXTURE = r'''
#include <cassert>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>
static bool s_onlineLookingUp;
static std::string s_onlineJoinCode;
%s
int main()
{
    typedef std::vector<std::string> F;
    const F quest = {"JOINED", "j1", "u", "p", "juice"};             // LobbyClient.java: no code
    const F web4 = {"JOINED", "j1", "u", "p"};                        // an older page
    const F a = {"JOINED", "jA", "u", "p", "webrtc", "AAAA2222"};
    const F b = {"JOINED", "jB", "u", "p", "webrtc", "BBBB3333"};
    // nothing out (cancelled): every JOINED is late
    s_onlineLookingUp = false;
    assert(gevrJoinedIsStale(a) && gevrJoinedIsStale(quest));
    // B's join out (typed in lower case): A's late answer dropped, B's taken
    s_onlineLookingUp = true;
    s_onlineJoinCode = " bbbb3333";
    assert(gevrJoinedIsStale(a));
    assert(!gevrJoinedIsStale(b));
    // a client that does not name the code: taken, as before
    assert(!gevrJoinedIsStale(quest) && !gevrJoinedIsStale(web4));
    std::puts("ok");
    return 0;
}
'''


def main():
    gxx = shutil.which('g++')
    if not gxx:
        print('FAIL: needs g++')
        return 1
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(name)

    tmp = Path(tempfile.mkdtemp(prefix='gevr-latejoined-'))
    try:
        src = tmp / 'late.cpp'
        src.write_text(FIXTURE % function('gevrJoinedIsStale'), encoding='utf-8')
        exe = tmp / 'late.exe'
        built = subprocess.run([gxx, '-std=c++17', '-O1', str(src), '-o', str(exe)], capture_output=True, text=True)
        check('gevrJoinedIsStale compiles', built.returncode == 0, built.stderr[-600:])
        if built.returncode == 0:
            ran = subprocess.run([str(exe)], capture_output=True, text=True)
            check('a JOINED for another code, or for no join out, is dropped; one without a code is taken',
                  ran.returncode == 0 and 'ok' in ran.stdout, (ran.stderr or ran.stdout)[-400:])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    # the online tick drops what gevrJoinedIsStale says is late
    check('the online tick asks gevrJoinedIsStale before taking a JOINED',
          'f[0] == "JOINED" && f.size() >= 4 && gevrJoinedIsStale(f)' in menus)
    # the class: every join sent from the front end's online engine remembers its code
    # (the migration rejoin, its own loop with its own JOINED, is not a front-end join)
    sends = [m.start() for m in re.finditer(r'gevrJavaCommand\(\s*"lobbyCommand",\s*\(\s*(?:std::string\()?"join\|"', menus)]
    remembered = [s for s in sends if 's_onlineJoinCode = ' in menus[max(0, s - 700):s]]
    migration = [s for s in sends if 'netGetLobbyCode()' in menus[s:s + 200]]
    check('every front-end join remembers its code', len(sends) >= 3 and len(remembered) == len(sends) - len(migration),
          f'{len(sends)} joins sent, {len(remembered)} remember the code, {len(migration)} migration rejoins')
    check('the PC lobby client names the code last',
          '"|" + hostTransport + "|" + requested);' in pc_lobby)
    check('the page names the code last', re.search(r'JOINED\|\$\{[^`]*\}\|webrtc\|\$\{cleanField\(code\)\}`', app) is not None)
    print('FAIL' if failed else 'PASS: a late JOINED for another join is dropped')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
