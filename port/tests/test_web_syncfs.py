"""The web page's IndexedDB sync (port/web/shell/app.js syncFs) under Node, with a
slow fake FS.syncfs: a restart (web_launcher.cpp pcRestartSelf: gevr_js_restart_page)
reloads only once the files written before it are stored, even with a sync already
running (the 15 s timer's, or one the game asked for). It reloaded at once then,
and a Restart Game lost its resume marker and its settings.
Needs node; without it, it skips.
"""
import json
import shutil
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
app = (root / 'port/web/shell/app.js').read_text(encoding='utf-8')


def function(name):
    start = app.index(f'function {name}(')
    end = app.index('{', start) + 1
    depth = 1
    while depth:
        depth += (app[end] == '{') - (app[end] == '}')
        end += 1
    return app[start:end]


HARNESS = r'''
let mod = null, syncingFs = false, syncFsAgain = false, syncFsWaiters = [];
const events = [];
const appendLog = (m) => events.push('log ' + m);
%s
const pending = [];
function fakeFs() {
    let written = 0, stored = 0;
    return {
        write() { written++; },
        get stored() { return stored; },
        syncfs(populate, cb) {
            const snapshot = written;   // what this pass stores: the files as they are when it begins
            pending.push(() => { stored = Math.max(stored, snapshot); cb(null); });
        },
    };
}
function settle() { while (pending.length) pending.shift()(); }
const out = {};

// a. a restart while a sync runs: the reload waits for a pass begun after the request
mod = { FS: fakeFs() };
mod.FS.write();
syncFs();                                   // the timer's sync, under way
mod.FS.write();                             // the resume marker, written after it began
let reloadedWith = -1, reloads = 0;
syncFs(() => { reloads++; reloadedWith = mod.FS.stored; });
out.a_early = reloads;                      // nothing yet
settle();
out.a_reloads = reloads;
out.a_stored = reloadedWith;                // both files stored at the reload

// b. pcRestartSelf alone (no sync running): one pass, then the reload
mod = { FS: fakeFs() }; syncingFs = false; syncFsAgain = false; syncFsWaiters = [];
mod.FS.write();
let b = 0, bStored = -1;
syncFs(() => { b++; bStored = mod.FS.stored; });
settle();
out.b_reloads = b; out.b_stored = bStored;

// c. no game yet (no FS): answered at once
mod = null; syncingFs = false; syncFsWaiters = [];
let c = 0; syncFs(() => c++);
out.c = c;
console.log(JSON.stringify(out));
'''


def main():
    node = shutil.which('node')
    if not node:
        print('SKIP: needs node')
        return 0
    js = HARNESS % function('syncFs')
    res = subprocess.run([node, '-e', js], capture_output=True, text=True)
    if res.returncode != 0:
        print(res.stderr)
        return 1
    out = json.loads(res.stdout.strip().splitlines()[-1])
    failed = []

    def check(name, ok):
        print(('PASS ' if ok else 'FAIL ') + name + f'  {out}' * (not ok))
        if not ok:
            failed.append(name)

    check('a. a restart during a sync: no reload before the files are stored', out['a_early'] == 0)
    check('a. one reload, with the file written after that sync began stored', out['a_reloads'] == 1 and out['a_stored'] == 2)
    check('b. a restart alone: one pass, then the reload', out['b_reloads'] == 1 and out['b_stored'] == 1)
    check('c. no game yet: answered at once', out['c'] == 1)
    # the restart and quit ask once: the sync with the reload as its callback
    launcher = (root / 'port/web/web_launcher.cpp').read_text(encoding='utf-8')
    for fn in ('void pcRestartSelf(void)', 'void pcQuitApp(void)'):
        body = launcher[launcher.index(fn):launcher.index('}', launcher.index(fn))]
        check(f'{fn}: the reload after the sync', 'gevr_js_restart_page();' in body and 'gevrWebSyncFs' not in body)
    print('FAIL' if failed else 'PASS: a web restart reloads only once its files are stored')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
