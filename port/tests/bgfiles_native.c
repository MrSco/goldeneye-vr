/* test_background_files.py: port/src/gevr_log.c, gevr_control.c and gevr_bean_ahead.c, the real ones, on threads */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "gevr_log.h"
#include "gevr_control.h"
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#define pipe(p) _pipe(p, 65536, _O_BINARY)
#define read(f, b, n) _read(f, b, (unsigned)(n))
#define fdopen _fdopen
#define _exit(c) TerminateProcess(GetCurrentProcess(), c)
#else
#include <unistd.h>
#endif

static int s_failed;
static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	fflush(stdout);
	s_failed += !ok;
}

static void line(int which, int who, int n)
{
	char text[64];
	gevrLogLine(which, text, (size_t)snprintf(text, sizeof(text), "%d %d\n", who, n));
}

#define EACH 4000
static int SDLCALL talker(void *arg)
{
	for (int i = 0; i < EACH; i++) line(GEVR_LOG_MAIN, (int)(size_t)arg, i);
	return 0;
}

/* every line of each talker is in the file, each one's in its order */
static int whole(const char *path, int talkers, int each)
{
	int next[16] = { 0 }, who, n, bad = 0;
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	while (fscanf(f, "%d %d\n", &who, &n) == 2) if (who < 0 || who > 15 || n != next[who]++) bad++;
	fclose(f);
	for (int i = 0; i < talkers; i++) bad += next[i] != each;
	return !bad;
}

static void onCrash(int sig)
{
	(void)sig;
	gevrLogCrash();
	line(GEVR_LOG_MAIN, 1, 0);   /* the crash's own line, by this thread */
	_exit(3);
}

static int logs(void)
{
	SDL_Thread *t[6];
	Uint64 start, longest = 0;
	int p[2], got = 0, n;
	static char buf[1 << 16];

	/* before the thread: at once */
	gevrLogOpen(GEVR_LOG_MAIN, fopen("before.log", "wb"));
	for (int i = 0; i < 3; i++) line(GEVR_LOG_MAIN, 0, i);
	check(whole("before.log", 1, 3), "a. before the writer runs, a line is in the file as it is logged");
	line(GEVR_LOG_VR, 0, 0);
	check(whole("vr_debug.txt", 1, 1), "a. and vr_debug.txt opens itself for its first");
	line(GEVR_LOG_ARG, 0, 0);   /* no --log: nowhere to go, no harm */

	gevrLogStart();
	gevrLogOpen(GEVR_LOG_MAIN, fopen("many.log", "wb"));
	for (int i = 0; i < 6; i++) t[i] = SDL_CreateThread(talker, "talker", (void *)(size_t)i);
	for (int i = 0; i < 6; i++) SDL_WaitThread(t[i], NULL);
	check(gevrLogFlush(20000) && whole("many.log", 6, EACH), "b. six threads at once: every line, each thread's in its order");

	/* a drive that takes nothing: a pipe nobody reads */
	if (pipe(p) != 0) return 1;
	gevrLogOpen(GEVR_LOG_MAIN, fdopen(p[1], "wb"));
	for (int i = 0; i < 40000; i++) {
		start = SDL_GetTicks64();
		line(GEVR_LOG_MAIN, 0, i);
		if (SDL_GetTicks64() - start > longest) longest = SDL_GetTicks64() - start;
	}
	check(longest < 200 && !gevrLogFlush(50), "c. a drive that takes nothing holds up nobody who logs");
	{
		int next = 0, who, i, at = 0;
		while (next < 40000 && (n = (int)read(p[0], buf + at, sizeof(buf) - 1 - (size_t)at)) > 0) {
			char *l = buf, *e;
			buf[at + n] = '\0';
			for (; (e = strchr(l, '\n')) != NULL; l = e + 1) if (sscanf(l, "%d %d", &who, &i) == 2 && i == next) next++; else got++;
			at = (int)strlen(l);
			memmove(buf, l, (size_t)at + 1);
		}
		check(next == 40000 && !got, "c. and has every line once it takes them again");
	}
	return s_failed;
}

/* the XBLA files' reader and what it is read through, their fopen ours: who opened what, and a drive that waits */
static _Thread_local int s_isGame;
static SDL_atomic_t s_gate, s_gameOpens, s_opens;
static char s_order[16][32];
static FILE *drive(const char *path, const char *mode)
{
	if (s_isGame) SDL_AtomicAdd(&s_gameOpens, 1);
	else {
		const int n = SDL_AtomicAdd(&s_opens, 1);
		if (n < 16) snprintf(s_order[n], sizeof(s_order[n]), "%s", path);
		while (SDL_AtomicGet(&s_gate)) SDL_Delay(1);
	}
	return fopen(path, mode);
}
#define fopen drive
#include "../src/gevr_bean_ahead.c"
#include "../src/gevr_bean_logic.c"
#undef fopen

static int SDLCALL opener(void *arg)
{
	(void)arg;
	SDL_Delay(150);
	SDL_AtomicSet(&s_gate, 0);
	return 0;
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");
	fputs(text, f);
	fclose(f);
}

static void ask(const char *a, const char *b, int keep)
{
	char places[GEVR_BEAN_PLACES][192] = { { 0 } };
	snprintf(places[0], sizeof(places[0]), "%s", a);
	if (b) snprintf(places[1], sizeof(places[1]), "%s", b);
	gevrBeanAheadFile(places, b ? 2 : 1, keep);
}

static int arrives(const char *place)
{
	for (int ms = 0; ms < 5000 && !gevrBeanAheadReady(place); ms++) SDL_Delay(1);
	return gevrBeanAheadReady(place);
}

/* the file has that text (NULL: is not there), and this many of the game's own opens told it */
static int reads(const char *path, const char *text, int opens)
{
	const int was = SDL_AtomicGet(&s_gameOpens);
	long size = 0;
	uint8_t *bytes = gevrBeanReadFile(path, 1 << 20, &size);
	const int same = text ? bytes && size == (long)strlen(text) && !memcmp(bytes, text, (size_t)size) : !bytes;
	free(bytes);
	return same && SDL_AtomicGet(&s_gameOpens) - was == opens;
}

static int there(const char *path, int is, int opens)
{
	const int was = SDL_AtomicGet(&s_gameOpens);
	return gevrBeanFileThere(path) == is && SDL_AtomicGet(&s_gameOpens) - was == opens;
}

static int ahead(void)
{
	SDL_Thread *t;
	char name[32];
	int ok = 1;

	s_isGame = 1;
	put("one", "the first");
	put("two", "the second one");
	put("three", "3");
	check(gevrBeanAheadReady("one") && reads("one", "the first", 1) && reads("none", NULL, 1), "h. never asked for: the disk's");
	ask("none", "one", 0);
	check(arrives("none") && there("none", 0, 0) && reads("none", NULL, 0) && there("one", 1, 0) && reads("one", "the first", 0),
		"h. asked for in two places: the reader has it with no look at the disk, and that the first has none");
	put("one", "written again");
	check(reads("one", "written again", 1) && reads("none", NULL, 0), "h. its first reader has it, then it is the disk's again");
	ask("none", "one", 0);
	check(arrives("none") && reads("one", "written again", 0), "h. wanted again, it is read again");
	ask("two", NULL, 1);
	check(arrives("two") && reads("two", "the second one", 0) && reads("two", "the second one", 0) && reads("two", "the second one", 0),
		"h. one that is kept is there for every reader");
	ask("gone", "gone too", 0);
	check(arrives("gone") && reads("gone", NULL, 0) && reads("gone too", NULL, 0), "h. one that is nowhere is known to be");

	gevrBeanAheadForget();
	put("two", "another folder's");
	check(gevrBeanAheadReady("two") && reads("two", "another folder's", 1), "h. forgotten: the disk's again");

	/* a drive that waits: three on their way, the reader wants the last */
	SDL_AtomicSet(&s_gate, 1);
	SDL_AtomicSet(&s_opens, 0);
	ask("one", NULL, 0);
	while (!SDL_AtomicGet(&s_opens)) SDL_Delay(1);
	ask("two", NULL, 0);
	ask("three", NULL, 0);
	check(!gevrBeanAheadReady("one") && !gevrBeanAheadReady("three"), "h. on a drive that waits, it says they are still on their way");
	t = SDL_CreateThread(opener, "opener", NULL);
	ok = reads("three", "3", 0);
	SDL_WaitThread(t, NULL);
	check(ok && arrives("two") && !strcmp(s_order[0], "one") && !strcmp(s_order[1], "three") && !strcmp(s_order[2], "two"),
		"h. one that is waited for is read next, once");

	SDL_AtomicSet(&s_gate, 1);
	SDL_AtomicSet(&s_opens, 0);
	ask("three", NULL, 0);
	while (!SDL_AtomicGet(&s_opens)) SDL_Delay(1);
	t = SDL_CreateThread(opener, "opener", NULL);
	gevrBeanAheadForget();
	SDL_WaitThread(t, NULL);
	put("three", "three");
	check(gevrBeanAheadReady("three") && reads("three", "three", 1) && reads("two", "another folder's", 1), "h. forgotten while it is read, it is gone too");

	for (int i = 0; i < 200; i++) {   /* more than it has room for */
		snprintf(name, sizeof(name), "many%d", i);
		put(name, name);
		ask(name, NULL, 0);
	}
	ok = 1;
	for (int i = 199; i >= 0; i--) {
		snprintf(name, sizeof(name), "many%d", i);
		ok &= reads(name, name, i >= 160);
	}
	check(ok, "h. more than it has room for: the rest are the disk's");
	return s_failed;
}

int main(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "";

	if (!strcmp(what, "logs")) return logs();
	if (!strcmp(what, "ahead")) return ahead();
	if (!strcmp(what, "exit") || !strcmp(what, "crash") || !strcmp(what, "restart")) {
		gevrLogStart();
		gevrLogOpen(GEVR_LOG_MAIN, fopen("end.log", "wb"));
		for (int i = 0; i < 20000; i++) line(GEVR_LOG_MAIN, 0, i);
		if (what[0] == 'e') exit(0);
		if (what[0] == 'r') {
			gevrLogCloseAll();
			line(GEVR_LOG_MAIN, 0, 20000);   /* the new run has the file: nowhere */
			_exit(0);
		}
		signal(SIGSEGV, onCrash);
		raise(SIGSEGV);
	}
	if (!strcmp(what, "stuck")) {   /* a crash while the writer hangs in a write: another log's, on a pipe nobody reads */
		int p[2];
		static char much[1 << 15];
		if (pipe(p) != 0) return 1;
		memset(much, 'x', sizeof(much));
		gevrLogStart();
		gevrLogOpen(GEVR_LOG_ARG, fdopen(p[1], "wb"));
		gevrLogOpen(GEVR_LOG_MAIN, fopen("end.log", "wb"));
		for (int i = 0; i < 10000; i++) line(GEVR_LOG_MAIN, 0, i);
		for (int i = 0; i < 8; i++) gevrLogLine(GEVR_LOG_ARG, much, sizeof(much));
		SDL_Delay(300);
		for (int i = 10000; i < 20000; i++) line(GEVR_LOG_MAIN, 0, i);
		signal(SIGSEGV, onCrash);
		raise(SIGSEGV);
	}
	if (!strcmp(what, "control")) {
		FILE *f;
		int seen = 0;
		check(!gevrControlOpen("gevr_none.txt", "r") && !gevrControlOpen("sub/gevr_none.txt", "r")
			&& !gevrControlOpen("no/such/folder/gevr_none.txt", "r"), "e. a file that is not there");
		check((f = gevrControlOpen("gevr_here.txt", "r")) != NULL, "e. one that was there before the first look");
		if (f) fclose(f);
		check((f = gevrControlOpen("other.txt", "r")) != NULL, "e. one that is no control file is asked for as it is");
		if (f) fclose(f);
		check(gevrControlThere("gevr_folder") && !gevrControlThere("gevr_nofolder"), "e. a folder");
		for (int i = 0; i < 20; i++) {   /* made, seen, gone, unseen, made again: as adb and a test do */
			f = fopen("gevr_new.tmp", "w");
			fclose(f);
			rename("gevr_new.tmp", "gevr_new.txt");
			for (int ms = 0; ms < 2000; ms += 5, SDL_Delay(5)) if ((f = gevrControlOpen("gevr_new.txt", "r")) != NULL) break;
			seen += f != NULL;
			if (f) fclose(f);
			remove("gevr_new.txt");
			seen += gevrControlOpen("gevr_new.txt", "r") == NULL;
		}
		check(seen == 40, "e. one that comes and goes twenty times is seen each time, and never once gone");
		{   /* one that stays, written again: a new stamp, once */
			long long was = gevrControlStamp("gevr_here.txt"), now = was;
			check(was != 0 && gevrControlStamp("gevr_none.txt") == 0, "e. a file that is there has a stamp, one that is not has none");
			for (int ms = 0; ms < 700; ms += 5, SDL_Delay(5)) if (gevrControlStamp("gevr_here.txt") != was) seen = 0;
			check(seen == 40, "e. left alone, it keeps it");
			f = fopen("gevr_here.txt", "w");
			fputs("more\n", f);
			fclose(f);
			for (int ms = 0; ms < 3000 && now == was; ms += 5, SDL_Delay(5)) now = gevrControlStamp("gevr_here.txt");
			check(now != was && now != 0, "e. written again, it has another");
		}
		return s_failed;
	}
	return 2;
}
