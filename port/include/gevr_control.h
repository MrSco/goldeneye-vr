#ifndef GEVR_CONTROL_H
#define GEVR_CONTROL_H
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

/*
 * The control files (gevr_*.txt: the test hooks, the tuning files and debug switches), which the
 * game looks for again and again while it plays and which are nearly always not there
 * (port/src/gevr_control.c). fopen for one of them, but the disk is asked only when it is there:
 * a thread watches the folders. A file that appears is seen within a twentieth of a second.
 */
FILE *gevrControlOpen(const char *path, const char *mode);
int gevrControlThere(const char *path);   /* a file or a folder */
long long gevrControlStamp(const char *path);   /* 0: not there; another number when it was written again (within half a second) */

#ifdef __cplusplus
}
#endif
#endif
