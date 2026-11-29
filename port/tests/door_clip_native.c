/*
 * doorBuildClippedVertices (propobj.c) on Dam's rising door (#381): the
 * cartridge's own vertices of model 325, a 1516 x 1400 x 30 slab drawn as
 * three quads (the underside, the front, the back). As it rises, the part above
 * the frame line folds down to the line, and each folded vertex takes the
 * texture coordinates of the line along its own quad, so the picture stays
 * where it is on the door. Its underside shares the front and back faces'
 * bottom corners (same x, y and z) with other texture coordinates.
 */
#include <stdio.h>
#include <string.h>
#include "bondtypes.h"
#include "bondconstants.h"

static ModelRwData_DisplayList_CollisionRecord rw;

union ModelRwData *modelGetNodeRwData(Model *model, ModelNode *node)
{
    (void)model;
    (void)node;
    return (union ModelRwData *)&rw;
}

/* INSERT_PRODUCTION_CODE */

/* x y z s t, as the game logged them from the cartridge */
static const s16 damDoor[12][5] = {
    {-758, -700, -15, -6104, 0}, {758, -700, -15, 8571, 0}, {758, -700, 15, 8571, -915}, {-758, -700, 15, -6104, -915},
    {-758, -700, 15, 0, 0},      {758, -700, 15, 1024, 0},  {758, 700, 15, 1024, 5145},  {-758, 700, 15, 0, 5145},
    {-758, 700, -15, 0, 5145},   {758, 700, -15, 1024, 5145}, {758, -700, -15, 1024, 0}, {-758, -700, -15, 0, 0},
};

static Vertex src[12], work[12];
static ModelRoData_DisplayList_CollisionRecord dl = {.Vertices = src, .numVertices = 12};
static ModelRoData_BoundingBoxRecord box = {.Bounds = {.xmin = -758, .xmax = 758, .ymin = -700, .ymax = 700,
                                                         .zmin = -15, .zmax = 15}};
static ModelNode dlNode = {.Data = (union ModelRoData *)&dl};
static ModelNode boxNode = {.Data = (union ModelRoData *)&box, .Child = &dlNode};
static ModelNode root = {.Child = &boxNode};
static ModelFileHeader header = {.RootNode = &root};
static Model model = {.obj = &header};

static int failures;

/* The door with its box's top at ymax; each vertex's y, s and t against want */
static void check(const char *name, f32 ymax, const s16 want[12][3])
{
    DoorRecord door;
    int i;

    memset(&door, 0, sizeof(door));
    memset(work, 0, sizeof(work));
    door.doorFlags = DOORFLAG_CLIP_TO_BBOX;
    door.doorType = DOORTYPE_VERTICAL;
    door.model = &model;
    door.bbox = box;
    door.bbox.Bounds.ymax = ymax;
    door.unkcc = work;
    doorBuildClippedVertices(&door);
    if (rw.Vertices != work) {
        fprintf(stderr, "FAIL: %s: the model draws the door's own vertices\n", name);
        failures++;
        return;
    }
    for (i = 0; i < 12; i++) {
        if (work[i].coord.x != src[i].coord.x || work[i].coord.z != src[i].coord.z || work[i].coord.y != want[i][0]
            || work[i].s != want[i][1] || work[i].t != want[i][2]) {
            fprintf(stderr, "FAIL: %s: vertex %d at y %d s %d t %d, want y %d s %d t %d\n", name, i, work[i].coord.y,
                    work[i].s, work[i].t, want[i][0], want[i][1], want[i][2]);
            failures++;
        }
    }
}

int main(void)
{
    s16 want[12][3];
    int i;

    for (i = 0; i < 12; i++) {
        src[i].coord.x = damDoor[i][0];
        src[i].coord.y = damDoor[i][1];
        src[i].coord.z = damDoor[i][2];
        src[i].s = damDoor[i][3];
        src[i].t = damDoor[i][4];
    }

    /* Shut: nothing moves */
    for (i = 0; i < 12; i++) {
        want[i][0] = damDoor[i][1];
        want[i][1] = damDoor[i][3];
        want[i][2] = damDoor[i][4];
    }
    check("shut", 700.f, (const s16(*)[3])want);

    /* Half risen: the top edge of the front and back faces comes down to the
     * frame line at y 0 with the texture coordinates of y 0 on their own face
     * (s as before, t halfway: 5145 - 700 * 5145 / 1400); the underside and the
     * faces' bottom corners keep theirs */
    for (i = 6; i <= 9; i++) {
        want[i][0] = 0;
        want[i][2] = 2573;
    }
    check("half risen", -0.5f, (const s16(*)[3])want);

    /* Nearly gone: the faces fold to a sliver at the bottom, the picture's
     * bottom row on it */
    for (i = 6; i <= 9; i++) {
        want[i][0] = -690;
        want[i][2] = 5145 + (700 + 690) * (0 - 5145) / 1400;
    }
    check("nearly gone", -690.5f, (const s16(*)[3])want);

    if (!failures) {
        puts("PASS: a rising door folds into its frame with its own picture");
    }
    return failures != 0;
}
