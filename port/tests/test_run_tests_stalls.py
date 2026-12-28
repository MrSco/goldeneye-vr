"""The runner tells a test's failure from its machine's (tools/gevr_run_tests.py Stalls): one that
failed while the machine stood still is run again and says so, and nothing else is.

2026-12-27: with both virtual machines on one drive, opening a file took up to 9 s; games stood as
long and five tests failed on nothing of theirs.

And one that asks to run alone (ALONE_MARK) does, after all the others.

Made-up tests, run by the runner itself: one fails the first time and passes the next, one
always fails, one passes. On a machine that stops they are run 2, 3 and 1 times; on one that doesn't,
once each, and the first is a failure. test_alone, first by name, passes only if the others are over.
The probe is the real one but for the stop, made here.
"""
import contextlib
import io
import os
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import gevr_run_tests as runner  # noqa: E402

TESTS = {
    'test_alone': 'sys.exit(0 if len(list(Path(__file__).parent.glob("*.over"))) == 4 else 1)   # gevr_run_tests: alone',
    'test_first_time': 'sys.exit(1 if runs == 1 else 0)',
    'test_never': 'sys.exit(1)',
    'test_fine': 'sys.exit(0)',
}
BODY = '''import sys, time
from pathlib import Path
count = Path(__file__).with_suffix('.runs')
runs = int(count.read_text()) + 1 if count.exists() else 1
count.write_text(str(runs))
time.sleep(0.6)
count.with_suffix('.over').write_text('')
'''


def play(stop):
    """the runner over the tests, the machine's probe blocked for stop seconds each time"""
    with tempfile.TemporaryDirectory(prefix='gevr-run-stalls-') as temp:
        folder = Path(temp) / 'port/tests'
        folder.mkdir(parents=True)
        for name, end in TESTS.items():
            (folder / f'{name}.py').write_text(BODY + end + '\n')
        real, probe = (runner.ROOT, sys.argv, runner.Stalls.LONG, runner.test_env), runner.Stalls.probe

        def slow(self):
            probe(self)
            time.sleep(stop)
        out = io.StringIO()
        try:
            runner.ROOT, runner.Stalls.LONG, runner.Stalls.probe = Path(temp), 0.3, slow
            runner.test_env = lambda *_: dict(os.environ)   # no assets, no build
            sys.argv = ['gevr_run_tests.py', '--quick', '--no-build', '--allow-skips', '-j', '3', '--logs', f'{temp}/logs']
            with contextlib.redirect_stdout(out):
                code = runner.main()
        finally:
            (runner.ROOT, sys.argv, runner.Stalls.LONG, runner.test_env), runner.Stalls.probe = real, probe
        kept = sorted(p.name for p in (Path(temp) / 'logs').glob('*.stalled*.log'))
        return code, {n: int((folder / f'{n}.runs').read_text()) for n in TESTS}, out.getvalue(), kept


def main():
    code, runs, out, kept = play(0.45)
    assert runs == {'test_alone': 1, 'test_first_time': 2, 'test_never': 3, 'test_fine': 1}, (runs, out)
    assert code == 1 and '  ok    test_first_time' in out and '  FAIL  test_never' in out, out
    assert '2 run again after this machine stood still: test_first_time test_never' in out, out
    assert kept == ['test_first_time.stalled1.log', 'test_never.stalled1.log', 'test_never.stalled2.log'], kept
    code, runs, out, kept = play(0)
    assert set(runs.values()) == {1} and not kept, (runs, kept, out)
    assert code == 2 and '  FAIL  test_first_time' in out and 'again' not in out, out
    # a stop before a test began is not the test's
    stalls = runner.Stalls(step=0.05)
    now = time.monotonic()
    stalls.seen.append((now - 9, now - 1))
    assert stalls.since(now - 5) > 7 and stalls.since(now) == 0, stalls.seen
    stalls.close()
    assert not stalls.file.parent.exists()
    print('PASS: a test that failed while the machine stood still is run again, and no other; one that asks runs alone')


if __name__ == '__main__':
    main()
