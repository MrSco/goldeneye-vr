/*
 * Whether a control file is there, without asking the disk (gevr_control.h).
 *
 * In play the game's thread tried to open some 25 files that are not there, a few times a second
 * each. A drive that is busy or asleep answers in 50 ms to seconds, not microseconds, and the
 * picture and sound stood still with it (measured 2026-12-27: opens of 2 to 22 s on a USB drive
 * two machines shared; Android's /sdcard goes through another process as well). So the names in
 * the folders they live in ("gevr_...") are kept in memory, listed at once the first time a folder
 * is asked about and from then on by a thread, and the game opens a file only once its name is in
 * the list. One that has just gone is asked for once more at most.
 * The browser has no thread for it: its files are in memory.
 */
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <SDL.h>
#include "gevr_control.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

#define PREFIX "gevr_"
#define FOLDERS 6
#define NAMES 96
#define NAME_LEN 64
#define WATCH_MS 50
#define IDLE_MS 500   /* while the game is paused or away and asks for none */

struct names {
	int n;               /* -1: more than fit, or a folder that cannot be read: every file is asked for */
	char name[NAMES][NAME_LEN];
	long long stamp[NAMES];
};
static struct folder {
	char path[512];      /* up to its last slash; "" is the working folder */
	struct names has;
} s_folders[FOLDERS];
static SDL_atomic_t s_folderCount;
static SDL_SpinLock s_lock;   /* the names, and a folder being added: held for a copy, never for the disk */
static SDL_atomic_t s_asked;  /* since the thread last looked */
static int s_started;

static void namesAdd(struct names *to, const char *name, long long stamp)
{
	if (to->n < 0) return;
	if (to->n >= NAMES || strlen(name) >= NAME_LEN) {
		to->n = -1;
		return;
	}
	to->stamp[to->n] = stamp;
	strcpy(to->name[to->n++], name);
}

#ifndef _WIN32
static long long stampOf(const struct stat *st)
{
#ifdef __APPLE__
	const long long ns = st->st_mtimespec.tv_sec * 1000000000LL + st->st_mtimespec.tv_nsec;
#else
	const long long ns = st->st_mtim.tv_sec * 1000000000LL + st->st_mtim.tv_nsec;
#endif
	return (ns ^ ((long long)st->st_size << 1)) | 1;
}
#endif

static void folderList(const char *path, struct names *to)
{
	to->n = 0;
#ifdef _WIN32
	{
		char pattern[600];
		WIN32_FIND_DATAA found;
		HANDLE h;
		snprintf(pattern, sizeof(pattern), "%s" PREFIX "*", path);
		h = FindFirstFileA(pattern, &found);
		if (h == INVALID_HANDLE_VALUE) {
			if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) to->n = -1;
			return;
		}
		do {
			const long long t = (long long)found.ftLastWriteTime.dwHighDateTime << 32 | found.ftLastWriteTime.dwLowDateTime;
			namesAdd(to, found.cFileName, (t ^ ((long long)found.nFileSizeLow << 1)) | 1);
		} while (FindNextFileA(h, &found));
		FindClose(h);
	}
#else
	{
		DIR *d = opendir(path[0] ? path : ".");
		struct dirent *e;
		if (!d) return;   /* no such folder: nothing in it */
		while ((e = readdir(d)) != NULL) {
			struct stat st;
			if (strncmp(e->d_name, PREFIX, sizeof(PREFIX) - 1) != 0 || fstatat(dirfd(d), e->d_name, &st, 0) != 0) continue;
			namesAdd(to, e->d_name, stampOf(&st));
		}
		closedir(d);
	}
#endif
}

#ifndef __EMSCRIPTEN__
static int SDLCALL controlThread(void *arg)
{
	static struct names now;
#ifndef _WIN32
	static struct { long long stamp; long listed; } seen[FOLDERS];
	long pass = 0;
#endif

	(void)arg;
	for (;;) {
		SDL_Delay(SDL_AtomicSet(&s_asked, 0) ? WATCH_MS : IDLE_MS);
#ifndef _WIN32
		pass++;
#endif
		for (int i = 0; i < SDL_AtomicGet(&s_folderCount); i++) {
#ifndef _WIN32
			/* a folder is listed again when something came or went in it (its own time says so), and
			 * now and then all the same: a file in it written again changes only its own time */
			struct stat st;
			const long long stamp = stat(s_folders[i].path[0] ? s_folders[i].path : ".", &st) == 0 ? stampOf(&st) : 0;
			if (stamp == seen[i].stamp && pass - seen[i].listed < 10) continue;
			seen[i].stamp = stamp;
			seen[i].listed = pass;
#endif
			folderList(s_folders[i].path, &now);
			SDL_AtomicLock(&s_lock);
			s_folders[i].has = now;
			SDL_AtomicUnlock(&s_lock);
		}
	}
	return 0;
}
#endif

/* the folder of a path, listed at once the first time; NULL: no room for another */
static struct folder *folderOf(const char *path, size_t len)
{
	struct names now;
	struct folder *f = NULL;
	int start = 0;

	for (int i = 0; i < SDL_AtomicGet(&s_folderCount); i++) {
		if (strncmp(s_folders[i].path, path, len) == 0 && !s_folders[i].path[len]) return &s_folders[i];
	}
	if (len >= sizeof(s_folders[0].path)) return NULL;
	{
		char at[sizeof(s_folders[0].path)];
		memcpy(at, path, len);
		at[len] = '\0';
		folderList(at, &now);
	}
	SDL_AtomicLock(&s_lock);
	if (SDL_AtomicGet(&s_folderCount) < FOLDERS) {
		f = &s_folders[SDL_AtomicGet(&s_folderCount)];
		memcpy(f->path, path, len);
		f->path[len] = '\0';
		f->has = now;
		SDL_AtomicAdd(&s_folderCount, 1);
		start = !s_started;
		s_started = 1;
	}
	SDL_AtomicUnlock(&s_lock);
#ifndef __EMSCRIPTEN__
	if (start) {
		SDL_Thread *thread = SDL_CreateThread(controlThread, "control files", NULL);
		if (thread) SDL_DetachThread(thread);
		else SDL_AtomicSet(&s_folderCount, -1);   /* nothing would ever be seen: ask the disk, as before */
	}
#endif
	return f;
}

/* its stamp in its folder's list, 0: not there, -1: only the disk can say */
static long long controlKnown(const char *path)
{
#ifdef __EMSCRIPTEN__
	(void)path;
	return -1;
#else
	const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path;
	const struct folder *f;
	long long there;

	if (SDL_AtomicGet(&s_folderCount) < 0 || strncmp(name, PREFIX, sizeof(PREFIX) - 1) != 0) return -1;
	SDL_AtomicSet(&s_asked, 1);
	f = folderOf(path, (size_t)(name - path));
	if (!f || SDL_AtomicGet(&s_folderCount) < 0) return -1;
	SDL_AtomicLock(&s_lock);
	there = f->has.n < 0 ? -1 : 0;
	for (int i = 0; i < f->has.n && !there; i++) if (strcmp(f->has.name[i], name) == 0) there = f->has.stamp[i];
	SDL_AtomicUnlock(&s_lock);
	return there;
#endif
}

long long gevrControlStamp(const char *path)
{
	const long long known = controlKnown(path);
	struct stat st;

	if (known != -1) return known;
	if (stat(path, &st) != 0) return 0;
	return (((long long)st.st_mtime << 20) ^ ((long long)st.st_size << 1)) | 1;
}

int gevrControlThere(const char *path)
{
	return gevrControlStamp(path) != 0;
}

FILE *gevrControlOpen(const char *path, const char *mode)
{
	return controlKnown(path) != 0 ? fopen(path, mode) : NULL;
}
