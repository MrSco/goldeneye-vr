#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <errno.h>
#include <sys/time.h>
#include <SDL.h>
#include <PR/ultratypes.h>
#include "gevr_modpack.h"
#include "gevr_fsreplace.h"
#include "gevr_log.h"
#include "platform.h"
#include "system.h"

#ifdef ANDROID
#include <android/log.h>
#include <fcntl.h>
#include <sys/stat.h>
extern const char *sysGetDataPath(void);
#define LOG_TAG "GoldenEye"
static s32 gevrLogIsOpen;
static size_t gevrLogSize;
#define GEVR_LOG_MAX (16 * 1024 * 1024)

static void gevrOpenLog(void)
{
    char current[1024], previous[1024];
    const char *data = sysGetDataPath();
    snprintf(current, sizeof(current), "%s/../gevr.log", data);
    snprintf(previous, sizeof(previous), "%s/../gevr.prev.log", data);
    rename(current, previous);
    const int fd = open(current, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    struct stat st;
    if (fd >= 0 && fstat(fd, &st) == 0) gevrLogSize = (size_t)st.st_size;
    FILE *f = fd >= 0 ? fdopen(fd, "ab") : NULL;
    gevrLogOpen(GEVR_LOG_MAIN, f);
    gevrLogIsOpen = f != NULL;
}
#endif

#if defined(GEVR_IOS) && !defined(GEVR_VISIONOS)
#include "../ios/ios_app.h"
#endif

#ifdef GEVR_PC
/* The Quest's gevr.log and gevr.prev.log, beside the exe: the crash report
 * (port/pc/pc_reports.cpp) sends the run before this one and this one. */
static s32 gevrLogIsOpen;
static size_t gevrLogSize;
#define GEVR_LOG_MAX (16 * 1024 * 1024)
void pcCrashRecord(const char *summary, const char *trace);   /* port/pc/pc_reports.cpp */

static void gevrOpenLog(void)
{
    /* gevr.log aside first: while another run still has it open (Windows
     * refuses the rename; the flat and VR exes share the folder), the older
     * gevr.prev.log stays instead of being deleted for nothing (report f0743b24) */
    remove("gevr.rot.log");
    if (rename("gevr.log", "gevr.rot.log") == 0) {
        gevrFileReplace("gevr.rot.log", "gevr.prev.log");   /* one step: a held prev.log keeps the rot.log */
    }
    FILE *f = fopen("gevr.log", "ab");
    gevrLogOpen(GEVR_LOG_MAIN, f);
    gevrLogIsOpen = f != NULL;
}

/* Before the game starts itself again (pc_launcher.cpp pcRestartSelf): the
 * new run can only rotate the log once this one has let go of it. */
void gevrLogClose(void)
{
    gevrLogIsOpen = 0;
    gevrLogCloseAll();
}
#endif

#ifdef PLATFORM_WIN32

#include <windows.h>

// on win32 we use waitable timers instead of nanosleep
typedef HANDLE WINAPI (*CREATEWAITABLETIMEREXAFN)(LPSECURITY_ATTRIBUTES, LPCSTR, DWORD, DWORD);
static HANDLE timer;
static CREATEWAITABLETIMEREXAFN pfnCreateWaitableTimerExA;

// winapi also provides a yield macro
#define DO_YIELD() YieldProcessor()

// ask system for high performance GPU, if any
__attribute__((dllexport)) u32 NvOptimusEnablement = 1;
__attribute__((dllexport)) u32 AmdPowerXpressRequestHighPerformance = 1;

#else

#include <unistd.h>

// figure out how to yield
#if defined(PLATFORM_X86) || defined(PLATFORM_X86_64)
// this should work even if the code is not built with SSE enabled, at least on gcc and clang,
// but if it doesn't we'll have to use  __builtin_ia32_pause() or something
#include <immintrin.h>
#define DO_YIELD() _mm_pause()
#elif defined(PLATFORM_ARM) && (defined(PLATFORM_64BIT) || PLATFORM_ARM == 7 || PLATFORM_ARM == 8)
// same as YieldProcessor() on ARM Windows
#define DO_YIELD() __asm__ volatile("dmb ishst\n\tyield":::"memory")
#else
// fuck it
#define DO_YIELD() do { } while (0)
#endif

#endif

#define LOG_FNAME "pd.log"
#define CRASHLOG_FNAME "pd.crash.log"
#define USEC_IN_SEC 1000000ULL

static u64 startTick = 0;
static char logPath[2048];

static s32 sysArgc;
static const char **sysArgv;

static inline void sysLogSetPath(const char *fname)
{
    // figure out where the log is and clear it
    // try working dir first
    snprintf(logPath, sizeof(logPath), "./%s", fname);
    FILE *f = fopen(logPath, "wb");
    if (!f) {
        // try home dir
        sysGetHomePath(logPath, sizeof(logPath) - 1);
        strncat(logPath, "/", sizeof(logPath) - 1);
        strncat(logPath, fname, sizeof(logPath) - 1);
        f = fopen(logPath, "wb");
    }
    if (f) {
        fclose(f);
        gevrLogOpenPath(GEVR_LOG_ARG, logPath);
    }
}

void sysInitArgs(s32 argc, const char **argv)
{
    sysArgc = argc;
    sysArgv = argv;
}

void sysInit(void)
{
    startTick = sysGetMicroseconds();

#if defined(ANDROID) || defined(GEVR_PC)
    gevrOpenLog();
#endif
    gevrLogStart();

    if (sysArgCheck("--log")) {
        sysLogSetPath(LOG_FNAME);
    }

#ifdef VERSION_HASH
    {
        // The per-build id (port/cmake/buildid.cmake), not the configure-time
        // VERSION_BRANCH/VERSION_HASH: those are cached with the build directory
        // and a v0.3.7 release once logged the feature branch it was configured on.
        extern const char gevrBuildId[], gevrBuildBranch[];
        sysLogPrintf(LOG_NOTE, "version: %s %s (" VERSION_TARGET ")", gevrBuildBranch, gevrBuildId);
    }
#endif

    char timestr[256];
    const time_t curtime = time(NULL);
    strftime(timestr, sizeof(timestr), "%d %b %Y %H:%M:%S", localtime(&curtime));
    sysLogPrintf(LOG_NOTE, "startup date: %s", timestr);

#ifdef PLATFORM_WIN32
    // this function is only present on Vista+, so try to import it from kernel32 by hand
	pfnCreateWaitableTimerExA = (CREATEWAITABLETIMEREXAFN)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateWaitableTimerExA");
	if (pfnCreateWaitableTimerExA) {
		// function exists, try to create a hires timer
		timer = pfnCreateWaitableTimerExA(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
	}
	if (!timer) {
		// no function or hires timers not supported, fallback to lower resolution timer
		sysLogPrintf(LOG_WARNING, "SYS: hires waitable timers not available");
		timer = CreateWaitableTimerA(NULL, FALSE, NULL);
	}
#endif
}

s32 sysArgCheck(const char *arg)
{
    for (s32 i = 1; i < sysArgc; ++i) {
        if (!strcasecmp(sysArgv[i], arg)) {
            return 1;
        }
    }
    return 0;
}

const char *sysArgGetString(const char *arg)
{
    for (s32 i = 1; i < sysArgc; ++i) {
        if (!strcasecmp(sysArgv[i], arg)) {
            if (i < sysArgc - 1) {
                return sysArgv[i + 1];
            }
        }
    }
    return NULL;
}

s32 sysArgGetInt(const char *arg, s32 defval)
{
    for (s32 i = 1; i < sysArgc; ++i) {
        if (!strcasecmp(sysArgv[i], arg)) {
            if (i < sysArgc - 1) {
                return strtol(sysArgv[i + 1], NULL, 0);
            }
        }
    }
    return defval;
}

/*
 * The monotonic clock, not the time of day: every user times something within
 * this run (net timeouts, the idle kick, the results deadline, shot ages). A
 * wall clock set forward (NTP, WSL syncing with Windows) aged them all at
 * once: the dedicated server's seat was kicked as idle for 5 minutes in the
 * first second of a match (P0, 2026-10-28).
 */
u64 sysGetMicroseconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ((u64)ts.tv_sec * USEC_IN_SEC + (u64)ts.tv_nsec / 1000) - startTick;
}

s32 sysLogIsOpen(void)
{
    return (logPath[0] != '\0');
}

void sysLogPrintf(s32 level, const char *fmt, ...)
{
    static const char *prefix[3] = {
            "", "WARNING: ", "ERROR: "
    };

    char logmsg[2048];

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logmsg, sizeof(logmsg), fmt, ap);
    va_end(ap);

    /* a community ROM hack's "hack data: " line ends its session (gevr_modpack.h) */
    gevrModLogLine(logmsg);
#if defined(GEVR_PC) && !defined(GEVR_WEB)
    /* a test script's "wait" lines (port/pc/pc_testinput.c) */
    extern void pcTestInputLogLine(const char *line);
    pcTestInputLogLine(logmsg);
#endif

#ifdef ANDROID
    int android_level = ANDROID_LOG_INFO;
    switch(level) {
        case LOG_WARNING: android_level = ANDROID_LOG_WARN; break;
        case LOG_ERROR: android_level = ANDROID_LOG_ERROR; break;
        default: android_level = ANDROID_LOG_INFO; break;
    }
    __android_log_print(android_level, LOG_TAG, "%s%s", prefix[level], logmsg);
    if (gevrLogIsOpen && gevrLogSize < GEVR_LOG_MAX) {
        char line[2304];
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        int len = snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d %s%s\n",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
            prefix[level], logmsg);
        if (len > 0) {
            size_t count = (size_t)len < sizeof(line) ? (size_t)len : sizeof(line) - 1;
            if (gevrLogSize + count <= GEVR_LOG_MAX) {
                gevrLogLine(GEVR_LOG_MAIN, line, count);
                gevrLogSize += count;
            }
        }
    }
#else
#ifdef GEVR_PC
    if (gevrLogIsOpen && gevrLogSize < GEVR_LOG_MAX) {
        char line[2304];
        time_t now = time(NULL);
        struct tm tm;
#ifdef _WIN32
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        const int len = snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d %s%s\n",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
            prefix[level], logmsg);
        if (len > 0) {
            const size_t count = (size_t)len < sizeof(line) ? (size_t)len : sizeof(line) - 1;
            gevrLogLine(GEVR_LOG_MAIN, line, count);
            gevrLogSize += count;
        }
    }
#endif
    if (logPath[0]) {
		char line[2304];
		const int len = snprintf(line, sizeof(line), "%s%s\n", prefix[level], logmsg);
		if (len > 0) gevrLogLine(GEVR_LOG_ARG, line, (size_t)len < sizeof(line) ? (size_t)len : sizeof(line) - 1);
	}

	FILE *fout = (level == LOG_NOTE) ? stdout : stderr;
	fprintf(fout, "%s%s\n", prefix[level], logmsg);
#endif
}

static void sysErrorExit(s32 recordCrash, const char *title, const char *fmt, va_list ap) __attribute__((noreturn));
static void sysErrorExit(s32 recordCrash, const char *title, const char *fmt, va_list ap)
{
    static s32 alreadyCrashed = 0;

    if (alreadyCrashed) {
        abort();
    }

    char errmsg[2048] = { 0 };

    alreadyCrashed = 1;

    vsnprintf(errmsg, sizeof(errmsg), fmt, ap);

    gevrLogCrash();   /* abort() below runs no exit handler */
    sysLogPrintf(LOG_ERROR, recordCrash ? "FATAL: %s" : "%s", errmsg);

    fflush(stdout);
    fflush(stderr);

#ifdef ANDROID
    /* PORT: no desktop to show a box on; a blocking dialog here left the process alive
       and silent on the headset. Abort on fatal errors so the failure leaves a tombstone;
       user setup errors (missing/wrong ROM) exit without creating a crash report. */
    if (!recordCrash) {
        exit(1);
    }
#ifdef GEVR_NATIVE_SERVICES
    {
        /* no MainActivity (Klepton on Vision Pro): no tombstone reaches a report,
           so port/pc/pc_reports.cpp records the error as on PC */
        extern int gevrAndroidJava;
        void pcCrashRecord(const char *summary, const char *trace);
        if (!gevrAndroidJava) pcCrashRecord(errmsg, "");
    }
#endif
    abort();
#elif defined(GEVR_VISIONOS)
    if (recordCrash) {
        pcCrashRecord(errmsg, "");
        abort();
    }
    exit(1);
#elif defined(GEVR_IOS)
    /* Record fatal errors for the next launch's crash-report offer (pc_reports.cpp).
       Avoid SDL_ShowSimpleMessageBox(..., NULL): SDL 2 creates a sceneless UIWindow
       that UIKit never composites under UIApplicationSceneManifest, hanging forever
       in UIKit_WaitUntilMessageBoxClosed on an empty launch screen. */
    if (recordCrash) {
        pcCrashRecord(errmsg, "");
    }
    if (!sysArgCheck("--input-script")) {
        gevrIosFatalError(errmsg);
    }
    exit(1);
#else
#ifdef GEVR_PC
    /* the Quest's abort leaves a tombstone, offered as a crash on the next start;
       a crash's own record (crash.c, with the trace) is already written. User setup
       errors (missing/wrong ROM) show the message box without recording a crash. */
    if (recordCrash) {
        pcCrashRecord(errmsg, "");
    }
    /* a scripted test run (port/pc/pc_testinput.c) has nobody to close the box */
    if (!sysArgCheck("--input-script"))
#endif
#ifndef GEVR_HEADLESS
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, errmsg, NULL);
#endif

    exit(1);
#endif
}

void sysFatalError(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    sysErrorExit(1, "Fatal error", fmt, ap);
}

void sysUserError(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    sysErrorExit(0, "GoldenEye VR", fmt, ap);
}

void sysGetExecutablePath(char *outPath, const u32 outLen)
{
    // try asking SDL
    char *sdlPath = SDL_GetBasePath();

    if (sdlPath && *sdlPath) {
        // -1 to trim trailing slash
        const u32 len = strlen(sdlPath) - 1;
        if (len < outLen) {
            memcpy(outPath, sdlPath, len);
            outPath[len] = '\0';
        }
    } else if (sysArgc && sysArgv[0] && sysArgv[0][0]) {
        // get exe path from argv[0]
        strncpy(outPath, sysArgv[0], outLen - 1);
        outPath[outLen - 1] = '\0';
    } else if (outLen > 1) {
        // give up, use working directory instead
        outPath[0] = '.';
        outPath[1] = '\0';
    }

#ifdef PLATFORM_WIN32
    // replace all backslashes with forward slashes, windows supports both
	for (u32 i = 0; i < outLen && outPath[i]; ++i) {
		if (outPath[i] == '\\') {
			outPath[i] = '/';
		}
	}
#endif

    SDL_free(sdlPath);
}

void sysGetHomePath(char *outPath, const u32 outLen)
{
#ifdef ANDROID
    extern const char* sysGetDataPath(void);
    const char* dataPath = sysGetDataPath();
    if (dataPath && *dataPath) {
        // For home path, use the parent directory of the data path
        strncpy(outPath, dataPath, outLen - 1);
        outPath[outLen - 1] = '\0';

        // Remove the "/data" suffix to get the parent directory
        char* lastSlash = strrchr(outPath, '/');
        if (lastSlash && strcmp(lastSlash, "/data") == 0) {
            *lastSlash = '\0';
        }
    } else if (outLen > 1) {
        outPath[0] = '.';
        outPath[1] = '\0';
    }
#else
    // try asking SDL
	char *sdlPath = SDL_GetPrefPath("", "goldeneye-vr");

	if (sdlPath && *sdlPath) {
		// -1 to trim trailing slash
		const u32 len = strlen(sdlPath) - 1;
		if (len < outLen) {
			memcpy(outPath, sdlPath, len);
			outPath[len] = '\0';
		}
	} else if (outLen > 1) {
		// give up, use working directory instead
		outPath[0] = '.';
		outPath[1] = '\0';
	}

#ifdef PLATFORM_WIN32
	// replace all backslashes with forward slashes, windows supports both
	for (u32 i = 0; i < outLen && outPath[i]; ++i) {
		if (outPath[i] == '\\') {
			outPath[i] = '/';
		}
	}
#endif

	SDL_free(sdlPath);
#endif
}

void *sysMemAlloc(const u32 size)
{
    return malloc(size);
}

void *sysMemZeroAlloc(const u32 size)
{
    return calloc(1, size);
}

void *sysMemRealloc(void *ptr, const u32 newSize)
{
    return realloc(ptr, newSize);
}

void sysMemFree(void *ptr)
{
    free(ptr);
}

void sysSleep(const s64 hns)
{
    if (hns <= 0) {
        return;
    }
#ifdef PLATFORM_WIN32
    static LARGE_INTEGER li;
	li.QuadPart = -hns;
	SetWaitableTimer(timer, &li, 0, NULL, NULL, FALSE);
	WaitForSingleObject(timer, INFINITE);
#else
    /* tv_nsec must be less than one second. The watchdog sleeps for a
     * second, which previously returned EINVAL immediately and busy-spun. */
    struct timespec spec = { hns / 10000000, (hns % 10000000) * 100 };
    while (nanosleep(&spec, &spec) != 0 && errno == EINTR) {
    }
#endif
}

void sysCpuRelax(void)
{
    DO_YIELD();
}
#ifdef ANDROID
s32 sysIsAndroid(void)
{
    return 1;
}
#else
s32 sysIsAndroid(void)
{
	return 0;
}
#endif
