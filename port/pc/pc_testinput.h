/* Scripted test input for the PC game (pc_testinput.c). */
#ifndef GEVR_PC_TESTINPUT_H
#define GEVR_PC_TESTINPUT_H

#include <PR/ultratypes.h>

#ifdef __cplusplus
extern "C" {
#endif

s32 pcTestInputActive(void);
s32 pcTestInputPadAllowed(s32 jidx);
void pcTestInputFrame(s32 *mdx, s32 *mdy, u32 *buttons, s32 *lock);
s32 pcTestInputKey(s32 scancode);
const char *pcTestInputTakeShot(void);
u32 pcTestInputOwnPresses(void);
s32 pcTestInputTakeBurst(char *name, s32 len);
s32 pcTestInputPointer(s32 *x, s32 *y);
s32 pcTestInputMouse(f32 *fx, f32 *fy);
s32 pcTestInputFingerDown(s64 touch, s64 finger);
s32 pcTestInputLeftDown(void);
s32 pcTestInputTakePick(char *out, s32 outLen);
s32 pcTestInputPadState(s32 pad, u32 *buttons, f32 *axes);
void pcTestInputLogLine(const char *line);
void pcTestInputBurstDone(void);

#ifdef __cplusplus
}
#endif

#endif
