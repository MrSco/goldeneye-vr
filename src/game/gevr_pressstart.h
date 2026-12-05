#ifndef GEVR_PRESSSTART_H
#define GEVR_PRESSSTART_H

/* PRESS START when a multiplayer stage loads (gevr_pressstart.c, GE32's "Press Start") */
void gevrPressStartArm(void);                                  /* lv.c: the stage loaded */
s32  gevrPressStartWaiting(s32 slot);                          /* still waiting: stands still, takes no harm */
s32  gevrPressStartInput(s32 slot, s32 pressed, s32 anyHeld);  /* input.c: a new press lets it go; TRUE: eat this frame's input */
s32  gevrPressStartAnyWaiting(void);
Gfx *gevrPressStartDraw(Gfx *gdl);                             /* bondview2.c: the view's prompt */

#endif
