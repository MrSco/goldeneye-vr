"""The Windows watchdog's stack dump can neither hang nor crash the game
(port/src/gevr_engine_shim.c gevrWinStackInit + gevrWinStackDump, compiled as written).

Release review finding 8: the dump walked the stalled game thread's stack while
the thread was suspended. RtlLookupFunctionEntry takes the process's function
table locks and calls a runtime's table callback; if the stalled thread holds
what they wait for, the watchdog waited for ever and never resumed the thread:
a stall that would have ended became a hang. And the leaf fallback read
*(ctx.Rsp) with only the stack's top checked: a stack pointer off the stack
faulted on the watchdog's thread.

Here a "game" thread loops in generated code, counting:
  lock    the thread holds a lock the unwind of its code needs (a function
          table callback for the generated code's range takes it; the stand-in
          for the loader lock): the thread runs on while the dump waits.
  badrsp  the thread's stack pointer is 0x10 (no table for the code, so the
          old walk read it as a leaf's return address): the dump says the
          pointer is off the stack and logs where the thread is, no fault.
          Windows on Arm's x64 translation faults (0xC0000005) when such a
          thread is only suspended and resumed, none of the dump's code run
          (tried first): there the dump is read with the thread left
          suspended, and its lines are what is checked.
  walk    a thread stopped in a C call chain three deep: the dump names the
          chain's functions, read from the copy.
Windows x64 only (elsewhere the watchdog's dump is a signal handler).
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define LOG_ERROR 1
static int s_mode;
static int s_resumes;   /* the dump's own calls, left out in mode 5 */
#define ResumeThread(h) (s_resumes++, s_mode == 5 ? 1 : ResumeThread(h))
static void sysLogPrintf(int level, const char *fmt, ...)
{
    va_list ap;
    (void)level;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}
/*SHIM*/

static CRITICAL_SECTION s_cs;
static volatile LONG64 s_count;
static volatile LONG s_ready;
static unsigned char *s_code;
/* s_mode: 0 lock, 1 badrsp, 2 walk, 3 badrsp only suspended and resumed, 5 badrsp never resumed */

static PRUNTIME_FUNCTION CALLBACK lockedTable(DWORD64 pc, PVOID context)
{
    (void)pc; (void)context;
    EnterCriticalSection(&s_cs);   /* the stalled thread holds it */
    LeaveCriticalSection(&s_cs);
    return NULL;
}

__attribute__((noinline)) void walkInner(void) { InterlockedExchange(&s_ready, 1); for (;;) InterlockedIncrement64(&s_count); }
__attribute__((noinline)) void walkMiddle(void) { walkInner(); __asm__ volatile(""); }
__attribute__((noinline)) void walkOuter(void) { walkMiddle(); __asm__ volatile(""); }

static DWORD WINAPI game(LPVOID arg)
{
    unsigned char *c = s_code;
    volatile LONG64 *count = &s_count;
    (void)arg;
    gevrWinStackInit();
    if (s_mode == 2) walkOuter();
    /* mov rax, &s_count; [mov rsp, 0x10;] loop: lock inc qword [rax]; jmp loop */
    *c++ = 0x48; *c++ = 0xB8; memcpy(c, &count, 8); c += 8;
    if (s_mode & 1) { static const unsigned char m[] = { 0x48, 0xC7, 0xC4, 0x10, 0, 0, 0 }; memcpy(c, m, sizeof(m)); c += sizeof(m); }
    *c++ = 0xF0; *c++ = 0x48; *c++ = 0xFF; *c++ = 0x00; *c++ = 0xEB; *c++ = 0xFA;
    FlushInstructionCache(GetCurrentProcess(), s_code, 64);
    if (s_mode == 0) EnterCriticalSection(&s_cs);
    InterlockedExchange(&s_ready, 1);
    ((void (*)(void))s_code)();
    return 0;
}

static DWORD WINAPI watchdog(LPVOID arg)
{
    (void)arg;
    if (s_mode == 3) { SuspendThread(gevrGameThreadWin); Sleep(20); ResumeThread(gevrGameThreadWin); return 0; }
    gevrWinStackDump();
    printf("dump done\n");
    fflush(stdout);
    return 0;
}

int main(int argc, char **argv)
{
    LONG64 a, b;
    s_mode = argc > 1 ? atoi(argv[1]) : 0;
    InitializeCriticalSection(&s_cs);
    s_code = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (s_mode == 0 && !RtlInstallFunctionTableCallback((DWORD64)(uintptr_t)s_code | 3, (DWORD64)(uintptr_t)s_code, 4096,
                                                        lockedTable, NULL, NULL)) {
        printf("no table callback\n");
        return 3;
    }
    printf("code at 0x%llx walkInner at 0x%llx walkMiddle at 0x%llx walkOuter at 0x%llx\n",
           (unsigned long long)(uintptr_t)s_code, (unsigned long long)(uintptr_t)walkInner,
           (unsigned long long)(uintptr_t)walkMiddle, (unsigned long long)(uintptr_t)walkOuter);
    fflush(stdout);
    CreateThread(NULL, 0, game, NULL, 0, NULL);
    while (!s_ready || !s_count) Sleep(1);   /* in its loop, the stack pointer set */
    Sleep(50);
    CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
    Sleep(500);
    a = s_count;
    Sleep(300);
    b = s_count;
    printf("resumed %d\n", s_resumes);
    printf("game thread %s\n", b > a ? "runs" : "stopped");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), b > a ? 0 : 1);
    return 0;
}
'''


def main():
    if sys.platform != 'win32':
        print('PASS: the Windows watchdog dump is Windows-only (elsewhere a signal handler)')
        return 0
    src = (ROOT / 'port/src/gevr_engine_shim.c').read_bytes().decode('utf-8').replace('\r\n', '\n')
    shim = re.search(r'static HANDLE gevrGameThreadWin;\n.*?\nstatic void gevrWinStackDump\(void\)\n\{.*?\n\}\n', src, re.S)
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('gevrWinStackInit and gevrWinStackDump are in gevr_engine_shim.c', shim is not None and
          'static void gevrWinStackInit(void)' in shim.group(0))
    check('the game thread sets up the dump with gevrWinStackInit', 'gevrWinStackInit();' in src)
    if failed:
        print('FAIL')
        return 1
    with tempfile.TemporaryDirectory(prefix='gevr-watchdog-walk-') as tmp:
        c = Path(tmp) / 'walk.c'
        exe = Path(tmp) / 'walk.exe'
        c.write_bytes(HARNESS.replace('/*SHIM*/', shim.group(0)).encode('utf-8'))
        build = subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O1', '-g', str(c), '-o', str(exe)],
                               capture_output=True, text=True)
        if build.returncode:
            print('FAIL: build\n' + build.stderr[-4000:])
            return 1

        def run(mode):
            try:
                r = subprocess.run([str(exe), str(mode)], capture_output=True, text=True, timeout=30)
                return r.returncode, r.stdout
            except subprocess.TimeoutExpired as e:
                return 'timeout', (e.stdout or b'').decode(errors='replace') if isinstance(e.stdout, bytes) else (e.stdout or '')

        code, out = run(0)
        print(out.strip())
        check('lock: the game thread runs on while the dump waits on a lock it holds',
              code == 0 and 'game thread runs' in out, f'exit {code}')

        alone, _ = run(3)   # can this Windows suspend and resume such a thread at all?
        translated = alone == 0xC0000005
        code, out = run(5 if translated else 1)
        print(out.strip())
        if translated:
            print('this Windows faults on suspend and resume alone: the dump is read with the thread left suspended')
            survives = code == 1 and 'dump done' in out and 'game thread stopped' in out and 'resumed 1\n' in out
        else:
            survives = alone == 0 and code == 0 and 'game thread runs' in out
        at = re.search(r'code at 0x([0-9a-f]+)', out)
        first = re.search(r'watchdog stack #0 0x([0-9a-f]+)', out)
        check('badrsp: a stack pointer off the stack is said, where the thread is logged, the game runs on, no fault',
              survives and 'is not on its stack' in out and bool(at) and bool(first)
              and 0 <= int(first.group(1), 16) - int(at.group(1), 16) < 64, f'exit {code}')

        code, out = run(2)
        print(out.strip())
        names = re.search(r'walkInner at 0x([0-9a-f]+) walkMiddle at 0x([0-9a-f]+) walkOuter at 0x([0-9a-f]+)', out)
        pcs = [int(x, 16) for x in re.findall(r'watchdog stack #\d+ 0x([0-9a-f]+)', out)]

        def within(addr, start):
            return 0 <= addr - start < 0x80

        ok = bool(names) and code == 0 and 'dump done' in out
        if ok:
            inner, middle, outer = (int(names.group(i), 16) for i in (1, 2, 3))
            ok = (any(within(p, inner) for p in pcs) and any(within(p, middle) for p in pcs)
                  and any(within(p, outer) for p in pcs))
        check('walk: the dump names the stopped chain, inner to outer', ok, f'exit {code}, {len(pcs)} lines')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
