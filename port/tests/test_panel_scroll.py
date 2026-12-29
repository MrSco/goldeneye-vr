"""The lists' wheel and page arrows (owner, 2026-12-10: "the mouse wheel should let you scroll the
list too"; 2026-12-15: pages, not scrolling), compiled as written from src/game/front.c (frontPointerSlot, frontPanelWheel,
frontMpOptionsScroll, frontPanelScrollBy, frontFolderScrollBy) and src/game/mpmenu.c
(gevrSetupInput, the in-match folder's, Scenario list's and the pre-match lobby's pages'):

  a. a page turned by the wheel or an arrow survives the next draw, on any list, from any row or
     the START tab, the cursor keeping its place on the page: on the tab the wheel up did nothing
     (the draw, keeping the tab on the last row's page, turned straight back);
  b. the in-match folder: a click on its arrows turns a page and chooses nothing (it was a dead
     target over the first and last rows); the wheel moves the cursor a row and stops at the
     list's ends (it went round from the last row to the first); the pointer over a row takes
     the cursor there and a click chooses that row (until 2026-12-28 a click anywhere chose the
     lit one), the tab's words and PREVIOUS are the pointer's too, the "< 3 >" halves step; a
     line that is only read takes nothing; a page that came up under a still pointer keeps its
     own row until the pointer moves or a mouse clicks; the pad steps past the read lines;
  c. the pointer's and the wheel's slot: the folder's (0) on the title stage whatever slot a game
     being joined or hosted gave this machine (they did nothing there for a machine not slot 0);
     in a match this machine's own slot; over another player's page of a split screen, nobody's;
  d. a row is chosen only if it was seen: a player left or the list was refreshed between the page's
     draw and its next tick, and the row under the click was another; what stayed is still chosen.

test_folder_scroll.py plays a. on the hidden PC build.
"""
from pathlib import Path
import re, shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
front = (root / 'src/game/front.c').read_text(encoding='utf-8')
menu = (root / 'src/game/mpmenu.c').read_text(encoding='utf-8')
header = (root / 'src/game/front.h').read_text(encoding='utf-8')


def function(source, signature):
    start = source.index(signature)
    opening = source.index('{', start)
    end = opening + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


hits = '\n'.join(re.findall(r'#define FRONT_HIT_\w+\s+\d+', header))

fixture = r'''
#include <stdio.h>
#include <stdint.h>
typedef int32_t s32;
#define MAX_PLAYER_COUNT 4
#define LEVELID_TITLE 90
''' + hits + r'''
static int s_active, s_local, s_stage = LEVELID_TITLE, s_wheel, s_ptrId = -1, s_ptrClick;
static int netIsActive(void) { return s_active; }
int netGetLocalSlot(void) { return s_local; }
static s32 bossGetStageNum(void) { return s_stage; }
static s32 s_lobby;
s32 gevrInMatchLobby(void) { return s_lobby; }
s32 inputMenuWheel(void) { return s_wheel; }
static s32 s_mpOptScroll[MAX_PLAYER_COUNT];
static s32 s_mpOptShown[MAX_PLAYER_COUNT];
static s32 s_folderSlot;
static s32 s_folderPinned[MAX_PLAYER_COUNT];   /* a table's rows above its columns */
static s32 s_elsewhere;
s32 frontPointerElsewhere(void) { return s_elsewhere; }
typedef uint32_t u32;
typedef uint8_t u8;
#define FRONT_ROWS_MAX ''' + re.search(r'#define FRONT_ROWS_MAX (\d+)', header).group(1) + r'''
''' + function(front, 'static s32 frontPointerSlot(void)\n{') + '\n' + function(front, 's32 frontPanelWheel(') + '\n' + \
    function(front, 's32 frontMpOptionsScroll(') + '\n' + function(front, 's32 frontPanelScrollBy(') + '\n' + \
    function(front, 's32 frontFolderScrollBy(') + r'''
/* the pointer: pointing at s_ptrId (none: -1) on its slot's screen, s_ptrClick a click */
static s32 frontPanelPointer(s32 slot, s32 *id, s32 *click)
{
    *id = s_ptrId;
    *click = s_ptrClick;
    return s_ptrId >= 0 && slot == frontPointerSlot();
}
static s32 s_still, s_mouseClick, s_padResult, s_padDx, s_padDy, s_held, s_beeps;
static s32 frontPointerStill(s32 slot) { (void)slot; return s_still; }
static void frontPointerHold(s32 slot) { (void)slot; s_held++; }
s32 inputMenuClickHeld(void) { return s_mouseClick; }
static s32 frontPanelPad(s32 slot, s32 *dx, s32 *dy) { (void)slot; *dx = s_padDx; *dy = s_padDy; return s_padResult; }
static void mpwatchPlayBeep(void) { s_beeps++; }
''' + menu[menu.index('typedef struct {\n    s32 cursor;   /* in and out'):menu.index('static void gevrSetupInput(')] + \
    function(menu, 'static void gevrSetupInput(') + '\n' + \
    front[front.index('static struct { u32 key[FRONT_ROWS_MAX]'):front.index('/*', front.index('s32 frontRowUnseen('))] + r'''
/* a frame of slot's list at cursor: the cursor after it */
static GevrSetupInput s_in;
static s32 step(s32 slot, s32 cursor, s32 first, s32 count, s32 tab)
{
    s_in = (GevrSetupInput){ .cursor = cursor, .first = first, .count = count, .tab = tab };
    gevrSetupInput(slot, &s_in);
    return s_in.cursor;
}
static void point(s32 id, s32 click) { s_ptrId = id; s_ptrClick = click; }
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

/* a draw of slot's list (frontMpOptionsDraw, frontFolderOptionsDraw): the scroll kept to the cursor */
static void draw(s32 slot, s32 cursor, s32 count, s32 shown)
{
    s_mpOptScroll[slot] = frontMpOptionsScroll(s_mpOptScroll[slot], cursor, count, shown);
    s_mpOptShown[slot] = shown;
}

int main(void) {
    /* a. every list longer than its view, every page, every row and the START tab */
    for (s32 shown = 1; shown <= 10; shown++)
    for (s32 count = shown + 1; count <= 20; count++)
    for (s32 s0 = 0; s0 < count; s0 += shown)
    for (s32 c = 0; c <= count; c++)
    for (s32 rows = -1; rows <= 1; rows += 2) {
        const s32 pages = (count + shown - 1) / shown;
        s32 want = s0 / shown + rows, cursor, end;
        s_mpOptScroll[1] = s0;
        if (frontMpOptionsScroll(s0, c, count, shown) != s0) continue;   /* not a page the draw shows it on */
        draw(1, c, count, shown);
        if (want < 0) want = 0;
        if (want > pages - 1) want = pages - 1;
        want *= shown;
        end = want + shown < count ? want + shown : count;
        cursor = frontPanelScrollBy(1, rows, c, count);
        draw(1, cursor, count, shown);
        CHECK(s_mpOptScroll[1] == want, "a. %d rows, %d shown, from %d with the cursor on %s%d: %+d turned to %d, not %d",
              count, shown, s0, c == count ? "the START tab " : "row ", c, rows, s_mpOptScroll[1], want);
        CHECK(cursor == count ? c == count && want == s0 : cursor >= want && cursor < end,
              "a. %d rows, %d shown, from %d, cursor %d: %+d left the cursor on %d", count, shown, s0, c, rows, cursor);
        /* its place on the page, where the new page has the row */
        if (c < count && want != s0 && want + (c - s0) < count)
            CHECK(cursor == want + (c - s0), "a. %d rows, %d shown: row %d's place on page %d is %d, not %d",
                  count, shown, c, want / shown + 1, want + (c - s0), cursor);
    }
    /* the folder's Practice: nine rows, eight shown, the START tab: the wheel up takes it to rows 1 to 8 */
    {
        s32 cursor = 9;
        s_mpOptScroll[0] = 0;
        draw(0, cursor, 9, 8);
        CHECK(s_mpOptScroll[0] == 8, "a. the tab is on the last row's page (row 9)");
        cursor = frontFolderScrollBy(1, cursor, 9);
        draw(0, cursor, 9, 8);
        CHECK(cursor == 9 && s_mpOptScroll[0] == 8, "a. the wheel down on the last page leaves the tab (cursor %d)", cursor);
        cursor = frontFolderScrollBy(-1, cursor, 9);
        draw(0, cursor, 9, 8);
        CHECK(s_mpOptScroll[0] == 0 && cursor == 7, "a. the wheel up on the tab: rows 1 to 8 (from %d), the cursor on the 8th (%d)",
              s_mpOptScroll[0] + 1, cursor);
        /* the games table (issue #447): two rows of its own above, twelve games, eight a page */
        s_folderPinned[0] = 2;
        s_mpOptScroll[0] = 0;
        s_mpOptShown[0] = 8;
        cursor = frontFolderScrollBy(1, 1, 14);
        CHECK(cursor == 10, "a. the table's wheel down from a row above the games: onto the second page's first (%d)", cursor);
        s_mpOptScroll[0] = 8;
        CHECK(frontFolderScrollBy(1, cursor, 14) == cursor, "a. on the last page it stays");
        CHECK(frontFolderScrollBy(-1, 13, 14) == 5, "a. up from the last game: the first page's fourth (%d)", frontFolderScrollBy(-1, 13, 14));
        s_folderPinned[0] = 0;
    }

    /* b. the in-match folder of slot 2 online, in a match: twelve rows and the START tab, five shown */
    s_active = 1; s_local = 2; s_stage = 33;
    {
        s32 cursor = 0;
        s_mpOptScroll[2] = 0;
        draw(2, cursor, 12, 5);
        point(FRONT_HIT_DOWN, 1);
        cursor = step(2, cursor, 0, 12, 1);
        draw(2, cursor, 12, 5);
        CHECK(s_in.result == 0 && s_mpOptScroll[2] == 5 && cursor == 5, "b. a click on the down arrow turns a page and chooses nothing (%d, scroll %d, cursor %d)",
              s_in.result, s_mpOptScroll[2], cursor);
        point(FRONT_HIT_UP, 1);
        cursor = step(2, cursor, 0, 12, 1);
        draw(2, cursor, 12, 5);
        CHECK(s_in.result == 0 && s_mpOptScroll[2] == 0 && cursor == 0, "b. the up arrow turns back (%d, scroll %d, cursor %d)",
              s_in.result, s_mpOptScroll[2], cursor);
        point(FRONT_HIT_UP, 0);
        cursor = step(2, cursor, 0, 12, 1);
        CHECK(s_in.result == 0 && cursor == 0, "b. pointing at an arrow without a click: nothing");
        point(-1, 0);
        /* the wheel: a row, stopped at the ends (the tab the last) */
        s_wheel = -120;
        cursor = step(2, 3, 0, 12, 1);
        CHECK(s_in.result == 0 && cursor == 4 && s_held, "b. the wheel down: the next row, a still pointer not taking it back (%d)", cursor);
        cursor = step(2, 12, 0, 12, 1);
        CHECK(cursor == 12, "b. the wheel down on the START tab stays there, not round to the first row (%d)", cursor);
        s_wheel = 120;
        cursor = step(2, 0, 0, 12, 1);
        CHECK(cursor == 0, "b. the wheel up on the first row stays there, not round to the tab (%d)", cursor);
        cursor = step(2, 12, 0, 12, 1);
        CHECK(cursor == 11, "b. the wheel up from the tab: the last row (%d)", cursor);
        /* the Scenario list: no tab */
        s_wheel = -120;
        cursor = step(2, 13, 0, 14, 0);
        CHECK(cursor == 13, "b. the wheel down on the Scenario list's last stays (%d)", cursor);
        s_wheel = 0;
        /* another slot's screen (a split screen's guest): the pointer is not there */
        point(FRONT_HIT_DOWN, 1);
        cursor = step(3, 0, 0, 12, 1);
        CHECK(s_in.result == 0 && cursor == 0, "b. slot 3's list: the pointer is slot 2's");
        /* the pointer over the rows */
        point(FRONT_HIT_ROW + 7, 0);
        s_beeps = 0;
        cursor = step(2, 2, 0, 12, 1);
        CHECK(cursor == 7 && s_in.result == 0 && s_beeps == 1, "b. over row 7 the cursor is there, with a beep (%d, %d)", cursor, s_beeps);
        point(FRONT_HIT_ROW + 4, 1);
        cursor = step(2, 2, 0, 12, 1);
        CHECK(cursor == 4 && s_in.result == 1, "b. a click chooses the row under the pointer, not the lit one (%d, %d)", cursor, s_in.result);
        point(FRONT_HIT_STEP + 2 * 4, 1);
        cursor = step(2, 2, 0, 12, 1);
        CHECK(cursor == 4 && s_in.result == 0 && s_in.dx == -1, "b. a value's left half steps it down");
        point(FRONT_HIT_STEP + 2 * 4 + 1, 1);
        step(2, 2, 0, 12, 1);
        CHECK(s_in.result == 0 && s_in.dx == 1, "b. its right half up");
        point(FRONT_HIT_OK, 1);
        cursor = step(2, 2, 0, 12, 1);
        CHECK(cursor == 12 && s_in.result == 1, "b. a click on the tab is START");
        cursor = step(2, 2, 0, 12, 0);
        CHECK(cursor == 2 && s_in.result == 0, "b. a page with no tab has none to click");
        point(FRONT_HIT_BACK, 1);
        step(2, 2, 0, 12, 1);
        CHECK(s_in.result == -1, "b. a click on PREVIOUS goes back");
        /* a lobby's page of a player: five lines to read, then three to choose */
        point(FRONT_HIT_ROW + 1, 1);
        cursor = step(2, 6, 5, 8, 1);
        CHECK(cursor == 6 && s_in.result == 0, "b. a line that is only read takes no click (%d, %d)", cursor, s_in.result);
        /* the page came up under the pointer: its own row is lit until the pointer moves; a mouse's click counts */
        s_still = 1;
        point(FRONT_HIT_ROW + 4, 0);
        cursor = step(2, 0, 0, 12, 1);
        CHECK(cursor == 0 && s_in.result == 0, "b. a still pointer moves no cursor (%d)", cursor);
        point(FRONT_HIT_ROW + 4, 1);
        cursor = step(2, 0, 0, 12, 1);
        CHECK(cursor == 0 && s_in.result == 1, "b. a pad's A or Enter is the lit row's (%d)", cursor);
        s_mouseClick = 1;
        cursor = step(2, 0, 0, 12, 1);
        CHECK(cursor == 4 && s_in.result == 1, "b. the mouse's own click is the row under it (%d)", cursor);
        s_still = s_mouseClick = 0;
        point(-1, 0);
        /* the pad: round the rows and the tab, past the lines that are only read */
        s_padDy = 1;
        CHECK(step(2, 12, 0, 12, 1) == 0 && step(2, 8, 5, 8, 1) == 5, "b. the pad down from the tab: the first row that is chosen");
        s_padDy = -1;
        CHECK(step(2, 0, 0, 12, 1) == 12 && step(2, 5, 5, 8, 1) == 8, "b. the pad up from it: the tab");
        s_padDy = 0;
        s_padResult = 1;
        CHECK(step(2, 3, 0, 12, 1) == 3 && s_in.result == 1, "b. A is the lit row's");
        s_padResult = 0;
    }

    /* d. a page of four rows, 11 to 14, drawn; the row chosen then */
    {
        const s32 ids[4] = { 11, 12, 13, 14 };
        frontRowsBegin(2);
        for (s32 i = 0; i < 4; i++) frontRowDrawn(2, frontRowsKey(0, ids[i], "Row"));
        CHECK(!frontRowUnseen(2, 1, frontRowsKey(0, 12, "Row")) && !frontRowUnseen(2, -1, frontRowsKey(0, 12, "Row")), "d. row 12 is where it was");
        /* 11 left: 12 is the first now, and what the mouse is on in the second place is 13 */
        CHECK(frontRowUnseen(2, 1, frontRowsKey(0, 13, "Row")), "d. a click on the second row, 12 as it was drawn, is not 13's");
        CHECK(!frontRowUnseen(2, -1, frontRowsKey(0, 12, "Row")), "d. the pad's A on 12, still lit, is 12's");
        CHECK(!frontRowUnseen(2, 3, frontRowsKey(0, 14, "Row")), "d. a click on a row that stayed counts, whoever came or went");
        CHECK(frontRowUnseen(2, -1, frontRowsKey(0, 12, "Another")) && frontRowUnseen(2, -1, frontRowsKey(0, 15, "Row")), "d. one not seen yet is not chosen");
        CHECK(frontRowsKey(frontRowsKey(0, 12, "Row"), 1, NULL) != frontRowsKey(frontRowsKey(0, 12, "Row"), 2, NULL), "d. a player's row is that player's");
        frontRowsBegin(2);
        CHECK(frontRowUnseen(2, -1, frontRowsKey(0, 12, "Row")) && !frontRowUnseen(9, 0, 1), "d. a new page begins with none");
        for (s32 i = 0; i < 2 * FRONT_ROWS_MAX; i++) frontRowDrawn(2, i);   /* (stays inside its array) */
        point(FRONT_HIT_ROW + 3, 1);
        step(2, 1, 0, 4, 1);
        CHECK(s_in.pointed && s_in.result == 1, "d. a click is the pointer's");
        point(-1, 0);
        s_padResult = 1;
        step(2, 1, 0, 4, 1);
        CHECK(!s_in.pointed && s_in.result == 1, "d. A is the lit row's");
        s_padResult = 0;
    }

    /* c. the wheel's slot */
    s_wheel = 120;
    s_active = 0; s_stage = LEVELID_TITLE;
    CHECK(frontPanelWheel(0) == -1 && frontPanelWheel(1) == 0, "c. offline: slot 0's");
    s_active = 1; s_local = 3;
    CHECK(frontPanelWheel(0) == -1, "c. the title stage, this machine slot 3 of a game: the folder's (slot 0) takes the wheel");
    CHECK(frontPanelWheel(3) == 0, "c. the title stage: nothing else does");
    s_lobby = 1;
    CHECK(frontPanelWheel(3) == -1 && frontPanelWheel(0) == 0, "c. the pre-match lobby on that stage: this machine's slot 3");
    s_lobby = 0;
    s_stage = 33;
    CHECK(frontPanelWheel(3) == -1 && frontPanelWheel(0) == 0, "c. in a match: this machine's slot 3");
    s_wheel = -120;
    CHECK(frontPanelWheel(3) == 1, "c. the wheel down: a row down");
    s_elsewhere = 1;
    CHECK(frontPanelWheel(3) == 0, "c. over another player's page: nobody's");

    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("PASS: the lists' wheel and arrows turn their pages, from the START tab too; the in-match folder's arrows "
           "work and its wheel stops at the ends; the folder takes the wheel whatever this machine's slot\n");
    return 0;
}
'''

compiler = shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
if compiler is None:
    raise SystemExit('FAIL: no C compiler')
with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / 'panel_scroll.c'
    exe = Path(tmp) / 'panel_scroll.exe'
    src.write_text(fixture, encoding='utf-8')
    subprocess.run([compiler, '-std=c99', '-Wall', '-Werror', '-o', str(exe), str(src)], check=True)
    result = subprocess.run([str(exe)], capture_output=True, text=True)
    print(result.stdout, end='')
    if result.returncode:
        raise SystemExit(result.returncode)
