#ifndef GEVR_RESUME_H
#define GEVR_RESUME_H

/*
 * Where a restarted game comes back to (docs/in-game-launcher.md, Restart
 * Game). The game boots straight to its front end; a choice that needs a
 * fresh boot (a campaign, an art set, packs) or the end of an online match
 * restarts the app, and the new run opens the place the old one named.
 *
 * gevrResumeSet writes it beside goldeneye-vr.ini before the restart; the
 * first gevrResumeWhere of the new run reads and removes the file, so a place
 * is opened once. A stale file (a crash before the restart) is ignored.
 */

#define GEVR_RESUME_OPTIONS  "options"    /* the file select, the Options panel open */
#define GEVR_RESUME_LAUNCHER "launcher"   /* the pre-game launcher (until the folders replace it) */

#ifdef __cplusplus
extern "C" {
#endif

void gevrResumeSet(const char *where);
/* restart the app (vr_launcher.cpp: Android's activity, the PC's process, the
 * web page; iOS closes), the new run opening there */
void gevrRestartTo(const char *where);
/* the place this run was restarted to, "" when none; the same all run long */
const char *gevrResumeWhere(void);
/* whether this run was restarted to that place */
int gevrResumeIs(const char *where);

#ifdef __cplusplus
}
#endif

#endif
