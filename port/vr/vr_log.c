#ifdef ANDROID
#include <android/log.h>
#endif
#include <stdarg.h>
#include "vr_log.h"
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
		FILE* logfile = fopen("vr_debug.txt", "a");
		if (!logfile) {
				return;
		}

		// Add timestamp
		time_t now;
		time(&now);
		struct tm* timeinfo = localtime(&now);
		fprintf(logfile, "[%02d:%02d:%02d] ",
				timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);

		// Write message
		va_list args;
		va_start(args, format);
		vfprintf(logfile, format, args);
		va_end(args);
#if defined(GEVR_PC) && !defined(GEVR_WEB)
		{
			/* a test script's "wait" lines (port/pc/pc_testinput.c) */
			extern void pcTestInputLogLine(const char *line);
			char line[1024];
			va_start(args, format);
			vsnprintf(line, sizeof(line), format, args);
			va_end(args);
			pcTestInputLogLine(line);
		}
#endif

		fprintf(logfile, "\n");
		fflush(logfile);
		fclose(logfile);
}
