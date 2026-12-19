/*
 * One file over another (gevr_fsreplace.h). On its own, with nothing of the
 * game's, so every build and every native test harness can link it.
 */
#include "gevr_fsreplace.h"

#include <errno.h>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>

/* the callers log strerror(errno), which MoveFileEx does not set */
static int replaceFailed(void)
{
	switch (GetLastError()) {
	case ERROR_FILE_NOT_FOUND:
	case ERROR_PATH_NOT_FOUND: errno = ENOENT; break;
	case ERROR_ACCESS_DENIED: errno = EACCES; break;
	case ERROR_SHARING_VIOLATION:
	case ERROR_LOCK_VIOLATION: errno = EBUSY; break;
	case ERROR_NOT_SAME_DEVICE: errno = EXDEV; break;
	case ERROR_DISK_FULL: errno = ENOSPC; break;
	default: errno = EIO; break;
	}
	return 0;
}
#endif

int gevrFileReplace(const char *from, const char *to)
{
#ifdef _WIN32
	/* rename() does not replace there, and remove-then-rename loses the old file if the move fails */
	wchar_t wf[1100], wt[1100];
	if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, from, -1, wf, 1100)
	    && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, to, -1, wt, 1100)
	    && MoveFileExW(wf, wt, MOVEFILE_REPLACE_EXISTING))
		return 1;
	/* not UTF-8, or not there as UTF-8: the ANSI code page, as fopen() and rename() read it
	 * (a launcher path from _fullpath, in a folder with an accent) */
	return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? 1 : replaceFailed();
#else
	return rename(from, to) == 0;
#endif
}
