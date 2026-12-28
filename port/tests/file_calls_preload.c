/*
 * test_game_thread_files.py: what a program asks of the disk, by thread (LD_PRELOAD, Linux).
 * Each call that goes to a drive (an open, a look, a move, a delete, a sync) on a path under
 * GEVR_FILES_IN, or under /sdcard, or a relative one, is a line in GEVR_FILES_OUT: milliseconds,
 * MAIN or other, the call, the path. While the file GEVR_FILES_SLOW names is there, every such
 * call of a thread other than the main one takes 1.5 s, as on a drive that is busy or asleep.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define REAL(name) ({ static __typeof__(&name) real; if (!real) real = (__typeof__(&name))dlsym(RTLD_NEXT, #name); real; })

static __thread int s_inside;   /* one call of the C library's may make another */

static void note(const char *call, const char *path)
{
	static int out = -2;
	const char *in = getenv("GEVR_FILES_IN"), *slow = getenv("GEVR_FILES_SLOW");
	const int isMain = syscall(SYS_gettid) == getpid();
	struct timespec t;
	char line[700];
	int n;

	if (s_inside || !path) return;
	if (path[0] == '/' && strncmp(path, "/sdcard/", 8) != 0 && (!in || strncmp(path, in, strlen(in)) != 0)) return;
	s_inside++;
	if (out == -2) {
		const char *to = getenv("GEVR_FILES_OUT");
		out = to ? REAL(open)(to, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644) : -1;
	}
	clock_gettime(CLOCK_MONOTONIC, &t);
	n = snprintf(line, sizeof(line), "%ld %s %s %s\n", t.tv_sec * 1000 + t.tv_nsec / 1000000, isMain ? "MAIN" : "other", call, path);
	if (out >= 0 && n > 0) n = (int)write(out, line, n < (int)sizeof(line) ? (size_t)n : sizeof(line) - 1);
	if (!isMain && slow && REAL(access)(slow, F_OK) == 0) usleep(1500000);
	s_inside--;
}

#define CALL(result) do { s_inside++; __typeof__(result) r = (result); s_inside--; return r; } while (0)

FILE *fopen(const char *path, const char *mode) { note(mode[0] == 'r' ? "read" : "write", path); CALL(REAL(fopen)(path, mode)); }
FILE *fopen64(const char *path, const char *mode) { note(mode[0] == 'r' ? "read" : "write", path); CALL(REAL(fopen64)(path, mode)); }
#define OPEN(name) int name(const char *path, int flags, ...) \
{ va_list ap; va_start(ap, flags); const int mode = flags & (O_CREAT | O_TMPFILE) ? va_arg(ap, int) : 0; va_end(ap); \
	note("open", path); CALL(REAL(name)(path, flags, mode)); }
OPEN(open)
OPEN(open64)
int stat(const char *path, struct stat *st) { note("stat", path); CALL(REAL(stat)(path, st)); }
int stat64(const char *path, struct stat64 *st) { note("stat", path); CALL(REAL(stat64)(path, st)); }
int lstat(const char *path, struct stat *st) { note("stat", path); CALL(REAL(lstat)(path, st)); }
int access(const char *path, int mode) { note("access", path); CALL(REAL(access)(path, mode)); }
int unlink(const char *path) { note("delete", path); CALL(REAL(unlink)(path)); }
int remove(const char *path) { note("delete", path); CALL(REAL(remove)(path)); }
int rename(const char *from, const char *to) { note("move", from); CALL(REAL(rename)(from, to)); }
int mkdir(const char *path, mode_t mode) { note("mkdir", path); CALL(REAL(mkdir)(path, mode)); }
DIR *opendir(const char *path) { note("list", path); CALL(REAL(opendir)(path)); }
int fsync(int fd) { note("sync", "a file"); CALL(REAL(fsync)(fd)); }
