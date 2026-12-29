"""GoldenEye's crosshair on every page with lines or portraits to choose (issue #447; owner, 2026-12-28:
"make the crosshair pointer consistant accorss screens").

Compiled as written, stubs around them: the crosshair (src/game/front.c, from its panel's places to
frontPanelPointer, and frontPointerTakes) with the pad's side (port/src/input.c inputStickMenuPush,
inputMenuStick). A page is drawn and read a frame at a time, as the game does:

  a. it is there from the first frame, on the lit line, and follows the line as the d-pad steps it;
  b. the stick moves it from where it is, faster for a harder push, stops at the page's edge, and what is
     under it is what A or the trigger takes; let go, it stays;
  c. the d-pad takes the lines back and the crosshair goes to the lit one;
  d. the mouse, a finger or a laser moves it too; a hand's tremble after the stick does not, a real move does;
  e. each player of a split screen has their own; the mouse is the first player's only;
  f. a page whose stick is GoldenEye's own (Select Character's strip) gives it no push, and shows the
     crosshair only while something points there; a page gone takes no stick;
  g. the panel over it (the port's own menu) and the Siri Remote's ring leave it alone;
  h. it is one size on the screen and round, on the folder, a lobby drawn over a wide screen and a match's
     smaller frame; less over a quarter of the screen;
  i. on a split screen a mouse button is whose page it was pressed on until it is let go, each button by
     itself (input.c inputUpdate): one pressed over another player's page is nobody's.

Mutation: draw it only while pointing (as it was), let the lines step on the stick too, or drop the tremble's
allowance, or draw it by the frame's own pixels, and it fails. test_menu_crosshair_play.py plays it in the game.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
front = (root / 'src/game/front.c').read_bytes().decode('utf-8').replace('\r\n', '\n')
pads = (root / 'port/src/input.c').read_bytes().decode('utf-8').replace('\r\n', '\n')
header = (root / 'src/game/front.h').read_text(encoding='utf-8')


def function(source, signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def between(source, first, last):
    start = source.index(first)
    return source[start:source.index(last, start)]


crosshair = between(front, '#define FRONT_PANEL_HITS 96', "/* the A and B words of a footer")
pushes = between(pads, 'static struct { s8 x, y; } s_menuStick', '/* slot\'s push') + function(pads, 'u32 inputMenuStick(')
scale = function(pads, 'static inline s32 inputAxisScale(') if 'static inline s32 inputAxisScale(' in pads else \
    function(pads, 'static s32 inputAxisScale(')
hits = '\n'.join(re.findall(r'#define FRONT_HIT_\w+\s+\d+', header))
# the pads' own code around the push: a stick with no right one beside it (the Siri Remote's ring) steps the lines
sticks = function(pads, 'static void inputFlatPadSticks(')
assert re.search(r'HasAxis\(pad, SDL_CONTROLLER_AXIS_RIGHTX\)\s*&& inputStickMenuPush\(', sticks), 'g. the Siri Remote'
# every page's end draws it, whatever the page: the panel's own, the folder's, Select Character's
for end in ('static Gfx *frontPanelEnd(Gfx *DL, s32 vx, s32 vy, s32 vw, s32 vh)\n{', 'Gfx *frontFolderTabsEnd('):
    body = front[re.search(re.escape(end.split(')\n{')[0]) + (r'\)\n\{' if end.endswith('{') else r'[^;{]*\{'), front).start():]
    assert 'frontCrosshairDraw(' in function(body, end), end

fixture = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
typedef int8_t s8; typedef uint8_t u8; typedef int16_t s16; typedef uint16_t u16;
typedef int32_t s32; typedef uint32_t u32; typedef uint64_t u64; typedef float f32;
typedef struct { int n; } Gfx;
#define GEVR 1
#define MAX_PLAYER_COUNT 4
#define LEVELID_TITLE 90
enum { L_JPAD = 0x200, R_JPAD = 0x100, U_JPAD = 0x800, D_JPAD = 0x400, L_CBUTTONS = 2, R_CBUTTONS = 1, U_CBUTTONS = 8, D_CBUTTONS = 4,
       A_BUTTON = 0x8000, B_BUTTON = 0x4000, Z_TRIG = 0x2000, START_BUTTON = 0x1000 };
@HITS@
struct controllercfg { s32 deadzone[4]; f32 sens[4]; };
static struct controllercfg s_cfg = { { 4096, 4096, 4096, 4096 }, { 1.0f, 1.0f, 1.0f, 1.0f } };
static s32 s_net, s_local, s_stage = LEVELID_TITLE, s_lobby, s_panel, s_active, s_ownCursor;
static u64 s_now = 1000000;
static f32 g_GlobalTimerDelta = 1.0f;
static s32 s_ptr;            /* the mouse, a finger or a laser this frame: 0 none, 1 still, 2 moved */
static f32 s_ptrU, s_ptrV;
static u16 s_held[4], s_pressed[4];
static struct { f32 x, y, w, h; s32 drawn; } s_seen;
static s32 s_frame[2] = { 440, 330 }, s_views = 1;   /* the frame the pages are drawn in; the players on this screen */
static f32 s_aspect = 4.0f / 3.0f;
static struct { s32 width, height, level; } s_image = { 32, 32, 0 }, *crosshairimage = &s_image;
static int netIsActive(void) { return s_net; }
int netGetLocalSlot(void) { return s_local; }
static s32 bossGetStageNum(void) { return s_stage; }
s32 gevrInMatchLobby(void) { return s_lobby; }
s32 gevrNativePauseOpen(void) { return s_panel; }
void gevrMenuActivity(void) { s_active++; }
static u64 sysGetMicroseconds(void) { return s_now; }
static f32 floorFloat(f32 v) { return floorf(v); }
void gevrVrScreenPointerOwnCursor(void) { s_ownCursor++; }
s32 gevrVrScreenPointer(f32 *u, f32 *v) { *u = s_ptrU; *v = s_ptrV; return s_ptr; }
static void frontPointerToFrame(s32 slot, f32 u, f32 v, f32 *x, f32 *y) { (void)slot; *x = u * 440.0f; *y = v * 330.0f; }
static s32 joyGetStickX(s32 slot) { (void)slot; return 0; }
static s32 joyGetStickY(s32 slot) { (void)slot; return 0; }
static u16 joyGetButtons(s32 slot, u16 mask) { return s_held[slot] & mask; }
static u16 joyGetButtonsPressedThisFrame(s32 slot, u16 mask) { return s_pressed[slot] & mask; }
static void texSelect(Gfx **DL, void *image, s32 a, s32 b, s32 c) { (void)DL; (void)image; (void)a; (void)b; (void)c; }
static void display_image_at_position(Gfx **DL, f32 *at, f32 *half, s32 w, s32 h, s32 a, s32 b, s32 c, s32 r, s32 g, s32 bl, s32 al, s32 l, s32 m)
{ (void)DL; (void)w; (void)h; (void)a; (void)b; (void)c; (void)r; (void)g; (void)bl; (void)al; (void)l; (void)m;
  s_seen.x = at[0]; s_seen.y = at[1]; s_seen.w = half[0] * 2.0f; s_seen.h = half[1] * 2.0f; s_seen.drawn++; }
static s32 viGetX(void) { return s_frame[0]; }
static s32 viGetY(void) { return s_frame[1]; }
static f32 portNativeAspect(void) { return s_aspect; }
static s32 gevrLocalViewCount(void) { return s_views; }
enum { MENU_MP_LOBBY = 26 };
static s32 current_menu, s_bean;
#define gevrBeanFolderStretched() s_bean
@SQUEEZE@
@TAKES@
@SCREEN@
@CROSSHAIR@
@POINTER@
@SCALE@
#define gevrNativePauseOpen() s_panel
@PUSHES@

enum { SDL_BUTTON_LMASK = 1, SDL_BUTTON_MMASK = 2, SDL_BUTTON_RMASK = 4 };
static s32 mouseLocked;
/* a poll with these buttons down: those the first player's page gets */
static u32 buttons(u32 mouseButtons)
{
@BUTTONS@
    return mouseButtons;
}

static s32 failures;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

/* a frame of slot's page of five lines, line `lit` lit, in the view l, t, w x h: the pads read, the page
 * read, the page drawn. sx, sy the stick, up positive; rests: the page gives the crosshair a rest */
static s32 s_id, s_click, s_took;
static s32 frame(s32 slot, f32 sx, f32 sy, s32 lit, s32 l, s32 t, s32 w, s32 h, s32 rests)
{
    Gfx DL;
    s32 on, i;
    s_now += 16667;
    s_menuStick[slot].x = s_menuStick[slot].y = 0;
    s_menuStickRead += 2;
    s_took = inputStickMenuPush(slot, sx, sy, &s_cfg, 0);
    on = frontPanelPointer(slot, &s_id, &s_click);
    frontPanelHitsBegin(slot);
    for (i = 0; i < 5; i++) frontPanelHit(i, l + w / 8, t + h / 4 + i * h / 10, l + w * 3 / 4, t + h / 4 + (i + 1) * h / 10);
    if (rests) { s_crossRest[0] = l + w / 2; s_crossRest[1] = t + h / 4 + lit * h / 10 + h / 20; }
    s_seen.drawn = 0;
    frontCrosshairDraw(&DL, slot, l, t, w, h);
    s_panelHitSlot = -1;
    s_pressed[slot] = 0;
    return on;
}
#define PAGE(sx, sy, lit) frame(0, sx, sy, lit, 0, 0, 440, 330, 1)
/* how wide and high it is on the screen, of a picture 1000 high that the frame fills (wide) or stands in 4:3 */
static int size(f32 w, f32 h, s32 fills)
{
    const f32 up = s_seen.h * 1000.0f / s_frame[1], across = s_seen.w * 1000.0f * (fills ? s_aspect : 4.0f / 3.0f) / s_frame[0];
    return fabsf(up - h) < 2.0f && fabsf(across - w) < 2.0f;
}
static int near(f32 x, f32 y) { return s_seen.drawn == 1 && fabsf(s_seen.x - x) < 1.0f && fabsf(s_seen.y - y) < 1.0f; }

int main(void)
{
    f32 x, y, slow, fast;
    s32 i;

    /* a. */
    check(!PAGE(0, 0, 0) && near(220, 98), "a. there from the first frame, on the lit line");
    PAGE(0, 0, 3);
    check(near(220, 197) && s_ownCursor == 2, "a. it goes with the line the d-pad lights; no second pointer beside it");
    /* b. */
    x = s_seen.x; y = s_seen.y;
    for (i = 0; i < 6; i++) PAGE(0.35f, 0, 3);
    slow = s_seen.x - x;
    check(s_took && slow > 4.0f && slow < 25.0f && s_seen.y == y, "b. a light push moves it a little, along the line");
    x = s_seen.x;
    for (i = 0; i < 6; i++) PAGE(1.0f, 0, 3);
    fast = s_seen.x - x;
    check(fast > 30.0f && fast < 40.0f && s_active, "b. the whole stick: the folder's own speed, 5.75 pixels a frame");
    for (i = 0; i < 8; i++) PAGE(0, 0, 3);
    check(s_seen.drawn && s_seen.x == x + fast, "b. let go, it stays where it is");
    x = s_seen.x;
    PAGE(-1.0f, 0, 3); PAGE(-1.0f, 0, 3);
    for (i = 0; i < 9; i++) PAGE(-1.0f, 0.8f, 3);
    check(PAGE(0, 0, 3) && s_id >= 0 && s_id < 3, "b. pushed up the page it is on a line above");
    i = s_id;
    s_pressed[0] = A_BUTTON;
    check(PAGE(0, 0, 3) && s_id == i && s_click, "b. and A takes that line, not the lit one");
    s_pressed[0] = Z_TRIG;
    check(PAGE(0, 0, 3) && s_id == i && s_click, "b. as the trigger does");
    s_pressed[0] = B_BUTTON;
    check(!PAGE(0, 0, 3), "b. B is the page's");
    for (i = 0; i < 200; i++) PAGE(1.0f, -1.0f, 3);
    check(near(420, 310), "b. it stops at the page's edge, all of it on the picture");
    check(!(s_pressed[0] = A_BUTTON, PAGE(0, 0, 3)) && !s_click, "b. A on nothing is the lit line's");
    /* c. */
    s_held[0] = D_JPAD;
    check(!PAGE(0, 0, 4) && near(220, 230), "c. the d-pad has the lines, and the crosshair is on the lit one");
    s_held[0] = 0;
    check(!PAGE(0, 0, 4) && near(220, 230), "c. it stays there");
    /* d. */
    s_ptr = 2; s_ptrU = 0.5f; s_ptrV = 0.32f;
    check(PAGE(0, 0, 4) && s_id == 0 && near(220, 106), "d. the mouse, a finger or a laser moves it");
    s_ptr = 1;
    check(PAGE(0, 0, 4) && near(220, 106), "d. held still, it has it yet");
    for (i = 0; i < 10; i++) { s_ptr = 2; s_ptrU += i & 1 ? 0.004f : -0.004f; PAGE(0.9f, 0, 4); }
    x = s_seen.x;
    check(x > 250.0f, "d. the stick takes it from a laser that trembles");
    for (i = 0; i < 20; i++) { s_ptrU += i & 1 ? 0.004f : -0.004f; PAGE(0, 0, 4); }
    check(s_seen.x == x, "d. and let go it stays there, not back at the laser");
    s_ptrU = 0.6f;
    PAGE(0, 0, 4);
    check(near(264, 106), "d. the laser truly moved takes it back");
    s_ptr = 0;
    PAGE(0, 0, 4);
    check(near(220, 230), "d. the pointer gone from the screen: on the lit line again");
    /* e. two views, side by side */
    s_net = 1; s_stage = 33; s_local = 0;
    s_ptr = 2; s_ptrU = 0.75f; s_ptrV = 0.5f;
    for (i = 0; i < 10; i++) { frame(0, 0, 0, 0, 0, 0, 220, 330, 1); x = s_seen.x; frame(1, -0.5f, 0, 2, 220, 0, 220, 330, 1); }
    y = s_seen.x;
    check(x == 330.0f && y < 325.0f && y > 230.0f, "e. two players' pages: each their own, the mouse the first's");
    s_pressed[1] = A_BUTTON;
    check(frame(1, 0, 0, 2, 220, 0, 220, 330, 1) && s_click && s_id == 2, "e. the second's A chooses under the second's");
    for (i = 0; i < 300; i++) frame(1, -1.0f, 0, 2, 220, 0, 220, 330, 1);
    check(near(230, 164), "e. it stays in the player's own view");
    s_ptr = 0; s_net = 0; s_stage = LEVELID_TITLE;
    /* f. */
    s_now += 1000000;
    s_held[0] = U_JPAD; frame(0, 0, 0, 0, 0, 0, 440, 330, 0); s_held[0] = 0;
    check(!frame(0, 1.0f, 0, 0, 0, 0, 440, 330, 0) && !s_took && !s_seen.drawn, "f. a page whose stick is its own: no crosshair, no push taken");
    s_ptr = 2; s_ptrU = 0.4f; s_ptrV = 0.4f;
    check(frame(0, 0, 0, 0, 0, 0, 440, 330, 0) && near(176, 132), "f. a pointer there shows it");
    s_ptr = 0;
    PAGE(0, 0, 0);
    check(frontCrosshairTakesStick(0), "f. a page up takes the stick");
    s_now += 300000;
    check(!frontCrosshairTakesStick(0) && !inputStickMenuPush(0, 1.0f, 0, &s_cfg, 0), "f. a page gone does not");
    /* g. */
    PAGE(0, 0, 0);
    s_panel = 1;
    check(!inputStickMenuPush(0, 1.0f, 0, &s_cfg, 0), "g. none of it under the port's own menu");
    s_panel = 0;
    /* h. */
    PAGE(0, 0, 0);
    check(size(97, 97, 0), "h. on the folder: 32 of the picture's 330 lines, round");
    s_aspect = 16.0f / 9.0f;
    PAGE(0, 0, 0);
    check(size(97, 97, 0), "h. a wide screen's folder stands in 4:3: the same");
    s_bean = 1;
    PAGE(0, 0, 0);
    check(size(97, 97, 1), "h. the release's folder fills it: round, the same size");
    s_bean = 0;
    s_views = 2;
    PAGE(0, 0, 0);
    check(size(97, 97, 0), "h. two players at the folder's own pages, which stand in 4:3: round");
    current_menu = MENU_MP_LOBBY;
    PAGE(0, 0, 0);
    check(size(97, 97, 0), "h. two players' lobby: each page 4:3 in its part of the screen (gevrLobbyPageBox), round, the page's size");
    s_stage = 33; s_frame[0] = 320; s_frame[1] = 220;
    frame(0, 0, 0, 0, 0, 0, 320, 110, 1);
    check(size(97, 97, 1), "h. a match's smaller frame: the same size on the screen");
    frame(0, 0, 0, 0, 0, 0, 160, 110, 1);
    check(size(68, 68, 1), "h. a quarter of the screen: smaller, round");
    /* i. */
    s_stage = LEVELID_TITLE; s_lobby = 1; s_net = 1; s_views = 2; s_frame[0] = 440; s_frame[1] = 330;
    frame(0, 0, 0, 0, 0, 0, 220, 330, 1);
    s_ptr = 1; s_ptrU = 0.25f; s_ptrV = 0.5f;
    check(!frontPointerElsewhere() && buttons(1) == 1, "i. the mouse on the first player's page: its button is theirs");
    s_ptrU = 0.75f;
    check(frontPointerElsewhere() && buttons(1) == 1, "i. held, it stays theirs over the other's page");
    check(buttons(1 | 4) == 1, "i. and the right one pressed there is nobody's");
    s_ptrU = 0.25f;
    check(buttons(1 | 4) == 1 && buttons(4) == 0, "i. nor once it is back on theirs, until it is let go");
    buttons(0);
    check(buttons(4) == 4, "i. let go and pressed there, it is");
    buttons(0); s_ptrU = 0.75f;
    check(buttons(1) == 0 && buttons(1 | 4) == 0, "i. one pressed over the other's page is nobody's");
    buttons(0); s_views = 1;
    check(buttons(1) == 1, "i. one player: the whole screen is theirs");
    buttons(0); s_views = 2; mouseLocked = 1;
    check(buttons(1) == 1, "i. held for looking, it has no place");
    return failures != 0;
}
'''
body = crosshair
owned = pads.index("            /* over the pages of a split screen a button is whose page it was pressed on")
owned = pads[owned:pads.index('            mouseButtons &= ~theirs;', owned)] + '            mouseButtons &= ~theirs;'
code = (fixture.replace('@HITS@', hits).replace('@TAKES@', function(front, 'static s32 frontPointerTakes('))
        .replace('@SCREEN@', function(front, 'static s32 frontScreenPointer(')).replace('@BUTTONS@', owned)
        .replace('@CROSSHAIR@', body).replace('@SQUEEZE@', function(front, 'static f32 frontCrosshairSqueeze('))
        .replace('@POINTER@', function(front, 'static s32 frontPointerSlot(void)\n{') + '\n' + function(front, 's32 frontPanelPointer('))
        .replace('@SCALE@', scale).replace('@PUSHES@', pushes))
with tempfile.TemporaryDirectory(prefix='gevr-crosshair-') as temp:
    source, exe = Path(temp) / 'crosshair.c', Path(temp) / 'crosshair.exe'
    source.write_text(code, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O1', str(source), '-lm', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
