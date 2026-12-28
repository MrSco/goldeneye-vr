"""Host migration lobby commands and rejoin loop in port/vr/vr_menus.cpp, compiled natively.

Checks:
  1. gevrLobbyResumeCommand: mid-match migration (NET_PHASE_IN_PROGRESS) sends warmup
     with 1 player (never in_progress with 1 player, which the lobby service refuses with
     HTTP 400); pre-match lobby sends lobby with 1 player; warmup sends warmup with 1.
  2. gevrLobbyResumeCommand appends the host's transport: "both" on native GEVR_WEBRTC
     builds, "juice" on native builds without WebRTC, and "webrtc" on GEVR_WEB.
  3. gevrMigrationRejoinTick: clears rejoinId and stops ICE on netIceStatus failure,
     failed answer apply and unanswered offer timeout, so the retry loop issues a fresh
     join before the migration deadline; leaves an answered offer's ICE checks to ICE's
     own timeout; ignores stale answers and never tears down an active ENet connect.
  4. gevrMigrationRejoinTick sends |255 (no input class) for permanent or join-as
     spectators, matching gevrMpJoinCode so flat/browser spectators are not refused
     with HTTP 403 by a VR-only lobby during host migration.
  5. gevrMigrationRejoinTick: a guest whose own game stood still (netMigrationReturning), in a
     match joined by address, goes back to that host's address; in a lobby, to the same lobby.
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
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

typedef uint32_t Uint32;
#define JUICE_MAX_SDP_STRING_LEN 4096
#define GEVR_NET_VERSION 31
#define vr_log(...) ((void)0)

enum NetPhase { NET_PHASE_WAITING = 0, NET_PHASE_WARMUP = 1, NET_PHASE_IN_PROGRESS = 2 };
struct NetDiscoveredServer { char server_name[64]; char host_ip[64]; uint16_t port; };

static NetPhase g_phase = NET_PHASE_IN_PROGRESS;
static bool g_inLobby = false;
static int g_maxPlayers = 4;
static bool g_joinedViaInternet = true;
static bool g_wantsRejoin = false;
static bool g_connecting = false;
static int g_inputClass = 1;
static bool g_permSpectator = false;
static bool g_joinSpectator = false;
static std::deque<std::string> g_events;
static std::vector<std::string> g_commands;
static std::string g_activePeer;
static bool g_activeWebRtc = false;
static int g_iceStops = 0;
static bool g_sdpReady = false;
static const char *g_iceStatus = nullptr;
static bool g_applyAnswerOk = true;
static int g_applyAnswerCalls = 0;

static bool netInMatchLobby(void) { return g_inLobby; }
static NetPhase netGetPhase(void) { return g_phase; }
static const char *netGetLobbyCode(void) { return "MIGR4TE1"; }
static const char *netGetLobbyToken(void) { return "owner-tok"; }
static const char *netGetGameName(void) { return "Bond"; }
static int netGetMaxPlayers(void) { return g_maxPlayers; }
static std::string gevrLobbyName(void) { return "Bond"; }
static int gevrNetLocalInputClass(void) { return g_inputClass; }
static bool netLocalIsPermanentSpectator(void) { return g_permSpectator; }
static bool netGetJoinAsSpectator(void) { return g_joinSpectator; }
static bool netMigrationWantsRejoin(const char **oldIp) { if (oldIp) *oldIp = ""; return g_wantsRejoin; }
static bool netMigrationConnecting(void) { return g_connecting; }
static void netDiscoveryInit(void) {}
static int netDiscoveryGetServerCount(void) { return 0; }
static const NetDiscoveredServer *netDiscoveryGetServer(int) { return nullptr; }
static std::string g_connectedTo;
static bool netConnect(const char *ip, uint16_t port) { g_connectedTo = std::string(ip) + ":" + std::to_string(port); return true; }
static bool g_returning = false;
static bool netMigrationReturning(const char **ip, uint16_t *port) { if (g_returning) { *ip = "192.168.1.7"; *port = 27015; } return g_returning; }

static int g_hostAnswered = 0;
static void netMigrationHostAnswered(void) { g_hostAnswered++; }

static void gevrJavaCommand(const char *name, const char *arg)
{
    if (std::strcmp(name, "lobbyCommand") == 0) g_commands.push_back(arg);
}
static std::string gevrJavaString(const char *name)
{
    if (std::strcmp(name, "lobbyEvent") != 0 || g_events.empty()) return "";
    std::string e = g_events.front();
    g_events.pop_front();
    return e;
}
static std::vector<std::string> gevrSplitLobbyEvent(const std::string &raw)
{
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        size_t bar = raw.find('|', start);
        if (bar == std::string::npos) { out.push_back(raw.substr(start)); break; }
        out.push_back(raw.substr(start, bar - start));
        start = bar + 1;
    }
    return out;
}
static std::string gevrEncodeUrl64(const std::string &s) { return s; }
static std::string gevrDecodeUrl64(const std::string &s) { return s; }
static void netIceStop(void) { g_iceStops++; g_activePeer.clear(); g_iceStatus = nullptr; }
static bool netIceStartClient(const char *id, const char *, const char *)
{
    g_activePeer = id; g_activeWebRtc = false; g_iceStatus = nullptr; return true;
}
static bool netIceStartWebRtcClient(const char *id, const char *, const char *)
{
    g_activePeer = id; g_activeWebRtc = true; g_iceStatus = nullptr; return true;
}
static bool netIceTakeDescription(const char *id, char *out, size_t cap)
{
    if (!g_sdpReady || g_activePeer != id) return false;
    g_sdpReady = false;
    std::snprintf(out, cap, "v=0");
    return true;
}
static bool netIceApplyAnswer(const char *id, const char *)
{
    g_applyAnswerCalls++;
    return g_activePeer == id && g_applyAnswerOk;
}
static const char *netIceStatus(const char *id)
{
    if (g_activePeer != id) return "Internet connection ended";
    return g_iceStatus;
}

static std::string gevrInputClassField(void) { return "|" + std::to_string(gevrNetLocalInputClass()); }

%s

%s

%s

%s

%s

%s

static int countJoins(void)
{
    int n = 0;
    for (const auto &c : g_commands) if (c.rfind("join|", 0) == 0) n++;
    return n;
}

static void testRejoin(void)
{
    // 1. ICE failure clears rejoinId, stops ICE, and retries join after cooldown
    g_wantsRejoin = true;
    g_connecting = false;
    g_commands.clear();
    g_events.clear();
    g_iceStops = 0;
    gevrMigrationRejoinTick(10000);
    assert(countJoins() == 1);
    g_events.push_back("JOINED|j1|u|p|both|MIGR4TE1");
    g_sdpReady = true;
    gevrMigrationRejoinTick(10250);
    assert(g_activePeer == "j1" && !g_activeWebRtc);
    assert(g_commands.back() == "offer|v=0");
    // ICE fails at t=11000: rejoinId cleared and netIceStop called
    const int stopsBefore = g_iceStops;
    g_iceStatus = "Internet connection failed";
    gevrMigrationRejoinTick(11000);
    assert(g_iceStops == stopsBefore + 1 && g_activePeer.empty());
    assert(countJoins() == 1);   // respects 4s cooldown
    gevrMigrationRejoinTick(14000);
    assert(countJoins() == 2);   // retried automatically!

    // 2. Unanswered offer (e.g. browser host dropped juice SDP) times out at 8s and retries
    g_events.push_back("JOINED|j2|u|p|both|MIGR4TE1");
    g_sdpReady = true;
    gevrMigrationRejoinTick(14250);
    assert(g_activePeer == "j2");
    gevrMigrationRejoinTick(22000);   // 7750 ms after JOINED: still waiting
    assert(countJoins() == 2 && g_activePeer == "j2");
    gevrMigrationRejoinTick(22250);   // 8000 ms after JOINED: expired, stopped, retried at once
    assert(countJoins() == 3);

    // 3. Stale ANSWER for j1 ignored; valid ANSWER for j3 resets wait; active ENet connect stays alive
    g_events.push_back("JOINED|j3|u|p|webrtc|MIGR4TE1");
    gevrMigrationRejoinTick(22500);
    assert(g_activePeer == "j3" && g_activeWebRtc);
    g_applyAnswerCalls = 0;
    g_events.push_back("ANSWER|j1|old-sdp");
    gevrMigrationRejoinTick(25000);
    assert(g_applyAnswerCalls == 0 && g_activePeer == "j3");
    g_events.push_back("ANSWER|j3|good-sdp");
    gevrMigrationRejoinTick(28000);
    assert(g_applyAnswerCalls == 1 && g_activePeer == "j3");
    gevrMigrationRejoinTick(34000);   // 6s after answer (> 8s after JOINED): not prematurely cancelled
    assert(countJoins() == 3 && g_activePeer == "j3");
    g_connecting = true;
    gevrMigrationRejoinTick(45000);   // ENet connecting: never cancelled by rejoin timer
    assert(countJoins() == 3 && g_activePeer == "j3");

    // 4. Answered: ICE's checks (a TURN relay's can be slow) are not cut short; ICE's own
    // failure or timeout (netIceStatus) clears and retries
    g_wantsRejoin = false;
    gevrMigrationRejoinTick(46000);   // reset migration state
    g_wantsRejoin = true;
    g_connecting = false;
    g_commands.clear();
    gevrMigrationRejoinTick(50000);
    assert(countJoins() == 1);
    g_events.push_back("JOINED|j4|u|p|webrtc|MIGR4TE1");
    gevrMigrationRejoinTick(50250);
    g_events.push_back("ANSWER|j4|sdp");
    gevrMigrationRejoinTick(51000);
    gevrMigrationRejoinTick(59000);   // 8 s after the answer, ICE still checking: kept
    assert(countJoins() == 1 && g_activePeer == "j4");
    g_iceStatus = "Internet connection timed out";
    gevrMigrationRejoinTick(59001);   // ICE gave up: cleared and asked again
    assert(countJoins() == 2);

    // 5. Failed netIceApplyAnswer clears rejoinId and retries
    g_events.push_back("JOINED|j5|u|p|webrtc|MIGR4TE1");
    gevrMigrationRejoinTick(59250);
    g_applyAnswerOk = false;
    g_events.push_back("ANSWER|j5|bad-sdp");
    gevrMigrationRejoinTick(63500);
    assert(countJoins() == 3);
    g_applyAnswerOk = true;

    // 6. Spectator rejoin sends |255 (no input class) so VR-only lobbies allow flat/browser spectators
    g_wantsRejoin = false;
    gevrMigrationRejoinTick(64000);
    g_wantsRejoin = true;
    g_connecting = false;
    g_commands.clear();
    g_inputClass = 1;
    g_permSpectator = false;
    g_joinSpectator = false;
    gevrMigrationRejoinTick(70000);
    assert(g_commands.size() == 1 && g_commands[0] == "join|MIGR4TE1|31|1");

    g_wantsRejoin = false;
    gevrMigrationRejoinTick(71000);
    g_wantsRejoin = true;
    g_commands.clear();
    g_inputClass = 1;
    g_permSpectator = true;
    g_joinSpectator = false;
    gevrMigrationRejoinTick(76000);
    assert(g_commands.size() == 1 && g_commands[0] == "join|MIGR4TE1|31|255");

    g_wantsRejoin = false;
    gevrMigrationRejoinTick(77000);
    g_wantsRejoin = true;
    g_commands.clear();
    g_inputClass = 2;
    g_permSpectator = false;
    g_joinSpectator = true;
    gevrMigrationRejoinTick(82000);
    assert(g_commands.size() == 1 && g_commands[0] == "join|MIGR4TE1|31|255");

    // 7. This game stood still, the host did not: to its address again, every four seconds
    g_wantsRejoin = false;
    gevrMigrationRejoinTick(83000);
    g_wantsRejoin = g_returning = true;
    g_joinedViaInternet = false;
    g_commands.clear();
    gevrMigrationRejoinTick(90000);
    assert(g_connectedTo == "192.168.1.7:27015" && g_commands.empty());
    g_connectedTo.clear();
    gevrMigrationRejoinTick(93000);
    assert(g_connectedTo.empty());
    gevrMigrationRejoinTick(94000);
    assert(g_connectedTo == "192.168.1.7:27015");
    // and in a lobby to the lobby it was in, not to an address
    g_wantsRejoin = false;
    gevrMigrationRejoinTick(95000);
    g_wantsRejoin = g_joinedViaInternet = true;
    g_connectedTo.clear();
    gevrMigrationRejoinTick(100000);
    assert(g_connectedTo.empty() && countJoins() == 1);
    g_returning = false;
}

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

    testRejoin();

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
    check('gevrLobbyGameTick calls gevrMigrationRejoinTick',
          'gevrMigrationRejoinTick(now);' in MENUS)

    tmp = Path(tempfile.mkdtemp(prefix='gevr-lobby-mig-'))
    try:
        src = tmp / 'mig.cpp'
        code = FIXTURE % (
            extract_transport_block(MENUS),
            extract_fn(MENUS, 'static bool gevrIceStartClientFor(const std::vector<std::string> &f)'),
            extract_fn(MENUS, 'static const char *gevrLobbyPhaseName(int players)'),
            extract_fn(MENUS, 'static const char *gevrLobbyResumeTransport(void)'),
            extract_fn(MENUS, 'static std::string gevrLobbyResumeCommand(void)'),
            extract_fn(MENUS, 'static void gevrMigrationRejoinTick(Uint32 now)'),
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
            check(f'migration helpers compile ({label})', built.returncode == 0, built.stderr[-600:])
            if built.returncode == 0:
                ran = subprocess.run([str(exe)], capture_output=True, text=True)
                check(f'resume and rejoin pass ({label}, transport "{want}")',
                      ran.returncode == 0 and 'ok' in ran.stdout, (ran.stderr or ran.stdout)[-400:])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print('FAIL' if failed else 'PASS: host migration lobby commands and rejoin are valid')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
