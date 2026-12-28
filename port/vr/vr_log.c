#ifdef ANDROID
#include <android/log.h>
#endif
#include <stdarg.h>
#include "vr_log.h"
#include "gevr_log.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>

void vr_log(const char* format, ...) {
#ifdef ANDROID
    /* PORT: fopen("vr_debug.txt") fails on Android, so every message here was lost; logcat instead */
    va_list ap;
    va_start(ap, format);
    __android_log_vprint(ANDROID_LOG_INFO, "GoldenEye-VR", format, ap);
    va_end(ap);
    return;
#endif
#ifdef __EMSCRIPTEN__
    /* the browser: the page's log (stdout: app.js appendLog, the log panel, ?debuglog=1's
     * console), where the engine's own lines go; a file here was in memory, never seen */
    {
        va_list ap;
        va_start(ap, format);
        vprintf(format, ap);
        va_end(ap);
        printf("\n");
        return;
    }
#endif
		/* vr_debug.txt, through the log files' writer (gevr_log.c): this opened and closed the
		 * file for each line, on the game's thread */
		char line[4096];
		time_t now;
		time(&now);
		struct tm* timeinfo = localtime(&now);
		int at = snprintf(line, sizeof(line), "[%02d:%02d:%02d] ",
				timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
		va_list args;
		va_start(args, format);
		int n = vsnprintf(line + at, sizeof(line) - at - 1, format, args);
		va_end(args);
		if (n < 0) {
				return;
		}
		if (n > (int)sizeof(line) - at - 2) {
				n = (int)sizeof(line) - at - 2;
		}
#if defined(GEVR_PC) && !defined(GEVR_WEB)
		{
			/* a test script's "wait" lines (port/pc/pc_testinput.c) */
			extern void pcTestInputLogLine(const char *line);
			pcTestInputLogLine(line + at);
		}
#endif

		line[at + n] = '\n';
		gevrLogLine(GEVR_LOG_VR, line, (size_t)(at + n + 1));
}
