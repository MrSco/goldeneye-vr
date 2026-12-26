"""The online engine's hold on a session (port/vr/vr_menus.cpp): whatever makes the
Online folder show a join under way (gevrOnlineJoining) is let go by one step,
gevrMpForgetSession, and every way a session ends comes through it: a disconnect,
Cancel, and a session stopped (a match left, a host migration given up). A migration
given up left the lobby's join id, and the folder stayed "joining" (found in review);
a cancelled address lookup still connected when it finished.

A join ends when its match begins, too (owner 2026-12-26: a guest whose host stopped
hosting took the party over, pressed B on mission select, and Hosting came up as
Joining, "Finding a connection to host...", with nothing reading B); and one that
cannot go on ends by itself, its page gone and why it ended on the page it began on.
Multiplayer's page lets go of a session once it is left (front.c gevrOnlineEntering).

Source checks, as the engine needs the whole launcher to run, and its own functions
compiled over a small fake of the net state; test_online_folder.py plays the cancels in
the game, and tools/gevr_coop_playtest.py --scenario hoststops (test_coop_host_leave.py)
the host stopping.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
src = (root / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')


def function(signature, text=None):
    text = text or src
    start = text.index(signature)
    end = text.index('{', start) + 1
    depth = 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[start:end]


# the engine's functions as they are, over a fake of what they read
ENGINE = r'''
#include <cstdio>
#include <cstdint>
#include <future>
#include <string>
#include <vector>
typedef uint32_t Uint32;
enum NetState { NET_STATE_OFFLINE, NET_STATE_HOSTING_LOBBY, NET_STATE_CONNECTING, NET_STATE_CLIENT_LOBBY, NET_STATE_INGAME, NET_STATE_MIGRATING };
struct NetMatchConfig { int mode; };
static NetState state; static bool host;
static NetMatchConfig config;
static NetState netGetState() { return state; }
static bool netIsActive() { return state != NET_STATE_OFFLINE; }
static bool netIsHost() { return host; }
static const NetMatchConfig *netGetMatchConfig() { return &config; }
static Uint32 SDL_GetTicks() { return 5000; }
static void vr_log(const char *, ...) {}
static struct { std::string hostedCode, onlineMessage, clientJoinId; std::vector<std::string> hostJoinIds;
                std::future<std::string> resolving; bool resolveWanted = false; } s_mp;
static bool s_onlineLookingUp, s_onlineStart, s_frontJoined;
static Uint32 s_joinBeganMs;
%s
#define CHECK(x) do { if (!(x)) { printf("line %%d: %%s\n", __LINE__, #x); return 1; } } while (0)
int main()
{
    /* a code's join: looked up, its id here, connecting, then in the match */
    s_onlineLookingUp = true;                     CHECK(gevrOnlineJoining());
    s_onlineLookingUp = false; s_mp.clientJoinId = "join1"; CHECK(gevrOnlineJoining());
    state = NET_STATE_CONNECTING;                 CHECK(gevrOnlineJoining() && s_joinBeganMs);
    state = NET_STATE_INGAME;
    CHECK(!gevrOnlineJoining());                  /* even before the engine's own step */
    s_onlineStart = true; gevrOnlineFrontStart();
    CHECK(s_frontJoined && s_mp.clientJoinId.empty() && !gevrOnlineJoining() && !s_joinBeganMs);
    /* the host goes: between hosts, then this one hosts: its Hosting page, no Joining */
    state = NET_STATE_MIGRATING;                  CHECK(!gevrOnlineJoining());
    state = NET_STATE_INGAME; host = true;        CHECK(!gevrOnlineJoining() && gevrOnlineInSession());
    /* out of the party: nothing of the join is left for the folder */
    state = NET_STATE_OFFLINE; host = false; gevrOnlineFrontStart();
    CHECK(!s_frontJoined && !gevrOnlineJoining());
    /* a server's address: connecting is the join, refused or timed out is none */
    state = NET_STATE_CONNECTING;                 CHECK(gevrOnlineJoining());
    state = NET_STATE_OFFLINE;                    CHECK(!gevrOnlineJoining());
    return 0;
}
'''

# net_core.c's netDisconnect as it is, over a fake socket
DISCONNECT = r'''
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define GEVR_MAX_PLAYERS 8
#define GEVR_MAX_LOCAL_PLAYERS 4
#define NET_LOG(...) ((void)0)
typedef struct { int id; } ENetPeer; typedef struct { int id; } ENetHost;
enum { NET_STATE_OFFLINE, NET_STATE_INGAME, NET_STATE_MIGRATING }; enum { NET_PHASE_WAITING };
%s
static ENetHost socket_; static ENetHost *s_host; static ENetPeer *s_server_peer, *s_client_peers[GEVR_MAX_PLAYERS];
static int s_state, s_phase, resets, sent, destroyed;
static int s_clock_sync[8], s_local_slots[GEVR_MAX_LOCAL_PLAYERS];
static void netPhotoResetAll(void) {} static void netClearHostHits(void) {} static void netVoiceReset(void) {}
static void netResetLobbyState(void) { resets++; }
static bool netPeerSeenBefore(int i, ENetPeer *p) { (void)i; (void)p; return false; }
static void enet_peer_disconnect_now(ENetPeer *p, int d) { (void)p; (void)d; sent++; }
static void enet_host_flush(ENetHost *h) { if (!h) destroyed = -99; }
static void enet_host_destroy(ENetHost *h) { destroyed += h ? 1 : -99; }
%s
#define CHECK(x) do { if (!(x)) { printf("line %%d: %%s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    ENetPeer peer;
    netDisconnect();   /* offline: nothing to leave */
    CHECK(s_state == NET_STATE_OFFLINE && !resets && !destroyed);
    s_state = NET_STATE_INGAME; s_host = &socket_; s_server_peer = &peer;
    netDisconnect();   /* a match: the goodbye, the socket closed */
    CHECK(s_state == NET_STATE_OFFLINE && !s_host && !s_server_peer && resets == 1 && sent == 1 && destroyed == 1);
    s_state = NET_STATE_MIGRATING; s_rejoining = true;
    netDisconnect();   /* between hosts, no socket: left all the same */
    CHECK(s_state == NET_STATE_OFFLINE && !s_rejoining && resets == 2 && sent == 1 && destroyed == 1);
    return 0;
}
'''


def compiled(name, text, compiler, std):
    cc = shutil.which(compiler) or shutil.which({'g++': 'c++', 'gcc': 'cc'}[compiler])
    if not cc:
        return False, f'no {compiler}'
    with tempfile.TemporaryDirectory(prefix='gevr-online-engine-') as temp:
        code, exe = Path(temp) / (name + ('.cpp' if compiler == 'g++' else '.c')), Path(temp) / (name + '.exe')
        code.write_text(text, encoding='utf-8')
        built = subprocess.run([cc, std, '-w', str(code), '-o', str(exe)] + (['-pthread'] if compiler == 'g++' else []),
                               capture_output=True, text=True)
        if built.returncode:
            return False, built.stderr[:600]
        ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        return ran.returncode == 0, ran.stdout.strip()


def main():
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(name)

    forget = function('static void gevrMpForgetSession()')
    joining = function('extern "C" int gevrOnlineJoining(void)')
    # every piece of the engine's own state the folder's "joining" reads (net state aside)
    state = set(re.findall(r'\bs_onlineLookingUp\b', joining)) | set(re.findall(r's_mp\.(\w+)', joining))
    state.discard('resolving')   # a lookup's future: counted only while resolveWanted, which is let go
    missing = [s for s in sorted(state)
               if not re.search(rf'(s_mp\.)?\b{s}\b\s*(=\s*false|\.clear\(\))', forget)]
    check('gevrMpForgetSession lets go of all gevrOnlineJoining reads', not missing and state, f'missing {missing}')
    check('a lookup counts as joining only while wanted', 's_mp.resolving.valid() && s_mp.resolveWanted' in joining)
    for name, sig in (('a disconnect', 'static void gevrMpDisconnect()'),
                      ('a session stopped (a match left, a migration given up)', 'extern "C" void gevrLobbySessionStopped(void)\n{')):
        check(f'{name}: the engine lets go', 'gevrMpForgetSession();' in function(sig))
    check('Cancel: a disconnect', 'gevrMpDisconnect();' in function('extern "C" void gevrOnlineCancel(void)'))
    tick = function('static void gevrJoinAddressTick()')
    wanted = tick.find('if (!s_mp.resolveWanted)')
    check('a lookup finished after a cancel joins nothing',
          0 <= wanted < tick.find('netConnect('), 'the resolveWanted check before netConnect')
    engine = '\n'.join(function(sig) for sig in (
        'extern "C" int gevrOnlineInSession(void)', 'extern "C" int gevrOnlineJoining(void)',
        'static void gevrOnlineFrontStart()'))
    check('a join is over once its match begins, and stays over when this machine hosts it',
          *compiled('engine', ENGINE % engine, 'g++', '-std=c++17'))

    core = (root / 'port/src/net/net_core.c').read_text(encoding='utf-8')
    leave = function('void netDisconnect(void) {', core)
    known = {'s_host', 's_server_peer', 's_client_peers', 's_state', 's_phase', 's_clock_sync', 's_local_slots'}
    flags = sorted(set(re.findall(r'\bs_\w+', leave)) - known)
    check('netDisconnect leaves a session between hosts with no socket',
          *compiled('disconnect', DISCONNECT % ('static long long ' + ', '.join(flags) + ';', leave), 'gcc', '-std=gnu11'))

    tick = function('static GevrOnlineShow gevrOnlineTick(bool &startMatch, bool romReady) {')
    refused, ended = tick.find('netTakeJoinRefusal()'), tick.find('} else if (joinEnded && !clientJoinId.empty() && netGetState() != NET_STATE_INGAME)')
    check("a join that cannot go on ends, after the host's own refusal is read",
          'joinEnded = netIceStatus(clientJoinId.c_str())' in tick and 0 < refused < ended
          and re.search(r'onlineMessage = joinEnded;\s*disconnect\(\);', tick[ended:]))

    front = (root / 'src/game/front.c').read_bytes().decode('utf-8', 'replace').replace('\r\n', '\n')
    menus = function('void menu_init(void)\n{', front)
    left = menus.find('if (current_menu != MENU_MP_OPTIONS) gevrOnlineEntering = FALSE;')
    check("Multiplayer's page lets go of a session once it is left, before an invite looks for the folder",
          0 < left < menus.find('gevrOnlineShowPending()'))
    print('FAIL' if failed else 'PASS: every way a session ends lets go of the online engine\'s join')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
