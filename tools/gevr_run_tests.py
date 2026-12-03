#!/usr/bin/env python3
"""Run every port/tests/test_*.py, a few at a time, and say which failed.

Ten tests had stopped building on the 0.5.34 batch (2026-12-02) and nobody
saw it: each runs alone, and nothing ran them all. This is the one command
that does, before a merge and before a release.

  python tools/gevr_run_tests.py              # all of them
  python tools/gevr_run_tests.py teleport mr  # names containing these words
  python tools/gevr_run_tests.py -j 4 --logs out/

Each test's output goes to --logs (a temporary folder by default); a failure
prints the end of its log. The exit code is the number of failures (capped).
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("words", nargs="*", help="only tests whose names contain one of these")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, min(6, (os.cpu_count() or 2) // 2)))
    ap.add_argument("--timeout", type=int, default=900, help="seconds per test")
    ap.add_argument("--logs", type=Path, help="folder for each test's output")
    args = ap.parse_args()

    tests = sorted((ROOT / "port/tests").glob("test_*.py"))
    if args.words:
        tests = [t for t in tests if any(w in t.stem for w in args.words)]
    if not tests:
        print("no tests match")
        return 1
    logs = args.logs or Path(tempfile.mkdtemp(prefix="gevr-tests-"))
    logs.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, GEVR_TEST_LOOPBACK="1")   # no firewall prompt from a test that opens a port

    def run(test):
        log = logs / (test.stem + ".log")
        start = time.monotonic()
        with open(log, "wb") as out:
            try:
                rc = subprocess.run([sys.executable, str(test)], cwd=ROOT, env=env, stdout=out,
                                    stderr=subprocess.STDOUT, timeout=args.timeout).returncode
            except subprocess.TimeoutExpired:
                rc = "timeout"
        return test.stem, rc, time.monotonic() - start, log

    failed = []
    print(f"{len(tests)} tests, {args.jobs} at a time; logs in {logs}")
    with ThreadPoolExecutor(args.jobs) as pool:
        for name, rc, secs, log in pool.map(run, tests):
            if rc == 0:
                print(f"  ok    {name} ({secs:.0f} s)")
                continue
            failed.append(name)
            print(f"  FAIL  {name} ({rc}, {secs:.0f} s)")
            tail = log.read_bytes().decode("utf-8", "replace").splitlines()[-8:]
            for line in tail:
                print("        " + line[:200])
    print(f"{len(tests) - len(failed)} passed, {len(failed)} failed" + (": " + " ".join(failed) if failed else ""))
    return min(len(failed), 100)


if __name__ == "__main__":
    sys.exit(main())
