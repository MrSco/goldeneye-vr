"""The dedicated server (GEVR_HEADLESS) leaves port/vr out but for a few files
(CMakeLists.txt): a function the server's sources call that only port/vr
defines leaves gevr-server unlinked, and the suite builds no server. The
launcher batch did it three times (gevrTitleInfoLine, gevrUnrankedAsk,
gevrUnrankedGo: stubbed in gevr_online.c's GEVR_HEADLESS block).

Each extern gevr*/vr* function declared in the server's sources must be
defined in them too, or be one of the calls below that a guard keeps out of
the server. A new one fails: stub it for the server, or guard the call and
add it here with the guard.
"""
import re
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
KEPT = {'port/vr/vr_settings.cpp', 'port/vr/vr_mr.cpp', 'port/vr/vr_settings_defaults.c', 'port/vr/vr_log.c'}
GUARDED = {
    'gevrLoadingBoot': 'main.c, non-headless graphics startup only',
    'gevrOnlinePractice': 'bondview2.c, the practice<N> test hook, not on the server',
    'gevrLauncherWebInit': 'main.c, GEVR_WEB only',
    'gevrLauncherWebStep': 'main.c, GEVR_WEB only',
    'gevrVrGripPose': 'bondview2.c, a headset path the server drops',
    'vr_configure_resolution': 'video.c, ANDROID only',
    'vr_exit_teardown': 'main.c, GEVR_PCVR only',
    'vr_restart_with_new_scale': 'video.c, ANDROID only',
}
DECL = re.compile(r'^\s*extern\s+(?:"C"\s+)?[\w\s\*]+?\b((?:gevr|vr)\w+)\s*\(', re.M)


def sources(globs):
    out = []
    for g in globs:
        out += repo_files(g)
    return out


def main():
    server = sources(['src/**/*.c', 'port/src/**/*.c', 'port/src/**/*.cpp', 'port/server/*.c', 'port/server/*.cpp',
                      'port/flat/*.c', 'port/flat/*.cpp'])
    server += [ROOT / f for f in sorted(KEPT) if (ROOT / f).exists()]
    vr_only = [p for p in sources(['port/vr/*.c', 'port/vr/*.cpp']) if p.relative_to(ROOT).as_posix() not in KEPT]
    text = {p: p.read_text(encoding='utf-8', errors='replace') for p in server}
    vr_text = [p.read_text(encoding='utf-8', errors='replace') for p in vr_only]
    wanted = {}
    for p, t in text.items():
        for m in DECL.finditer(t):
            wanted.setdefault(m.group(1), p.relative_to(ROOT).as_posix())
    missing = []
    for name, where in sorted(wanted.items()):
        defn = re.compile(r'^(?:extern\s+"C"\s+)?(?:static\s+)?[A-Za-z_][\w\s\*]*?\b' + name + r'\s*\([^;]*\)\s*(?:\{|$)', re.M)
        if any(defn.search(t) for t in text.values()):
            continue
        if any(defn.search(t) for t in vr_text) and name not in GUARDED:
            missing.append(f'{name} (called in {where}) is defined only in port/vr, which gevr-server leaves out')
    stale = [n for n in GUARDED if n not in wanted]
    assert not missing, '\n'.join(missing)
    assert not stale, 'no longer called, take out of GUARDED: ' + ', '.join(stale)
    print(f'headless links: {len(wanted)} extern calls, all defined for the server or guarded ({len(GUARDED)})')


if __name__ == '__main__':
    main()
