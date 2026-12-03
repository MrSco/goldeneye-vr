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
static int s_read;

void gevrResumeSet(const char *where)
{
	FILE *f = fopen(fsFullPath(RESUME_FILE), "w");

	if (!f) {
		sysLogPrintf(LOG_WARNING, "resume: could not write %s", RESUME_FILE);
		return;
	}
	fprintf(f, "%s %lld\n", where && where[0] ? where : "-", (long long)time(NULL));
	fclose(f);
	sysLogPrintf(LOG_NOTE, "resume: the next run opens %s", where && where[0] ? where : "the title");
}

const char *gevrResumeWhere(void)
{
	if (!s_read) {
		char where[32] = "";
		long long written = 0;
		const char *path = fsFullPath(RESUME_FILE);
		FILE *f = fopen(path, "r");

		s_read = 1;
		if (f) {
			const int n = fscanf(f, "%31s %lld", where, &written);

			fclose(f);
			remove(path);
			if (n == 2 && strcmp(where, "-") != 0 && (long long)time(NULL) - written < RESUME_STALE_SECONDS) {
				snprintf(s_where, sizeof(s_where), "%s", where);
				sysLogPrintf(LOG_NOTE, "resume: restarted to %s", s_where);
			}
		}
	}
	return s_where;
}

int gevrResumeIs(const char *where)
{
	return where && strcmp(gevrResumeWhere(), where) == 0;
}
