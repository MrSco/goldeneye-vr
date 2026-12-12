/* port/tests/test_romcampaign.py's Enemy Xenias check: what gevr_modpack.c needs from the game beyond the
 * binder harness (the file system; the harness logs). */
#include "fs.h"

#include <stdio.h>

const char *fsFullPath(const char *relPath)
{
    return relPath;
}

FILE *fsFileOpenWrite(const char *relPath)
{
    (void)relPath;
    return NULL;
}
