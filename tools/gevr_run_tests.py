#!/usr/bin/env python3
"""Run every port/tests/test_*.py, a few at a time, and say which failed.

Ten tests had stopped building on the 0.5.34 batch (2026-12-02) and nobody
saw it: each runs alone, and nothing ran them all. This is the one command
that does, before a merge and before a release.

  python tools/gevr_run_tests.py              # all of them
  python tools/gevr_run_tests.py teleport mr  # names containing these words
  python tools/gevr_run_tests.py -j 4 --logs out/
  python tools/gevr_run_tests.py --quick      # before every commit: those that don't start the game

--quick leaves out every test that names the PC or web build (STARTS_GAME). What is left cuts
functions out of the game's sources and compiles them with stand-ins: a function the game now
calls and the stand-ins lack fails only there, and five such tests, broken for days, were found
by the full suites at a release (2026-12-24).

Each test's output goes to --logs (a temporary folder by default); a failure
prints the end of its log. The exit code is the number of failures (capped).

The tests get what they need here (test_env): the owner's test assets (the ROMs,
hack ROMs and XBLA: GEVR_TEST_ASSETS, by default OneDrive/GoldenEyeVR), the main
checkout's extracted XBLA files, and this checkout's PC and web builds, built first
(--no-build uses them as they are). A test that says SKIP is a gap, not a pass: it
fails the run unless --allow-skips (a machine without the assets).

A test whose source has the line GAME_PORT_MARK hosts on the game's one port (27007,
net_protocol.h GEVR_DEFAULT_PORT): those run one at a time, else two hosting at once
fail by chance ("Failed to create ENet host"). The turn is a file lock in the system's
temp folder (GamePort), so runs from other checkouts on this computer wait too, in the
order they asked (a ticket queue: one that takes it again at once can't starve the rest).

A test whose source has the line "# gevr_run_tests: timeout N" may take N seconds rather
than --timeout's, if longer (test_campaign_level_sweep plays every stage of eight runs).

A test that can only run on one platform has the line "# gevr_run_tests: only on windows"
(or linux, darwin): elsewhere it is not run and is listed as not for this platform, neither a
pass nor a failure. Everything else runs on every platform and must pass there
(owner, 2026-12-11).

A test that measures the game's speed has the line ALONE_MARK: it runs by itself after the
others (test_coop_playtest's 180 fps, with other games drawn beside it, was half that).

A test that has Gradle build something has the line SDK_MARK: without an Android SDK it is
not run, and the last lines say so (release/full_suites.sh runs those on the Mac itself, whose
virtual machines have none).

A test that fails while this machine itself stood still is run again, and says so: see Stalls,
and game_stop for its graphics driver and its memory; so is one whose screen went away (Linux: Screen).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from itertools import chain
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME_PORT_MARK = "# gevr_run_tests: hosts on the game's port"
PLATFORM_MARK = re.compile(r"^# gevr_run_tests: only on (windows|linux|darwin)\b", re.M)
ALONE_MARK = "# gevr_run_tests: alone"
SDK_MARK = "# gevr_run_tests: only with the Android SDK"
TIMEOUT_MARK = re.compile(r"^# gevr_run_tests: timeout (\d+)", re.M)
STARTS_GAME = re.compile(r"find_build|GEVR_PC_BUILD|GEVR_PC_EXE_DIR|GEVR_PACKMESH_EXE|GEVR_WEB_BUILD_DIR|gradlew|^# gevr_run_tests: (hosts|timeout)", re.M)
SYSTEM_TEMP = tempfile.gettempdir()


def run_env(env, folder):
    """A test's variables: its own temp folder (deleted when it passes; 25 tests' mkdtemp
    run folders were never deleted and filled the disk, 201 GB on 2026-12-04), and the
    system's for what is kept from run to run (GEVR_TEST_CACHE: test_multiplayer's
    Steam Audio download)"""
    return dict(env, TEMP=str(folder), TMP=str(folder), TMPDIR=str(folder), GEVR_TEST_CACHE=SYSTEM_TEMP)


def is_link(path):
    """a symlink or a Windows junction: removed, never followed"""
    return os.path.islink(path) or (hasattr(os.path, "isjunction") and os.path.isjunction(path))


def game_port_lines(path):
    """the game's own word that a test's copies hosted on or joined the game's one port:
    net_core.c netGamePortUsed appends a line to GEVR_TEST_PORT_FILE (path) for each. Not
    from the copies' logs: tests delete their game folders when they pass"""
    try:
        return [l.strip() for l in Path(path).read_text(encoding="utf-8", errors="replace").splitlines() if l.strip()]
    except OSError:
        return []


def remove_run_folder(path):
    """Delete a test's temp folder. A link in it (test_death_texture_memory and the Bean
    tests link the real XBLA files and HD pack in as junctions) goes as a link: followed,
    the delete would empty the assets. What can't go (a file a game still holds) is
    returned."""
    left = []

    def clear(folder):
        with os.scandir(folder) as entries:
            for entry in entries:
                p = entry.path
                try:
                    if is_link(p):
                        try:
                            os.rmdir(p)
                        except OSError:
                            os.unlink(p)
                    elif entry.is_dir(follow_symlinks=False):
                        clear(p)
                        os.rmdir(p)
                    else:
                        try:
                            os.unlink(p)
                        except PermissionError:   # read-only
                            os.chmod(p, 0o666)
                            os.unlink(p)
                except OSError as e:
                    left.append(f"{p}: {e}")

    try:
        clear(path)
        os.rmdir(path)
    except OSError as e:
        left.append(f"{path}: {e}")
    return left


def try_lock(file):
    """Lock a file's first byte without waiting: True if this handle now holds it. Another
    handle's lock refuses, in this process too; the OS drops a lock when its process ends."""
    try:
        if os.name == "nt":
            import msvcrt
            file.seek(0)
            msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(file.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        return True
    except OSError:
        return False


def unlock(file):
    if os.name == "nt":
        import msvcrt
        file.seek(0)
        msvcrt.locking(file.fileno(), msvcrt.LK_UNLCK, 1)
    else:
        import fcntl
        fcntl.flock(file.fileno(), fcntl.LOCK_UN)


class GamePort:
    """The game's port, one hosting test at a time on this computer: this run's threads
    (a lock) and other runs, other checkouts' too, served in the order they asked.

    A bare file lock was not fair: on 2026-12-19 a stress loop that took it again the moment
    it let go (and a second runner) kept another checkout's full run waiting over 70 minutes,
    its 2 s polls never landing in the gap. So each waiter takes a numbered ticket in a queue
    folder beside the lock, and goes when its ticket is the lowest one left: one that let go
    and asks again queues behind everyone already waiting. A ticket's file stays locked by its
    waiter, so a waiter that died (its lock gone) is dropped from the queue. The holder still
    locks the old byte too, for runs whose runner predates the queue (test_run_tests_port_fair)."""

    def __init__(self, path=None, poll=0.1):
        self.threads = threading.Lock()
        self.path = Path(path) if path else Path(tempfile.gettempdir()) / "gevr-game-port.lock"
        self.queue = self.path.with_name(self.path.name + ".queue")
        self.poll = poll

    def _guarded(self, work):
        """work() with the queue's own short lock held (taking or dropping a ticket)"""
        self.queue.mkdir(parents=True, exist_ok=True)
        with open(self.queue / "guard", "a+b") as guard:
            while not try_lock(guard):
                time.sleep(0.01)
            try:
                return work()
            finally:
                unlock(guard)

    def _take_ticket(self):
        counter = self.queue / "counter"
        try:
            number = int(counter.read_text() or 0)
        except (OSError, ValueError):
            number = 0
        # never below a waiting ticket (a counter lost or cut short must not jump the queue)
        number = max([number] + [int(t.name[1:13]) for t in self.queue.glob("t*") if t.name[1:13].isdigit()]) + 1
        counter.write_text(str(number))
        path = self.queue / f"t{number:012d}-{os.getpid()}"
        file = open(path, "a+b")
        try_lock(file)   # held while waiting: the sign this waiter is alive
        return number, path, file

    def _first(self, mine):
        """True when no live ticket is before mine; a dead waiter's ticket is removed"""
        for path in sorted(self.queue.glob("t*")):
            if path == mine:
                return True
            try:
                with open(path, "a+b") as other:
                    if not try_lock(other):
                        return False   # a live waiter before this one
                    unlock(other)
                os.remove(path)        # its waiter is gone
            except FileNotFoundError:
                pass
            except OSError:
                return False   # open elsewhere (Windows won't remove it): treat as live
        return True

    def __enter__(self):
        self.threads.acquire()
        self.ticket = self.file = None
        try:
            self.number, ticket, self.ticket = self._guarded(self._take_ticket)
            self.file = open(self.path, "a+b")
            while not (self._guarded(lambda: self._first(ticket)) and try_lock(self.file)):
                time.sleep(self.poll)   # another run's hosting test, or an earlier ticket: theirs first
            self._guarded(lambda: self._drop(ticket))
            return self
        except BaseException:   # interrupted while waiting: leave the queue
            for f in (self.ticket, self.file):
                if f:
                    f.close()
            self.threads.release()
            raise

    def _drop(self, path):
        self.ticket.close()
        try:
            os.remove(path)
        except OSError:
            pass

    def __exit__(self, *exc):
        try:
            unlock(self.file)
        finally:
            self.file.close()
            self.threads.release()


class Screen:
    """The X server the games draw to (Linux, DISPLAY :N), by the process its lock file names.

    2026-12-28: the virtual screen of the test machine ended in mid-run. Four games died with it (two
    failures on nothing of the game's), and as nothing started it again, the 210 tests after them drew
    off screen, which SDL falls back to, and nobody was told. A test that fails as the screen goes is
    run again, and the run's last line says if it never came back."""
    BACK = 10.0   # seconds a new one may take

    def __init__(self, locks="/tmp"):
        at = re.fullmatch(r"(?:unix)?:(\d+)(?:\.\d+)?", os.environ.get("DISPLAY", ""))
        self.lock = Path(locks) / f".X{at.group(1)}-lock" if at and sys.platform == "linux" else None
        self.pid = self.server()
        self.gone = []   # when, monotonic
        self.missing = None   # the time of day it went, while there is none

    def server(self):
        """its process, or None: no screen of this kind here, or it is gone"""
        try:
            pid = int(self.lock.read_text())
            return pid if Path(f"/proc/{pid}").is_dir() else None
        except (AttributeError, OSError, ValueError):
            return None

    def look(self):
        now = self.server()
        if self.pid and now != self.pid:
            self.gone.append(time.monotonic())
            self.missing = time.strftime("%H:%M:%S")
        if now:
            self.missing = None
        self.pid = now

    def went(self, start):
        """whether it went since start; if so, once a new one is there"""
        self.look()
        if not any(at > start for at in self.gone):
            return False
        end = time.monotonic() + self.BACK
        while self.missing and time.monotonic() < end:
            time.sleep(0.2)
            self.look()
        return True


class Stalls:
    """The times this machine stood still while the tests ran, measured beside them.

    Two virtual machines testing on one drive (the Mac, 2026-12-27) stopped each other's: opening a
    file took up to 9 s, every game writing its log stood for as long, and a script's presses, 0.5 s
    apart, then ran one a frame: 5 tests failed on nothing of the game's. So a small file is opened
    and written four times a second, as the game's log is. A test that failed while that took LONG or
    more is run again, twice at most, and its line says so; one that failed on a machine that kept
    going is not, and one that fails every time fails.

    One out of memory stops a game too, waiting for its own pages to come back, while the probe, small
    and always in use, goes on (2026-12-28: 5 s in a frame, 206 MB left of 8 GB). Linux counts the time
    every program waited so: LONG of it within WINDOW is a stop as well."""
    LONG = 2.0
    AGAIN = 2
    WINDOW = 10.0

    def __init__(self, step=0.25):
        self.step = step
        self.seen = []                 # (start, end) of each stop, monotonic
        self.waits = [(time.monotonic(), self.memory_waits())]   # the last WINDOW's
        self.last = time.monotonic()   # the probe before this one ended
        self.file = Path(tempfile.mkdtemp(prefix="gevr-stalls-")) / "probe.txt"
        self.screen = Screen()
        self.over = threading.Event()
        self.thread = threading.Thread(target=self._loop, daemon=True)
        self.thread.start()

    def probe(self):
        with open(self.file, "w") as f:
            f.write("x" * 200)

    @staticmethod
    def memory_waits():
        """seconds all programs together have waited for memory since the machine started (Linux)"""
        try:
            return int(re.search(r"full .*total=(\d+)", Path("/proc/pressure/memory").read_text()).group(1)) / 1e6
        except (OSError, AttributeError):
            return 0.0

    def _memory(self):
        now = time.monotonic()
        self.waits = [w for w in self.waits if now - w[0] <= self.WINDOW] + [(now, self.memory_waits())]
        waited = self.waits[-1][1] - self.waits[0][1]
        if waited >= self.LONG:
            self.seen.append((now - waited - self.step, now))
            self.waits = self.waits[-1:]   # counted

    def _loop(self):
        while not self.over.wait(self.step):
            self._memory()
            self.screen.look()
            try:
                self.probe()
            except OSError:   # a full disk: no stop
                pass
            now = time.monotonic()
            if now - self.last - self.step >= self.LONG:
                self.seen.append((self.last, now))
            self.last = now

    def since(self, start):
        """seconds of the longest stop that touched the time from start to now, or 0"""
        now, last = time.monotonic(), self.last
        stops = [(a, b) for a, b in list(self.seen) + [(last, now)] if b > start]
        longest = max([b - a - self.step for a, b in stops], default=0)
        return longest if longest >= self.LONG else 0

    def close(self):
        self.over.set()
        self.thread.join(1)
        remove_run_folder(self.file.parent)


DRIVER = re.compile(r"prl_|nvogl|atio|ig\w+icd|libgallium|libGLX|d3d1|dxgi", re.I)
# the watchdog's word on memory: what the machine had left, and the game thread's own pages read back from the drive
STARVED = re.compile(r"memory \(stall\): .*?system available (\d+) MB.*?game thread (\d+), state D\b")


def in_driver(stack):
    """whether the game's thread stood in the graphics driver: that comes before anything of the game's. Linux
    asks the thread itself, so its stack begins with the game's signal handler and libc's way into it"""
    lines = stack.splitlines()
    if len(lines) > 1 and "GoldenEyeVR" in lines[0] and "libc.so" in lines[1]:
        lines = lines[2:]
    return bool(DRIVER.search("\n".join(lines).split("GoldenEyeVR", 1)[0]))


def game_stop(folder):
    """seconds a game of this run stood by its machine's fault, by the game's own watchdog, or 0:
    - in the graphics driver: the virtual machine's stood 5 s in one draw while the files, the memory and the
      other games went on (Windows on the Mac, 2026-12-28, "no retrace for 5 s"). A game that hangs there by
      its own fault does so again.
    - for memory: under 512 MB left and its thread waiting on the drive (D), which had fetched 20 or more of its
      pages back since it began (Linux, 2026-12-28: 19 s, with 300 of 8000 MB left; the other games went on, so
      Stalls saw no time that all of them waited)"""
    longest = 0.0
    for at, folders, files in os.walk(folder):
        folders[:] = [f for f in folders if f != "texture-packs"]   # may be a link to the XBLA files
        if "gevr.log" not in files:
            continue
        text = (Path(at) / "gevr.log").read_text(encoding="utf-8", errors="replace")
        if (any(in_driver(stack) for stack in re.findall(r"(?:^.*watchdog stack #\d+ .*\n)+", text, re.M))
                or any(int(left) < 512 and int(pages) >= 20 for left, pages in STARVED.findall(text))):
            longest = max([longest] + [int(ms) / 1000 for ms in re.findall(r"the game stood still, (\d+) ms", text)])
    return longest


# the asset files, by the variable each test reads (port/tests)
ASSETS = {
    "GEVR_GE_ROM": "007 - GoldenEye.z64",
    "GEVR_GF64_ROM": "goldfinger64.z64",
    "GEVR_GF_ROM": "goldfinger64.z64",
    "GEVR_TND64_ROM": "tnd64.z64",
    "GEVR_MARIO_ROM": "mario.z64",
    "GEVR_MIRROR_ROM": "mirror.z64",
    # Enemy Xenias as n64vault serves it (https://n64vault.com/ge-misc:enemy-xenias): a patch, not a
    # ROM; the "rom" pack checks build its cartridge (test_patch, test_romcampaign, test_romhack_audit)
    "GEVR_XENIAS_PATCH": "GE_Enemy_Xenias[johnnythunder].zip",
    # the hacks' own downloads, as their players get them: convert takes the newest release in
    # each (test_rompack_convert); Multiplayer Mirror Mode is a different hack from mirror.z64
    "GEVR_GF64_PATCH": "goldfinger64.zip",
    "GEVR_TND64_PATCH": "tnd64.zip",
    "GEVR_MARIO_PATCH": "GE with Mario Characters V3.17.zip",
    "GEVR_MIRRORMULTI_PATCH": "gemirrormulti.zip",
    # GoldenEye: Tower Project 1.0 (n64vault.com/ge-campaigns:goldeneye-tower-project): an xdelta
    # in a zip, 210 guard animations; its stage 33 cutscene crashed 0.6.4 (reports #87/#88,
    # #439; test_anim_table_play)
    "GEVR_TOWER_PATCH": "GoldenEye Tower.zip",
    # Store by jan84 (n64vault.com/ge-levels:store): an xdelta in a zip, one level in Dam's slot on the
    # Footsteps patch, its music row with no X track; its ending stopped 0.6.4 with "FATAL: music:
    # invalid sequence -1" (report a82c5c5d, #90; test_music_hack_play)
    "GEVR_STORE_PATCH": "GoldenEye Store.zip",
    # RickRollEye 64 2.0 (n64vault.com/ge-for-fun:rickrolleye-64): four xdeltas in a zip, 2.0 the
    # first; its boot screen draws with a tile it never declared, which stopped 0.6.4 with "Bad size
    # for RGBA texture in tile 0: 00" (test_texture_formats_play)
    "GEVR_RICKROLL_PATCH": "RickRollEye 64 2.0.zip",
    # GoldenEye X 6a (data/gex.z64, gevr_gex.c) and the XBLA Community Edition updater (the Mods
    # page's, gevr_bean_ce.c): the GE-X and CE art sets every stage plays on (test_campaign_level_sweep)
    "GEVR_GEX_ROM": "gex-6a.z64",
    "GEVR_CE_PATCH": "CommunityEditionUpdaterV6.zip",
}


def main_checkout():
    common = subprocess.check_output(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                     cwd=ROOT, text=True).strip()
    return Path(common).parent


def android_sdk():
    """whether this machine has an Android SDK, where test_quest1_flavor.gradle_env looks for it"""
    if os.environ.get("ANDROID_HOME") or (Path.home() / "gevr-linux-deps" / "android-sdk").is_dir():
        return True
    return any((c / "android" / "local.properties").is_file() for c in (ROOT, main_checkout()))


def test_env(build, problems, quick=False):
    """The variables the tests read, set where this machine has the thing (one given
    already stays); what is missing goes in problems"""
    env = dict(os.environ, GEVR_TEST_LOOPBACK="1")   # a test that opens a port: no firewall prompt
    # and no sound on the desktop (owner, 2026-12-04); a scripted game run is silent by
    # itself too (port/src/main.c), this covers anything started some other way
    env["SDL_AUDIODRIVER"] = "dummy"
    # a match's PRESS START (src/game/gevr_pressstart.c) off: the play tests drive the match
    # from its first frame; test_press_start.py turns it back on for its own run. Off whatever
    # the shell says: a "0" left there (from a run of those) armed it in every play test of the
    # 2026-12-10 release gate, and the first START, death or cheat of each went to the prompt
    # (test_pause_face, test_spectate_out, test_kill_feed_sync, test_bot_face_play, ...)
    env["GEVR_TEST_NO_PRESS_START"] = "1"
    # no update check reaches GitHub: a newer release would raise the title's update
    # notice (vr_menus.cpp gevrUpdateOfferTick) over the menus a play test drives. A test
    # of the updater gives its own mock (GEVR_UPDATES_URL), as the playtest tools do
    env.setdefault("GEVR_UPDATES_URL", "http://127.0.0.1:9/u")
    assets = Path(os.environ.get("GEVR_TEST_ASSETS") or Path.home() / "OneDrive" / "GoldenEyeVR")
    for var, name in ASSETS.items():
        if not env.get(var) and (assets / name).is_file():
            env[var] = str(assets / name)
        if not env.get(var):
            problems.append(f"{var}: no {name} in {assets} (GEVR_TEST_ASSETS)")
    if not env.get("GEVR_BEAN_FILES"):
        xbla = main_checkout() / "build" / "xbla-files"   # a short path: the files' names are long
        if xbla.is_dir():
            env["GEVR_BEAN_FILES"] = str(xbla)
        else:
            problems.append(f"GEVR_BEAN_FILES: no extracted XBLA files at {xbla}")
    if not env.get("GEVR_HD_PACK"):
        hd = main_checkout().parent / "GoldenEye-007-HD"   # the HD pack's checkout, beside the repo's
        if (hd / "GOLDENEYE").is_dir():
            env["GEVR_HD_PACK"] = str(hd)
        else:
            problems.append(f"GEVR_HD_PACK: no HD pack (a GoldenEye-007-HD checkout) at {hd}")
    if not env.get("ANDROID_HOME") and os.name != "nt":
        sdk = Path.home() / "gevr-linux-deps" / "android-sdk"   # beside what tools/build_linux.sh takes there
        if sdk.is_dir():
            env["ANDROID_HOME"] = str(sdk)
    if not env.get("GEVR_CHROME") and os.name != "nt":
        chrome = Path.home() / "gevr-linux-deps" / "chrome" / "chrome-linux64" / "chrome"
        if chrome.is_file():
            env["GEVR_CHROME"] = str(chrome)
    sys.path.insert(0, str(ROOT / "tools"))
    import build_pc
    if build:
        print("building the PC game (tools/build_pc.py)...", flush=True)
        if subprocess.run([sys.executable, str(ROOT / "tools" / "build_pc.py")], cwd=ROOT,
                          stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT).returncode != 0:
            problems.append("the PC build failed (python tools/build_pc.py)")
        print("building the web game (tools/build_web.ps1)...", flush=True)
        if subprocess.run(["pwsh", "-NoProfile", "-File", str(ROOT / "tools" / "build_web.ps1")], cwd=ROOT,
                          stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT).returncode != 0:
            problems.append("the web build failed (pwsh tools/build_web.ps1)")
    # built now or before (--no-build: as they are), the tests find them here
    env.setdefault("GEVR_PC_BUILD", build_pc.default_build_dir())
    env.setdefault("GEVR_PC_EXE_DIR", build_pc.default_build_dir())
    web = ROOT / "build-web"
    if not build and not (web / "index.html").is_file():
        release = ROOT / "build" / "web-release"
        if (release / "index.html").is_file():
            web = release
    env.setdefault("GEVR_WEB_BUILD_DIR", str(web))
    # without it the web tests' server exits and Chrome says "connection refused" (Linux, 2026-12-24); the
    # web build is one for every platform, so another checkout's will do
    if not quick and not (Path(env["GEVR_WEB_BUILD_DIR"]) / "index.html").is_file():
        problems.append(f"GEVR_WEB_BUILD_DIR: no built web game at {env['GEVR_WEB_BUILD_DIR']} (tools/build_web.ps1)")
    # the flat game the pack runtime tests start (test_packmesh/packoptic/modblood_runtime);
    # unset, they printed SKIP in every runner pass
    env.setdefault("GEVR_PACKMESH_EXE", str(Path(env["GEVR_PC_EXE_DIR"]) /
                                            ("GoldenEyeVR.exe" if os.name == "nt" else "GoldenEyeVR")))
    return env


def this_platform():
    return "windows" if os.name == "nt" else "linux" if sys.platform.startswith("linux") else sys.platform


def only_on(test):
    """the platform a test is marked for (PLATFORM_MARK), or None: every platform"""
    m = PLATFORM_MARK.search(Path(test).read_text(encoding="utf-8", errors="replace"))
    return m.group(1) if m else None


def skipped(log):
    """the lines where a test said it left something out"""
    text = log.read_bytes().decode("utf-8", "replace").splitlines()
    return [l.strip() for l in text if l.lstrip().startswith("SKIP")]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("words", nargs="*", help="only tests whose names contain one of these")
    ap.add_argument("--quick", action="store_true", help="only the tests that don't start the game")
    ap.add_argument("-j", "--jobs", type=int, default=max(1, min(6, (os.cpu_count() or 2) // 2)))
    ap.add_argument("--timeout", type=int, default=900, help="seconds per test")
    ap.add_argument("--logs", type=Path, help="folder for each test's output")
    ap.add_argument("--no-build", action="store_true", help="use the PC and web builds as they are")
    ap.add_argument("--allow-skips", action="store_true", help="a test's SKIP passes (a machine without the assets)")
    args = ap.parse_args()

    tests = sorted((ROOT / "port/tests").glob("test_*.py"))
    if args.words:
        tests = [t for t in tests if any(w in t.stem for w in args.words)]
    if args.quick:
        tests = [t for t in tests if not STARTS_GAME.search(t.read_text(encoding="utf-8", errors="replace"))]
    elsewhere = [t for t in tests if only_on(t) not in (None, this_platform())]
    tests = [t for t in tests if t not in elsewhere]
    if elsewhere:
        print(f"not for {this_platform()}, not run: " + " ".join(f"{t.stem} (only on {only_on(t)})" for t in elsewhere))
    no_sdk = [t for t in tests if SDK_MARK in t.read_text(encoding="utf-8", errors="replace")]
    if no_sdk and android_sdk():
        no_sdk = []
    tests = [t for t in tests if t not in no_sdk]
    if not tests and no_sdk:
        print("not run, no Android SDK here: " + " ".join(t.stem for t in no_sdk))
        return 1
    if not tests:
        print("no tests match")
        return 1
    logs = args.logs or Path(tempfile.mkdtemp(prefix="gevr-tests-"))
    logs.mkdir(parents=True, exist_ok=True)
    problems = []
    env = test_env(not args.no_build and not args.quick, problems, args.quick)
    for p in problems:
        print("  missing: " + p)
    if problems and not args.allow_skips:
        print("the tests need these (or --allow-skips)")
        return 1

    port = GamePort()   # the game's port: one hosting test at a time
    stalls = Stalls()

    def run(test):
        log = logs / (test.stem + ".log")
        if GAME_PORT_MARK in test.read_text(encoding="utf-8", errors="replace"):
            with port:
                return run_whole(test, log)
        return run_whole(test, log)

    def run_whole(test, log):
        """run_one, and again if it failed while the machine stood still; the last run counts (a test
        that never ended is not run again: it may be a hang)"""
        stopped = []
        while True:
            start = time.monotonic()
            result = run_one(test, log, start)
            failed_here = result[1] not in (0, "timeout")
            stop = (stalls.since(start) or game_stop(result[4])) if failed_here else 0
            stop = f"{stop:.0f} s" if stop else "its screen went away" if failed_here and stalls.screen.went(start) else ""
            if not stop or len(stopped) == Stalls.AGAIN:
                return result + (stopped,)
            stopped.append((stop, result[4]))
            os.replace(log, log.with_name(f"{test.stem}.stalled{len(stopped)}.log"))

    def run_one(test, log, start):
        folder = Path(tempfile.mkdtemp(prefix=f"gevr-run-{test.stem[5:]}-"))
        port_file = log.with_suffix(".port")   # the copies' game port use (game_port_lines)
        port_file.unlink(missing_ok=True)
        mark = TIMEOUT_MARK.search(test.read_text(encoding="utf-8", errors="replace"))
        timeout = max(args.timeout, int(mark.group(1))) if mark else args.timeout
        with open(log, "wb") as out:
            try:
                rc = subprocess.run([sys.executable, str(test)], cwd=ROOT,
                                    env=dict(run_env(env, folder), GEVR_TEST_PORT_FILE=str(port_file)), stdout=out,
                                    stderr=subprocess.STDOUT, timeout=timeout).returncode
            except subprocess.TimeoutExpired:
                rc = "timeout"
        return test.stem, rc, time.monotonic() - start, log, folder

    alone = [t for t in tests if ALONE_MARK in t.read_text(encoding="utf-8", errors="replace")]
    beside = [t for t in tests if t not in alone]
    failed, reran = [], []
    print(f"{len(tests)} tests, {args.jobs} at a time; logs in {logs}")
    with ThreadPoolExecutor(args.jobs) as pool:
        for name, rc, secs, log, folder, stopped in chain(pool.map(run, beside), map(run, alone)):
            if stopped:
                reran.append(name)
                print(f"  again {name}: failed while this machine stood still (" +
                      ", ".join(s for s, _ in stopped) + f"), logs {name}.stalled*.log")
                for _, kept in stopped:
                    print(f"        that run's temp folder is kept: {kept}")
            skips = skipped(log) if rc == 0 else []
            # a test that hosted on or joined the game's port without the mark ran beside
            # others that do (2026-12-18: a solo test reached another checkout's host, "ROM pack
            # differs"): it fails until it carries GAME_PORT_MARK
            if rc == 0 and GAME_PORT_MARK not in (ROOT / "port" / "tests" / (name + ".py")).read_text(
                    encoding="utf-8", errors="replace"):
                used = game_port_lines(log.with_suffix(".port"))
                if used:
                    rc = "used the game's port without the mark"
                    with open(log, "a", encoding="utf-8") as out:
                        out.write(f"\nFAIL: the game's port without the line \"{GAME_PORT_MARK}\": {'; '.join(used[:3])}\n")
            if rc == 0 and not skips:
                left = remove_run_folder(folder)
                print(f"  ok    {name} ({secs:.0f} s)" + (f"; {len(left)} left in {folder}" if left else ""))
                continue
            if rc == 0:
                print(f"  {'skip' if args.allow_skips else 'SKIP'}  {name} ({secs:.0f} s): " + "; ".join(skips)[:300])
                if not args.allow_skips:
                    failed.append(name)
                continue
            failed.append(name)
            print(f"  FAIL  {name} ({rc}, {secs:.0f} s)")
            tail = log.read_bytes().decode("utf-8", "replace").splitlines()[-8:]
            for line in tail:
                print("        " + line[:200])
            print(f"        its temp folder is kept: {folder}")
    stalls.close()
    if reran:
        print(f"{len(reran)} run again after this machine stood still (read their first logs): " + " ".join(reran))
    if no_sdk:
        print(f"{len(no_sdk)} not run, no Android SDK here (run them where there is one): " +
              " ".join(t.stem for t in no_sdk))
    unseen = f"; no screen since {stalls.screen.missing}, the games after it drew off screen" if stalls.screen.missing else ""
    print(f"{len(tests) - len(failed)} passed, {len(failed)} failed" + (": " + " ".join(failed) if failed else "") + unseen)
    return min(len(failed), 100)


if __name__ == "__main__":
    sys.exit(main())
