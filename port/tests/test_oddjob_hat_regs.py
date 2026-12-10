"""Oddjob's hat: a knife model's registration (port/src/gevr_oddjobhat.c hatRegPick).

Release review finding 13: gevrHatModelLoaded took a free registration and then ran
the drawn-longest-ago pass anyway. A freed registration keeps its last model's "used",
so a live one drawn earlier (the held knife, not in hand) won over it and was
overwritten: Oddjob's hat went back to a knife in hand. hatRegPick is compiled as
written here: a free registration is taken whatever the others' times; with none free
the one drawn longest ago is.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    src = (ROOT / 'port/src/gevr_oddjobhat.c').read_text(encoding='utf-8')
    pick = re.search(r'static struct hatModel \*hatRegPick\(void\)\n\{.*?\n\}\n', src, re.S)
    loaded = re.search(r'void gevrHatModelLoaded\(.*?\n\}\n', src, re.S)
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('hatRegPick is in gevr_oddjobhat.c', pick is not None)
    check('gevrHatModelLoaded takes a new registration from hatRegPick',
          loaded is not None and 'if (!m) m = hatRegPick();' in loaded.group(0))
    if pick is None:
        print('FAIL')
        return 1
    max_regs = re.search(r'#define HAT_MAX_REGS\s+(\d+)', src)
    harness = '\n'.join([
        '#include <stdio.h>',
        '#include <string.h>',
        f'#define HAT_MAX_REGS {max_regs.group(1) if max_regs else 16}',
        'struct hatModel { void *header; unsigned used; };',
        'static struct hatModel s_models[HAT_MAX_REGS];',
        pick.group(0),
        'static int fails;',
        'static void check(const char *name, int ok) { printf("%s %s\\n", ok ? "PASS" : "FAIL", name); if (!ok) fails++; }',
        'int main(void)',
        '{',
        '    static int live;',
        '    int r;',
        '    /* every registration live, drawn at 100 + r; slot 0 the held knife drawn at 50 */',
        '    for (r = 0; r < HAT_MAX_REGS; r++) { s_models[r].header = &live; s_models[r].used = 100 + r; }',
        '    s_models[0].used = 50;',
        '    /* slot 1 freed (its header reloaded as another model), its last use kept: 100 */',
        '    s_models[1].header = NULL;',
        '    check("a free registration is taken, not the live one drawn longest ago", hatRegPick() == &s_models[1]);',
        '    s_models[1].header = &live;',
        '    check("none free: the one drawn longest ago", hatRegPick() == &s_models[0]);',
        '    s_models[7].header = NULL;',
        '    s_models[7].used = 0xFFFFFFFFu;',
        '    check("a free one whatever its time", hatRegPick() == &s_models[7]);',
        '    return fails ? 1 : 0;',
        '}',
        '',
    ])
    with tempfile.TemporaryDirectory(prefix='gevr-hatregs-') as tmp:
        c = Path(tmp) / 'hatregs.c'
        exe = Path(tmp) / 'hatregs.exe'
        c.write_bytes(harness.encode('utf-8'))
        build = subprocess.run([shutil.which('gcc') or 'gcc', '-std=c11', '-O1', str(c), '-o', str(exe)],
                               capture_output=True, text=True)
        if build.returncode:
            print('FAIL: build\n' + build.stderr[-3000:])
            return 1
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout.strip())
        check('the registrations', run.returncode == 0)
    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
