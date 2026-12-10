"""The watch companion's two threads (port/src/gevr_companion.c), release review finding 14.

The game's thread and the LAN thread (compWorker: its standby state, the music's parts)
both number packets (compHeader's s_seq) and both post to the platform
(s_platformHasWatch). Unsynchronized, the count lost steps: two packets with one number.

1. compHeader is compiled as written (the file included, its test half) and called
   from two threads at once, 400,000 times each: every number is given once, so the
   count ends where the calls say.
2. The rest, read from the source: the platform flag is atomic as well; no
   inet_ntoa (one shared buffer for the process) in the LAN thread's status; the
   Apple half's dns_sd waits poll the service's socket (select's FD_SET writes past
   an fd_set for an fd of FD_SETSIZE or more, or -1). That half needs Apple's dns_sd
   and is not built here.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'port/src/gevr_companion.c'
FAKE_SDL = re.search(r"FAKE_SDL = r'''(.*?)'''", (ROOT / 'port/tests/test_livesplit.py').read_text(encoding='utf-8'),
                     re.S).group(1)

HARNESS = r'''
#include "SDL.h"
#include "gevr_companion.h"
int VrWatchCompanion = 0;
int gevrCompanionGather(GevrCompanionState *s, GevrCompanionObjectives *o,
                        GevrCompanionInventory *inv, GevrCompanionBriefing *b, GevrCompanionScores *sc)
{ (void)s; (void)o; (void)inv; (void)b; (void)sc; return 0; }
#include "gevr_companion.c"

#define CALLS 400000
static volatile int s_go;
static int numberer(void *arg)
{
    GevrCompanionHeader h;
    (void)arg;
    while (!s_go) {}
    for (int i = 0; i < CALLS; i++)
        compHeader(&h, GEVR_COMP_STATE);
    return 0;
}
int main(void)
{
    pthread_t a, b;
    struct fake_sdl_start *sa = malloc(sizeof(*sa)), *sb = malloc(sizeof(*sb));
    sa->fn = numberer; sa->arg = NULL;
    sb->fn = numberer; sb->arg = NULL;
    pthread_create(&a, NULL, fake_sdl_run, sa);
    pthread_create(&b, NULL, fake_sdl_run, sb);
    s_go = 1;
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    printf("seq %u want %u\n", (unsigned)s_seq, (unsigned)((2u * CALLS) & 0xFFFFu));
    return (unsigned)s_seq == ((2u * CALLS) & 0xFFFFu) ? 0 : 1;
}
'''


def main():
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    src = SOURCE.read_text(encoding='utf-8')
    with tempfile.TemporaryDirectory(prefix='gevr-companion-threads-') as tmp:
        work = Path(tmp)
        (work / 'SDL.h').write_bytes(FAKE_SDL.encode('utf-8'))
        (work / 'harness.c').write_bytes(HARNESS.encode('utf-8'))
        exe = work / ('harness.exe' if sys.platform == 'win32' else 'harness')
        args = [shutil.which('gcc') or 'gcc', '-std=gnu11', '-O1', '-pthread', '-Wno-unused-function',
                '-I', str(work), '-I', str(ROOT / 'port/include'), '-I', str(SOURCE.parent),
                '-DGEVR_COMPANION_TEST_RELAY_PORT=1', '-DGEVR_COMPANION_TEST_MDNS_PORT=2',
                str(work / 'harness.c'), '-o', str(exe)]
        if sys.platform == 'win32':
            args += ['-lws2_32']
        build = subprocess.run(args, capture_output=True, text=True)
        if build.returncode:
            print('FAIL: build\n' + build.stderr[-4000:])
            return 1
        run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        check('1. two threads numbering packets give every number once', run.returncode == 0, run.stdout.strip())

    check('2. the platform flag is atomic too', re.search(r'static _Atomic int s_platformHasWatch;', src) is not None)
    check('2. no inet_ntoa (its buffer is the process\'s, the LAN thread\'s status used it)', 'inet_ntoa(' not in src)
    apple = re.search(r'#if defined\(__APPLE__\) && !defined\(GEVR_COMPANION_TEST_RELAY_PORT\)\n/\* dns_sd:(.*?)\n#else\n',
                      src, re.S)
    check('2. the Apple dns_sd waits poll their socket, no FD_SET',
          apple is not None and 'FD_SET(' not in apple.group(1) and apple.group(1).count('poll(&p, 1, 100)') == 2
          and apple.group(1).count('if (p.fd < 0)') == 2)
    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
