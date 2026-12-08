#ifndef GEVR_PAUSE_MENU_H
#define GEVR_PAUSE_MENU_H
#ifdef __cplusplus
extern "C" {
#endif
enum { GEVR_PAUSE_MATCH, GEVR_PAUSE_RULES, GEVR_PAUSE_PLAYER, GEVR_PAUSE_AUDIO, GEVR_PAUSE_SETTINGS };
enum { GEVR_PAUSE_STEP, GEVR_PAUSE_CHOICE, GEVR_PAUSE_TOGGLE, GEVR_PAUSE_SLIDER };
typedef struct {
    int id, kind, editable, selected, count;
    char label[64], value[128];
} GevrPauseField;
/* C bridge: keep the game's bool and vertex types out of the ImGui view. */
typedef struct {
    float x, y;
    unsigned char r, g, b, a;
} GevrPauseGaugeVertex;
typedef struct {
    float x, y; /* Local-heading-relative coordinates, clamped to unit radius. */
    unsigned char r, g, b, a;
    signed char floor; /* +1 a floor above, -1 below, 0 level (gevr_radar_floor.h) */
} GevrPauseRadarBlip;
typedef struct {
    int visible, count;
    GevrPauseRadarBlip blips[8 + 48];   /* the centre, seven others, and Horde's guards (radar.c) */
} GevrPauseRadarView;
int gevrNativePauseOpen(void);
void gevrNativePauseResume(void);
void gevrNativePauseRender(void);
int gevrPauseReadField(int tab, int index, GevrPauseField *field);
const char *gevrPauseChoice(int id, int index);
void gevrPauseSelect(int id, int index);
void gevrPauseStep(int id, int direction);
void gevrPauseVolume(int id, int percent);
int gevrPauseActionAvailable(const char *label);
void gevrPauseAction(const char *label);
void gevrPauseLocalGauges(GevrPauseGaugeVertex vertices[92]);
void gevrPanelGauges(GevrPauseGaugeVertex vertices[92]);   /* the in-game panel: solo too */
void gevrPauseLocalRadar(GevrPauseRadarView *radar);
/* any player's view; online 0: GoldenEye's own split screen (every other player) */
void gevrPlayerRadar(int slot, int online, GevrPauseRadarView *radar);
void gevrPausePlayerStats(int slot, int *points, int *kills, int *losses);
/* "7:42 left" in a timed match (returns the seconds left), "3:18 played" in
 * any other (returns -1). */
int gevrPauseMatchClock(char *text, unsigned size);
int gevrPauseObjective(int index, char *text, unsigned size);
void gevrFeedPauseInput(int opening);
#ifdef __cplusplus
}
#endif
#endif
