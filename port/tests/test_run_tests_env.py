"""The test runner's environment (tools/gevr_run_tests.py test_env): a match's PRESS START
(src/game/gevr_pressstart.c) is off for every test it runs, whatever the shell says. A "0"
left in the shell armed it in every play test of the 2026-12-10 release gate, so each one's
first START, death or cheat went to the prompt (test_pause_face, test_spectate_out,
test_kill_feed_sync, test_bot_face_play, test_online_folder's Practice). The tests that want
it (test_press_start.py, the companion tests) turn it on for their own copies.

The pack runtime tests (test_packmesh/packoptic/modblood_runtime) start the flat game named
by GEVR_PACKMESH_EXE; the runner set only GEVR_PC_EXE_DIR, so they printed SKIP in every
runner pass. It now points at the game in GEVR_PC_EXE_DIR, and a value given stays.

A test that can only run on one platform carries "# gevr_run_tests: only on windows" (or
linux) and is not run elsewhere (owner, 2026-12-11: no failures anywhere, and a test not
meant for a platform is not run there). A test that skips itself by the platform without
the mark would read as a pass, or a SKIP, on the other one: every such test has it."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import gevr_run_tests  # noqa: E402

failed = []
for shell in (None, '0', '1', ''):
    if shell is None:
        os.environ.pop('GEVR_TEST_NO_PRESS_START', None)
    else:
        os.environ['GEVR_TEST_NO_PRESS_START'] = shell
    got = gevr_run_tests.test_env(False, []).get('GEVR_TEST_NO_PRESS_START')
    print(('PASS' if got == '1' else 'FAIL') + f' the shell\'s {shell!r}: the tests get {got!r}')
    if got != '1':
        failed.append(shell)
exe = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'
os.environ['GEVR_PC_EXE_DIR'] = str(Path('somebuild'))
for given, want in ((None, str(Path('somebuild') / exe)), ('mine/game', 'mine/game')):
    if given is None:
        os.environ.pop('GEVR_PACKMESH_EXE', None)
    else:
        os.environ['GEVR_PACKMESH_EXE'] = given
    got = gevr_run_tests.test_env(False, []).get('GEVR_PACKMESH_EXE')
    print(('PASS' if got == want else 'FAIL') + f' GEVR_PACKMESH_EXE given {given!r}: the tests get {got!r}')
    if got != want:
        failed.append(f'packmesh {given!r}')
import re  # noqa: E402
GATE = re.compile(r"if [^\n]*(os\.name != ['\"]nt['\"]|sys\.platform != ['\"]win32['\"]|"
                  r"not sys\.platform\.startswith\(['\"]linux['\"]\))[^\n]*:\n[^\n]*print\([^\n]*(SKIP|skipped)")
marked = {}
for test in sorted((ROOT / 'port/tests').glob('test_*.py')):
    text = test.read_text(encoding='utf-8', errors='replace')
    marked[test.stem] = gevr_run_tests.only_on(test)
    if GATE.search(text) and not marked[test.stem]:
        print(f'FAIL {test.stem} skips itself on a platform without "# gevr_run_tests: only on ..."')
        failed.append(test.stem)
for name, want in (('test_coop_playtest', 'windows'), ('test_crash_windows', 'windows'), ('test_crash_linux', 'linux')):
    if marked.get(name) != want:   # the gate's pattern would let these slip if it stopped matching
        print(f'FAIL {name} is marked {marked.get(name)!r}, not {want!r}')
        failed.append(name)
print(f'PASS platform marks: {", ".join(f"{k} ({v})" for k, v in marked.items() if v)}')
print('FAIL' if failed else 'PASS')
sys.exit(1 if failed else 0)
