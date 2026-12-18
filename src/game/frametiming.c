#include <ultra64.h>
#include "frametiming.h"
#ifdef GEVR
#include "system.h"
#endif

// data
s32 lastFrameCounter = -1;
s32 currentFrameCounter = 0;

/**
 * Appears to be rendered framerate, or some kind of counter since the last frame update.
 */
s32 speedgraphframes = 1;

#if defined(BUGFIX_R1)
// EU address D_8004111C
f32 jpD_800484CC = 1.0f;

// EU address D_80041120
f32 jpD_800484D0 = 1.0f;
#endif

s32 previousFrameCounter = -1;
s32 halfFrameCounter = 0; // half of currentFrameCounter
s32 isFrameCounterOdd = 0; // is currentFrameCounter Odd
s32 halfMinusPreviousCounter = 0; // half - previousFrameCounter
u32 copy_of_osgetcount_value_0 = 0;
u32 copy_of_osgetcount_value_1 = 0;
s32 frameDelay = 1; //usually 1



/**
 * Stores the current OS count in the two global variables.
 */
void store_osgetcount(void)
{
    copy_of_osgetcount_value_1 = osGetCount();
    copy_of_osgetcount_value_0 = copy_of_osgetcount_value_1;
}


/**
 * Updates the timing-related counters and frame information based on the given argument.
 *
 * @param deltaFrames The number of frames to add to the current frame counter.
 */
void updateFrameCounters(s32 deltaFrames)
{
    copy_of_osgetcount_value_0 = (s32) copy_of_osgetcount_value_1;
    copy_of_osgetcount_value_1 = osGetCount();

    lastFrameCounter = currentFrameCounter;
    currentFrameCounter = (s32) (currentFrameCounter + deltaFrames);
    speedgraphframes = deltaFrames;

    #ifdef BUGFIX_R1
    jpD_800484CC = (f32) deltaFrames;
    #ifdef REFRESH_PAL
    jpD_800484D0 = (jpD_800484CC * 60.0f) / 50.0f;
    #else
    jpD_800484D0 = (f32) jpD_800484CC;
    #endif
    #endif

    previousFrameCounter = (s32) halfFrameCounter;
    halfFrameCounter = (s32) (currentFrameCounter / 2);
    isFrameCounterOdd = (s32) (currentFrameCounter & 1);
    halfMinusPreviousCounter = (s32) (halfFrameCounter - previousFrameCounter);
}


/**
 * Waits until the appropriate time has passed before updating the frame counters.
 * This function effectively controls the frame rate by waiting for the next tick.
 */
void waitForNextFrame(void) //maybe WaitForTick
{
  u32 nextFrameTime; //next frame time?
#ifdef GEVR
  /*
   * osGetCount is the frame pump's retrace clock (libultra.c): it moves on
   * only while the game blocks on the frame queue, plus at most 16 ms of real
   * time inside the current frame. This loop does not block, so when no
   * retrace has come since the last tick took copy_of_osgetcount_value_1 -
   * after a stage load that showed no frame - the count stops short and the
   * wait spun for ever (the joining copy in test_mute_everyone_play, Dec 17).
   * Once the count has not moved for 20 ms, a frame is due: go on.
   */
  u32 lastCount = osGetCount();
  u64 stillSinceUs = sysGetMicroseconds();
#endif
  
  do {
    #ifdef REFRESH_PAL
    nextFrameTime = ((osGetCount() - copy_of_osgetcount_value_1) + 465525) / 931050; 
    #else
    nextFrameTime = ((osGetCount() - copy_of_osgetcount_value_1) + 387937) / 775875; //current time + 1/5
    #endif
#ifdef GEVR
    if (nextFrameTime < frameDelay) {
      const u32 count = osGetCount();
      const u64 nowUs = sysGetMicroseconds();
      if (count != lastCount) {
        lastCount = count;
        stillSinceUs = nowUs;
      } else if (nowUs - stillSinceUs > 20000) {
        sysLogPrintf(LOG_NOTE, "frame wait: no retrace since the last tick, went on after 20 ms");
        nextFrameTime = frameDelay;
        break;
      }
    }
#endif
  } while (nextFrameTime < frameDelay);

  frameDelay = 1;
#ifdef GEVR
  /*
   * D155 (gepc-ref): osGetCount is wall-clock here, not a VI-locked counter,
   * so a real stall - an asset load at a stage or cutscene boundary, a host
   * hitch - arrives as hundreds of "frames". That becomes g_ClockTimer, which
   * drives modelTickAnim's per-character tick loop and dozens of
   * for (i = 0; i < g_ClockTimer; i++) sim loops: one frame then takes seconds
   * of catch-up and feeds a bigger delta to the next. The N64 was VI-bound and
   * never produced more than a couple. Cap the catch-up at 6 (~100 ms); after a
   * hitch the game resumes at roughly real-time pace, as the console did when
   * it dropped frames.
   */
  { extern void gevrSpeedrunStep(u32 fields); gevrSpeedrunStep(nextFrameTime); }   /* the debrief's stamp */
  if (nextFrameTime > 6) {
    nextFrameTime = 6;
  }
  /*
   * GEVR_TEST_STEADY_CLOCK=1 (a play test that times the game's own seconds): every frame is
   * one tick of 1/60 s, however long it took. A busy computer (a suite running beside the game)
   * then plays the same game more slowly, not a different one: frames of up to 6 ticks walked
   * the house's guards round slower in the game's own seconds and test_house_rooms failed by
   * chance (2026-12-11). The headsets never set it.
   */
  {
    extern char *getenv(const char *);
    static s32 steady = -1;

    if (steady < 0) {
      const char *e = getenv("GEVR_TEST_STEADY_CLOCK");
      steady = e && e[0] == '1';
    }
    if (steady) {
      nextFrameTime = 1;
    }
  }
#endif
  updateFrameCounters(nextFrameTime);
}


void setFrameDelay(s32 arg0) {
    #ifdef LEFTOVERDEBUG
    frameDelay = arg0;
    #endif
}

#ifdef VERSION_EU
void eu_sub_7f0c00a4(void)
{
  
}
#endif




