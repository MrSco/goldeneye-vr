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
#define GEVR_RESUME_ONLINE   "online"     /* Multiplayer's Online folder: an online match left */

#ifdef __cplusplus
extern "C" {
#endif

void gevrResumeSet(const char *where);
/* what the next run is to do there, one word ("join:CODE": the Online folder joins
 * that game), written with the place by the next gevrResumeSet */
void gevrResumeSetArg(const char *arg);
/* restart the app (vr_launcher.cpp: Android's activity, the PC's process, the
 * web page; iOS closes), the new run opening there */
void gevrRestartTo(const char *where);
/* out of the match: the goodbye (the host frees the slot at once), then a
 * restart to the Online folder (couch co-op's, which is on this machine only,
 * to the launcher); a dedicated server ends (server_host.c) */
void gevrLeaveMatch(void);
/* the place this run was restarted to, "" when none; the same all run long */
const char *gevrResumeWhere(void);
/* whether this run was restarted to that place */
int gevrResumeIs(const char *where);
/* that place's word (gevrResumeSetArg), "" when none */
const char *gevrResumeArg(void);

#ifdef __cplusplus
}
#endif

#endif
