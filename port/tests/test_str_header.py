"""GoldenEye's str.h after a C library that makes its names macros (the Apple builds).

Apple's fortified <string.h> defines strcpy, strncpy and strcat as function-like
macros (__builtin___strcpy_chk ...). str.h declares the game's own; when a
header brings <string.h> in ahead of it, a plain declaration expands the macro
and stops the compile. The CTF and Search and destroy rules headers
(net_ctf.h, net_snd.h, included by net_game.h) did that to bondview.c and
bondview2.c, and the iOS build broke while every other build passed
(2026-12-04). This compiles str.h, and bondview.c's own include order, after
such macros, with the host's compiler.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

MACROS = r'''
#include <string.h>
#include <stdlib.h>
#undef strcpy
#undef strncpy
#undef strcat
#undef strcmp
#undef strncmp
#undef strtol
/* as Apple's <secure/_string.h> has them */
#define strcpy(d, s) __builtin___strcpy_chk(d, s, (size_t)-1)
#define strncpy(d, s, n) __builtin___strncpy_chk(d, s, n, (size_t)-1)
#define strcat(d, s) __builtin___strcat_chk(d, s, (size_t)-1)
#define strcmp(a, b) __builtin_strcmp(a, b)
#define strncmp(a, b, n) __builtin_strncmp(a, b, n)
#define strtol(s, e, b) (strtol)(s, e, b)
'''

CASES = {
    'str.h after the macros': MACROS + '#include <str.h>\n',
    "bondview.c's order (net_game.h first)": MACROS + '#include "net_game.h"\n#include <ultra64.h>\n#include <bondtypes.h>\n#include <str.h>\n',
}


def main():
    cc = shutil.which('gcc') or shutil.which('cc')
    if not cc:
        print('FAIL: needs gcc or cc')
        return 1
    failed = []
    with tempfile.TemporaryDirectory() as tmp:
        for name, text in CASES.items():
            src = Path(tmp) / 'case.c'
            src.write_text(text + 'int main(void) { char b[8]; strcpy(b, "x"); strcat(b, "y"); return strcmp(b, "xy"); }\n')
            out = subprocess.run([cc, '-std=c11', '-fsyntax-only', '-fms-extensions', '-DPLATFORM_64BIT=1', '-D_LANGUAGE_C',
                                  '-DGEVR', '-DVERSION_US', '-DGEVR_PC',
                                  *['-I' + str(ROOT / p) for p in ('.', 'include', 'src', 'src/game', 'port/include',
                                                                   'port/src/net')],
                                  str(src)], capture_output=True, text=True)
            errors = [line for line in out.stderr.splitlines() if 'error' in line]
            ok = out.returncode == 0
            print(('PASS ' if ok else 'FAIL ') + name + ('' if ok else ': ' + ' | '.join(errors[:3])), flush=True)
            if not ok:
                failed.append(name)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
