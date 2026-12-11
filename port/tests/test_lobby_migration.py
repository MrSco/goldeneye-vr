"""Host migration lobby commands in port/vr/vr_menus.cpp, compiled natively against stubs.

Checks:
  1. gevrLobbyResumeCommand: mid-match migration (NET_PHASE_IN_PROGRESS) sends warmup
     with 1 player (never in_progress with 1 player, which the lobby service refuses with
     HTTP 400); pre-match lobby sends lobby with 1 player; warmup sends warmup with 1.
  2. gevrLobbyResumeCommand appends the host's transport: "both" on native GEVR_WEBRTC
     builds, "juice" on native builds without WebRTC, and "webrtc" on GEVR_WEB.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MENUS = (ROOT / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')


def extract_fn(text, signature):
    start = text.index(signature)
    opening = text.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


def extract_transport_block(text):
    start = text.index('#if defined(GEVR_WEBRTC) || defined(GEVR_WEB)')
    end = text.index('#endif', start) + len('#endif')
    return text[start:end]


FIXTURE = r'''
#include <cassert>
#include <cstdio>
#include <string>

enum NetPhase { NET_PHASE_WAITING = 0, NET_PHASE_WARMUP = 1, NET_PHASE_IN_PROGRESS = 2 };

static NetPhase g_phase = NET_PHASE_IN_PROGRESS;
static bool g_inLobby = false;
static int g_maxPlayers = 4;

static bool netInMatchLobby(void) { return g_inLobby; }
static NetPhase netGetPhase(void) { return g_phase; }
static const char *netGetLobbyCode(void) { return "MIGR4TE1"; }
static const char *netGetLobbyToken(void) { return "owner-tok"; }
static int netGetMaxPlayers(void) { return g_maxPlayers; }
static std::string gevrLobbyName(void) { return "Bond"; }

%s

%s

%s

%s

int main()
{
    const std::string want = WANT_TRANSPORT;
    // Mid-match migration: 1 live player must resume as warmup (never in_progress|1)
    g_phase = NET_PHASE_IN_PROGRESS;
    g_inLobby = false;
    std::string cmd = gevrLobbyResumeCommand();
    assert(cmd.find("|in_progress|1|") == std::string::npos);
    assert(cmd == "resume|MIGR4TE1|owner-tok|4|warmup|1|Bond|" + want);

    // Pre-match lobby migration: resumes as lobby|1
    g_inLobby = true;
    cmd = gevrLobbyResumeCommand();
    assert(cmd == "resume|MIGR4TE1|owner-tok|4|lobby|1|Bond|" + want);

    // Warmup migration: resumes as warmup|1
    g_inLobby = false;
    g_phase = NET_PHASE_WARMUP;
    cmd = gevrLobbyResumeCommand();
    assert(cmd == "resume|MIGR4TE1|owner-tok|4|warmup|1|Bond|" + want);

    std::puts("ok");
    return 0;
}
'''


def main():
    gxx = shutil.which('g++')
    if not gxx:
        print('FAIL: needs g++')
        return 1
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(label)

    check('gevrLobbyGameTick uses gevrLobbyResumeCommand on takeover',
          'gevrJavaCommand("lobbyCommand", gevrLobbyResumeCommand().c_str());' in MENUS)

    tmp = Path(tempfile.mkdtemp(prefix='gevr-lobby-mig-'))
    try:
        src = tmp / 'mig.cpp'
        code = FIXTURE % (
            extract_transport_block(MENUS),
            extract_fn(MENUS, 'static const char *gevrLobbyPhaseName(int players)'),
            extract_fn(MENUS, 'static const char *gevrLobbyResumeTransport(void)'),
            extract_fn(MENUS, 'static std::string gevrLobbyResumeCommand(void)'),
        )
        src.write_text(code, encoding='utf-8')
        for label, defs, want in (
            ('native WebRTC', ['-DGEVR_WEBRTC'], 'both'),
            ('native juice-only', [], 'juice'),
            ('browser', ['-DGEVR_WEB'], 'webrtc'),
        ):
            exe = tmp / f'mig_{want}.exe'
            built = subprocess.run([gxx, '-std=c++17', '-O1', *defs, f'-DWANT_TRANSPORT="{want}"',
                                    str(src), '-o', str(exe)], capture_output=True, text=True)
            check(f'resume command compiles ({label})', built.returncode == 0, built.stderr[-600:])
            if built.returncode == 0:
                ran = subprocess.run([str(exe)], capture_output=True, text=True)
                check(f'resume sends valid phase and transport "{want}" ({label})',
                      ran.returncode == 0 and 'ok' in ran.stdout, (ran.stderr or ran.stdout)[-400:])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print('FAIL' if failed else 'PASS: host migration lobby commands are valid')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
