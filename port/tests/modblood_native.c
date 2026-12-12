/* gevr_modblood.c against a stub game: the seven effect sheets either all
 * load or the call is refused and stock effects stay; Blood patch off and
 * co-op keep stock effects; blood(false) clears what's on screen; a drop that
 * lands leaves the Blood patch's splat (gevrBloodStamp), not a stain of the
 * pack's own, and that splat draws in the pack's sheets.
 *
 *   modblood_native <sheet folder> ok|refused
 *
 * One case a run: the module tries its sheets once a process, as the game
 * does once a boot (test_modblood.py writes each folder). */
#include "gevr_modblood.c"

#include <errno.h>

static const char *s_folder;
static int s_net;
static char s_lastLog[256];

f32 D_800364CC = 1.f;
int VrBloodPatch = 1;
s32 g_GlobalTimer = 100;
bg_portal_data_entry *g_BgPortals;
struct image_entry *g_Textures;

/* The sheets: assets/effects/<name>.png in the test's folder */
FILE *gevrModAssetOpenEffect(const char *name)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.png", s_folder, name);
    return fopen(path, "rb");
}

/* pngread.c's decode isn't under test: an RGBA buffer the IHDR's size */
u8 *pngReadMem(const void *data, u32 size, const char *name, s32 *outWidth, s32 *outHeight)
{
    const u8 *b = data;
    (void)name;
    if (size < 24) return NULL;
    *outWidth = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19];
    *outHeight = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23];
    return calloc((size_t)*outWidth * (size_t)*outHeight, 4);
}

bool netIsActive(void) { return s_net; }
s32 sysArgCheck(const char *arg) { (void)arg; return 0; }
void sysLogPrintf(s32 level, const char *format, ...)
{
    va_list args;
    (void)level;
    va_start(args, format);
    vsnprintf(s_lastLog, sizeof(s_lastLog), format, args);
    va_end(args);
}

/* The view: identity, so a point at z -500 is in front of the camera */
static Mtxf s_view = {.m = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
Mtxf *camGetWorldToScreenMtxf(void) { return &s_view; }
static Mtx s_projection;
Mtx *currentPlayerGetProjectionMatrix(void) { return &s_projection; }
void mtx4TransformVecInPlace(Mtxf *matrix, struct coord3d *vector)
{
    f32 *vec = vector->f, out[3];
    for (int i = 0; i < 3; ++i) {
        out[i] = matrix->m[0][i] * vec[0] + matrix->m[1][i] * vec[1] + matrix->m[2][i] * vec[2] + matrix->m[3][i];
    }
    memcpy(vec, out, sizeof(out));
}
void mtx4RotateVecInPlace(Mtxf *matrix, struct coord3d *vector)
{
    f32 *vec = vector->f, out[3];
    for (int i = 0; i < 3; ++i) {
        out[i] = matrix->m[0][i] * vec[0] + matrix->m[1][i] * vec[1] + matrix->m[2][i] * vec[2];
    }
    memcpy(vec, out, sizeof(out));
}
static Mtx s_matrices[4096];
static Vtx s_vertices[16384];
static int s_matrixCount, s_vertexCount;
Mtx *dynAllocateMatrix(void) { return &s_matrices[s_matrixCount++ % 4096]; }
Vtx *dynAllocateVertices(s32 count)
{
    Vtx *v = &s_vertices[s_vertexCount % (16384 - 64)];
    s_vertexCount += count;
    return v;
}
void guMtxF2L(float mf[4][4], Mtx *m) { (void)mf; (void)m; }
uintptr_t osVirtualToPhysical(void *address) { return (uintptr_t)address; }

/* The Blood patch's splats (game/gevr_blood.c): what the drops hand it */
typedef struct Stamp { float pos[3], normal[3], radius; int room; } Stamp;
static Stamp s_stamps[64];
static int s_stampCount;
void gevrBloodStamp(const float pos[3], const float normal[3], int room, float radius)
{
    if (s_stampCount < 64) {
        Stamp *s = &s_stamps[s_stampCount];
        memcpy(s->pos, pos, sizeof(s->pos));
        memcpy(s->normal, normal, sizeof(s->normal));
        s->radius = radius;
        s->room = room;
    }
    ++s_stampCount;
}

/* No ragdolls, no Bean. The world: none, or with s_floor set a floor in
 * room 1 at y = s_floorY whose normal is the level's, not unit length */
static int s_floor;
static const float s_floorY = -100.f;
void bgFindRoomsAlongSegment(coord3d *pos1, coord3d *pos2, u8 *initialRooms, u8 *outRoomSet, s32 *outRoomNums,
    s32 *outRoomNumsCount, s32 outRoomNumsMax)
{
    (void)pos1, (void)pos2, (void)initialRooms, (void)outRoomSet, (void)outRoomNums, (void)outRoomNumsMax;
    *outRoomNumsCount = 0;
}
s32 bgTestBulletHitBackground(coord3d *from, coord3d *to, s32 roomnum, struct HitThing *hit)   /* bg.h's bool */
{
    if (!s_floor || roomnum != 1 || from->y < s_floorY || to->y > s_floorY || from->y == to->y) return FALSE;
    const float t = (from->y - s_floorY) / (from->y - to->y);
    memset(hit, 0, sizeof(*hit));
    hit->hitpos = (coord3d){.f = {from->x + (to->x - from->x) * t, s_floorY, from->z + (to->z - from->z) * t}};
    hit->normal = (coord3d){.f = {0, 3000.f, 0}};
    hit->texturenum = -1;
    return TRUE;
}
s32 getTileRoom(StandTile *tile) { (void)tile; return -1; }
f32 get_room_data_float1(void) { return 1.f; }
int gevrBeanIsEnabled(void) { return 0; }
int gevrBeanWorldShotSurface(const float from[3], const float dir[3], float near, float far, float hit[3],
    float normal[3])
{
    (void)from, (void)dir, (void)near, (void)far, (void)hit, (void)normal;
    return 0;
}
void gevrRagdollBloodStain(int handle, int part, const float hit[3], const float direction[3])
{
    (void)handle, (void)part, (void)hit, (void)direction;
}
int gevrTextureCount(void) { return 0; }
int pdphysIsReady(void) { return 0; }
int pdphysRaycastAnyRoom(const float from[3], const float to[3], float outhit[3], float outnormal[3], int *outroom)
{
    (void)from, (void)to, (void)outhit, (void)outnormal, (void)outroom;
    return 0;
}
int pdphysRaycastRagdoll(const float from[3], const float to[3], float radius, float outhit[3], int *outhandle,
    int *outpart)
{
    (void)from, (void)to, (void)radius, (void)outhit, (void)outhandle, (void)outpart;
    return 0;
}
StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *yRtn)
{
    (void)pos, (void)rooms, (void)yRtn;
    return NULL;
}

static int failures;
static void expect(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        ++failures;
    }
}

static const f32 s_point[3] = {0, 0, -500}, s_shot[3] = {0, 0, -1};
static Gfx s_list[8192];

/* How many commands a frame's draw adds */
static long drawn(void)
{
    s_matrixCount = s_vertexCount = 0;
    return (long)(gevrModBloodDraw(s_list) - s_list);
}

static GevrModBloodConfig config(void)
{
    GevrModBloodConfig c = {.headBurst = 10};
    c.bodies[2] = 1;
    return c;
}

static void refused(void)
{
    const GevrModBloodConfig c = config();
    expect(!gevrModGameBlood(&c), "a bad sheet refuses the call");
    expect(strstr(s_lastLog, "missing or invalid blood atlas") != NULL, "the log names the bad sheet");
    expect(!gevrModBloodEnabled(), "nothing is enabled");
    expect(!gevrModBloodImpact(0, s_point, s_shot), "an impact keeps the stock hit puffs");
    expect(!gevrModBloodHeadChance(2), "no head bursts");
    expect(drawn() == 0, "nothing draws");
    for (int i = 0; i < FX_ATLASES; ++i) expect(s_atlases[i] == NULL, "no sheet is kept");
    expect(!gevrModGameBlood(&c), "a later call is refused too");
}

static void loaded(void)
{
    const GevrModBloodConfig c = config();
    expect(gevrModGameBlood(&c), "seven good sheets load");
    expect(gevrModBloodEnabled(), "enabled");
    expect(gevrModBloodHeadChance(2) == 10 && gevrModBloodHeadChance(3) == 0, "head bursts for the named bodies");

    VrBloodPatch = 0;
    expect(!gevrModBloodEnabled() && !gevrModBloodImpact(0, s_point, s_shot),
           "Blood patch off: the impact keeps the stock hit puffs");
    expect(!gevrModBloodHeadChance(2), "Blood patch off: no head bursts");
    VrBloodPatch = 1;
    s_net = 1;
    expect(!gevrModBloodEnabled() && !gevrModBloodImpact(0, s_point, s_shot),
           "co-op: the impact keeps the stock hit puffs");
    s_net = 0;
    expect(drawn() == 0, "refused impacts left nothing to draw");

    expect(gevrModBloodImpact(0, s_point, s_shot), "an impact takes the hit");
    expect(drawn() > 0, "the impact draws");
    expect(gevrModGameBlood(NULL), "blood(false) answers true");
    expect(!gevrModBloodEnabled() && !gevrModBloodImpact(0, s_point, s_shot),
           "after blood(false) the stock hit puffs are back");
    expect(drawn() == 0, "blood(false) clears what was on screen");
    expect(gevrModGameBlood(&c), "a later call enables again from the kept sheets");
    expect(drawn() == 0, "and nothing from before comes back");

    /* The Blood patch's splats in the pack's sheets: the load only while the
     * pack's blood runs, each frame its own part of the sheet */
    expect(gevrModBloodSplatArt(s_list, 0) > s_list && gevrModBloodSplatArt(s_list, 1) > s_list,
           "the splat and pool sheets load while the pack's blood runs");
    for (int frame = 0; frame < GEVR_MOD_BLOOD_FRAMES; ++frame) {
        short s0, t0, s1, t1, next;
        gevrModBloodSplatUV(frame, 0, 0, &s0, &t0);
        gevrModBloodSplatUV(frame, 1, 1, &s1, &t1);
        gevrModBloodSplatUV(frame + 1, 0, 0, &next, &t0);
        expect(s1 > s0 && t1 > t0, "a frame's corners span it");
        expect(frame == GEVR_MOD_BLOOD_FRAMES - 1 ? next < s0 : next > s1, "frames don't overlap; the last wraps");
    }

    /* A drop that lands: one Blood patch splat where it met the floor, the
     * floor's normal unit length and facing the drop, in the floor's room */
    s_floor = 1;
    s_stampCount = 0;
    const f32 at[3] = {0, 0, -500};
    expect(gevrModBloodImpact(1, at, s_shot), "an impact over the floor takes the hit");
    for (int tick = 0; tick < FX_BLOOD_FLIGHT_LIFE + 10; ++tick) {
        ++g_GlobalTimer;
        gevrModBloodTick();
    }
    expect(s_stampCount >= 3, "the drops landed as Blood patch splats");
    for (int i = 0; i < s_stampCount && i < 64; ++i) {
        const Stamp *s = &s_stamps[i];
        expect(s->room == 1, "the splat is in the floor's room");
        expect(fabsf(s->pos[1] - s_floorY) < .01f, "the splat lies on the floor");
        expect(fabsf(s->normal[0]) < 1e-4f && fabsf(s->normal[1] - 1.f) < 1e-4f && fabsf(s->normal[2]) < 1e-4f,
               "the normal is unit length, facing up");
        expect(s->radius >= 9.f && s->radius <= 9.f + 7.f * 2.5f, "a floor drop's size");
    }
    expect(gevrModGameBlood(NULL), "blood(false) after the landing");
    expect(gevrModBloodSplatArt(s_list, 0) == s_list, "blood(false): the splats draw in the stock look again");
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    s_folder = argv[1];
    if (!strcmp(argv[2], "ok")) loaded();
    else if (!strcmp(argv[2], "refused")) refused();
    else return 2;
    if (failures) return EXIT_FAILURE;
    printf("modblood %s: ok\n", argv[2]);
    return EXIT_SUCCESS;
}
