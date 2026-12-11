/*
 * Your House, a headset: where the eye is drawn from (bondview2.c, the camera).
 *
 * Playing, Bond is the head (gevrHouseHeadSeat seats him there each tick), so the eye is
 * his. Down or dead the body stays where it fell and the eye is the real head. Paused
 * too (owner, 2026-12-09: "When I pause the game on my Quest headset and move around,
 * walk around my house, the windows and objects kind of float and move around with me
 * instead of staying pinned... After I unpause it, they fix themselves"): the pause
 * stops the body (or leaves it to the head seat, with the menu's own head offset on
 * top), so the eye is the real head then as well, every frame, and never the menu's
 * offset.
 *
 * view_lock: the house view lock holds (a stereo Your House round, this headset's own
 * player); head_lock: Bond himself follows the head (alive, not down); paused: the
 * pause window, the watch, or the world stopped.
 */
#ifndef GEVR_HOUSE_EYE_H
#define GEVR_HOUSE_EYE_H

static inline int gevrHouseEyeIsHead(int view_lock, int head_lock, int paused)
{
    return view_lock && (!head_lock || paused);
}

#endif
