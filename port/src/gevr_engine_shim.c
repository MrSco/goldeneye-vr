/**
 * Port-side stand-ins for the engine services that lived in N64 hardware drivers.
 *
 * src/sched.c, src/motor.c and src/tlb_manage.c are excluded from this build
 * (see CMakeLists.txt): they drive the RSP, the VI and the MIPS TLB through
 * libultra, none of which exist on a headset. Excluding them removes those
 * dependencies but leaves the game code calling their front doors, so those
 * doors are defined here.
 *
 * Audio (music.c / snd.c / audi.c) is linked for real; the frame pump drives
 * gevrAudioFrame each retrace because OS threads are stubs.
 */

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <PR/ultratypes.h>
#include <PR/libaudio.h>
#include <bondtypes.h>
#include <sched.h>
#include <tlb_manage.h>
#include <stdarg.h>
#include <stdio.h>
#include "system.h" /* sysGetMicroseconds */
#include <PR/sptask.h>
#include "input.h"
#include "video.h"
#include "gevr_sched.h"
#include "gevr_frame_timing.h"
#include "gevr_bean_control.h"
#include "gevr_rom_segments.h"
#include <music.h> /* musicFadeTick: the retrace-driven music cross-fade */

/* ---------------------------------------------------------------- video */

/*
 * The VI mode tables. fr.c copies entries out of osViModeTable into g_ViModes
 * and then edits width and scale; on this port nothing reads the result,
 * because frame timing and scanout belong to OpenXR and the swapchain. They are
 * defined so that copying stays harmless.
 */
/* Indices run 0..41 (see the OS_VI_* defines in PR/os.h). */
#define GEVR_VI_MODE_COUNT 42
OSViMode osViModeTable[GEVR_VI_MODE_COUNT];
OSViMode g_ViModes[2];

/* ------------------------------------------------------------ scheduler */

/*
 * The N64 scheduler handed RSP and RDP tasks to the hardware and paced on VI
 * retrace. The scheduler thread, and the boot code in init.c that created it
 * and registered the game as a client, are not in this build. What the game
 * still does is talk to it through two message queues, and the frame pump
 * below answers on the scheduler's behalf - see gevr_sched.h for the protocol.
 */
void osCreateScheduler(OSSched *s, void *stack, u8 mode, u32 numFields)
{
	(void)stack;
	(void)mode;
	(void)numFields;

	if (s) {
		memset(s, 0, sizeof(*s));
		s->retraceMsg.type = OS_SC_RETRACE_MSG;
		s->prenmiMsg.type = OS_SC_PRE_NMI_MSG;
		osCreateMesgQueue(&s->interruptQ, s->intBuf, OS_SC_MAX_MESGS);
		osCreateMesgQueue(&s->cmdQ, s->cmdMsgBuf, OS_SC_MAX_MESGS);
	}
}

/* ------------------------------------------------------- video, remaining */

s32 g_ViChangeVideoModes[2];
OSViMode *g_ViModePtrs[2];
f32 g_ViXScales[2] = { 1.0f, 1.0f };
f32 g_ViYScales[2] = { 1.0f, 1.0f };

/* --------------------------------------------------- scheduler, remaining */

extern OSMesgQueue g_ContInputMessageQueue; /* joy.c */
void joyPoll(void);

OSSched os_scheduler;
OSScClient gfxClient[3];
OSMesgQueue gfxFrameMsgQ;
OSMesgQueue *sched_cmdQ = &os_scheduler.cmdQ; /* what rspGfxTaskStart() sends tasks to */

static OSMesg gevrFrameMsgBuf[OS_SC_MAX_MESGS];
static s32 gevrSchedInitDone;
static s32 gevrFrameOpen;        /* videoStartFrame() has run and videoEndFrame() has not */
static u32 gevrTasksThisFrame;   /* display lists drawn since the last retrace */
static uint64_t gevrGameSpan;
static u32 gevrFramesLogged;


/* ------------------------------------------------------------- watchdog */

/*
 * A silent spin on the game thread shows as a frozen last frame and 100% CPU
 * with nothing in the log. This thread watches the retrace count. After five
 * seconds it logs the game thread's stack. A stall that is still there at
 * eight seconds is aborted so the crash handler writes a report, unless the
 * headset is asleep or paused: the app in the background (SDL parks the game
 * thread in its event pump), the XR session not focused, or the stack in the
 * frame wait.
 */
#include <pthread.h>
static u64 gevrPerfNs(void);
void gevrPerfAdd(int section, u64 ns);
static void gevrPerfFrameDone(void);
#include <unistd.h>
#include <signal.h>
static s32 gevrVrFrameBegun; /* tentative; defined with the VR lifecycle below */
static pthread_t gevrGameThread;
static volatile u32 gevrPumpStage, gevrPumpEntries, gevrPumpLoops; /* PORT probe: where the pump is when it stalls */
void gevrSchedTraceMenu(s32 menu, s32 afterTick)
{
	static s32 lastMenu[2] = { -999, -999 };
	static u64 lastUs[2];
	u64 now = sysGetMicroseconds();
	s32 phase = afterTick != 0;
	/* Menu 5 is file select. Limit steady-state logging to one pair/sec. */
	if (menu != lastMenu[phase] || (menu == 5 && now - lastUs[phase] >= 1000000)) {
		sysLogPrintf(LOG_NOTE, "menu-pump: %s menu=%d sched=%p frame=%u pump=%u/%u/%u queue=%d/%d first=%d buf=%p",
			phase ? "after" : "before", menu, (void *)&os_scheduler, os_scheduler.frameCount,
			gevrPumpStage, gevrPumpEntries, gevrPumpLoops,
			gfxFrameMsgQ.validCount, gfxFrameMsgQ.msgCount, gfxFrameMsgQ.first, (void *)gfxFrameMsgQ.msg);
		lastMenu[phase] = menu;
		lastUs[phase] = now;
	}
}

/*
 * A hang in play (2026-09-24, Frigate: stuck at pump stage 6, inside the audio
 * frame, right after a focus change) left no stack. When frames stop, the
 * watchdog signals the game thread with SIGUSR2; this handler logs its stack
 * (function names where dladdr knows them) and notes a frame wait. A pause
 * (see gevrWatchdog) is left alone. Any other stall that is still there a
 * few seconds later is aborted, so the crash handler writes a report.
 */
volatile int g_gevrAppBackgrounded;   /* input.c: SDL's SDL_APP_*BACKGROUND, set on the game thread before it blocks */
extern int gevrVrSessionFocused(void);
static volatile sig_atomic_t gevrWatchdogStackReady;
static volatile sig_atomic_t gevrWatchdogFrameWait;
#if !defined(_WIN32) && !defined(GEVR_WEB)   /* Windows: gevrWinStackDump, below */
#include <unwind.h>
#include <dlfcn.h>
struct gevrBt { uintptr_t pc[32]; int n; };
static _Unwind_Reason_Code gevrBtStep(struct _Unwind_Context *ctx, void *arg)
{
	struct gevrBt *bt = (struct gevrBt *)arg;
	uintptr_t pc = _Unwind_GetIP(ctx);
	if (pc && bt->n < 32) bt->pc[bt->n++] = pc;
	return bt->n < 32 ? _URC_NO_REASON : _URC_END_OF_STACK;
}
static int gevrStackIsFrameWait(const char *name)
{
	return name && (strstr(name, "xrWaitFrame") || strstr(name, "vr_begin_frame_and_update_poses") ||
		strstr(name, "vr_idle_pace"));
}

static void gevrStackDumpHandler(int sig)
{
	struct gevrBt bt;
	int i, frameWait = 0;
	(void)sig;
	bt.n = 0;
	_Unwind_Backtrace(gevrBtStep, &bt);
	for (i = 0; i < bt.n; i++) {
		Dl_info info;
		if (dladdr((void *)bt.pc[i], &info) && info.dli_sname) {
			if (gevrStackIsFrameWait(info.dli_sname)) frameWait = 1;
			sysLogPrintf(LOG_ERROR, "watchdog stack #%d %s+0x%lx", i, info.dli_sname,
				(unsigned long)(bt.pc[i] - (uintptr_t)info.dli_saddr));
		} else {
			sysLogPrintf(LOG_ERROR, "watchdog stack #%d %p (%s)", i, (void *)bt.pc[i],
				info.dli_fname ? info.dli_fname : "?");
		}
	}
	gevrWatchdogFrameWait = frameWait;
	gevrWatchdogStackReady = 1;
}
#endif

/*
 * Memory beside a stall (report 4616972e, v0.5.13, Quest 2): the whole game
 * crawled for a minute and a half, its own stack dump a line a second, and the
 * report held no number to say whether the headset was out of memory. One line:
 * this process's resident, peak and swapped size, the system's available memory
 * and free swap, major page faults (pages read back from storage) for the
 * process and the game thread, the game thread's run state (D = waiting on
 * storage) and the kernel's memory pressure where it is readable. Logged once
 * a minute while frames run, and at each stall.
 */
#ifdef GEVR_WEB
static void gevrLogMemory(s32 level, const char *why)
{
	(void)level;
	(void)why;
}
#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>
static void gevrLogMemory(s32 level, const char *why)
{
	PROCESS_MEMORY_COUNTERS pmc;
	MEMORYSTATUSEX ms;
	memset(&pmc, 0, sizeof(pmc));
	ms.dwLength = sizeof(ms);
	GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));
	GlobalMemoryStatusEx(&ms);
	sysLogPrintf(level, "memory (%s): working set %lu MB, peak %lu MB; system available %llu MB of %llu MB",
			why, (unsigned long)(pmc.WorkingSetSize >> 20), (unsigned long)(pmc.PeakWorkingSetSize >> 20),
			(unsigned long long)(ms.ullAvailPhys >> 20), (unsigned long long)(ms.ullTotalPhys >> 20));
}

/*
 * The game thread's stack at a stall, on Windows (reports #65 to #68, #70 and
 * #71: PC runs that stopped with nothing in the log to say where). While the
 * thread is stopped only its registers and the stack above its stack pointer
 * are copied (two system calls: no lock it may hold is taken, so the watchdog
 * cannot wait on a thread it stopped), and only when that pointer is inside
 * its own stack; then it runs on, and the walk reads the copy with the
 * system's own unwind tables (RtlVirtualUnwind: no allocation and no DbgHelp).
 * The table lookup may wait on a loader lock the stalled thread holds, but the
 * thread runs while it does. The lines name module+offset, for the release's
 * .debug file (llvm-addr2line), as the crash report's trace does.
 */
static HANDLE gevrGameThreadWin;
static DWORD64 gevrGameStackBase;
static DWORD64 gevrGameStackLow;   /* its reserved bottom: a stack pointer below is not on it */
#define GEVR_WIN_STACK_COPY (1024 * 1024)
/* the copy, and room past it for an unwind reading a frame's top (no heap: its lock) */
static unsigned char gevrWinStackCopy[GEVR_WIN_STACK_COPY + 64 * 1024] __attribute__((aligned(16)));

/* on the game thread: the handle and the stack's bounds the watchdog's dump needs */
static void gevrWinStackInit(void)
{
	MEMORY_BASIC_INFORMATION mbi;
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &gevrGameThreadWin,
			THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
	gevrGameStackBase = (DWORD64)(uintptr_t)((NT_TIB *)NtCurrentTeb())->StackBase;
	if (VirtualQuery(&mbi, &mbi, sizeof(mbi))) gevrGameStackLow = (DWORD64)(uintptr_t)mbi.AllocationBase;
}

static void gevrWinStackDump(void)
{
#if defined(__x86_64__) || defined(_M_X64)
	DWORD64 pcs[32];
	CONTEXT ctx;
	DWORD64 rsp0 = 0;
	SIZE_T len = 0;
	int n = 0, i, got;
	if (!gevrGameThreadWin || SuspendThread(gevrGameThreadWin) == (DWORD)-1) {
		sysLogPrintf(LOG_ERROR, "watchdog stack: the game thread could not be stopped");
		return;
	}
	memset(&ctx, 0, sizeof(ctx));
	ctx.ContextFlags = CONTEXT_FULL;
	got = GetThreadContext(gevrGameThreadWin, &ctx) != 0;
	if (got && ctx.Rsp >= gevrGameStackLow && ctx.Rsp < gevrGameStackBase) {
		rsp0 = ctx.Rsp;
		len = (SIZE_T)(gevrGameStackBase - rsp0);
		if (len > GEVR_WIN_STACK_COPY) len = GEVR_WIN_STACK_COPY;
		/* a read that fails says so (an unreadable page), where a plain one would fault */
		if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)rsp0, gevrWinStackCopy, len, NULL)) len = 0;
	}
	ResumeThread(gevrGameThreadWin);
	if (!got) {
		sysLogPrintf(LOG_ERROR, "watchdog stack: the game thread's registers could not be read");
		return;
	}
	if (!len)
		sysLogPrintf(LOG_ERROR, "watchdog stack: its stack pointer 0x%llx is not on its stack (0x%llx to 0x%llx)",
				(unsigned long long)ctx.Rsp, (unsigned long long)gevrGameStackLow,
				(unsigned long long)gevrGameStackBase);
	for (;;) {
		const DWORD64 lo = (DWORD64)(uintptr_t)gevrWinStackCopy, hi = lo + len;
		DWORD64 *const regs[16] = { &ctx.Rax, &ctx.Rcx, &ctx.Rdx, &ctx.Rbx, &ctx.Rsp, &ctx.Rbp, &ctx.Rsi, &ctx.Rdi,
					    &ctx.R8, &ctx.R9, &ctx.R10, &ctx.R11, &ctx.R12, &ctx.R13, &ctx.R14, &ctx.R15 };
		DWORD64 sp, image = 0;
		PRUNTIME_FUNCTION fn;
		int r;
		pcs[n++] = ctx.Rip;
		if (n >= 32 || !len) break;
		/* the stack's addresses to the copy's (a frame pointer, a saved one read back) */
		for (r = 0; r < 16; r++)
			if (*regs[r] >= rsp0 && *regs[r] - rsp0 < len) *regs[r] += lo - rsp0;
		if (ctx.Rsp < lo || ctx.Rsp >= hi) break;
		sp = ctx.Rsp;
		fn = RtlLookupFunctionEntry(ctx.Rip, &image, NULL);
		if (fn) {
			PVOID data;
			DWORD64 frame;
			RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, ctx.Rip, fn, &ctx, &data, &frame, NULL);
		} else {
			/* a leaf function: its return address is where the stack points */
			if (ctx.Rsp + 8 > hi) break;
			ctx.Rip = *(const DWORD64 *)(uintptr_t)ctx.Rsp;
			ctx.Rsp += 8;
		}
		if (ctx.Rsp <= sp || !ctx.Rip) break;   /* each frame is further up the stack, or the walk is lost */
	}
	for (i = 0; i < n; i++) {
		HMODULE mod = NULL;
		char path[MAX_PATH] = "?";
		const char *name = path;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				(LPCSTR)(uintptr_t)pcs[i], &mod);
		if (mod && GetModuleFileNameA(mod, path, sizeof(path))) {
			const char *slash = strrchr(path, '\\');
			if (slash) name = slash + 1;
		}
		sysLogPrintf(LOG_ERROR, "watchdog stack #%d 0x%llx (%s+0x%llx)", i, (unsigned long long)pcs[i], name,
				(unsigned long long)(mod ? pcs[i] - (DWORD64)(uintptr_t)mod : 0));
	}
#else
	sysLogPrintf(LOG_ERROR, "watchdog stack: not on this processor");
#endif
}
#else
#include <sys/syscall.h>
static pid_t gevrGameTid;
static long gevrProcKb(const char *path, const char *key)
{
	char line[256];
	long kb = -1;
	size_t n = strlen(key);
	FILE *f = fopen(path, "r");
	if (!f) return -1;
	while (fgets(line, sizeof(line), f)) {
		if (strncmp(line, key, n) == 0) {
			kb = strtol(line + n, NULL, 10);
			break;
		}
	}
	fclose(f);
	return kb;
}
/* Fields 3 (state) and 12 (major faults) of a /proc stat line. */
static void gevrProcStat(const char *path, char *state, unsigned long *majflt)
{
	char buf[512];
	const char *p;
	size_t len;
	FILE *f = fopen(path, "r");
	*state = '?';
	*majflt = 0;
	if (!f) return;
	len = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	buf[len] = '\0';
	p = strrchr(buf, ')'); /* the thread name may hold spaces */
	if (p) sscanf(p + 1, " %c %*d %*d %*d %*d %*d %*u %*u %*u %lu", state, majflt);
}
static void gevrLogMemory(s32 level, const char *why)
{
	char path[64], line[160], procState, state;
	unsigned long procMaj, threadMaj;
	float some = -1.0f, full = -1.0f;
	long rss = gevrProcKb("/proc/self/status", "VmRSS:");
	long hwm = gevrProcKb("/proc/self/status", "VmHWM:");
	long swapped = gevrProcKb("/proc/self/status", "VmSwap:");
	long avail = gevrProcKb("/proc/meminfo", "MemAvailable:");
	long swapFree = gevrProcKb("/proc/meminfo", "SwapFree:");
	long swapTotal = gevrProcKb("/proc/meminfo", "SwapTotal:");
	FILE *f = fopen("/proc/pressure/memory", "r");
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			if (strncmp(line, "some avg10=", 11) == 0) some = strtof(line + 11, NULL);
			else if (strncmp(line, "full avg10=", 11) == 0) full = strtof(line + 11, NULL);
		}
		fclose(f);
	}
	gevrProcStat("/proc/self/stat", &procState, &procMaj);
	snprintf(path, sizeof(path), "/proc/self/task/%d/stat", (int)gevrGameTid);
	gevrProcStat(path, &state, &threadMaj);
#define GEVR_MB(kb) ((kb) < 0 ? -1L : (kb) / 1024)
	sysLogPrintf(level, "memory (%s): rss %ld MB, peak %ld MB, swapped %ld MB; system available %ld MB, swap free %ld of %ld MB; "
			"major faults %lu (game thread %lu, state %c); pressure 10 s some %.1f%% full %.1f%%",
			why, GEVR_MB(rss), GEVR_MB(hwm), GEVR_MB(swapped), GEVR_MB(avail), GEVR_MB(swapFree), GEVR_MB(swapTotal),
			procMaj, threadMaj, state, some, full);
#undef GEVR_MB
}
#endif

#ifndef GEVR_WEB
static void *gevrWatchdog(void *arg)
{
	u32 last = 0, stalled = 0, reported = 0, memTick = 0, memFrame = 0;
	(void)arg;
	for (;;) {
		sysSleep(10000000); /* 1 s in 100 ns units */
		if (++memTick >= 60) {
			memTick = 0;
			/* not while paused: a headset asleep overnight would log a line a minute */
			if (os_scheduler.frameCount != memFrame) {
				memFrame = os_scheduler.frameCount;
				gevrLogMemory(LOG_NOTE, "minute");
			}
		}
		/*
		 * Arm only once the game is well into its frame loop: the first frames
		 * can legitimately wait several seconds for the runtime (the loading
		 * transition when launched from the library), which is where an
		 * earlier version of this killed the app on the user's own launch.
		 */
		if (last == 0) {
			if (os_scheduler.frameCount >= 30) {
				last = os_scheduler.frameCount;
			}
			continue;
		}
		if (os_scheduler.frameCount == last) {
			stalled++;
			if (stalled >= 5 && !reported) {
				reported = 1;
				gevrWatchdogStackReady = 0;
				gevrWatchdogFrameWait = 0;
				sysLogPrintf(LOG_ERROR, "watchdog: no retrace for %u s (pump stage %u, entries %u, xr loops %u, frame open %d, xr begun %d, background %d, focused %d)",
						stalled, gevrPumpStage, gevrPumpEntries, gevrPumpLoops, gevrFrameOpen, gevrVrFrameBegun,
						g_gevrAppBackgrounded, gevrVrSessionFocused());
				gevrLogMemory(LOG_ERROR, "stall");
#ifndef _WIN32
				/* where the game thread is (a paused headset shows the frame wait, a hang its cause) */
				{
					static int installed;
					if (!installed) {
						signal(SIGUSR2, gevrStackDumpHandler);
						installed = 1;
					}
					pthread_kill(gevrGameThread, SIGUSR2);
				}
#else
			gevrWinStackDump();
#endif
			}
#if defined(_WIN32) || defined(GEVR_PC)
			/* still there: where it is now (the same place, or a wait it went on to). On every PC
			 * the game plays on through a stall (a load, a dialog); only the Quest aborts below
			 * (Linux had the Quest's abort at 8 s: test_pc_watchdog, 2026-12-11) */
			if (stalled == 30) {
				sysLogPrintf(LOG_ERROR, "watchdog: still no retrace after %u s", stalled);
#ifdef _WIN32
				gevrWinStackDump();
#else
				pthread_kill(gevrGameThread, SIGUSR2);
#endif
			}
#endif
#if !defined(_WIN32) && !defined(GEVR_PC)
			/* A stack costs the process; only take one when asked for by a marker file. */
			if (stalled >= 5 && access("/sdcard/Android/data/com.gevr.port/files/gevr_watchdog_kill.txt", F_OK) == 0) {
				sysLogPrintf(LOG_ERROR, "watchdog: marker present, signalling the game thread for a stack");
				pthread_kill(gevrGameThread, SIGSEGV);
				return NULL;
			}
			/* The dump has had time to run. A paused or sleeping headset is not a hang. */
			if (stalled >= 8 && gevrWatchdogStackReady && !gevrWatchdogFrameWait &&
				!g_gevrAppBackgrounded && gevrVrSessionFocused()) {
				sysLogPrintf(LOG_ERROR, "watchdog: hung for %u s outside the frame wait; aborting for a crash report", stalled);
				gevrLogMemory(LOG_ERROR, "abort");
				pthread_kill(gevrGameThread, SIGSEGV);
				return NULL;
			}
#endif
		} else {
			/* a stall that ended: a long wait (a dialog, a load), not a hang */
			if (reported) sysLogPrintf(LOG_NOTE, "watchdog: frames again after %u s", stalled);
			stalled = 0;
			reported = 0;
			gevrWatchdogStackReady = 0;
			gevrWatchdogFrameWait = 0;
			last = os_scheduler.frameCount;
		}
	}
}
#endif   /* !GEVR_WEB */

static void gevrSchedEnsureInit(void)
{
	if (gevrSchedInitDone) {
		return;
	}

	gevrSchedInitDone = 1;
	osCreateScheduler(&os_scheduler, NULL, 0, 1);
#ifndef GEVR_WEB
	{
		pthread_t t;
		gevrGameThread = pthread_self();
#ifdef _WIN32
		/* the watchdog's stack of this thread (gevrWinStackDump) */
		gevrWinStackInit();
#endif
#if !defined(_WIN32) && !defined(GEVR_TVOS)   /* tvOS refuses syscall(); the id only reads Linux's /proc */
		gevrGameTid = (pid_t)syscall(SYS_gettid);
#endif
		if (pthread_create(&t, NULL, gevrWatchdog, NULL) == 0) {
			pthread_detach(t);
		}
	}
#endif
	osCreateMesgQueue(&gfxFrameMsgQ, gevrFrameMsgBuf, OS_SC_MAX_MESGS);
	osScAddClient(&os_scheduler, &gfxClient[0], &gfxFrameMsgQ, NULL);
}

void osScAddClient(OSSched *s, OSScClient *c, OSMesgQueue *msgQ, OSScClient *next)
{
	(void)next;
	c->msgQ = msgQ;
	c->next = s->clientList;
	s->clientList = c;
}

OSMesgQueue *osScGetCmdQ(OSSched *s)
{
	gevrSchedEnsureInit();
	return &s->cmdQ;
}

/*
 * A task arriving on the command queue. Graphics tasks are drawn now, inside
 * the current frame, and the task's reply is queued for the game as the
 * scheduler would have done when the RCP finished. Audio tasks have no
 * RSP work left: the classic mixer macros execute during alAudioFrame.
 */
int gevrVrBeginDeferredFrame(void);

s32 gevrSchedSend(OSMesgQueue *mq, OSMesg msg)
{
	OSScTask *t = (OSScTask *)msg;

	if (mq != &os_scheduler.cmdQ || !t) {
		return 0;
	}

	gevrSchedEnsureInit();

    if (t->list.t.type == M_GFXTASK && t->list.t.data_ptr) {
        const uint64_t renderSpan = gevrFrameTimingEnter(GEVR_TIME_FRESH);
		if (!gevrFrameOpen) {
			videoStartFrame();
			gevrFrameOpen = 1;
		}

		{
			const u64 t0 = gevrPerfNs();
			videoSubmitCommands((Gfx *)t->list.t.data_ptr);
			gevrPerfAdd(1, gevrPerfNs() - t0);
		}
		/* gfx_run begins an early tick's XR frame (after its eye pass, or before
		 * one it cannot defer); a list that took another path begins it here. */
		gevrVrBeginDeferredFrame();
        gevrTasksThisFrame++;
        gevrFrameTimingLeave(renderSpan);
	}

	if (t->msgQ) {
		osSendMesg(t->msgQ, t->msg, OS_MESG_NOBLOCK);
	}

	return 1;
}


/* ------------------------------------------------------------- headset */

/*
 * The OpenXR session lives in port/vr/vr_openxr.cpp and was driven by Perfect
 * Dark's main loop (port/src/pdmain.c), which this build does not use. Until
 * these calls were made from here, no session was ever begun and nothing the
 * game drew reached the headset: the runtime kept showing its loading
 * environment while the game ran on. The order is the one pdmain.c used:
 * initialise once the GL context exists, then per game frame poll events,
 * begin the XR frame (xrWaitFrame paces us to the display), let the game
 * draw, and submit at the next retrace.
 */
#ifdef ANDROID
#include <EGL/egl.h>
#endif
extern void vr_initialize(void);
extern bool vr_is_initialized(void);
extern void vr_poll_events(void);
extern bool vr_begin_frame_and_update_poses(void);
extern bool vr_end_frame_and_submit(void);
extern bool vr_apply_pending_scale(void);
extern void vrSettingsLoad(void);
extern bool get_button_state(int hand_index, const char *button_name); /* vr_input.cpp */
extern void vr_screen_recenter(void);                                    /* vr_openxr.cpp */

static s32 gevrVrInitDone;
static s32 gevrVrFrameBegun;
static u32 gevrXrFramesBegun; /* PORT probe */
static u32 gevrRedraws;       /* in-between frames drawn again (issue #53) */

/*
 * The early game tick. A game frame's tick and display-list build used to run
 * inside its XR frame, after xrWaitFrame: about 2 ms of the 8.3 ms a 120 Hz
 * frame has, while the pump sat in xrWaitFrame for most of the frame before.
 * When the next XR frame is the game's, the pump locates that frame's poses
 * (vr_prepare_next_frame) and hands the game the retrace without waiting; the
 * wait and xrBeginFrame come when the game sends its display list
 * (gfx_pc.cpp gfx_run): after its eye pass, which is kept and drawn by the
 * redraw replay inside the frame. files/gevr_pipeline.txt: 0 the old order,
 * 1 the early tick drawing its eye pass inside the frame, 2 (default) all of it.
 */
extern int vr_prepare_next_frame(void);
extern void vr_cancel_next_frame(void);
extern long long vr_display_period_ns(void);
extern int vr_eyes_hold_stereo(void);
extern unsigned vr_early_poses_missed(void);
static s32 gevrVrBeginDeferred;  /* poses located, the XR frame not yet begun */
static s32 gevrPipelineOn = -1;  /* -1: files/gevr_pipeline.txt not read yet */
static s32 gevrPipelineSkip;     /* the last early tick drew nothing: wait as before once */
static u64 gevrVrLastBeginUs;    /* when the last xrWaitFrame returned */
static u64 gevrEarlyTickUs;      /* when the early tick began */
static u32 gevrEarlyTicks, gevrEarlyUnused, gevrLateTicks; /* PORT probe, per second */
static u32 gevrRetraceSlots = 1;   /* 1/60 s slots the last retrace covered (gevrSchedBlockedRecv) */

static int gevrPipelineEnabled(void)
{
	if (gevrPipelineOn < 0) {
		FILE *control = gevrBeanControlOpen("gevr_pipeline.txt");
		int mode = 2;
		if (control) {
			if (fscanf(control, "%d", &mode) != 1 || mode < 0 || mode > 2) mode = 2;
			fclose(control);
		}
		gevrPipelineOn = mode;
		sysLogPrintf(LOG_NOTE, "gevr pipeline: %d", gevrPipelineOn);
	}
	return gevrPipelineOn;
}

static void gevrVrFrameEnd(void)
{
    gevrFrameTimingLeave(gevrGameSpan);
    gevrGameSpan = 0;
	if (gevrVrFrameBegun) {
		gevrVrFrameBegun = 0;
		vr_end_frame_and_submit();
		vr_apply_pending_scale();
	}
}

static void gevrVrFrameBegin(void);

/*
 * The in-VR launcher (port/vr/vr_menus.cpp) drives XR frames itself before
 * the game boots: the same begin (which also brings the session up and loads
 * goldeneye-vr.ini) and end as the frame pump. Begin returns whether a frame
 * is open.
 */
int gevrVrPumpBegin(void)
{
	gevrVrFrameBegin();
	return gevrVrFrameBegun;
}

void gevrVrPumpEnd(void)
{
	gevrVrFrameEnd();
}

/*
 * The loading screen's frames (port/vr/gevr_loading.cpp, #269), from inside a
 * game tick (a stage load): the tick's own frame, open or waited for early,
 * is given up first (it would only have held a frozen picture), then each
 * loading picture is a frame of its own, as the launcher's are. The game's
 * next pump opens the next frame as usual.
 */
int gevrVrLoadingFrameBegin(void)
{
	if (gevrVrBeginDeferred) {
		gevrVrBeginDeferred = 0;
		gevrEarlyTickUs = 0;
		vr_cancel_next_frame();
		gevrPipelineSkip = 1;
	}
	gevrVrFrameEnd();
	gevrVrFrameBegin();
	return gevrVrFrameBegun;
}

void gevrVrLoadingFrameEnd(void)
{
	gevrVrFrameEnd();
}

/*
 * Performance readout (Show stats): where a frame's CPU time goes, averaged
 * each second - WAIT for the headset (xrWaitFrame), DRAW (fast3d running the
 * display lists and issuing GL: videoSubmitCommands), END (finishing and
 * submitting the frame), GAME (the rest: game logic and building the display
 * lists) - and the draw calls and triangles per frame.
 */
#include <time.h>
extern uint32_t gevr_perf_draws, gevr_perf_tris;   /* fast3d gfx_pc.cpp */
/* also gfx_pc.cpp: vertices loaded, triangles submitted and clip-rejected, drawn
 * from room lists, and eye passes with the presentation camera of all passes */
extern uint32_t gevr_perf_verts, gevr_perf_tri_calls, gevr_perf_clipped, gevr_perf_room_tris;
extern uint32_t gevr_perf_present_passes, gevr_perf_passes;
extern int VrShowStats;                            /* vr_settings: the readout is on */
static u64 gevrPerfNs(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (u64)ts.tv_sec * 1000000000ull + (u64)ts.tv_nsec;
}
static u64 gevrPerfAcc[3], gevrPerfFrameStart, gevrPerfSecStart, gevrPerfWorstGame;
static u64 gevrPerfFrameAcc[3];
static u64 gevrPerfPeakDraw;
static u64 gevrPerfAudioNs, gevrPerfAudioPeak;   /* the synthesizer and mixer (#269 #7) */
static u32 gevrPerfFrames;
static char gevrPerfBuf[320];
const char *gevrPerfText(void) { return gevrPerfBuf; }
void gevrPerfAdd(int section, u64 ns)
{
	gevrPerfFrameAcc[section] += ns;
	/* Peak duration of a single fresh-render/redraw CPU call, not GPU time. */
	if (section == 1 && ns > gevrPerfPeakDraw) gevrPerfPeakDraw = ns;
}
u64 gevrPerfNow(void) { return gevrPerfNs(); }
/* the voices the synthesizer is playing (synthesizer.c) */
static u32 gevrPerfVoices(void)
{
	extern void gevrSynStats(u32 *, u32 *, u32 *, u32 *, u32 *, u32 *);
	u32 a, b, c, voices, d, e;
	gevrSynStats(&a, &b, &c, &voices, &d, &e);
	return voices;
}
/* at the end of each presented frame */
static void gevrPerfFrameDone(void)
{
	const u64 now = gevrPerfNs();
	int i;
	if (gevrPerfFrameStart) {
		const u64 total = now - gevrPerfFrameStart;
		const u64 known = gevrPerfFrameAcc[0] + gevrPerfFrameAcc[1] + gevrPerfFrameAcc[2];
		const u64 game = total > known ? total - known : 0;
		if (game > gevrPerfWorstGame) gevrPerfWorstGame = game;
		for (i = 0; i < 3; i++) gevrPerfAcc[i] += gevrPerfFrameAcc[i];
		gevrPerfAcc[0] += 0;
		gevrPerfFrames++;
		if (!gevrPerfSecStart) gevrPerfSecStart = now;
		{
			static u64 gameAcc;
			gameAcc += game;
			if (now - gevrPerfSecStart >= 1000000000ull && gevrPerfFrames) {
				const double n = (double)gevrPerfFrames;
				snprintf(gevrPerfBuf, sizeof(gevrPerfBuf),
					"CPU GAME %.1f MAX %.1f MS\nDRAW/TICK %.1f PEAK %.1f MS\nFINISH %.1f WAIT %.1f MS\nDRAWS %u TRIS %uK"
					"\nVTX %uK TRI1 %uK CLIP %uK ROOM %uK PRES %u/%u\nAUDIO %.2f PEAK %.2f MS VOICES %u",
					gameAcc / n / 1e6, gevrPerfWorstGame / 1e6, gevrPerfAcc[1] / n / 1e6,
					gevrPerfPeakDraw / 1e6, gevrPerfAcc[2] / n / 1e6, gevrPerfAcc[0] / n / 1e6,
					(unsigned)(gevr_perf_draws / gevrPerfFrames), (unsigned)(gevr_perf_tris / gevrPerfFrames / 1000),
					(unsigned)(gevr_perf_verts / gevrPerfFrames / 1000), (unsigned)(gevr_perf_tri_calls / gevrPerfFrames / 1000),
					(unsigned)(gevr_perf_clipped / gevrPerfFrames / 1000), (unsigned)(gevr_perf_room_tris / gevrPerfFrames / 1000),
					(unsigned)gevr_perf_present_passes, (unsigned)gevr_perf_passes,
					gevrPerfAudioNs / n / 1e6, gevrPerfAudioPeak / 1e6, gevrPerfVoices());
				/* Apple (Vision Pro, iPhone, Apple TV): every 10 s anyway, so a
				 * player's report says where a frame goes when the game slows;
				 * --perf-log every second, for a benchmark run unattended */
				static u32 perfSeconds;
				perfSeconds++;
#if defined(GEVR_VISIONOS) || defined(GEVR_IOS)
				static int perfEvery;
				if (!perfEvery) perfEvery = sysArgCheck("--perf-log") ? 1 : 10;
				const int perfLog = VrShowStats || perfSeconds % perfEvery == 0;
#else
				const int perfLog = VrShowStats;
#endif
				if (perfLog) {
					char oneLine[sizeof(gevrPerfBuf)];
					snprintf(oneLine, sizeof(oneLine), "%s", gevrPerfBuf);
					for (char *c = oneLine; *c; c++) if (*c == 10) *c = ' ';
					sysLogPrintf(LOG_NOTE, "perf: %.1f fps %s", n * 1e9 / (double)(now - gevrPerfSecStart), oneLine);
				}
				gameAcc = 0;
				gevrPerfWorstGame = 0;
				gevrPerfPeakDraw = 0;
				gevrPerfFrames = 0;
				gevr_perf_draws = gevr_perf_tris = 0;
				gevr_perf_verts = gevr_perf_tri_calls = gevr_perf_clipped = gevr_perf_room_tris = 0;
				gevr_perf_present_passes = gevr_perf_passes = 0;
				gevrPerfAudioNs = gevrPerfAudioPeak = 0;
				for (i = 0; i < 3; i++) gevrPerfAcc[i] = 0;
				gevrPerfSecStart = now;
			}
		}
	}
	for (i = 0; i < 3; i++) gevrPerfFrameAcc[i] = 0;
	gevrPerfFrameStart = now;
}

static void gevrVrFrameBegin(void)
{
	if (!gevrVrInitDone) {
#ifdef ANDROID
		if (eglGetCurrentDisplay() == EGL_NO_DISPLAY || eglGetCurrentContext() == EGL_NO_CONTEXT) {
			return;
		}
#endif
		/* Load once, before the first session can request a refresh rate. */
		vrSettingsLoad();
		vr_initialize();
		if (!vr_is_initialized()) {
			return;
		}
		vr_poll_events();
		gevrVrInitDone = 1;
		sysLogPrintf(LOG_NOTE, "vr: session driven from the frame pump");
	}

	vr_poll_events();
	{
		const u64 t0 = gevrPerfNs();
		gevrVrFrameBegun = vr_begin_frame_and_update_poses() ? 1 : 0;
		gevrPerfAdd(0, gevrPerfNs() - t0);
	}
	gevrVrLastBeginUs = gevrVrFrameBegun ? sysGetMicroseconds() : 0;
    gevrXrFramesBegun++; /* false: no session yet, or an empty frame already closed */
    gevrGameSpan = gevrFrameTimingEnter(GEVR_TIME_GAME);

	/* Hold the left stick click for about a second to bring the virtual screen back in front of you. */
	if (gevrVrFrameBegun) {
		static u32 held;
		/* not with both grips: that hold restarts the mission (input.c, #280) */
		if (get_button_state(0, "thumbstick_click") && !(get_button_state(0, "grip") && get_button_state(1, "grip"))) {
			if (++held == 72) {
				vr_screen_recenter();
			}
		} else {
			held = 0;
		}
	}
}

/* gfx_pc.cpp gfx_run: the early tick's frame has not begun yet, and its eye pass may be replayed */
int gevrVrFrameDeferred(void)
{
	return gevrVrBeginDeferred && gevrPipelineOn >= 2;
}

/* gfx_run, once the early tick's display list has run: wait for and begin its frame. 1 if it did. */
int gevrVrBeginDeferredFrame(void)
{
	if (!gevrVrBeginDeferred) {
		return 0;
	}
	gevrVrBeginDeferred = 0;
	if (gevrEarlyTickUs) {
		gevrFrameTimingOutside(GEVR_TIME_GAME, (sysGetMicroseconds() - gevrEarlyTickUs) * 1000ull);
		gevrEarlyTickUs = 0;
	}
	gevrVrFrameBegin();
	return 1;
}

/*
 * The game blocking on an empty frame queue: it has drawn what it is going to
 * draw this frame and is waiting for the next vsync. Present, poll input, and
 * hand it the retrace. If it drew nothing since the last retrace there is
 * nothing to present; yield briefly so a loop that is only waiting on the
 * clock does not spin flat out.
 */
s32 gevrSchedBlockedRecv(OSMesgQueue *mq, OSMesg *msg)
{
	if (mq != &gfxFrameMsgQ) {
		return 0;
	}

	gevrSchedEnsureInit();
	gevrPumpStage = 1; gevrPumpEntries++;

	if (gevrVrBeginDeferred) {
		/* The early tick drew nothing, so its XR frame never began: wait as before next time. */
		gevrVrBeginDeferred = 0;
		gevrEarlyTickUs = 0;
		vr_cancel_next_frame();
		gevrPipelineSkip = 1;
		gevrEarlyUnused++;
	}

	if (gevrFrameOpen) {
		{
            const u64 t0 = gevrPerfNs();
            const uint64_t finishSpan=gevrFrameTimingEnter(GEVR_TIME_FINALIZE);
            videoEndFrame();
            gevrFrameTimingLeave(finishSpan);
			gevrPerfAdd(2, gevrPerfNs() - t0);
		}
		gevrFrameOpen = 0;
		gevrPerfFrameDone();

		if (gevrFramesLogged < 3) {
			gevrFramesLogged++;
			sysLogPrintf(LOG_NOTE, "frame %u presented (%u display lists)", os_scheduler.frameCount, gevrTasksThisFrame);
		}
	} else {
		sysSleep(10000); /* 1 ms, in 100 ns units */
	}

	gevrTasksThisFrame = 0;
	gevrPumpStage = 2;

	gevrVrFrameEnd();
	gevrPumpStage = 3;


#ifndef GEVR_FLAT
    const uint64_t inputStart=gevrFrameTimingNow();
    inputUpdate();

	/*
	 * The controller poll ran from the scheduler's retrace handler on the
	 * N64. joyPoll() consumes the sample the port's osContGetReadData()
	 * produces and starts the next read; if no read is outstanding, start
	 * one so the next retrace has something to consume.
	 */
	joyPoll();
    if (g_ContInputMessageQueue.validCount == 0) {
        osContStartReadData(&g_ContInputMessageQueue);
    }
    if(inputStart) gevrFrameTimingOutside(GEVR_TIME_INPUT,gevrFrameTimingNow()-inputStart);
#endif

	/*
	 * __scHandleRetrace() called this right after joyPoll(), and nothing in
	 * this port did. musicTrack*FadeOut/FadeIn only record a fade; the volume
	 * ramp and the alCSPStop that ends a fade-out live here, so every fade in
	 * the game was set and never run -- opening the watch started the pause
	 * track with the level track still at full volume under it, and closing
	 * it left the pause track playing. One tick per retrace, which is what
	 * FADE_FRAMERATE counts - per 1/60 s slot the last retrace covered.
	 */
    const uint64_t fadeStart=gevrFrameTimingNow();
	for (u32 slot = 0; slot < gevrRetraceSlots; slot++) {
		musicFadeTick();
	}
    if(fadeStart) gevrFrameTimingOutside(GEVR_TIME_AUDIO,gevrFrameTimingNow()-fadeStart);

#ifdef GEVR
	/*
	 * The retrace's audio frame, mixed here between XR frames: after the loop
	 * below it ran inside the next game frame and took 0.25-0.45 ms of its
	 * 8.3 ms budget at 120 Hz (every other retrace mixes two retraces' worth).
	 * One per slot the last retrace covered: a frame mixes at most about one
	 * frame's samples, so at SpaceWarp's 45 retraces a second the queue ran dry.
	 */
	{
        extern void gevrAudioFrame(void);
        const uint64_t audioStart=gevrFrameTimingNow();
		const u64 audioNs0 = gevrPerfNs();
		for (u32 slot = 0; slot < gevrRetraceSlots; slot++) {
			gevrAudioFrame();
		}
		{
			const u64 ns = gevrPerfNs() - audioNs0;
			gevrPerfAudioNs += ns;
			if (ns > gevrPerfAudioPeak) gevrPerfAudioPeak = ns;
		}
        if(audioStart) gevrFrameTimingOutside(GEVR_TIME_AUDIO,gevrFrameTimingNow()-audioStart);
		gevrPumpStage = 7;
	}
#endif


	/*
	 * The N64 delivered a retrace every 1/60 s and the game ticks once per
	 * retrace (bossMainloop only checks that at least half a frame passed).
	 * xrWaitFrame paces us at the display's rate, 72 Hz on this headset, so
	 * handing the game one retrace per XR frame ran it a fifth too fast.
	 * Frames that come before the next retrace is due show the last game frame
	 * again - drawn anew from the head's pose for that frame (issue #53,
	 * gfx_pc.cpp gfx_vr_redraw_frame), not the old image for the compositor to
	 * turn, which left anything near or moving doubled.
	 */
	{
		static u64 nextRetraceUs;
		static u32 nextRetraceSub;
		u64 now;

		s32 earlyFailed = 0, lateTick = 0;
		gevrPumpStage = 4; gevrPumpLoops = 0;
		for (;;) {
			gevrPumpLoops++;
			const s32 pipelined = gevrVrInitDone && nextRetraceUs != 0 && !gevrPipelineSkip && !earlyFailed &&
			                      vr_eyes_hold_stereo() && gevrPipelineEnabled();
			/* The next XR frame is the game's: tick it now, on that frame's poses. */
			if (pipelined && gevrVrLastBeginUs != 0) {
				const long long period = vr_display_period_ns();
				/* 1 ms more than the check after a wait below: the waits' jitter must not
				 * flip a retrace near the edge between this slot and the next one. */
				if (period > 0 && gevrVrLastBeginUs + (u64)(period / 1000) + 3000 >= nextRetraceUs) {
					vr_poll_events();
					if (vr_prepare_next_frame()) {
						gevrVrBeginDeferred = 1;
						now = sysGetMicroseconds();
						gevrEarlyTickUs = now;
						gevrEarlyTicks++;
						gevrPumpStage = 8;
						break;
					}
					earlyFailed = 1;
				}
			}
			gevrPipelineSkip = 0;
			gevrVrFrameBegin();
			gevrPumpStage = 5;
			now = sysGetMicroseconds();
			if (!gevrVrInitDone) {
				nextRetraceUs = now;
				break;
			}
			s32 due = nextRetraceUs == 0 || now + 2000 >= nextRetraceUs;
			/* Due after all (the wait came back later than foreseen): rather than
			 * run the whole display list inside this frame, draw it from the last
			 * game frame and tick early for the next, a few ms late, once. */
			if (due && pipelined && !lateTick && gevrVrFrameBegun && nextRetraceUs != 0 && now < nextRetraceUs + 6000) {
				lateTick = 1;
				due = 0;
			}
			if (due) {
				break;
			}
			if (gevrVrFrameBegun) {
				extern int gfx_vr_redraw_frame(void);
                const u64 t0 = gevrPerfNs();
                const uint64_t redrawSpan=gevrFrameTimingEnter(GEVR_TIME_REDRAW);

                const int redrawn = gfx_vr_redraw_frame();
                gevrFrameTimingLeave(redrawSpan);
                gevrFrameTimingRedrawResult(redrawn);
				gevrRedraws += redrawn;
				gevrPerfAdd(1, gevrPerfNs() - t0);
				if (lateTick == 1) {
					if (!redrawn) {
						break;   /* nothing to redraw: the game ticks in this frame, as before */
					}
					lateTick = 2;
					gevrLateTicks++;
				}
			}
			gevrVrFrameEnd();
		}
		if (nextRetraceUs == 0 || now > nextRetraceUs + 100000) {
			nextRetraceUs = now;
			nextRetraceSub = 0;
		}
		/*
		 * The 1/60 s slots this retrace covers. Under SpaceWarp the runtime runs
		 * the game at half the display rate: 45 frames a second at 90 Hz, 36 at
		 * 72, so one slot per retrace ran the game at 75% or 60% speed (v0.5.4,
		 * a Quest 3S player's "slow motion"). A retrace that lands after the next
		 * slot was due covers that one too, and the game's clock (osGetCount,
		 * libultra.c) advances by both: the game steps 1, 1, 2 frames at 45 Hz, as
		 * the N64 stepped its own frame rate (frametiming.c waitForNextFrame).
		 */
		u32 slots = 1;
#ifdef GEVR_FLAT
		/*
		 * A flat game at half rate (flat_window.cpp, #269): each frame is on
		 * the screen for two refreshes, so it steps the game two sixtieths.
		 * Counted from when the CPU got here, as below, the steps came out 1,
		 * 3, 2, 2, 1, 3: the swap no longer waits in step with the screen
		 * (Metal's presentDrawable:afterMinimumDuration: holds the picture,
		 * not the CPU), so a steady 30 moved as if it were 15 to 20 ("very
		 * un-smooth 30fps, feels more like 15fps"). Two a frame, as the N64
		 * stepped GoldenEye at its own rate; a slot more only once the frame
		 * is most of a slot behind the steady timeline (a frame that really
		 * missed its refresh, or a hitch), and the timeline starts again
		 * from here if the game is far ahead of it.
		 */
		extern int flatHalfRateActive(void);
		if (flatHalfRateActive()) {
			if (now + 50000 < nextRetraceUs) {
				nextRetraceUs = now;
				nextRetraceSub = 0;
			}
			slots = now + 25000 < nextRetraceUs ? 1 : 2;   /* the swap not holding two refreshes after all */
			while (slots < 6 && now >= nextRetraceUs + 16667ULL * (slots - 1) + 12500) {
				slots++;
			}
		} else
#endif
		while (slots < 4 && now + 2000 >= nextRetraceUs + (50000ULL * slots + nextRetraceSub) / 3ULL) {
			slots++;
		}
		{
			const u64 advance = 50000ULL * slots + nextRetraceSub;
			nextRetraceUs += advance / 3ULL;
			nextRetraceSub = (u32)(advance % 3ULL);
		}
		gevrRetraceSlots = slots;

		{
			extern u32 gevrRetraceClockFrames;
			extern u64 gevrRetraceClockUs;
			gevrRetraceClockFrames += slots;
			gevrRetraceClockUs = now;
		}

		{
			/* PORT probe: measured pacing */
			static u64 sStatUs; static u32 sRetraces, sSlots;
			static u32 sSteps[3];   /* frames that stepped the game 1, 2, 3+ sixtieths (#269: an even 30 is all 2s) */
			sRetraces++;
			sSlots += slots;
			sSteps[slots >= 3 ? 2 : slots - 1]++;
			if (sStatUs == 0) sStatUs = now;
			if (now - sStatUs >= 1000000) {
				/* diagnostics only: Show stats or a profile trace */
#ifdef GEVR_VISIONOS
				static u32 pumpSeconds;
				if (VrShowStats || gevrFrameTimingTracing() || ++pumpSeconds % 10 == 0)
#else
				static int perfArg = -1;   /* --perf-log: a benchmark run unattended */
				if (perfArg < 0) perfArg = sysArgCheck("--perf-log") != 0;
				if (VrShowStats || gevrFrameTimingTracing() || perfArg)
#endif
				sysLogPrintf(LOG_NOTE, "pump: %u retraces (%u game frames: steps 1/2/3+ %u/%u/%u), %u xr frames (%u redrawn) in %llu ms; early ticks %u unused %u late %u, other display time %u",
					sRetraces, sSlots, sSteps[0], sSteps[1], sSteps[2], gevrXrFramesBegun, gevrRedraws, (unsigned long long)((now - sStatUs) / 1000),
					gevrEarlyTicks, gevrEarlyUnused, gevrLateTicks, vr_early_poses_missed());
				sStatUs = now; sRetraces = 0; sSlots = 0; sSteps[0] = sSteps[1] = sSteps[2] = 0; gevrXrFramesBegun = 0; gevrRedraws = 0;
				gevrEarlyTicks = gevrEarlyUnused = gevrLateTicks = 0;
			}
		}
	}

#ifdef GEVR_FLAT
	/*
	 * On flat high-refresh displays (#274), sample mouse and controller input right
	 * after the in-between redraw pump finishes and immediately before the upcoming
	 * 60 Hz game tick runs. Running inputUpdate() before the pump drained the mouse
	 * into mouseDX and zeroed s_mousePeekDX while redraws were still running,
	 * causing each 60 Hz game frame to snap back to an older angle (60 Hz ghosting).
	 */
	{
		const uint64_t inputStart = gevrFrameTimingNow();
		inputUpdate();
		joyPoll();
		if (g_ContInputMessageQueue.validCount == 0) {
			osContStartReadData(&g_ContInputMessageQueue);
		}
		if (inputStart) gevrFrameTimingOutside(GEVR_TIME_INPUT, gevrFrameTimingNow() - inputStart);
	}
#endif

	gevrPumpStage = 6;
	os_scheduler.frameCount++;

	if (msg) {
		*msg = (OSMesg)&os_scheduler.retraceMsg;
	}

	return 1;
}

#ifdef GEVR_WEB
/*
 * Browser non-blocking frame pump: called once per requestAnimationFrame by
 * bossWebStep(). Runs audio/music fades, advances the 60 Hz retrace clock,
 * polls SDL input, and returns 1 when a game tick is due (0 when a high-Hz
 * display only needs a look redraw or is between 60 Hz ticks).
 */
s32 gevrSchedWebBeginTick(void)
{
	static u64 nextRetraceUs;
	static u32 nextRetraceSub;
	extern void gevrAudioFrame(void);

	gevrSchedEnsureInit();
	gevrTasksThisFrame = 0;

	if (!gevrVrInitDone) {
		gevrVrFrameBegin();
	}

	const u64 now = sysGetMicroseconds();
	if (nextRetraceUs == 0 || now > nextRetraceUs + 100000ULL) {
		nextRetraceUs = now;
		nextRetraceSub = 0;
	}

	if (now + 2000ULL < nextRetraceUs) {
		extern int flatRedrawFrame(void);
		flatRedrawFrame();
		return 0;
	}

	u32 slots = 1;
	while (slots < 4 && now + 2000ULL >= nextRetraceUs + (50000ULL * slots + nextRetraceSub) / 3ULL) {
		slots++;
	}
	{
		const u64 advance = 50000ULL * slots + nextRetraceSub;
		nextRetraceUs += advance / 3ULL;
		nextRetraceSub = (u32)(advance % 3ULL);
	}
	gevrRetraceSlots = slots;

	for (u32 slot = 0; slot < slots; slot++) {
		musicFadeTick();
	}
	{
		const u64 audioNs0 = gevrPerfNs();
		for (u32 slot = 0; slot < slots; slot++) {
			gevrAudioFrame();
		}
		const u64 ns = gevrPerfNs() - audioNs0;
		gevrPerfAudioNs += ns;
		if (ns > gevrPerfAudioPeak) gevrPerfAudioPeak = ns;
	}

	{
		extern u32 gevrRetraceClockFrames;
		extern u64 gevrRetraceClockUs;
		gevrRetraceClockFrames += slots;
		gevrRetraceClockUs = now;
	}

	inputUpdate();
	joyPoll();
	if (g_ContInputMessageQueue.validCount == 0) {
		osContStartReadData(&g_ContInputMessageQueue);
	}

	os_scheduler.frameCount++;
	return 1;
}

void gevrSchedWebPresent(void)
{
	if (gevrFrameOpen) {
		const u64 t0 = gevrPerfNs();
		videoEndFrame();
		gevrPerfAdd(2, gevrPerfNs() - t0);
		gevrFrameOpen = 0;
		gevrPerfFrameDone();
	}
	gevrVrFrameEnd();
}
#endif

/*
 * sched.c (excluded) owned the RDP performance counters the LEFTOVERDEBUG speed
 * graph reads. There is no RDP here: clock 1, everything else 0, so the
 * graph's percentages divide safely.
 */
u32 *get_counters(void)
{
	static u32 counters[4] = { 1, 0, 0, 0 }; /* clock, cmd, pipe, tmem */
	return counters;
}

/* ------------------------------------------------------------ rumble pak */

/*
 * Perfect Dark's port routes the motor through libultra.c: osMotorProbe for
 * init, __osMotorAccess for start/stop, which drives inputRumble (and so the
 * Quest controller haptics). src/motor.c talks to the SI bus and is excluded.
 */
extern s32 osMotorProbe(OSMesgQueue *ctrlrqueue, OSPfs *pfs, s32 channel);
extern s32 __osMotorAccess(OSPfs *pfs, s32 cmd);

s32 osMotorInit(OSMesgQueue *q, OSPfs *pfs, int channel)
{
	return osMotorProbe(q, pfs, channel);
}

s32 osMotorStart(OSPfs *pfs) { return __osMotorAccess(pfs, MOTOR_START); }
s32 osMotorStop(OSPfs *pfs)  { return __osMotorAccess(pfs, MOTOR_STOP); }

/* ------------------------------------------------------------------- TLB */

/*
 * GoldenEye used the MIPS TLB to map a scratch block in and out. Here the
 * address space is flat, so there is nothing to map - but callers do use the
 * block as memory, so it is allocated once and handed back rather than
 * returning NULL and letting them write through it.
 */
void tlbmanageEstablishManagementTable(void) { }
void tlbmanageResetCurrentEntriesCount(void) { }
void initTLBPrepareContext(void) { }
void resolve_TLBaddress_for_InvalidHit(void) { }

u8 (*tlbmanageGetTlbAllocatedBlock(void))[TLB_BLOCK_SIZE]
{
	/* The scratch block sits at the top of the region the ROM loader allocates,
	   so that boss.c's (tlbBlock - bssEnd) still measures the heap. */
	return (u8 (*)[TLB_BLOCK_SIZE])gevrHeapTlbBlock();
}

/* --------------------------------------------------------- demo replays */

/*
 * The attract-mode demos are recorded controller streams stored in the
 * cartridge as their own segments (assets/ramrom). They are not in the file
 * table, so the manifest does not reach them; until a loader does, the table
 * points at nothing and the engine simply has no demo to play.
 */
u32 *ramrom_Dam_1, *ramrom_Dam_2;
u32 *ramrom_Facility_1, *ramrom_Facility_2, *ramrom_Facility_3;
u32 *ramrom_Runway_1, *ramrom_Runway_2;
u32 *ramrom_Silo_1, *ramrom_Silo_2;
u32 *ramrom_Frigate_1, *ramrom_Frigate_2;
u32 *ramrom_BunkerI_1, *ramrom_BunkerI_2;
u32 *ramrom_Train;

/* ---------------------------------------------------------- RSP microcode */

/*
 * The RSP microcode blobs (src/rspboot.s, src/gspboot.s). Fast3D interprets
 * display lists on the CPU, so no microcode is ever uploaded or run - these
 * exist only so the code that would have pointed the RSP at them still links.
 */
long long int rspbootTextStart[1];
long long int rspbootTextEnd[1];
long long int gsp3DTextStart[1];
long long int gsp3DDataStart[1];
long long int aspMainTextStart[1];
long long int aspMainDataStart[1];

/* Lived in init.c; only used to point OSThread stacks at the high end. */
void *setSPToEnd(u8 *stack, u32 size)
{
	return stack + size;
}

/* ---------------------------------------------------------------- misc */

/* Quiet NaN, declared by src/libultra/gu/guint.h for the trig helpers. */
float __libm_qnan_f = (float)(0.0 / 0.0);

/* Lived in the scheduler; gated debug output to stderr. */
void permit_stderr(u32 flag)
{
	(void)flag;
}

/* ------------------------------------------------------- debug output */

/*
 * The engine's debug print. On hardware it went down the SGI Indy dev link via
 * src/rmon.c, which is excluded here. Routing it to the port's log means the
 * game's own diagnostics show up in logcat next to everything else - which is
 * how anyone is going to find out what happens on the first boot.
 */
void osSyncPrintf(const char *fmt, ...)
{
	char line[1024];
	va_list args;

	va_start(args, fmt);
	vsnprintf(line, sizeof(line), fmt, args);
	va_end(args);

	sysLogPrintf(LOG_NOTE, "%s", line);
}

/* The dev-link transport itself. There is no host on the other end. */
void osReadHost(void *dramAddr, u32 nbytes)  { (void)dramAddr; (void)nbytes; }
void osWriteHost(void *dramAddr, u32 nbytes) { (void)dramAddr; (void)nbytes; }

s32 rmonGetToken(void) { return 0; }
s32 rmonStatus(void)   { return 0; }

/* --------------------------------------------------------------- printf */

/*
 * The formatter behind sprintf(). Upstream it lives in
 * src/libultrare/libc/xprintf.c, a hand-written IRIX-era implementation that is
 * not part of this build; the host C library does the same job correctly and
 * with fewer surprises around 64-bit types.
 *
 * The contract is libultra's: format, then hand the result to prout(), which
 * appends it wherever the caller wanted and returns the new write position.
 */
typedef u8 *(*gevrOutFun)(u8 *dst, const u8 *src, size_t count);

int _Printf(gevrOutFun prout, char *arg, const char *fmt, va_list args)
{
	char buf[1024];
	int n;

	n = vsnprintf(buf, sizeof(buf), fmt, args);
	if (n < 0) {
		return -1;
	}

	if (n > (int)sizeof(buf) - 1) {
		n = (int)sizeof(buf) - 1;   /* truncated, but report what was emitted */
	}

	if (prout) {
		prout((u8 *)arg, (const u8 *)buf, (size_t)n);
	}

	return n;
}
