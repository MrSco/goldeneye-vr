/* The scanned home for the bodies (docs/house-mixed-reality.md). A house's rooms have floor
 * tiles (rdWorldInit takes them, as any room's) but no BG render lists, so rdWorldUpdate
 * found no walls in them and a body there fell against nothing but the floor: "no walls
 * yet" for good. Its walls (doors, windows and blown breaches cut out), floors, ceilings and
 * furniture, the surfaces the passthrough occluder draws (gevr_house_occlude.h), go in as one
 * wall group under the house's first room, and a body in any house room collides with all of
 * them (the house's rooms have no portals for rdRooms to follow): open where a stair comes up
 * through a floor, with the stair's walk the guards stand on (review R4). Rebuilt when a breach
 * opens. Life size in a house round, six times it in the Diorama's figures' house, from a
 * figure's first landing there. */
#include "gevr_ragdoll_internal.h"
#include "system.h"
#include "gevr_house_level.h"
#include "gevr_house_occlude.h"
#include "gevr_house_stan.h"

static int s_room = -1, s_tris;
static unsigned s_revision;

void rdHouseReset(void) { s_room = -1; s_tris = 0; s_revision = 0; }

void rdHouseUpdate(void)
{
    const GevrHouse *h = gevrHouseLevelHouse();
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    /* the Diorama's figures' house from its first use (a figure lands in it), not at every load
     * where it sits unused (review R7) */
    if (!h || !pl || pl->rooms < 1 || !gevrHouseLevelUsed()) return;
    const unsigned revision = gevrHouseLevelBreachRevision();
    if (s_room == pl->firstRoom && revision == s_revision) return;
    if (s_room >= 0) pdphysLevelRemoveRoomGroup(s_room, 1);
    s_room = pl->firstRoom;
    s_revision = revision;
    s_tris = 0;
    int n = gevrHouseOccludersAt(h, 0.0f, NULL, 0);   /* on the floors a body lies on */
    float *tris = n > 0 ? malloc((size_t)n * 9 * sizeof(float)) : NULL;
    float *v = n > 0 ? malloc((size_t)n * 9 * sizeof(float)) : NULL;
    int *ix = n > 0 ? malloc((size_t)n * 3 * sizeof(int)) : NULL;
    if (tris && v && ix) {
        n = gevrHouseOccludersAt(h, 0.0f, tris, n);
        for (int i = 0; i < n * 3; i++) {
            gevrHouseToWorld(pl, &tris[i * 3], &v[i * 3]);
            ix[i] = i;
        }
        if (pdphysLevelAddRoomGroup(s_room, 1, v, n * 3, ix, n)) s_tris = n;
    }
    free(tris);
    free(v);
    free(ix);
    sysLogPrintf(s_tris ? LOG_NOTE : LOG_WARNING, "ragdoll: the house's walls, floors, ceilings and furniture: %d triangles for rooms %d-%d",
                 s_tris, pl->firstRoom, pl->firstRoom + pl->rooms - 1);
}

/* 1: a house room, with its walls in */
int rdHouseRoomWalled(int room) { return s_tris > 0 && gevrHouseLevelIsRoom(room); }

/* a body in a house room collides with the whole house's walls and floors */
void rdHouseRooms(const unsigned char *include, unsigned char *nearby)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    int in = 0;
    if (!pl) return;
    for (int r = 0; r < pl->rooms && !in; r++)
        in = pl->firstRoom + r < MAXROOMCOUNT && include[pl->firstRoom + r];
    for (int r = 0; in && r < pl->rooms && pl->firstRoom + r < MAXROOMCOUNT; r++) nearby[pl->firstRoom + r] = 1;
}

/* the Diorama's figures' house: drawn by the room pass, not the level's */
int rdHouseFigureRoom(int room) { return gevrHouseLevelFigures() && gevrHouseLevelIsRoom(room); }

/* where a body in the house lay: come to rest, or fading before it did ("lies still", "fades"),
 * in house metres (the play tests read it) */
void rdHouseRestLog(unsigned serial, const float world[3], const char *how)
{
    const GevrHouseStanPlace *pl = gevrHouseLevelPlace();
    float house[3];
    if (!pl) return;
    gevrHouseFromWorld(pl, world, house);
    sysLogPrintf(LOG_NOTE, "ragdoll: body %u %s in the house at %.2f %.2f %.2f", serial, how, house[0], house[1], house[2]);
}
