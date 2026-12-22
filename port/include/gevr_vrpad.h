#ifndef GEVR_VRPAD_H
#define GEVR_VRPAD_H

/*
 * Player 1's game pad in the headset, answered as a Touch pair
 * (port/vr/vr_input.cpp gevrPadAsTouch, from port/src/input.c
 * inputPadVrState), as the Vision Pro build answers one
 * (port/visionos/vos_input.mm).
 */
#define INPUT_VRPAD_A     0x001
#define INPUT_VRPAD_B     0x002
#define INPUT_VRPAD_X     0x004
#define INPUT_VRPAD_Y     0x008
#define INPUT_VRPAD_LB    0x010
#define INPUT_VRPAD_RB    0x020
#define INPUT_VRPAD_START 0x040
#define INPUT_VRPAD_BACK  0x080
#define INPUT_VRPAD_LS    0x100
#define INPUT_VRPAD_RS    0x200

#ifdef __cplusplus
extern "C" {
#endif

/* sticks: the left's x and y, the right's x and y (up positive); triggers:
 * left, right; buttons: INPUT_VRPAD_*. 0 with no pad. */
int inputPadVrState(float sticks[4], float triggers[2], unsigned int *buttons);

/*
 * The watch's Controls page (src/game/gevr_touch.c gevrPadRender): the pad
 * player plays with, as it is held now. sticks and triggers as above, raw
 * (the d-pad stays the d-pad); buttons: a bit each, SDL's
 * SDL_CONTROLLER_BUTTON_* numbers. 0 with no pad connected for them.
 */
int inputWatchPadState(int player, float sticks[4], float triggers[2], unsigned int *buttons);

/*
 * The controls (CK_*) player's binds put on a pad button (SDL's number; 30
 * the left trigger, 31 the right), any pad's, up to max of them: how many.
 */
int inputPadButtonCks(int player, int button, unsigned int *cks, int max);

/*
 * The page's keyboard and mouse (gevrKbmRender): 1 while player plays on them
 * (a press on them was the last, and they are this player's); whether a VK_*
 * key or mouse button is held (0: none, never); and the keys and mouse buttons
 * player's binds give a control (CK_*), up to max of them: how many.
 */
int inputWatchKeyboard(int player);
int inputWatchKeyHeld(unsigned int vk);
int inputCkKeys(int player, unsigned int ck, unsigned int *vks, int max);

#ifdef __cplusplus
}
#endif

#endif
