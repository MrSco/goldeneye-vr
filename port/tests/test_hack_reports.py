# gevr_run_tests: hosts on the game's port
"""Imported community ROM hacks: no crash reports, and a hack that hits unsupported data
goes back to GoldenEye (gevr_modpack.h), played on the hidden, muted PC build.

The owner's policy (2026-12-18): the hacks the game ships support for (GoldenEye, XBLA,
Goldfinger 64, TND64, Mario, Mirror, GE-X, the Community Edition) report as before; a ROM
hack the player imported (a patch, a cartridge or a pack ZIP: a GEVR_MOD_ROM pack) sends
nothing, and the player is asked for a GitHub issue instead.

  a. a "hack data: " line in an imported hack's run: the run ends once (a second line in
     the same frame changes nothing), the campaign is GoldenEye from the next start, saved,
     and the next start (the game's own restart) says why, once, then never again;
  b. a crash in an imported hack's run: nothing sent or offered; the next start plays
     GoldenEye and says why, once;
  c. a crash in GoldenEye, and in a built-in campaign (Mirror): the report is offered as
     before, and Send posts it, marked as no community hack;
  d. a "hack data: " line in GoldenEye and in a built-in campaign: nothing happens;
  e. online co-op on the host's imported hack: the host's line ends the party's session
     and each copy says why once; a guest's own line takes only the guest out
     (tools/gevr_coop_playtest.py --scenario hackhost / hackguest);
  f. one real fallback site (gfx_sp_vertex: 200 vertices into the 128-vertex buffer,
     gevr_crashtest.txt "v"; owner 2026-12-19, system.h sysFatalUnlessHack): GoldenEye and
     a built-in campaign (Mario Characters) stop with v0.6.4's fatal, and the next start
     offers the crash report and Send posts it; the imported hack's run logs a "hack data:"
     line instead, ends once and goes back to GoldenEye, with nothing offered or sent.

The hack is Enemy Xenias (GEVR_XENIAS_PATCH, else the shared test assets' zip), imported by
the game's own importer (romimport_pack_native.c, as test_romimport_pack.py). Reports go to
a local server here; nothing goes online (GEVR_TEST_LOOPBACK).
"""
import hashlib
import http.server
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_split_playtest import find_build, find_rom
from test_boot_straight import EXE
import test_romcampaign

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import gevr_romhack as rh   # noqa: E402

ASSETS = Path(os.environ.get('USERPROFILE', '~')) / 'OneDrive' / 'GoldenEyeVR'
NOTICE = 'notice: a community ROM hack stopped'
OFFER = 'notice: crash report offer'


def find_asset(var, name):
    for p in (os.environ.get(var), ASSETS / name):
        if p and Path(p).is_file():
            return Path(p)
    return None


class Reports(http.server.BaseHTTPRequestHandler):
    """the report endpoint: every POST kept (path, JSON body)"""
    posts = []

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        try:
            Reports.posts.append((self.path, json.loads(body)))
        except ValueError:
            Reports.posts.append((self.path, {'raw': body[:200].decode('latin-1')}))
        out = b'{"ok":true,"id":"test0001"}'
        self.send_response(201)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def log_message(self, *a):
        pass


def build_pack(rom, patch_path, work):
    """Enemy Xenias, imported as the game imports a patch: its rom-<hash> pack folder"""
    exe = test_romcampaign.build("port/tests/romimport_pack_native.c",
                                 extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c",
                                        "port/vr/miniz/miniz.c", "port/tests/rompack_stubs.c",
                                        "port/src/gevr_romhack.c", "port/src/gevr_rommeasure.c"),
                                 defines=("GEVR_TEST_ROMPACK=1",))
    root = work / 'import'
    root.mkdir(parents=True)
    base, _ = rh.normalise_rom_order(Path(rom).read_bytes())
    patch, name = rh.read_patch(str(patch_path))
    target, _, _ = rh.apply_patch_bytes(base, patch, label=name)
    (root / 'ge.z64').write_bytes(base)
    (root / 'patch.xdelta').write_bytes(patch)
    subprocess.run([str(exe), 'patch.xdelta'], cwd=root, check=True, capture_output=True)
    shutil.rmtree(exe.parent, ignore_errors=True)
    folder = root / '$S/texture-packs/mods' / ('rom-' + hashlib.sha256(target).hexdigest()[:28])
    assert (folder / 'mod.json').is_file(), f'no pack at {folder}'
    return folder


class Game:
    """one copy of the game in its own folder, started again and again with new scripts"""

    def __init__(self, build, rom, folder, reports_url, ini='[VR]\nFrameRate=60\n', pack=None, hack_rom=None):
        self.dir = Path(folder)
        (self.dir / 'data').mkdir(parents=True)
        shutil.copy2(build / EXE, self.dir / EXE)
        for dll in build.glob('*.dll'):
            shutil.copy2(dll, self.dir / dll.name)
        shutil.copy2(rom, self.dir / 'data' / 'ge.z64')
        if hack_rom:
            shutil.copy2(hack_rom[1], self.dir / hack_rom[0])
        if pack:
            shutil.copytree(pack, self.dir / 'texture-packs' / 'mods' / pack.name)
            ini += f'Campaign=0\nCampaignMod={pack.name}\n'
        (self.dir / 'goldeneye.ini').write_text('[Video]\nDefaultWidth=640\nDefaultHeight=360\nDefaultFullscreen=0\n')
        (self.dir / 'goldeneye-vr.ini').write_text(ini)
        self.env = dict(os.environ, GEVR_TEST_LOOPBACK='1', SDL_AUDIODRIVER='dummy')   # hidden and muted
        for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL'):
            self.env[k] = 'http://127.0.0.1:9'
        self.env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
        self.env['GEVR_REPORTS_URL'] = reports_url
        self.runs = 0

    def write(self, name, text):
        (self.dir / name).write_text(text)

    def run(self, script):
        """one start, to its end; then any restart it made of itself, to its end"""
        self.runs += 1
        (self.dir / 'script.txt').write_text(script)
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        with open(self.dir / f'out{self.runs}.txt', 'wb') as out:
            try:
                code = subprocess.run([str(self.dir / EXE), '--portable', '--hidden', '--input-script', 'script.txt'],
                                      cwd=self.dir, env=self.env, stdout=out, stderr=subprocess.STDOUT,
                                      creationflags=flags, timeout=120).returncode
            except subprocess.TimeoutExpired:
                code = 'timeout'
        end = time.time() + 90
        while self.running() and time.time() < end:
            time.sleep(1)
        self.kill()
        return code

    def pids(self):
        """Linux: the copies running from this folder (each process's /proc/<pid>/exe)"""
        inside = os.path.realpath(self.dir) + os.sep
        found = []
        for pid in filter(str.isdigit, os.listdir('/proc')):
            try:
                if os.path.realpath(f'/proc/{pid}/exe').startswith(inside):
                    found.append(int(pid))
            except OSError:
                pass   # gone already, or not ours to read
        return found

    def running(self):
        if os.name != 'nt':
            return bool(self.pids())
        r = subprocess.run(['powershell', '-NoProfile', '-Command',
                            f"@(Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like '{self.dir}\\*' }}).Count"],
                           capture_output=True, text=True)
        return r.stdout.strip() not in ('', '0')

    def kill(self):
        if os.name != 'nt':
            for pid in self.pids():
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
            return
        if os.name == 'nt':
            subprocess.run(['powershell', '-NoProfile', '-Command',
                            f"Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like '{self.dir}\\*' }} | "
                            "ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"], capture_output=True)

    def read(self, name):
        p = self.dir / name
        for attempt in range(20):
            try:
                return p.read_text(errors='replace') if p.exists() else ''
            except PermissionError:
                time.sleep(0.1)
        return ''

    def vr_log(self):
        """vr_debug.txt (vr_log, appended by every run), taken and emptied"""
        text = self.read('vr_debug.txt')
        (self.dir / 'vr_debug.txt').unlink(missing_ok=True)
        return text

    def campaign(self):
        ini = self.read('goldeneye-vr.ini')
        c = re.search(r'^Campaign=(.*)$', ini, re.M)
        m = re.search(r'^CampaignMod=(.*)$', ini, re.M)
        return (c.group(1).strip() if c else ''), (m.group(1).strip() if m else '')


SHOT = '8500 shot {name}\n10500 quit\n'
QUIET = '6000 quit\n'
# the hack notice (a.): its Save debug report (165, 217 in the 640x360 window: the panel's
# 960-high canvas, the point word's units), clicked
SAVE = ('7500 shot hack_data_notice\n8000 point 440 579\n8300 point 447 583\n8800 click 80\n'
        '11000 shot hack_data_saved\n12500 quit\n')
CRASH = '6000 crash\n20000 quit\n'   # pc_testinput.c: a null write, the crash handler's record


def main():
    build, rom = find_build(), find_rom()
    xenias = find_asset('GEVR_XENIAS_PATCH', 'GE_Enemy_Xenias[johnnythunder].zip')
    mirror = find_asset('GEVR_MIRROR_ROM', 'mirror.z64')
    mario = find_asset('GEVR_MARIO_ROM', 'mario.z64')
    missing = [n for n, v in (('a PC build', build), ('the ROM', rom), ('Enemy Xenias', xenias),
                              ('the Mirror cartridge', mirror), ('the Mario cartridge', mario)) if not v]
    if missing:
        print('FAIL: needs ' + ', '.join(missing)
              + ' (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_XENIAS_PATCH, GEVR_MIRROR_ROM, GEVR_MARIO_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-hackrep-'))
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Reports)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f'http://127.0.0.1:{server.server_address[1]}/v1/reports'
    failed = []
    only = set(sys.argv[1:])

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def want(part):
        return not only or part in only

    pack = build_pack(rom, xenias, temp)
    print(f'pack {pack.name}', flush=True)

    # a. "hack data: " in an imported hack's run
    if want('a'):
        g = Game(build, rom, temp / 'hackdata', url, pack=pack)
        g.write('gevr_crashtest.txt', 'd')
        g.write('gevr_hackdata.txt', 'test: an unsupported thing\ntest: a second line in the same frame\n')
        posts = len(Reports.posts)
        g.run(SAVE)
        first, later, vr = g.read('gevr.prev.log'), g.read('gevr.log'), g.vr_log()
        check('a. the hack run is recorded as one (no reports)', 'mods: community ROM hack run: ' in first
              and pack.name in first)
        check('a. both lines logged, the run ended once', first.count('hack data: test:') == 2
              and len(re.findall(r'hack stop: .*unsupported hack data; ending the run', vr)) == 1,
              f"{first.count('hack data: test:')} lines, "
              f"{len(re.findall(r'hack stop: .*ending the', vr))} stops")
        check('a. GoldenEye from the next start, saved', g.campaign() == ('0', ''), str(g.campaign()))
        check('a. the restart plays GoldenEye', 'resume: restarted to title' in later
              and 'mods: community ROM hack run' not in later and 'mods: playing' not in later)
        check('a. the next start says why, once', vr.count(NOTICE) == 1 and 'stopped last run (data)' in vr,
              f'{vr.count(NOTICE)} shown')
        check('a. the screenshot of the message', (g.dir / 'shots' / 'hack_data_notice.bmp').is_file())
        check('a. the handoff files are used up', not (g.dir / 'gevr_hack_stopped.txt').exists()
              and not (g.dir / 'gevr_run_hack.txt').exists())
        saved = sorted((g.dir / 'debug-reports').glob('gevr-report-*.txt'))
        text = saved[0].read_text(errors='replace') if saved else ''
        check('a. Save debug report: the bundle saved, the hack named, the folder asked open',
              len(saved) == 1 and 'Community ROM hack' in text and pack.name in text
              and '=== previous game run ===' in text and 'hack help: would open file:///' in vr,
              f'{len(saved)} files')
        check('a. the screenshot of the saved report', (g.dir / 'shots' / 'hack_data_saved.bmp').is_file())
        check('a. nothing sent', len(Reports.posts) == posts)
        g.run(QUIET)
        vr = g.vr_log()
        check('a. never a loop: the start after says nothing', NOTICE not in vr and 'hack stop' not in vr
              and g.campaign() == ('0', ''))

    # b. a crash in an imported hack's run
    if want('b'):
        g = Game(build, rom, temp / 'hackcrash', url, pack=pack)
        posts = len(Reports.posts)
        code = g.run(CRASH)
        check('b. the hack run crashed', code not in (0, 'timeout') and (g.dir / 'gevr_crash.txt').exists(),
              f'exit {code}')
        g.vr_log()
        g.run(SHOT.format(name='hack_crash_notice'))
        log, vr = g.read('gevr.log'), g.vr_log()
        check('b. the reporter keeps it back', re.search(r'reports: the run from .* community ROM hack .*not sent', log)
              is not None)
        check('b. nothing offered or sent', OFFER not in vr and len(Reports.posts) == posts,
              f'{len(Reports.posts) - posts} posts')
        check('b. the next start plays GoldenEye, saved', g.campaign() == ('0', '') and 'mods: playing' not in log,
              str(g.campaign()))
        check('b. it says why, once', vr.count(NOTICE) == 1 and 'stopped last run (crash)' in vr, f'{vr.count(NOTICE)} shown')
        check('b. the screenshot of the message', (g.dir / 'shots' / 'hack_crash_notice.bmp').is_file())
        g.run(QUIET)
        vr = g.vr_log()
        check('b. never a loop: the start after says nothing', NOTICE not in vr and OFFER not in vr)

    # c. GoldenEye's and a built-in campaign's crashes: offered and sent as before
    for part, name, kwargs in (('c', 'GoldenEye', {}), ('c', 'Mirror', {'hack_rom': ('mirror.z64', mirror),
                                                                          'ini': '[VR]\nFrameRate=60\nCampaign=3\n'})):
        if not want(part):
            continue
        g = Game(build, rom, temp / ('crash-' + name), url, **kwargs)
        code = g.run(CRASH)
        first = g.read('gevr.log')
        check(f'c. {name}: crashed, not recorded as a hack', code not in (0, 'timeout')
              and 'community ROM hack run' not in first and not (g.dir / 'gevr_run_hack.txt').exists(), f'exit {code}')
        g.vr_log()
        posts = len(Reports.posts)
        g.run(SEND_SCRIPT.format(name='offer_' + name))
        vr, log = g.vr_log(), g.read('gevr.log')
        sent = Reports.posts[posts:]
        check(f'c. {name}: the crash report offered', vr.count(OFFER) == 1 and NOTICE not in vr)
        check(f'c. {name}: Send posts it, as no community hack', len(sent) == 1 and sent[0][1].get('kind') == 'crash'
              and sent[0][1].get('community_hack') == '', f'{len(sent)} posts'
              + (f", kind {sent[0][1].get('kind')}, community_hack {sent[0][1].get('community_hack')!r}" if sent else ''))
        check(f'c. {name}: the campaign kept', g.campaign()[0] == ('3' if name == 'Mirror' else g.campaign()[0]))

    # d. "hack data: " in GoldenEye and in a built-in campaign: nothing
    for name, kwargs in (('GoldenEye', {}), ('Mirror', {'hack_rom': ('mirror.z64', mirror),
                                                        'ini': '[VR]\nFrameRate=60\nCampaign=3\n'})):
        if not want('d'):
            continue
        g = Game(build, rom, temp / ('data-' + name), url, **kwargs)
        g.write('gevr_crashtest.txt', 'd')
        g.write('gevr_hackdata.txt', 'test: an unsupported thing\n')
        code = g.run('9000 quit\n')
        log, vr = g.read('gevr.log'), g.vr_log()
        check(f'd. {name}: the line logged, nothing else happens', 'hack data: test:' in log and 'hack stop' not in vr
              and NOTICE not in vr and 'resume: restarted' not in vr and code == 0
              and not (g.dir / 'gevr_hack_stopped.txt').exists(), f'exit {code}')

    # e. online co-op on the host's imported hack
    for scenario in ('hackhost', 'hackguest'):
        if not want('e'):
            continue
        r = subprocess.run([sys.executable, str(ROOT / 'tools' / 'gevr_coop_playtest.py'), str(build), '--rom', str(rom),
                            '--rom-pack', str(pack), '--scenario', scenario, '--work', str(temp / scenario), '--keep'],
                           env=dict(os.environ, SDL_AUDIODRIVER='dummy'), capture_output=True, text=True, timeout=900)
        for line in r.stdout.splitlines():
            if line.startswith(('PASS', 'FAIL')):
                print(f'   {scenario}: {line}')
        check(f'e. co-op, {scenario}: every check passed', r.returncode == 0, f'exit {r.returncode}')

    # f. a real fallback site: fatal and reported in GoldenEye and a built-in campaign,
    # the hack-data quit (no report) in an imported hack's run
    vertex_fatal = 'FATAL: a display list loads 200 vertices at 0; the vertex buffer holds 128'
    for name, kwargs in (('GoldenEye', {}), ('Mario', {'hack_rom': ('mario.z64', mario),
                                                       'ini': '[VR]\nFrameRate=60\nCampaign=4\n'})):
        if not want('f'):
            continue
        g = Game(build, rom, temp / ('vertex-' + name), url, **kwargs)
        g.write('gevr_crashtest.txt', 'v')
        code = g.run('20000 quit\n')
        first = g.read('gevr.log')
        check(f'f. {name}: the vertex load stops the game with the v0.6.4 fatal',
              code not in (0, 'timeout') and 'crashdl: vertex test' in first and vertex_fatal in first
              and 'hack data: a display list loads' not in first, f'exit {code}')
        check(f'f. {name}: not a hack run, the campaign kept', 'community ROM hack run' not in first
              and not (g.dir / 'gevr_run_hack.txt').exists()
              and g.campaign()[0] == ('4' if name == 'Mario' else g.campaign()[0]), str(g.campaign()))
        if name == 'Mario':
            check('f. Mario: the campaign was playing', 'rom: loaded mario.z64' in first and 'not installed' not in first)
        g.vr_log()
        posts = len(Reports.posts)
        g.run(SEND_SCRIPT.format(name='vertex_offer_' + name))
        vr = g.vr_log()
        sent = Reports.posts[posts:]
        check(f'f. {name}: the crash report offered', vr.count(OFFER) == 1 and NOTICE not in vr)
        check(f'f. {name}: Send posts it, as no community hack', len(sent) == 1 and sent[0][1].get('kind') == 'crash'
              and sent[0][1].get('community_hack') == '', f'{len(sent)} posts'
              + (f", kind {sent[0][1].get('kind')}, community_hack {sent[0][1].get('community_hack')!r}" if sent else ''))
    if want('f'):
        g = Game(build, rom, temp / 'vertex-hack', url, pack=pack)
        g.write('gevr_crashtest.txt', 'v')
        posts = len(Reports.posts)
        g.run(QUIET.replace('6000', '12000'))
        first, vr = g.read('gevr.prev.log'), g.vr_log()
        check('f. the hack: the same load logs hack data, no fatal', 'crashdl: vertex test' in first
              and 'hack data: a display list loads 200 vertices at 0' in first and 'FATAL:' not in first)
        check('f. the hack: the run ended once, back to GoldenEye',
              len(re.findall(r'hack stop: .*unsupported hack data; ending the run', vr)) == 1
              and g.campaign() == ('0', ''), f"{len(re.findall(r'hack stop: ', vr))} stops, {g.campaign()}")
        check('f. the hack: nothing offered or sent, no crash record', OFFER not in vr and len(Reports.posts) == posts
              and not (g.dir / 'gevr_crash.txt').exists(), f'{len(Reports.posts) - posts} posts')

    server.shutdown()
    keep = os.environ.get('GEVR_HACKREP_SHOTS')   # the messages' screenshots, kept for a review
    if keep:
        Path(keep).mkdir(parents=True, exist_ok=True)
        for shot in temp.rglob('shots/*.bmp'):
            shutil.copy2(shot, Path(keep) / f'{shot.parent.parent.name}-{shot.name}')
    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: imported hacks send nothing and go back to GoldenEye; GoldenEye and built-in '
          'campaigns stop and report as before')
    return 1 if failed else 0


# the crash report's notice at the title (vr_menus.cpp gevrReportPage): its Send (230, 156 in
# the 640x360 window, the panel's 960-high canvas over it: the point word's units), clicked
SEND_SCRIPT = '7500 shot {name}\n8000 point 613 416\n8300 point 620 420\n8800 click 80\n14000 quit\n'


if __name__ == '__main__':
    sys.exit(main())
