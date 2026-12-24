/*
 * What a mission played in the Diorama counts for (docs/mixed-reality.md).
 *
 * The table shows round corners and through roofs, and Bond's aim there finds
 * guards by itself, so a run in it is not a run by GoldenEye's rules (owner,
 * 2026-12-22: "we have to disqualify achievements and unlocks when using
 * diorama modes"). The mission still counts as completed and opens the next;
 * it earns no achievement (gevr_achievements_game.c), no cheat and no best time
 * (file.c), and its ghost is unranked (gevr_ghost.c). One rule for every
 * Diorama played in: a headset's and a flat screen's. Watching counts for
 * nothing either way.
 *
 * In all more than DIORAMA_COUNTS_S of play in it: the headset's stick hold
 * steps from Stereo through the Diorama to the flat screen, and passing by is
 * no use of it.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "player.h"
#include "system.h"

#define DIORAMA_COUNTS_S 3.0f

extern int vr_mr_diorama_playing(void);   /* vr_mr.cpp */
extern int gevrSpectating(void);
extern f32 g_GlobalTimerDelta;
extern s32 g_ClockTimer;
extern void gevrNotifyModeChange(const char *label);

static f32 s_played;   /* seconds of this mission in the Diorama */

/* prop.c, a stage loads: the title too shows the debrief, whose mission this still is */
void gevrDioramaStageReset(s32 stage)
{
    if (stage != LEVELID_TITLE)
    {
        s_played = 0.0f;
    }
}

/* this mission was played in the Diorama */
s32 gevrDioramaUsed(void)
{
    return s_played > DIORAMA_COUNTS_S;
}

/* bondview2.c gevrStereoFrame, every frame in a level */
void gevrDioramaWatch(void)
{
    const s32 was = gevrDioramaUsed();

    if (g_ClockTimer <= 0 || !vr_mr_diorama_playing() || gevrSpectating())
    {
        return;
    }
    if (!was)
    {
        s_played += g_GlobalTimerDelta / 60.0f;
    }
    if (!was && gevrDioramaUsed() && gevrSoloRules())
    {
        /* said once a mission, as it starts to matter */
        gevrNotifyModeChange("Diorama: no achievements or best time");
        sysLogPrintf(LOG_NOTE, "diorama: this mission is played in it: no achievement, cheat or best time");
    }
}
