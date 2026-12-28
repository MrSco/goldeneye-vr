"""The runner tells a test's failure from its machine's (tools/gevr_run_tests.py Stalls): one that
failed while the machine stood still is run again and says so, and nothing else is.

2026-12-27: with both virtual machines on one drive, opening a file took up to 9 s; games stood as
long and five tests failed on nothing of theirs.

And one that asks to run alone (ALONE_MARK) does, after all the others.

Made-up tests, run by the runner itself: one fails the first time and passes the next, one
always fails, one passes. On a machine that stops they are run 2, 3 and 1 times; on one that doesn't,
once each, and the first is a failure. test_alone, first by name, passes only if the others are over.
The screen the games draw to may go too (Linux): screen_goes.
The stops are made up as well: a real one here must not count. A test that never ends is not run
again, a run that failed in a stop keeps its folder, and test_sdk (SDK_MARK) runs only with an SDK.
"""
import contextlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import gevr_run_tests as runner  # noqa: E402

TESTS = {
    'test_alone': 'sys.exit(0 if len(list(Path(__file__).parent.glob("*.over"))) == 5 + (Path(__file__).parent / "test_sdk.over").exists() else 1)   # gevr_run_tests: alone',
    'test_first_time': 'sys.exit(1 if runs == 1 else 0)',
    'test_never': 'sys.exit(1)',
    'test_fine': 'sys.exit(0)',
    'test_hang': 'time.sleep(60)',
    'test_sdk': 'sys.exit(0)   # gevr_run_tests: only with ' + 'the Android SDK',   # in two: the runner looks for it here too
}
BODY = '''import sys, time
from pathlib import Path
count = Path(__file__).with_suffix('.runs')
runs = int(count.read_text()) + 1 if count.exists() else 1
count.write_text(str(runs))
time.sleep(0.6)
count.with_suffix('.over').write_text('')
'''


def play(stop, sdk):
    """the runner over the tests, the machine's probe blocked for stop seconds each time"""
    with tempfile.TemporaryDirectory(prefix='gevr-run-stalls-') as temp:
        folder = Path(temp) / 'port/tests'
        folder.mkdir(parents=True)
        for name, end in TESTS.items():
            (folder / f'{name}.py').write_text(BODY + end + '\n')
        real = runner.ROOT, sys.argv, runner.Stalls.LONG, runner.test_env, runner.android_sdk, runner.Stalls.probe
        out = io.StringIO()
        try:
            # (a busy machine may hold the probe's thread up itself: 20 s is no pause of that kind)
            runner.ROOT, runner.Stalls.LONG = Path(temp), 0.3 if stop else 20
            runner.Stalls.probe = lambda self: time.sleep(stop)
            runner.android_sdk = lambda: sdk
            runner.test_env = lambda *_: dict(os.environ)   # no assets, no build
            sys.argv = ['gevr_run_tests.py', '--quick', '--no-build', '--allow-skips', '-j', '4', '--timeout', '4',
                        '--logs', f'{temp}/logs']
            with contextlib.redirect_stdout(out):
                code = runner.main()
        finally:
            runner.ROOT, sys.argv, runner.Stalls.LONG, runner.test_env, runner.android_sdk, runner.Stalls.probe = real
        kept = sorted(p.name for p in (Path(temp) / 'logs').glob('*.stalled*.log'))
        folders = [Path(f) for f in re.findall(r'temp folder is kept: (.+)', out.getvalue())]
        there = [f.is_dir() for f in folders]
        for f in folders:
            shutil.rmtree(f, ignore_errors=True)
        ran = {n: int((folder / f'{n}.runs').read_text()) for n in TESTS if (folder / f'{n}.runs').exists()}
        return code, ran, out.getvalue(), kept, there


def screen_goes():
    """a made-up X server ends as the first test runs: with a new one after it, that test is run again;
    with none, the last line says since when the games drew off screen"""
    for back in (True, False):
        real, display = runner.Screen.__init__.__defaults__, os.environ.get('DISPLAY')
        with tempfile.TemporaryDirectory(prefix='gevr-run-screen-') as temp:
            servers = [subprocess.Popen(['sleep', '60']) for _ in range(2)]
            lock = Path(temp) / '.X77-lock'
            lock.write_text(f'{servers[0].pid:10d}\n')

            def end():
                servers[0].kill()
                servers[0].wait()
                if back:
                    lock.write_text(f'{servers[1].pid:10d}\n')
            timer = threading.Timer(0.4, end)
            try:
                runner.Screen.__init__.__defaults__, runner.Screen.BACK = (temp,), 1.0
                os.environ['DISPLAY'] = ':77'
                timer.start()
                code, runs, out, kept, there = play(0, sdk=False)
            finally:
                runner.Screen.__init__.__defaults__, runner.Screen.BACK = real, 10.0
                if display is None:
                    del os.environ['DISPLAY']
                else:
                    os.environ['DISPLAY'] = display
                timer.join()
                for s in servers:
                    s.kill()
                    s.wait()
        assert runs['test_first_time'] == 2 and 'test_first_time: failed while this machine stood still (its screen went away)' in out, out
        assert ('; no screen since' in out.splitlines()[-1]) == (not back), out


def main():
    code, runs, out, kept, there = play(0.45, sdk=True)
    assert runs == {'test_alone': 1, 'test_first_time': 2, 'test_never': 3, 'test_fine': 1, 'test_hang': 1,
                    'test_sdk': 1}, (runs, out)
    assert there == [True] * 5, (there, out)   # first_time's first, never's three, the hang's
    assert code == 2 and '  ok    test_first_time' in out and '  FAIL  test_never' in out, out
    assert '2 run again after this machine stood still (read their first logs): test_first_time test_never' in out, out
    assert kept == ['test_first_time.stalled1.log', 'test_never.stalled1.log', 'test_never.stalled2.log'], kept
    code, runs, out, kept, there = play(0, sdk=False)
    assert set(runs.values()) == {1} and not kept, (runs, kept, out)
    assert 'test_sdk' not in runs and '1 not run, no Android SDK here (run them where there is one): test_sdk' in out, out
    assert code == 3 and '  FAIL  test_first_time' in out and 'stood still' not in out, out
    # a stop before a test began is not the test's
    stalls = runner.Stalls(step=0.05)
    now = time.monotonic()
    stalls.seen.append((now - 9, now - 1))
    assert stalls.since(now - 5) > 7 and stalls.since(now) == 0, stalls.seen
    stalls.close()
    assert not stalls.file.parent.exists()
    # every program waiting for memory, 0.3 s a second, is one; 0.1 s a second is a busy machine
    for part, stop in ((0.3, True), (0.1, False)):
        real, began = runner.Stalls.memory_waits, time.monotonic()
        runner.Stalls.memory_waits = staticmethod(lambda: (time.monotonic() - began) * 10 * part)
        try:   # ten times as fast as it happens
            stalls = runner.Stalls(step=0.05)
            stalls.WINDOW = 1.0
            time.sleep(1.5)
            stalls.close()
        finally:
            runner.Stalls.memory_waits = staticmethod(real)
        assert (stalls.since(began) >= 2) == stop, (part, stalls.seen)
    assert runner.Stalls.memory_waits() >= 0
    # a game that stood in the graphics driver, by its watchdog's stack; not one that stood in itself. Linux's
    # begins with the handler that says it. And one that waited for its memory on a machine with none left
    line = '2026-12-28 01:47:28 ERROR: watchdog stack #{} 0x7ff ({}+0x1)\n'
    memory = ('2026-12-28 13:43:57 ERROR: memory (stall): rss 469 MB, peak 469 MB, swapped 0 MB; system available {} MB, '
              'swap free 5647 of 8191 MB; major faults 102 (game thread {}, state {}); pressure 10 s some 0.0% full 0.0\n')
    game, libc, mesa = '/tmp/game/GoldenEyeVR', '/lib/libc.so.6', '/lib/libgallium-25.2.8.so'
    for modules, said, stop in ((('win32u.dll', 'prl_gldd.dll', 'GoldenEyeVR.exe'), '', 5.322),
                                (('ntdll.dll', 'GoldenEyeVR.exe', 'prl_gldd.dll'), '', 0),
                                ((game, libc, libc, mesa, game), '', 5.322),
                                ((game, libc, game, mesa), '', 0),
                                ((game, libc, game), memory.format(308, 97, 'D'), 5.322),
                                ((game, libc, game), memory.format(5200, 97, 'D'), 0),    # memory enough: its own reads
                                ((game, libc, game), memory.format(308, 0, 'S'), 0)):     # it waited for something else
        with tempfile.TemporaryDirectory(prefix='gevr-run-stalls-') as temp:
            (Path(temp) / 'client').mkdir()
            (Path(temp) / 'client/gevr.log').write_text(
                'input script: 11379 ms: the game stood still, 5322 ms left out\n' + said
                + ''.join(line.format(i, m) for i, m in enumerate(modules)))
            assert runner.game_stop(Path(temp)) == stop, (modules, said)
    if sys.platform == 'linux':
        screen_goes()
    print('PASS: a test that failed while the machine stood still is run again, and no other; one that asks runs alone')


if __name__ == '__main__':
    main()
