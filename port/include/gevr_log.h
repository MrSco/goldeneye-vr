#ifndef GEVR_LOG_H
#define GEVR_LOG_H
#include <stddef.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

/*
 * The log files' writer (port/src/gevr_log.c). The game's thread hands a line over and goes
 * on; a thread of its own writes it.
 */
enum { GEVR_LOG_MAIN, GEVR_LOG_VR, GEVR_LOG_ARG, GEVR_LOG_FILES };   /* gevr.log, vr_debug.txt, --log's */

void gevrLogStart(void);                             /* from here on the writer thread writes; before, each line's caller */
void gevrLogOpen(int which, FILE *f);                /* an open file; the writer flushes and closes it */
void gevrLogOpenPath(int which, const char *path);   /* one opened (to append) for its first line */
void gevrLogLine(int which, const char *text, size_t n);
int gevrLogFlush(int ms);                            /* what was handed over is written; 0: not within ms */
void gevrLogCrash(void);                             /* a crash handler: the same, and each line after it at once */
void gevrLogCloseAll(void);                          /* before another run opens them */

#ifdef __cplusplus
}
#endif
#endif
