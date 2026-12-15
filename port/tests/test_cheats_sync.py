"""Unlock all is read live: the mission and 007 gates (debugmenu_handler.c), compiled as
they are, with and without the leftover debug menu; nothing copies it at boot (main.c),
so the Cheat Options page's Unlock All row takes effect at once (test_cheats_page*.py)."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'src/game/debugmenu_handler.c').read_text(encoding='utf-8')
gates = ['get_debug_enable_all_levels_flag', 'get_debug_007_unlock_flag']


def getter(name):
    start = source.index(f's32 {name}(void) {{')
    return source[start:source.index('\n}', start) + 2]


program = """
typedef int s32;
int VrUnlockAll, debug_enable_all_levels_flag, debug_007_unlock_flag;
""" + '\n'.join(map(getter, gates)) + """
int main(void) {
    for (int i = 0; i < 4; ++i) {
        VrUnlockAll = i % 2;
        if (get_debug_enable_all_levels_flag() != VrUnlockAll ||
            get_debug_007_unlock_flag() != VrUnlockAll) return 1;
    }
    VrUnlockAll = 0;
#ifdef LEFTOVERDEBUG
    debug_007_unlock_flag = 1;
    if (get_debug_enable_all_levels_flag() || !get_debug_007_unlock_flag()) return 2;
    debug_007_unlock_flag = 0;
    debug_enable_all_levels_flag = 1;
    if (!get_debug_enable_all_levels_flag() || get_debug_007_unlock_flag()) return 3;
#endif
    return 0;
}
"""


def main():
    failed = False
    with tempfile.TemporaryDirectory(prefix='gevr-cheats-gates-') as folder:
        exe = Path(folder) / 'test.exe'
        for flags in ([], ['-DLEFTOVERDEBUG']):
            subprocess.run([shutil.which('gcc') or 'gcc', '-DGEVR', *flags, '-x', 'c', '-', '-o', str(exe)],
                           input=program, text=True, check=True)
            ok = subprocess.run([str(exe)]).returncode == 0
            print(('PASS ' if ok else 'FAIL ') + 'live mission and 007 gates, debug menu ' + ('enabled' if flags else 'disabled'))
            failed |= not ok
    boot = (ROOT / 'port/src/main.c').read_text(encoding='utf-8')
    clean = all(flag not in boot for flag in ('debug_enable_all_levels_flag', 'debug_007_unlock_flag'))
    print(('PASS ' if clean else 'FAIL ') + 'no boot-time unlock override')
    return int(failed or not clean)


if __name__ == '__main__':
    raise SystemExit(main())
