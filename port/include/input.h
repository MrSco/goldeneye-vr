#ifndef _IN_INPUT_H
#define _IN_INPUT_H

#include <PR/ultratypes.h>
#include <PR/os.h>

#define INPUT_MAX_CONTROLLERS MAXCONTROLLERS
/* Online player slots (MAX_PLAYER_COUNT): pads 4..7 have no port of their own (src/joy.c) */
#define INPUT_MAX_SLOT_PADS 8
#define INPUT_MAX_CONNECTED_CONTROLLERS 8
#define INPUT_MAX_CONTROLLER_BUTTONS 32
#define INPUT_MAX_BINDS 4

#define CONT_STICK_XNEG 0x10000
#define CONT_STICK_XPOS 0x20000
#define CONT_STICK_YNEG 0x40000
#define CONT_STICK_YPOS 0x80000

#define CONT_NUM_BUTTONS 32 // not including the stick axes



enum virtkey {
	/* same order as SDL scancodes */
	VK_KEYBOARD_BEGIN = 0,
	VK_A = 4,
	VK_Z = 29,
	VK_1 = 30,
	VK_9 = 38,
	VK_0 = 39,
	VK_RETURN = 40,
	VK_ESCAPE = 41,
	VK_BACKSPACE = 42,
	VK_SPACE = 44,
	VK_MINUS = 45,
	VK_LEFTBRACKET = 47,
	VK_RIGHTBRACKET = 48,
	VK_SEMICOLON = 51,
	VK_GRAVE = 53,
	VK_COMMA = 54,
	VK_PERIOD = 55,
	VK_F1 = 58,
	VK_F2 = 59,
	VK_F9 = 66,
	VK_DELETE = 76,
	VK_LCTRL = 224,
	VK_LSHIFT = 225,
	VK_LALT = 226,
	VK_RCTRL = 228,
	VK_RSHIFT = 229,

	/* same order as SDL mouse buttons */
	VK_MOUSE_BEGIN = 512,
	VK_MOUSE_LEFT = VK_MOUSE_BEGIN,
	VK_MOUSE_MIDDLE,
	VK_MOUSE_RIGHT,
	VK_MOUSE_X1,
	VK_MOUSE_X2,
	VK_MOUSE_WHEEL_UP,
	VK_MOUSE_WHEEL_DN,

	/* same order as SDL gamecontroller buttons plus two buttons for triggers */
	VK_JOY_BEGIN,
	VK_JOY1_BEGIN = VK_JOY_BEGIN,
	VK_JOY1_LSHOULDER = VK_JOY1_BEGIN + 9,
	VK_JOY1_RSHOULDER = VK_JOY1_BEGIN + 10,
	VK_JOY1_LTRIG = VK_JOY1_BEGIN + 30,
	VK_JOY1_RTRIG = VK_JOY1_BEGIN + 31,
	VK_JOY2_BEGIN = VK_JOY1_BEGIN + INPUT_MAX_CONTROLLER_BUTTONS,
	VK_JOY3_BEGIN = VK_JOY2_BEGIN + INPUT_MAX_CONTROLLER_BUTTONS,
    VK_JOY4_BEGIN = VK_JOY3_BEGIN + INPUT_MAX_CONTROLLER_BUTTONS,

/* VR controller buttons */
    VK_VR_BEGIN = VK_JOY_BEGIN + INPUT_MAX_CONTROLLERS * INPUT_MAX_CONTROLLER_BUTTONS,

// Left Hand (index 0)
    VK_VR_LEFT_TRIGGER = VK_VR_BEGIN,
    VK_VR_LEFT_GRIP,
    VK_VR_LEFT_X,
    VK_VR_LEFT_Y,
    VK_VR_LEFT_MENU,
    VK_VR_LEFT_THUMBSTICK_CLICK,

// Right Hand (index 1)
    VK_VR_RIGHT_TRIGGER,
    VK_VR_RIGHT_GRIP,
    VK_VR_RIGHT_A,
    VK_VR_RIGHT_B,
    VK_VR_RIGHT_THUMBSTICK_CLICK,

    VK_VR_END,

    VK_TOTAL_COUNT = VK_VR_END,
};



enum keymod {
	/* same order as SDL keymods */
	KM_LSHIFT = 0x0001,
	KM_RSHIFT = 0x0002,
	KM_LCTRL = 0x0040,
	KM_RCTRL = 0x0080,
	KM_CAPS = 0x2000,
	KM_CTRL = KM_LCTRL | KM_RCTRL,
	KM_SHIFT = KM_LSHIFT | KM_RSHIFT
};

enum contkey {
	CK_C_R,
	CK_C_L,
	CK_C_D,
	CK_C_U,
	CK_RTRIG,
	CK_LTRIG,
	CK_X, // gap in CONT_
	CK_Y, // gap in CONT_
	CK_DPAD_R,
	CK_DPAD_L,
	CK_DPAD_D,
	CK_DPAD_U,
	CK_START,
	CK_ZTRIG,
	CK_B,
	CK_A,
	CK_STICK_XNEG,
	CK_STICK_XPOS,
	CK_STICK_YNEG,
	CK_STICK_YPOS,
	CK_ACCEPT,
	CK_CANCEL,
	CK_PREV_WEAPON, // gap in CONT_: previous weapon (default: mouse wheel up)
	CK_0040 = CK_PREV_WEAPON,
	CK_0080,
	CK_0100,
	CK_0200,
	CK_0400,
	CK_0800,
	CK_1000,
	CK_2000,
	CK_4000,
	CK_8000,
	CK_RESTART, // past CONT_'s 32 bits, never a pad button: restart the mission (#280, default: Backspace)
	CK_CROUCH,  // toggle crouch, as the Quest's left stick click (default: C / Left Ctrl; no pad default: a pad playing VR clicks the stick for it)
	/* a spectator's (docs/spectator.md): read only while watching, so they may share keys with play */
	CK_SPEC_SELECT, // the player under the pointer; again, into their eyes (default: L-Click / Pad A)
	CK_SPEC_VIEW,   // the Diorama, or a player's eyes (default: Space, V / Pad Y)
	CK_SPEC_NEXT,   // the next player (default: E / RB)
	CK_SPEC_PREV,   // the previous player (default: Q / LB)
	CK_SPEC_BACK,   // out a step: a player's eyes to the Diorama, a player to the whole arena (default: Backspace, Mouse 4 / Pad B)
	CK_SPEC_HUD,    // the clean HUD, for recording (default: H / Back)
	CK_SPEC_FLOOR,  // the whole arena cut at the next floor up, past the top the lowest (default: F / Pad X)
	/* voice chat (Options > Voice, Talk): read while playing and while watching, so its keys are free in both */
	CK_TALK,        // push to talk / toggle (default: T)
	/* Co-op & Horde drop weapon (#409): default G on keyboard, R3 on gamepad */
	CK_DROP_WEAPON,
	/* the Diorama and back; a headset's keyboard: the next view (default: V; a pad holds the right stick's click a second) */
	CK_VIEW,
	CK_TOTAL_COUNT
};

enum mouselockmode {
	MLOCK_OFF = 0,
	MLOCK_ON = 1,
	MLOCK_AUTO = 2
};

// returns bitmask of connected controllers or -1 if failed
s32 inputInit(void);

// read the specified player's inputs into the N64 pad struct
// returns 0 if read, non-0 if failed
s32 inputReadController(s32 idx, OSContPad *npad);

// returns 1 if rumble is supported for specified player's controller
s32 inputRumbleSupported(s32 idx);

// returns 1 if specified player has a live controller assigned
s32 inputControllerConnected(s32 idx);

// returns bitmask of players with assigned controllers
s32 inputControllerMask(void);

// local split screen (flat builds): the join page before a Multiplayer match
// (src/game/front.c) and the players it seats
s32 inputJoinDeviceCount(void);           // devices that could join: pads, the own controls
void inputJoinBegin(void);                // open it: the device that chose Multiplayer is player 1
s32 inputJoinFrame(s32 onPrevTab, s32 onStartTab);   // 0 stay, 1 play (seated), -1 back
s32 inputJoinCount(void);
void inputJoinSetMinimum(s32 players);   // START plays once this many joined (Multiplayer 2, couch co-op 1)
s32 inputJoinMinimum(void);
void inputJoinOwnFirst(void);             // couch co-op: the keyboard/mouse (touch) seat becomes player 1
void inputCouchCoopAdopt(void);           // couch co-op began: the joined players become its seats
const char *inputJoinName(s32 player);    // the device player joined with
void inputSeatsClear(void);               // back to no join (the mode select)
s32 inputSeated(void);                    // the seated players, 0: none
s32 inputPlayerSlot(s32 player);          // the slot (device) a player reads
s32 inputPlayerRumbleSlot(s32 player);    // the slot that rumbles for it (solo: the pad played last)
s32 inputOwnPlayer(void);                 // the player the keyboard and mouse or touch drive

// get/set Input.Player%d.SwapSticks
s32 inputControllerGetSticksSwapped(s32 cidx);
void inputControllerSetSticksSwapped(s32 cidx, s32 swapped);

// get/set Input.Player%d.StickCButtons (DualAnalog is 1 if StickCButtons is 0)
s32 inputControllerGetDualAnalog(s32 cidx);
void inputControllerSetDualAnalog(s32 cidx, s32 enable);

// get/set Input.Player%d.CancelCButtons
s32 inputControllerGetCancelCButtons(s32 cidx);
void inputControllerSetCancelCButtons(s32 cidx, s32 cancel);

// get/set sensitivity for a given player
f32 inputControllerGetAxisScale(s32 cidx, s32 stick, s32 axis);
void inputControllerSetAxisScale(s32 cidx, s32 stick, s32 axis, f32 value);

// get/set deadzone for a given player
f32 inputControllerGetAxisDeadzone(s32 cidx, s32 stick, s32 axis);
void inputControllerSetAxisDeadzone(s32 cidx, s32 stick, s32 axis, f32 value);

// writes array of up to INPUT_MAX_CONNECTED_CONTROLLERS controller IDs
// for all the controllers available on this machine into out if it's not NULL
// returns number of IDs that would've been written (or were written if out is not NULL)
s32 inputGetConnectedControllers(s32 *out);

// get name of connected controller id
// returns "Invalid" on failure
const char *inputGetConnectedControllerName(s32 id);

// get id of the controller currently assigned to player cidx or -1 if none
s32 inputGetAssignedControllerId(s32 cidx);

// assign connected controller id to player cidx
// if id is -1, unassigns controller from player, if any
// returns true on success, false on failure
s32 inputAssignController(s32 cidx, s32 id);

// vk is a value from the virtkey enum above
s32 inputKeyPressed(u32 vk);
s32 inputKeyJustPressed(u32 vk);

// idx is controller index, contbtn is one of the CONT_ constants
s32 inputButtonPressed(s32 idx, u32 contbtn);

// bind virtkey vk to n64 pad #idx's button/axis ck as represented by its contkey value
// if bind is -1, picks a bind slot automatically
void inputKeyBind(s32 idx, u32 ck, s32 bind, u32 vk);

const u32 *inputKeyGetBinds(s32 idx, u32 ck);

// get VK_ value from human-readable name
s32 inputGetKeyByName(const char *name);

// get human-readable name from VK_ value
const char *inputGetKeyName(s32 vk);

// get CK_ value from human-readable name
s32 inputGetContKeyByName(const char *name);

// get human-readable name from CK_ value
const char *inputGetContKeyName(u32 ck);

// strength is 0 .. 1; 0 strength turns it off
void inputRumble(s32 idx, f32 strength, f32 time);

f32 inputRumbleGetStrength(s32 cidx);
void inputRumbleSetStrength(s32 cidx, f32 val);

// Direct weapon and damage haptics for VR and controller rumble
void gevrRumbleGunfire(s32 hand, s32 item_id);
void gevrRumbleDamage(f32 damage_amount, s32 is_explosion);
s32 gevrIsThrowable(s32 item);
float get_analog_value(int hand_index, const char *input_name);

// locks the mouse cursor in the window and makes it invisible if argument is true
void inputLockMouse(s32 lock);

// returns the current state of the above
s32 inputMouseIsLocked(void);

// sets x, y to mouse position in native viewport coordinates (ie, 320x240 most of the time)
// returns true if mouse has moved this input frame
s32 inputMouseGetPosition(s32 *x, s32 *y);

// returns changes in mouse position since last frame, in window coordinates
void inputMouseGetRawDelta(s32 *dx, s32 *dy);

// returns changes in mouse position since last frame, scaled by sensitivity
// returns 0, 0 when the mouse is not locked into the window
void inputMouseGetScaledDelta(f32 *dx, f32 *dy);
#if defined(GEVR_PC) || defined(GEVR_FLAT)
void inputMouseGetLookDeg(f32 *dxdeg, f32 *dydeg);   // mouse look, degrees this poll (Project Midas)
#endif
#ifdef GEVR_PC_FLAT
// the free mouse over the game's picture (u, v 0..1, v down) for the front
// end's cursor: 0 = not over the window, 1 = over it, 2 = and it moved
s32 inputMenuPointer(f32 *u, f32 *v);
#endif

// returns changes in mouse position since last frame, scaled by absolute sensitivity
// returns 0, 0 when the mouse is not locked into the window
void inputMouseGetAbsScaledDelta(f32 *dx, f32 *dy);

void inputMouseGetSpeed(f32 *x, f32 *y);
void inputMouseSetSpeed(f32 x, f32 y);

s32 inputMouseIsEnabled(void);
void inputMouseEnable(s32 enabled);

// call this every frame
void inputUpdate(void);
// the game's tick took the samples polled so far (src/joy.c): a press kept for it is done
void inputSamplesTaken(void);
// the panel's own presses, a tap between two of its frames too: call inputPanelFrame once a
// frame it is up, then ask (a pad's SDL_CONTROLLER_BUTTON_*, a key's SDL_SCANCODE_*)
struct _SDL_GameController;
void inputPanelFrame(void);
s32 inputPanelPadButton(struct _SDL_GameController *pad, s32 button);
s32 inputPanelKey(s32 scancode, s32 held);
void inputPanelForget(void);   // as it opens: nothing pressed before is its

// call this before configSave()
void inputSaveBinds(void);
void inputSaveConfigNow(void);
void inputLoadBindsNow(void);

// reset given player's binds to either PC or N64 defaults
void inputSetDefaultKeyBinds(s32 cidx, s32 n64mode);
void inputResetClassBinds(s32 cidx, s32 isGamepad);

// per-device-class (keyboard/mouse vs gamepad) Primary (0) / Secondary (1) bind helpers
u32 inputGetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot);
void inputSetClassBind(s32 cidx, u32 ck, s32 isGamepad, s32 slot, u32 vk);
const char *inputGetKeyDisplayName(s32 vk);
/* the Gamepad tab's writes: every pad alike */
void inputPadSetBindAll(u32 ck, s32 slot, u32 vk);
void inputPadResetBindsAll(void);
void inputPadSetSticksSwappedAll(s32 swapped);
void inputPadSetMoveAll(f32 deadzone, f32 scale);
s32 inputCountKeyBinds(s32 cidx, u32 vk, s32 isGamepad, const u32 *actions, s32 actionCount);

/*
 * A spectator's input this frame (gevr_spectator.c, docs/spectator.md): the
 * CK_SPEC_* actions' presses from player 1's keyboard, mouse and pad, the free
 * pointer over the picture, the mouse's drags and wheel, and the pad's sticks.
 */
typedef struct GevrSpecInput {
    u32 pressed;          /* 1 << (ck - CK_SPEC_SELECT): pressed this frame */
    u32 held;
    s32 pointer;          /* the mouse is over the picture at u, v (0..1, v down) */
    f32 u, v;
    s32 mouseL, mouseR, mouseM;   /* held */
    s32 mouseDX, mouseDY; /* window pixels this frame */
    s32 wheel;            /* +1 up (in), -1 down */
    f32 pan[2];           /* walk keys, left stick: x right, y forward */
    f32 orbit[2];         /* look keys, right stick: x right, y up */
    f32 zoom;             /* the pad's triggers: + in */
} GevrSpecInput;
void inputSpecRead(GevrSpecInput *in);

/* The device the player last used: the prompts name its buttons */
enum { INPUT_DEVICE_KBM = 0, INPUT_DEVICE_PAD = 1, INPUT_DEVICE_TOUCH = 2 };
enum { INPUT_PAD_XBOX = 0, INPUT_PAD_PLAYSTATION = 1, INPUT_PAD_NINTENDO = 2 };
s32 inputLastDevice(void);
s32 inputPadFamily(void);
/* the first key or button bound to ck on the device last used, as a prompt
 * names it ("L-Click", "Cross", "RB"); "" when nothing is bound there */
const char *inputPromptName(u32 ck);
/* a hint line with {A} {B} {START} {LR} {STICK} named for the input in use
 * (docs/in-game-launcher.md step 9); slot -1: the menus, else a match's player */
const char *gevrHint(const char *fmt);
const char *gevrHintKeys(s32 slot, const char *fmt);

// rising-edge check for CK_PREV_WEAPON (consumed once per press)
s32 inputConsumePrevWeapon(s32 player);
// rising-edge check for CK_DROP_WEAPON / Touch DROP / VR drop (consumed once per press)
s32 inputConsumeDropWeapon(s32 player);
s32 inputConsumeVrDropWeapon(s32 player, s32 hand);
void inputQueueDropWeapon(s32 player);   // the cheat hook's "dropgun": a press of Drop weapon

// raw input & capture-mode suppression for the launcher/pause keybind UI
s32 inputGetRawInput(void);
void inputSetRawInput(s32 enable);
s32 inputIsBindingCapture(void);
void inputSetBindingCapture(s32 active);

// clear or get the last pressed button
void inputClearLastKey(void);
s32 inputGetLastKey(void);

// get/set Input.MouseLockMode
s32 inputGetMouseLockMode(void);
void inputSetMouseLockMode(s32 lockmode);

// same as inputLockMouse but works only if mouse is enabled and lockmode == MLOCK_AUTO
s32 inputAutoLockMouse(s32 wantlock);

// show/hide mouse cursor; if mouse lock is on the cursor is always hidden
void inputMouseShowCursor(s32 show);

/* the game's text box takes typing; text: what it holds now (Vision Pro's field starts from it) */
void inputStartTextInput(const char *text);
void inputStopTextInput(void);
/* The platform's keyboard for a text box, the game's or an in-game panel's: SDL's (a phone's
 * or the Quest's; a desktop has its own), Vision Pro's window (no SDL video there), and on a
 * phone's browser the page's (port/web/shell/app.js). text: the box's text now. */
void inputKeyboardShow(s32 on, const char *text, s32 multiline);
s32 inputKeyboardShown(void);   /* the last inputKeyboardShow opened one */
/* a keyboard that sends the whole text (Vision Pro's field) for the game's box: it replaces
 * the box's; submit is its Return */
void inputTextReplace(const char *utf8, s32 submit);
s32 inputIsTextInputActive(void);
// a gamepad's B or Back pressed since the last call (the pads themselves: while a box
// takes text their buttons reach nothing else), a text box's way out
s32 inputTextPadDone(void);
// the mouse's left button (a tap, the test rig's click) pressed since the last call:
// a menu's pointer still chooses while a box takes text, which mutes its buttons
s32 inputTextClick(void);
s32 inputMenuClickHeld(void);

void inputClearLastTextChar(void);
char inputGetLastTextChar(void);

s32 inputTextHandler(char *out, const u32 outSize, s32 *curCol, s32 oskCharsOnly);

void inputClearClipboard(void);
const char *inputGetClipboard(void);
void inputCopyText(const char *text);   // to the system's clipboard (the browser's on the web)

// returns keymod values
u32 inputGetKeyModState(void);

// setup default VR bindings for player cidx
void inputSetupVRBindings(s32 cidx); // VR

#include "gevr_vrpad.h"   // player 1's pad in the headset (inputPadVrState)


#endif
