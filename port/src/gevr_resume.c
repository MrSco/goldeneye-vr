/*
 * Where a restarted game comes back to (port/include/gevr_resume.h).
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "fs.h"
#include "gevr_resume.h"
#include "system.h"

#define RESUME_FILE "$S/gevr_resume.txt"
#define RESUME_STALE_SECONDS 300

static char s_where[32];
static char s_arg[32];       /* what the place is to do there (gevrResumeSetArg), this run's */
static char s_nextArg[32];   /* for the next run, written with the place */
static int s_read;

void gevrResumeSetArg(const char *arg)
{
	snprintf(s_nextArg, sizeof(s_nextArg), "%s", arg ? arg : "");
}

void gevrResumeSet(const char *where)
{
	FILE *f = fopen(fsFullPath(RESUME_FILE), "w");

	if (!f) {
		sysLogPrintf(LOG_WARNING, "resume: could not write %s", RESUME_FILE);
		return;
	}
	fprintf(f, "%s %lld%s%s\n", where && where[0] ? where : "-", (long long)time(NULL), s_nextArg[0] ? " " : "", s_nextArg);
	fclose(f);
	sysLogPrintf(LOG_NOTE, "resume: the next run opens %s%s%s", where && where[0] ? where : "the title",
	             s_nextArg[0] ? ", to " : "", s_nextArg);
	s_nextArg[0] = '\0';
}

const char *gevrResumeWhere(void)
{
	if (!s_read) {
		char where[32] = "";
		char arg[32] = "";
		long long written = 0;
		const char *path = fsFullPath(RESUME_FILE);
		FILE *f = fopen(path, "r");

		s_read = 1;
		if (f) {
			const int n = fscanf(f, "%31s %lld %31s", where, &written, arg);

			fclose(f);
			remove(path);
			if (n >= 2 && strcmp(where, "-") != 0 && (long long)time(NULL) - written < RESUME_STALE_SECONDS) {
				snprintf(s_where, sizeof(s_where), "%s", where);
				snprintf(s_arg, sizeof(s_arg), "%s", n == 3 ? arg : "");
				sysLogPrintf(LOG_NOTE, "resume: restarted to %s%s%s", s_where, s_arg[0] ? ", to " : "", s_arg);
			}
		}
	}
	return s_where;
}

int gevrResumeIs(const char *where)
{
	return where && strcmp(gevrResumeWhere(), where) == 0;
}

const char *gevrResumeArg(void)
{
	gevrResumeWhere();
	return s_arg;
}
