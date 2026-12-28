/*
 * The log files, written off the game's thread.
 *
 * Each line was written and flushed by whoever logged it, and vr_debug.txt opened and closed
 * for it: in play that is the game's own thread, between two frames. On a slow or sleeping
 * drive (a USB disk, a busy one, a virus scanner) one such call takes anything from 50 ms to
 * seconds, and the picture and sound stood still with it (measured 2026-12-27: opens of 2 to
 * 22 s on a USB drive two machines shared). Now a line goes into a ring in memory, in order,
 * and one thread writes them all as they come: a millisecond or so behind.
 *
 * Nothing is lost by it: the game's end (atexit), a restart (gevrLogCloseAll) and a crash
 * (gevrLogCrash, port/src/crash.c) wait for what is still in the ring, a crash's own lines are
 * then written by the crashing thread as before (and what waits, when the writer is the one that
 * crashed or its drive hangs), and a full ring waits rather than drops. Only
 * a process ended from outside can lose its last millisecond.
 * No thread in the browser (its files are in memory), in the dedicated server or in a test
 * that never calls gevrLogStart: there each line is written at once.
 */
#include <string.h>
#include <stdlib.h>
#include <SDL.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#define fileno _fileno
#define fdopen _fdopen
/* not _dup: it waits for a write on the same descriptor to end */
static int logDup(int fd)
{
	const HANDLE of = (HANDLE)_get_osfhandle(fd), us = GetCurrentProcess();
	HANDLE own;
	return of != INVALID_HANDLE_VALUE && DuplicateHandle(us, of, us, &own, 0, FALSE, DUPLICATE_SAME_ACCESS)
		? _open_osfhandle((intptr_t)own, _O_APPEND | _O_BINARY) : -1;
}
#else
#include <unistd.h>
#define logDup dup
#endif
#include "gevr_log.h"

#define RING (1u << 20)
#define RECORD 4u   /* a line's head: its file, then its length */

static struct {
	FILE *f;
	int fd;            /* f's: fileno() waits for a stream in use on some systems (gevrLogCrash) */
	char path[1024];
} s_files[GEVR_LOG_FILES] = { [GEVR_LOG_VR] = { NULL, -1, "vr_debug.txt" } };
static unsigned char s_ring[RING];
static unsigned s_head, s_tail;   /* bytes ever put in and taken out: their difference is what waits */
static int s_busy;                /* the writer has taken bytes it has not written yet */
static int s_at;                  /* the file it writes them to */
static SDL_mutex *s_lock;
static SDL_cond *s_wake, *s_done;
static SDL_atomic_t s_running;    /* the writer thread writes; 0: whoever logs does */

static void logPut(int which, const char *text, size_t n)
{
	if (!s_files[which].f && s_files[which].path[0]) {
		gevrLogOpen(which, fopen(s_files[which].path, which == GEVR_LOG_VR ? "a" : "ab"));
	}
	if (s_files[which].f) fwrite(text, 1, n, s_files[which].f);
}

static void logFlushFiles(void)
{
	for (int i = 0; i < GEVR_LOG_FILES; i++) if (s_files[i].f) fflush(s_files[i].f);
}

static void ringCopyIn(const void *from, unsigned n)
{
	const unsigned at = s_head & (RING - 1), first = n < RING - at ? n : RING - at;

	memcpy(s_ring + at, from, first);
	memcpy(s_ring, (const char *)from + first, n - first);
	s_head += n;
}

static void ringCopyOut(void *to, unsigned n)
{
	const unsigned at = s_tail & (RING - 1), first = n < RING - at ? n : RING - at;

	memcpy(to, s_ring + at, first);
	memcpy((char *)to + first, s_ring, n - first);
	s_tail += n;
}

static int SDLCALL logThread(void *arg)
{
	static char line[1 << 16];

	(void)arg;
	SDL_LockMutex(s_lock);
	for (;;) {
		while (s_head == s_tail) {
			s_busy = 0;
			SDL_CondBroadcast(s_done);
			SDL_CondWait(s_wake, s_lock);
		}
		s_busy = 1;
		while (s_head != s_tail) {
			unsigned char head[RECORD];
			unsigned n;
			ringCopyOut(head, RECORD);
			n = head[1] | head[2] << 8 | (unsigned)head[3] << 16;
			ringCopyOut(line, n);
			SDL_CondBroadcast(s_done);   /* there is room for one that waits */
			SDL_UnlockMutex(s_lock);
			if (head[0] != s_at && s_files[s_at].f) fflush(s_files[s_at].f);   /* one log that hangs keeps no other's lines */
			s_at = head[0];
			logPut(head[0], line, n);
			SDL_LockMutex(s_lock);
		}
		SDL_UnlockMutex(s_lock);
		logFlushFiles();
		SDL_LockMutex(s_lock);
	}
	return 0;
}

/* all that was handed over is written, within ms: 1 */
static int logDrain(int ms)
{
	const Uint64 end = SDL_GetTicks64() + (Uint64)ms;

	/* a crash may have come with the lock held: asked for, never waited on */
	for (;;) {
		if (SDL_TryLockMutex(s_lock) == 0) {
			const int all = s_head == s_tail && !s_busy;
			SDL_UnlockMutex(s_lock);
			if (all) return 1;
		}
		if (SDL_GetTicks64() >= end) return 0;
		SDL_Delay(1);
	}
}

/* From here on whoever logs writes (another exit handler, say); the lines before it are written */
static int logStop(int ms)
{
	if (!SDL_AtomicGet(&s_running)) return 1;
	SDL_LockMutex(s_lock);   /* no line on its way into the ring is left behind there */
	SDL_AtomicSet(&s_running, 0);
	SDL_UnlockMutex(s_lock);
	return logDrain(ms);
}

static void logAtExit(void)
{
	logStop(10000);
}

void gevrLogStart(void)
{
#if !defined(__EMSCRIPTEN__) && !defined(GEVR_HEADLESS)
	SDL_Thread *thread;

	if (SDL_AtomicGet(&s_running) || s_lock) return;
	s_lock = SDL_CreateMutex();
	s_wake = SDL_CreateCond();
	s_done = SDL_CreateCond();
	if (!s_lock || !s_wake || !s_done) return;
	thread = SDL_CreateThread(logThread, "log", NULL);
	if (!thread) return;
	SDL_DetachThread(thread);
	SDL_AtomicSet(&s_running, 1);
	atexit(logAtExit);
#endif
}

void gevrLogOpen(int which, FILE *f)
{
	s_files[which].fd = f ? fileno(f) : -1;
	s_files[which].f = f;
}

void gevrLogOpenPath(int which, const char *path)
{
	snprintf(s_files[which].path, sizeof(s_files[which].path), "%s", path);
}

void gevrLogLine(int which, const char *text, size_t n)
{
	unsigned char head[RECORD];

	if (which < 0 || which >= GEVR_LOG_FILES || (!s_files[which].f && !s_files[which].path[0])) return;
	if (n > 1 << 15) n = 1 << 15;
	if (!SDL_AtomicGet(&s_running)) {
		logPut(which, text, n);
		if (s_files[which].f) fflush(s_files[which].f);
		return;
	}
	head[0] = (unsigned char)which;
	head[1] = (unsigned char)n;
	head[2] = (unsigned char)(n >> 8);
	head[3] = (unsigned char)(n >> 16);
	SDL_LockMutex(s_lock);
	if (!SDL_AtomicGet(&s_running)) {   /* it stopped as this came */
		SDL_UnlockMutex(s_lock);
		gevrLogLine(which, text, n);
		return;
	}
	while (RING - (s_head - s_tail) < n + RECORD) SDL_CondWait(s_done, s_lock);   /* a megabyte behind: as slow as the drive, as before */
	ringCopyIn(head, RECORD);
	ringCopyIn(text, (unsigned)n);
	SDL_CondSignal(s_wake);
	SDL_UnlockMutex(s_lock);
}

int gevrLogFlush(int ms)
{
	return !SDL_AtomicGet(&s_running) || logDrain(ms);
}

void gevrLogCrash(void)
{
	static char line[1 << 16];
	const int done = gevrLogFlush(3000);

	SDL_AtomicSet(&s_running, 0);
	if (done) return;
	/* The writer is the one that crashed, or stays in a write: each stream it may hold is replaced
	 * by one of this thread's own on the same file, and what waits is written here */
	for (int i = 0; i < GEVR_LOG_FILES; i++) {
		const int fd = s_files[i].f ? logDup(s_files[i].fd) : -1;
		FILE *own = fd >= 0 ? fdopen(fd, "ab") : NULL;
		if (own) s_files[i].f = own;
	}
	for (int i = 0; SDL_TryLockMutex(s_lock) != 0; i++) {   /* a line on its way in; not one that never gets there */
		if (i == 200) return;
		SDL_Delay(1);
	}
	while (s_head - s_tail >= RECORD && s_head - s_tail <= RING) {
		unsigned char head[RECORD];
		unsigned n;
		ringCopyOut(head, RECORD);
		n = head[1] | head[2] << 8 | (unsigned)head[3] << 16;
		if (n > s_head - s_tail || n > sizeof(line)) break;   /* the crash came as it was put in */
		ringCopyOut(line, n);
		if (head[0] == GEVR_LOG_MAIN || head[0] != s_at) logPut(head[0], line, n);   /* gevr.log is worth a hang, the others not */
	}
	SDL_UnlockMutex(s_lock);
	logFlushFiles();
}

void gevrLogCloseAll(void)
{
	if (!logStop(10000)) return;   /* the writer still uses them: left open */
	for (int i = 0; i < GEVR_LOG_FILES; i++) {
		if (s_files[i].f) fclose(s_files[i].f);
		s_files[i].f = NULL;   /* one with a path is opened again for a line that still comes */
	}
}
