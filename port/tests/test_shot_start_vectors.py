"""Who asks where a shot starts gives it room for the answer.

bullet_path_from_screen_center (gunfire.c) writes two coord3d: the start and the direction. The
thrown grenade, knife and mine (gun.c) gave it the address of one s32 for the start, as the
decompilation had it; the other eight bytes went over whatever the compiler had put beside it. An
AddressSanitizer build stopped at the first knife thrown (2026-12-28).

Every caller's two variables must be declared coord3d (or be a member of one: shotdata's).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CALL = re.compile(r'\bbullet_path_from_screen_center\(\s*&([\w.]+)\s*,\s*&([\w.]+)\s*,')


def main():
    calls, bad = 0, []
    for path in sorted((ROOT / 'src').rglob('*.c')) + sorted((ROOT / 'port/src').rglob('*.c')):
        text = path.read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')
        for call in CALL.finditer(text):
            calls += 1
            body = text[text.rfind('\n}\n', 0, call.start()) + 1:call.start()]   # its function, up to the call
            for name in call.groups():
                if '.' in name:   # a member: its struct's own declaration
                    member = name.split('.')[-1]
                    ok = any(re.search(rf'\bcoord3d\s+{member}\s*;', h.read_text(encoding='utf-8', errors='replace'))
                             for h in (ROOT / 'src').rglob('*.h'))
                else:
                    ok = re.search(rf'\bcoord3d\s+(?:\w+\s*,\s*)*{name}\s*[;,=]', body)
                if not ok:
                    line = text.count('\n', 0, call.start()) + 1
                    bad.append(f'{path.relative_to(ROOT)}:{line}: {name} is no coord3d')
    assert calls >= 6, f'only {calls} calls found'
    if bad:
        print('FAIL: ' + '; '.join(bad))
        return 1
    print(f'PASS: {calls} calls, each with room for the start and the direction')
    return 0


if __name__ == '__main__':
    sys.exit(main())
