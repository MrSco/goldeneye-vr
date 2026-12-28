"""The PC game's crash handler on Windows records a stack overflow too.

Reports #70 and #71 (v0.5.34, PC VR on SteamVR, 2026-12-08): runs that ended
with no FATAL line, no gevr_crash.txt and no trace, only the foreground
marker's "ended unexpectedly". Report #69 (ce009aee) showed one way that
happens: vr_passthrough_supported and vr_mr_backend called each other until
the stack ran out, on every runtime without Meta's passthrough layer (SteamVR
among them). On Windows the unhandled-exception filter then runs in what is
left of the stack, a page or so, and its own work (an 8 KB message on the
stack, DbgHelp's walk, the log) overflowed again: the process ended
with nothing written.

This builds port/src/crash.c as the Windows PC game does (GEVR_PC on _WIN32)
with the real pcCrashRecord from port/pc/pc_reports.cpp, and crashes it in
child processes:

- a null write (access violation): the record, the FATAL line, a trace;
- a stack overflow, on the game's thread and on another: the same, and the
  process still ends with the overflow's code (no message box from a
  thread with no stack).

Windows only (the Linux handler is test_crash_linux.py); elsewhere it says so
and passes.
"""
# gevr_run_tests: only on windows (the Windows crash handler; test_crash_linux.py is Linux's)
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ACCESS_VIOLATION = 0xC0000005
STACK_OVERFLOW = 0xC00000FD


def function(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


FIXTURE = r"""
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

void crashInit(void);
void pcCrashRecord(const char *summary, const char *trace);

/* system.c's log: its two line buffers on the stack, as the game's */
void sysLogPrintf(int level, const char *fmt, ...)
{
    char logmsg[2048];
    char line[2304];
    va_list ap;
    (void)level;
    va_start(ap, fmt);
    vsnprintf(logmsg, sizeof(logmsg), fmt, ap);
    va_end(ap);
    snprintf(line, sizeof(line), "%s\n", logmsg);
    fputs(line, stdout);
    fflush(stdout);
}

int sysLogIsOpen(void) { return 1; }

/* system.c's fatal error on the PC: the record, then the message box (here a
 * stack's worth of work standing in for it) and exit(1) */
void sysFatalError(const char *fmt, ...)
{
    volatile char box[16384];
    box[0] = 0;
    box[sizeof(box) - 1] = box[0];
    pcCrashRecord(fmt, "");
    puts("FATAL ERROR BOX");
    fflush(stdout);
    exit(1);
}

void pcReportStartup(void) { }
void gevrLogCrash(void) { }              /* gevr_log.c, vr_settings.cpp: test_background_files.py has them */
void gevrSavesAtCrash(int ms) { (void)ms; }
int gevrGfxCrashContext(const void *fault) { (void)fault; return 0; }

__attribute__((noinline)) static int deep(int n)
{
    volatile char pad[512];
    pad[0] = (char)n;
    return deep(n + 1) + pad[0];
}

static DWORD WINAPI overflowThread(LPVOID arg)
{
    (void)arg;
    return (DWORD)deep(0);
}

__attribute__((noinline)) void crashTestNullWrite(void)
{
    volatile int *volatile p = NULL;   /* a store the compiler must make */
    *p = 42;
}

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    crashInit();
    const char *mode = argc > 1 ? argv[1] : "segv";
    if (!strcmp(mode, "segv")) {
        crashTestNullWrite();
    } else if (!strcmp(mode, "overflow")) {
        return deep(0);
    } else if (!strcmp(mode, "overflow-thread")) {
        /* another thread's (SDL's, the network's): no stack set aside for it */
        HANDLE t = CreateThread(NULL, 256 * 1024, overflowThread, NULL, 0, NULL);
        WaitForSingleObject(t, INFINITE);
    }
    return 3;   /* not reached */
}
"""

RECORD = r"""
#include <atomic>
#include <string>
#include <cstdio>
#include <cstring>
namespace {
const char *const kCrashFile = "gevr_crash.txt";
std::atomic<bool> s_recorded{false};
long long wallMs() { return 1764000000000LL; }
FILE *openFile(const std::string &path, const char *mode) { return fopen(path.c_str(), mode); }
}
extern "C" {
/* RECORD_FUNCTION */
}
"""


def main():
    if sys.platform != "win32":
        print("test_crash_windows: skipped (the Windows handler; run it on Windows)")
        return
    cc = shutil.which("gcc")
    cxx = shutil.which("g++")
    assert cc and cxx, "no MinGW gcc/g++ on PATH"
    reports = (ROOT / "port/pc/pc_reports.cpp").read_text(encoding="utf-8")
    record = function(reports, "void pcCrashRecord(const char *summary, const char *trace)")

    with tempfile.TemporaryDirectory(prefix="gevr-crash-windows-") as temp:
        temp = Path(temp)
        (temp / "sdl").mkdir()
        (temp / "sdl" / "SDL.h").write_text("/* crash.c needs nothing of SDL */\n", encoding="utf-8")
        (temp / "fixture.c").write_text(FIXTURE, encoding="utf-8")
        (temp / "record.cpp").write_text(RECORD.replace("/* RECORD_FUNCTION */", record), encoding="utf-8")
        exe = temp / "crashtest.exe"
        common = ["-O1", "-g", "-DGEVR_PC=1", "-D_LANGUAGE_C=1", "-DPLATFORM_X86_64=1",
                  "-I" + str(temp / "sdl"), "-I" + str(ROOT / "include"), "-I" + str(ROOT / "port/include")]
        objs = []
        for src, compiler, extra in ((ROOT / "port/src/crash.c", cc, ["-std=gnu11"]),
                                      (temp / "fixture.c", cc, ["-std=gnu11"]),
                                      (temp / "record.cpp", cxx, ["-std=c++17"])):
            obj = temp / (src.stem + ".o")
            result = subprocess.run([compiler, *common, *extra, "-c", str(src), "-o", str(obj)],
                                    capture_output=True, text=True)
            assert result.returncode == 0, result.stderr
            objs.append(str(obj))
        result = subprocess.run([cxx, *objs, "-static", "-o", str(exe), "-ldbghelp", "-lpsapi"],
                                capture_output=True, text=True)
        assert result.returncode == 0, result.stderr

        cases = (("segv", ACCESS_VIOLATION, {1}),
                 ("overflow", STACK_OVERFLOW, {STACK_OVERFLOW}),
                 ("overflow-thread", STACK_OVERFLOW, {STACK_OVERFLOW}))
        for mode, code, endings in cases:
            work = temp / ("run-" + mode)
            work.mkdir()
            run = subprocess.run([str(exe), mode], cwd=work, capture_output=True, text=True, timeout=60)
            ended = run.returncode & 0xFFFFFFFF
            record_file = work / "gevr_crash.txt"
            assert record_file.exists(), "%s: no gevr_crash.txt (ended 0x%08x)\n%s%s" % (
                mode, ended, run.stdout, run.stderr)
            text = record_file.read_text(encoding="utf-8", errors="replace")
            first, _, trace = text.partition("\n")
            assert re.match(r"^1764000000000 EXCEPTION 0x%08x at " % code, first), "%s: record line %r" % (mode, first)
            assert "BACKTRACE:" in trace, "%s: trace\n%s" % (mode, trace)
            assert "FATAL: Crashed" in run.stdout and ("CODE=0x%08x" % code) in run.stdout, \
                "%s: no FATAL line in the log\n%s" % (mode, run.stdout)
            assert ended in endings, "%s: ended 0x%08x, not %s\n%s" % (
                mode, ended, " or ".join("0x%x" % e for e in endings), run.stdout)
            print("  ok   %s: ended 0x%08x, record %r, %d trace lines" % (mode, ended, first[:60], trace.count("\n")))
    print("test_crash_windows: passed")


if __name__ == "__main__":
    main()
