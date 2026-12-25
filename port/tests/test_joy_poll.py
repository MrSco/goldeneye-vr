"""Stage loads must not switch the controller poll off for good (#374).

boss.c checks the controllers' status before every stage load
(joyCheckStatusThreadSafe). On the N64 that pauses the controller thread's
poll with a disable and an enable request; the port has no such thread, and
joyPoll answered the two requests on later calls. A second load after
exactly one poll lost its enable request (the queues hold one message), so
no pad, key or button was read again until the game was restarted.

The fixture runs the production joyCheckStatusThreadSafe, the head of the
production joyPoll and the port's message queues over every small pattern
of loads and polls.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]


def main():
    joy = (ROOT / 'src/joy.c').read_text()
    ultra = (ROOT / 'port/src/libultra.c').read_text()
    poll = block(joy, 'void joyPoll(void)')
    marker = '    // Poll controller input from SI'
    assert marker in poll
    head = poll[:poll.index(marker)]
    # the head keeps the requests and the disable count's early return
    assert 'g_ContPollDisableCount++' in head and 'g_ContPollDisableCount--' in head
    assert 'if (g_ContPollDisableCount)' in head
    # a stage load is where the status check runs
    boss = (ROOT / 'src/boss.c').read_text()
    assert 'joyCheckStatusThreadSafe();\n        lvlStageLoad(g_StageNum);' in boss.replace('\r\n', '\n')
    # an online seat nobody sits in has no pad: its reading then changes as somebody joins, and
    # joyPoll checks the pads that poll, not at its 120th (#443: a newcomer's presses were lost)
    seats = block((ROOT / 'port/src/input.c').read_text(), 's32 inputReadController(s32 idx, OSContPad *npad)')
    empty = block(seats[seats.index('if (netIsActive() && !inMenus && !isLocalOnline) {'):], 'if (netIsActive()')
    remote = block(empty, 'if (netIsRemotePlayerActive(idx))')
    assert 'return 0;' in remote and 'return 0;' not in empty.replace(remote, '') and 'return -1;' in empty
    parts = {
        'QUEUES': '\n'.join(block(ultra, sig) for sig in (
            's32 osSendMesg(OSMesgQueue *mq, OSMesg msg, s32 flag)',
            's32 osRecvMesg(OSMesgQueue *mq, OSMesg *msg, s32 flag)')),
        'CHECK': block(joy, 'void joyCheckStatusThreadSafe(void)'),
        'POLL': head,
    }
    fixture = (ROOT / 'port/tests/joy_poll_native.c').read_text()
    for name, code in parts.items():
        fixture = fixture.replace('/* INSERT_' + name + ' */', code)
    with tempfile.TemporaryDirectory(prefix='gevr-joy-poll-') as temp:
        source, exe = Path(temp) / 'joy.c', Path(temp) / 'joy'
        source.write_text(fixture)
        result = subprocess.run([shutil.which('gcc') or 'gcc', '-std=c11', '-O1', '-g', '-DGEVR=1',
                                 str(source), '-o', str(exe)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    main()
