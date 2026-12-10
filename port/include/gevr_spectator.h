#ifndef GEVR_SPECTATOR_H
#define GEVR_SPECTATOR_H

/*
 * Watching a match (docs/spectator.md): port/src/gevr_spectator.c.
 *
 * A permanent spectator starts at the Diorama, the whole arena seen from above
 * with its roofs cut away, on every platform: over a table in a headset, on a
 * flat screen from a virtual head that orbits it. A player picked there (a
 * click, a pad's shoulder buttons, a headset's pointing hand) is followed and
 * named on a card with their score; picked again (or pulled to the face from
 * the table in a headset) the view goes into their eyes, exactly what they
 * see. Back out to the Diorama at any time.
 */

#ifdef __cplusplus
extern "C" {
#endif

enum { GEVR_SPEC_DIORAMA = 0, GEVR_SPEC_PLAYER = 1 };

int  gevrSpecActive(void);          /* this machine's permanent spectator, in a level */
int  gevrSpecView(void);            /* GEVR_SPEC_* */
int  gevrSpecArena(void);           /* the Diorama shows the whole arena, not the player followed */
int  gevrSpecDioramaWanted(void);   /* the stereo decision's: the Diorama, whatever the Play mode */
int  gevrSpecWantsPointer(void);    /* a flat screen's mouse is a pointer for picking players */
int  gevrSpecShowsGun(void);        /* a screen showing a player's eyes has their gun in hand */
int  gevrSpecArenaFloor(float *y);
/* where the game's sounds are heard from while watching at the Diorama (gevr_sndpath.c):
 * 2 the arena (pos, scale), 1 following, 0 their eyes or not watching */
int  gevrSpecListener(float pos[3], float fwd[3], float up[3], float *scale);
void gevrSpecWaitingKeys(char *out, int size);   /* a waiting late joiner's keys, for its label */  /* the floor the arena is cut at: the one most players stand on (bondview2.c) */
void gevrSpecFrame(void);           /* once a frame, after the stereo decision (lv.c) */

/* the moves, from any device: a flat screen's input (gevr_spectator.c), a headset's (input.c) */
void gevrSpecFocus(int slot);       /* the Diorama follows that player (-1: the whole arena) */
void gevrSpecJumpIn(int slot);      /* into that player's eyes (-1: the player followed) */
void gevrSpecBack(void);            /* a player's eyes to the Diorama; a followed player to the arena */
void gevrSpecStep(int direction);   /* the next (+1) or previous (-1) player, in either view */
void gevrSpecToggleCleanHud(void);
/* the arena cut at the next floor up the players have stood on, past the top the lowest
 * (owner, 2026-12-02: the Diorama could not tell which floor was wanted); framed
 * afresh, the players' floor again */
void gevrSpecFloorNext(void);
int  gevrSpecFloorText(char *out, int size);   /* "FLOOR 2 OF 3", "" with one floor */
/* a headset in a player's eyes (owner, 2026-12-02: "like their first-person view"):
 * their view on the virtual screen, their gun in hand. Never stereo where they stand:
 * the world moving under a still body sickens (owner, the same day) */
int  gevrSpecEyesOnScreen(void);    /* the stereo decision's (bondview2.c): the screen now */
/* the hand whose pointer shows (vr_openxr.cpp: the menu laser's, the controller whose
 * button was pressed last; flat_headset.c: the right) */
int  gevrVrPointerHand(void);
/* a headset's hands at the table: each points like a mouse (a line drawn out of it,
 * vr_mr.cpp); the trigger follows the figure pointed at, the grip plucks it and
 * pulled toward the face watches from its eyes */
void gevrSpecVrHands(int trigL, int trigR, int gripL, int gripR);
int  gevrSpecHandHover(int hand);   /* the figure a hand points at or holds, -1 */
int  gevrSpecVrPointed(void);       /* either hand's, held first, -1 */
void gevrSpecVrMoved(int panned, int zoomed);   /* the sticks moved the table: the arena keeps it */
/* where a grip pose points (its -Y, as the gun's barrel and the menu laser) */
void gevrSpecGripPointing(const float q[4], float f[3]);
/* a device's name (NET_PLATFORM_*), and a player's card as HUD lines */
const char *gevrSpecPlatformName(int platform);
int  gevrSpecCardText(int slot, char *out, int size);
/* a headset's controls at the table as lines, for the board beside it (vr_mr.cpp) */
int  gevrSpecVrTipsText(char *out, int size);
int  gevrSpecVrTipsTextFor(char *out, int size, int onBoard);   /* onBoard 0: the HUD label, no board up */

/* the Diorama camera this frame (bondview2.c), for picking and labels */
void gevrSpecNoteCamera(const float pos[3], const float look[3], const float up[3], float fovyDeg, float aspect);
/* where a world point shows on the picture: u, v 0..1 (v down); 0 behind the camera */
int  gevrSpecProject(const float world[3], float *u, float *v);
/* the player whose body is under the picture's u, v, or -1 */
int  gevrSpecPick(float u, float v);

/* What a flat screen's overlay draws (port/flat/window/flat_spectator.cpp) */
#define GEVR_SPEC_ROWS 8
#define GEVR_SPEC_PROMPTS 8
typedef struct GevrSpecRow {
    int slot;
    char name[24];
    int points, kills, losses;
    int team;          /* NET_TEAM_RED/BLUE, or -1 */
    int alive;
    int followed;      /* the player followed (the card's, the eyes') */
    int hovered;       /* under the pointer */
    int shown;         /* on the picture at u, v (the label's place, over the head) */
    int above;         /* on a floor over the one cut at: their body is cut away */
    float u, v;
    int platform;      /* NET_PLATFORM_* */
    int ping;          /* ms, -1 unknown */
    float health, armour;   /* 0..1, 1 full; -1 unknown */
} GevrSpecRow;
typedef struct GevrSpecPrompt { char key[24]; char label[24]; } GevrSpecPrompt;
typedef struct GevrSpecHud {
    int active;        /* draw at all (a flat screen's spectator, no pause up) */
    int view;          /* GEVR_SPEC_* */
    int arena;
    int clean;         /* the clean HUD: names and prompts away, for recording */
    int pad;           /* the prompts are a pad's */
    int rows;          /* by points, best first */
    GevrSpecRow row[GEVR_SPEC_ROWS];
    int prompts;
    GevrSpecPrompt prompt[GEVR_SPEC_PROMPTS];
    char clock[16];    /* the match clock, "" none */
    char stage[32];
    char floor[24];    /* "Floor 2 of 3" at the Diorama, "" with one floor */
    char toast[48];    /* a moment's note ("Clean HUD on") */
    float toastAlpha;
} GevrSpecHud;
void gevrSpecHudGet(GevrSpecHud *out);
/* the scoreboard's rows as the overlay laid them out last frame: picture u, v rects */
void gevrSpecSetRowRects(int count, const int slots[], const float rects[][4]);
/* and the name labels over the players' heads: the pointer on one hovers that player */
void gevrSpecSetLabelRects(int count, const int slots[], const float rects[][4]);

#ifdef __cplusplus
}
#endif

#endif
