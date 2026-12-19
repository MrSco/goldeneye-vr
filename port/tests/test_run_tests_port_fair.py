"""tools/gevr_run_tests.py's game port turn (GamePort) serves its waiters in the order they
asked, across processes.

It was a bare file lock, polled every 2 s. On 2026-12-19 a stress loop that took it again
the moment it let go (and a second runner beside it) kept another checkout's full run
waiting for the port for over 70 minutes: the gap between one turn and the next was too short
for a 2 s poll to land in. GamePort now queues numbered tickets. This plays that case and
the queue's edges, with a private lock file (not the real one other runs use):

  a. a loop taking the turn again at once can't keep a slow-polling waiter out: the waiter
     goes next;
  b. waiters go in the order they asked, one at a time;
  c. a waiter that dies in the queue doesn't hold up the ones behind it;
  d. a holder that dies frees the turn;
  e. a run whose runner predates the queue (the bare byte lock) still keeps a new one out.
"""
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from gevr_run_tests import GamePort, try_lock, unlock  # noqa: E402


def hold(lock, name, secs, times, log, poll):
    """A helper process: take the turn `times` times back to back, each for `secs`"""
    port = GamePort(lock, poll=poll)
    for i in range(times):
        with port:
            with open(log, 'a') as f:
                f.write(f'{name} in\n')
            time.sleep(secs)
            with open(log, 'a') as f:
                f.write(f'{name} out\n')


def start(lock, name, secs, times, log, poll=0.1):
    return subprocess.Popen([sys.executable, __file__, '--hold', str(lock), name, str(secs), str(times),
                             str(log), str(poll)])


def lines(log):
    return log.read_text().splitlines() if log.exists() else []


def tickets(lock):
    return sorted(Path(str(lock) + '.queue').glob('t*'))


def wait_for(what, secs=20):
    end = time.monotonic() + secs
    while time.monotonic() < end:
        if what():
            return True
        time.sleep(0.02)
    return False


def exclusive(entries):
    """in/out alternate, each out by the one that went in"""
    for i in range(0, len(entries) - 1, 2):
        a, b = entries[i].split(), entries[i + 1].split()
        if a[1] != 'in' or b != [a[0], 'out']:
            return False
    return True


def main():
    fails = []
    procs = []

    def fail(msg):
        print('FAIL ' + msg)
        fails.append(msg)

    with tempfile.TemporaryDirectory(prefix='gevr-port-fair-') as tmp:
        tmp = Path(tmp)
        try:
            # a. the stress loop's case: re-entry at once vs a waiter polling every 2 s
            lock, log = tmp / 'a.lock', tmp / 'a.log'
            hog = start(lock, 'hog', 1.0, 10, log)
            procs.append(hog)
            if not wait_for(lambda: 'hog in' in lines(log)):
                fail('a. the looping holder never took the turn')
            waiter = start(lock, 'waiter', 0.1, 1, log, poll=2.0)
            procs.append(waiter)
            waiter.wait(30)
            got = lines(log)
            hog.kill()
            hog.wait()
            if 'waiter in' not in got:
                fail(f'a. the waiter never got the turn beside a loop taking it again at once: {got}')
            elif got[:got.index('waiter in')].count('hog in') > 2:
                fail(f'a. the waiter waited behind {got[:got.index("waiter in")].count("hog in")} of the loop\'s turns: {got}')
            elif not exclusive(got[:got.index('waiter out') + 1]):
                fail(f'a. turns overlapped: {got}')

            # b. arrival order: four waiters queue behind a holder, each asking after the last
            lock, log = tmp / 'b.lock', tmp / 'b.log'
            first = start(lock, 'first', 1.5, 1, log)
            procs.append(first)
            wait_for(lambda: 'first in' in lines(log))
            order = ['w1', 'w2', 'w3', 'w4']
            ws = []
            for k, name in enumerate(order):
                ws.append(start(lock, name, 0.2, 1, log, poll=0.3 if k % 2 else 0.05))
                procs.append(ws[-1])
                if not wait_for(lambda: len(tickets(lock)) == k + 1):
                    fail(f'b. {name} never queued')
            for p in [first] + ws:
                p.wait(30)
            got = lines(log)
            went = [l.split()[0] for l in got if l.endswith(' in')]
            if went != ['first'] + order:
                fail(f'b. waiters went in {went}, not the order they asked ({["first"] + order})')
            if not exclusive(got):
                fail(f'b. turns overlapped: {got}')
            if tickets(lock):
                fail(f'b. tickets left in the queue: {tickets(lock)}')

            # c. a waiter that dies in the queue is dropped
            lock, log = tmp / 'c.lock', tmp / 'c.log'
            holder = start(lock, 'holder', 1.5, 1, log)
            procs.append(holder)
            wait_for(lambda: 'holder in' in lines(log))
            dead = start(lock, 'dead', 0.1, 1, log)
            procs.append(dead)
            wait_for(lambda: len(tickets(lock)) == 1)
            dead.kill()
            dead.wait()
            after = start(lock, 'after', 0.1, 1, log)
            procs.append(after)
            if after.wait(30) != 0 or 'after in' not in lines(log):
                fail(f'c. a waiter behind a dead one never got the turn: {lines(log)}')
            if 'dead in' in lines(log):
                fail('c. the killed waiter took the turn')
            if tickets(lock):
                fail(f'c. the dead waiter\'s ticket stayed: {tickets(lock)}')

            # d. a holder that dies frees the turn
            lock, log = tmp / 'd.lock', tmp / 'd.log'
            holder = start(lock, 'holder', 60, 1, log)
            procs.append(holder)
            wait_for(lambda: 'holder in' in lines(log))
            nxt = start(lock, 'next', 0.1, 1, log)
            procs.append(nxt)
            wait_for(lambda: len(tickets(lock)) == 1)
            holder.kill()
            holder.wait()
            if nxt.wait(30) != 0 or 'next in' not in lines(log):
                fail(f'd. the turn stayed taken after its holder died: {lines(log)}')

            # e. an old runner's bare byte lock on the same file still keeps a new one out
            lock, log = tmp / 'e.lock', tmp / 'e.log'
            with open(lock, 'a+b') as old:
                if not try_lock(old):
                    fail('e. could not take the bare lock')
                late = start(lock, 'new', 0.1, 1, log)
                procs.append(late)
                wait_for(lambda: len(tickets(lock)) == 1)
                time.sleep(1.0)
                if 'new in' in lines(log):
                    fail('e. a new runner took the turn while an old one held the bare lock')
                unlock(old)
            if late.wait(30) != 0 or 'new in' not in lines(log):
                fail('e. the new runner never got the turn once the old one let go')
        finally:
            for p in procs:
                if p.poll() is None:
                    p.kill()
                    p.wait()

    if fails:
        return 1
    print('PASS: the game port turn goes in arrival order; re-entry at once, dead waiters and '
          'dead holders can\'t keep a waiter out; an old runner\'s bare lock is still honoured')
    return 0


if __name__ == '__main__':
    if sys.argv[1:2] == ['--hold']:
        lock, name, secs, times, log, poll = sys.argv[2:8]
        hold(lock, name, float(secs), int(times), log, float(poll))
        sys.exit(0)
    sys.exit(main())
