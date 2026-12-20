"""A door the load did not reset leaves every door link (prop.c gevrUnlinkUnresetDoors),
compiled as written. Rare's setupDoor leaves a door's prop NULL when its pad stands on no
floor tile ("not reset"), but the doors linked to it still named it: opening one, and its
tick, moved the unreset door and read its NULL prop and model. Goldfinger 64's leftover
Facility multiplayer setup has such doors; v0.6.4 never got that far (its start pads had no
floor either) and the fixed start crashed on the first door (2026-12-19 sweep).

Each chain goes on past the unreset doors to the next door in the world, a chain of one
links to nothing, an unreset door links to nothing, and a setup whose doors are all reset
(GoldenEye's, Mario Characters') keeps every link as it was."""
from pathlib import Path
import shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/game/prop.c').read_text(encoding='utf-8', errors='replace')
start = source.index('static void gevrUnlinkUnresetDoors(void)')
end = source.index('#endif', start)

fixture = r'''
#include <stdio.h>
#include <string.h>
#include <stdint.h>
typedef int32_t s32; typedef uint32_t u32; typedef uint8_t u8;
enum { PROPDEF_DOOR = 1, PROPDEF_PROP = 3, PROPDEF_END = 0x30 };
#define LOG_NOTE 0
typedef struct { u8 type; } PropDefHeaderRecord;
/* a door record as the setup holds it: the header first, the link offset in records */
struct DoorRecord { PropDefHeaderRecord head; s32 linkedDoorOffset; void *prop; struct DoorRecord *linkedDoor; };
static struct DoorRecord defs[16];
static struct { PropDefHeaderRecord *propDefs; } g_CurrentSetup;
static int logs;
static void sysLogPrintf(int level, const char *fmt, ...) { (void)level; (void)fmt; logs++; }
static s32 sizepropdef(PropDefHeaderRecord *p) { (void)p; return sizeof(struct DoorRecord) / sizeof(u32); }
static struct DoorRecord *setupGetPtrToCommandByIndex(s32 index) { return index >= 0 && index < 16 ? &defs[index] : NULL; }
#define ObjectRecord DoorRecord
''' + source[start:end] + r'''
static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

static int world[16];
/* the setup: n records, kinds[i] 'D' a door in the world, 'u' an unreset door, 'p' a prop; link[i]
 * the record a door links to (-1 none) as the setup says it; the reset doors' links resolved as
 * setupDoor resolves them, the unreset doors' left as the file had them (garbage) */
static void setup(const char *kinds, const int *link) {
    int n = (int)strlen(kinds);
    memset(defs, 0, sizeof(defs));
    for (int i = 0; i < n; i++) {
        defs[i].head.type = kinds[i] == 'p' ? PROPDEF_PROP : PROPDEF_DOOR;
        defs[i].linkedDoorOffset = link[i] >= 0 ? link[i] - i : 0;
        defs[i].prop = kinds[i] == 'D' ? &world[i] : NULL;
        defs[i].linkedDoor = kinds[i] != 'D' ? (struct DoorRecord *)(uintptr_t)0xdead : link[i] >= 0 ? &defs[link[i]] : NULL;
        if (kinds[i] == 'p') defs[i].linkedDoor = NULL;
    }
    defs[n].head.type = PROPDEF_END;
    g_CurrentSetup.propDefs = &defs[0].head;
    logs = 0;
    gevrUnlinkUnresetDoors();
}
#define TO(i) (&defs[i])

int main(void) {
    /* every door in the world: links as they were, nothing logged */
    setup("DDpDD", (const int[]){ 1, 0, -1, 4, 3 });
    CHECK(defs[0].linkedDoor == TO(1) && defs[1].linkedDoor == TO(0) && defs[3].linkedDoor == TO(4) &&
          defs[4].linkedDoor == TO(3) && !logs, "a setup of reset doors keeps its links");

    /* a double door, one half unreset: the other links to nothing */
    setup("Du", (const int[]){ 1, 0 });
    CHECK(defs[0].linkedDoor == NULL && defs[1].linkedDoor == NULL && logs == 1, "a pair with one unreset half");

    /* a ring of three, the middle unreset: the ring closes past it */
    setup("DuD", (const int[]){ 1, 2, 0 });
    CHECK(defs[0].linkedDoor == TO(2) && defs[2].linkedDoor == TO(0) && defs[1].linkedDoor == NULL, "a ring past its unreset door");

    /* a chain past two unreset doors, a prop between */
    setup("DpuuD", (const int[]){ 2, -1, 3, 4, 0 });
    CHECK(defs[0].linkedDoor == TO(4) && defs[4].linkedDoor == TO(0) && defs[2].linkedDoor == NULL &&
          defs[3].linkedDoor == NULL, "a chain past two unreset doors");

    /* unreset doors linked only to each other: no garbage link left */
    setup("Duu", (const int[]){ -1, 2, 1 });
    CHECK(defs[0].linkedDoor == NULL && defs[1].linkedDoor == NULL && defs[2].linkedDoor == NULL, "unreset doors link to nothing");

    if (failures) return 1;
    puts("PASS: an unreset door is out of every door link; reset doors' chains go on past it; all-reset setups as they were");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='gevr-door-links-') as temp:
    c = Path(temp) / 'door_links.c'
    exe = Path(temp) / 'door_links.exe'
    c.write_text(fixture, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-Wall', '-Wno-unused-function', str(c), '-o', str(exe)],
                   cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)
