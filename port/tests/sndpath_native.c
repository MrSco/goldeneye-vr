/* Other players' sounds through the portals (src/game/gevr_sndpath.c), over a synthetic row of rooms. */
#include "../../src/game/gevr_sndpath.c"
#define EXPORT __declspec(dllexport)
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

bg_portal_data_entry *g_BgPortals;
f32 room_data_float1 = 1.0f;
struct player *g_playerPointers[MAX_PLAYER_COUNT];
/* the distance itself, or (s_curve) a volume: the nearer the louder, as the game's */
static int s_curve;
s32 sub_GAME_7F0537B8(f32 distance, f32 min, f32 max) { (void)min; return s_curve ? (distance >= max ? 0 : (s32)(max - distance)) : (s32)distance; }
static int s_online = 1, s_players = 1, s_seated = 1;
bool netIsActive(void) { return s_online; }
s32 getPlayerCount(void) { return s_players; }
/* net_core.c's: online occupied, a couch match's seats taken, a bit each */
int gevrSlotInWorld(int slot) { return (s_seated >> slot) & 1; }
enum CAMERAMODE g_CameraMode = CAMERAMODE_FP;
/* the players at this machine, a bit each */
static int s_localHumans = 1;
int gevrNetSlotIsLocalHuman(int slot) { return (s_localHumans >> slot) & 1; }
void sysLogPrintf(s32 level, const char *fmt, ...) { (void)level; (void)fmt; }
/* the scanned home's rooms (gevr_house_level.c): here room 9, which no portal reaches */
int gevrHouseLevelIsRoom(int room) { return room == 9; }
static s32 s_volume;
void sndCreatePostEvent(ALSoundState *state, s16 type, s32 value) { (void)state; (void)type; s_volume = value; }
/* the floor's room: rooms 1, 2, 3 along x, a thousand wide */
static StandTile s_floor;
StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *y) { (void)rooms; (void)y; s_floor.room = (u8)(1 + (s32)(pos->x / 1000.0f)); return &s_floor; }
static int s_spatialInits;
int netSpatialInit(void) { return ++s_spatialInits; }
void netSpatialResetSlot(unsigned slot) { (void)slot; }
/* looking down -z, as the head does at no turn */
void gevrVoiceListenerBasis(float forward[3], float up[3]) { forward[0] = 0; forward[1] = 0; forward[2] = -1; up[0] = 0; up[1] = 1; up[2] = 0; }
/* a spectator at the Diorama (gevr_spectator.c): 0 none, 1 following, 2 the whole arena */
static int s_specMode;
static float s_specAt[3], s_specFwd[3] = { 0, 0, -1 }, s_specUp[3] = { 0, 1, 0 }, s_specScale = 1.0f;
/* the Diorama's figures' room (gevr_house_figures.c): a sound past x 100000 is in it, the head there */
s32 gevrHouseFigureListener(const f32 pos[3], f32 at[3], f32 fwd[3], f32 up[3])
{
    if (pos[0] < 100000.0f) return 0;
    at[0] = 100000; at[1] = 0; at[2] = 0;
    fwd[0] = 1; fwd[1] = 0; fwd[2] = 0;
    up[0] = 0; up[1] = 1; up[2] = 0;
    return 1;
}
int gevrSpecListener(float pos[3], float fwd[3], float up[3], float *scale)
{
    if (s_specMode == 0) return 0;
    memcpy(fwd, s_specFwd, sizeof(s_specFwd));
    memcpy(up, s_specUp, sizeof(s_specUp));
    if (s_specMode == 2) { memcpy(pos, s_specAt, sizeof(s_specAt)); *scale = s_specScale; }
    return s_specMode;
}

/*
 * Rooms 1, 2, 3 in a row along x, 1000 wide, each joined to the next by a
 * doorway at z = 900 (the far side): from room 1 to room 3 a sound goes up
 * to the doorways, across, and back down.
 */
static struct { bg_portal_entry portal; coord3d more[3]; } s_doors[2];
static bg_portal_data_entry s_table[3];

static void rooms(void)
{
    for (s32 d = 0; d < 2; d++) {
        f32 x = 1000.0f * (d + 1);
        coord3d *p = &s_doors[d].portal.point;
        s_doors[d].portal.numPoints = 4;
        p[0] = (coord3d){ { x, 0, 800 } };  p[1] = (coord3d){ { x, 200, 800 } };
        p[2] = (coord3d){ { x, 200, 1000 } }; p[3] = (coord3d){ { x, 0, 1000 } };
        s_table[d].offset_portal = &s_doors[d].portal;
        s_table[d].connectedRoom1 = (u8)(d + 1);
        s_table[d].connectedRoom2 = (u8)(d + 2);
    }
    s_table[2].offset_portal = NULL;
    g_BgPortals = s_table;
}

EXPORT int test_sndpath(void)
{
    coord3d here = { { 500, 100, 0 } }, there = { { 2500, 100, 0 } }, nextdoor = { { 1500, 100, 0 } };
    f32 d;

    rooms();
    gevrSndPathStageLoaded();
    CHECK(s_count == 2 && !s_rowReady[0] && spRow(0)[1] > 999.0f && spRow(0)[1] < 1001.0f && s_rowReady[0]);
    /* the same room: a straight line */
    CHECK(gevrSndPathDistance(1, &here, 1, &nextdoor) == spDist(&here, &nextdoor));
    /* the next room behind the wall: round by its doorway, never nearer than straight */
    d = gevrSndPathDistance(1, &here, 2, &nextdoor);
    CHECK(d > spDist(&here, &nextdoor) + 500.0f);
    /* two rooms on: through both doorways */
    d = gevrSndPathDistance(1, &here, 3, &there);
    CHECK(d > 2.0f * 1000.0f + 900.0f && d < 3000.0f + 2.0f * 1000.0f);
    /* a room unknown: straight */
    CHECK(gevrSndPathDistance(-1, &here, 3, &there) == spDist(&here, &there));
    /* the house's rooms have no portals: straight, not silent (SP_FAR) */
    CHECK(gevrSndPathDistance(1, &here, 9, &there) == spDist(&here, &there));
    CHECK(gevrSndPathDistance(9, &here, 1, &there) == spDist(&here, &there));
    /* a placed sound: measured from the local player, in the room under it */
    {
        static struct player me;
        static PropRecord body;
        static ALSoundState shot, other;
        coord3d left = { { -300, 100, 0 } };

        body.pos = here;
        body.rooms[0] = 1;
        me.prop = &body;
        g_playerPointers[0] = &me;
        CHECK(gevrSndPathVolume(&there, -1, 5000.0f, 6000.0f) == (s32)gevrSndPathDistance(1, &here, 3, &there));
        CHECK(gevrSndPathVolume(&nextdoor, 1, 5000.0f, 6000.0f) == (s32)spDist(&here, &nextdoor));
        /* heard from where it is: 3 m to the listener's left */
        left.x += here.x;
        gevrSndSpatialPlace(&shot, &left);
        CHECK(s_spatialInits == 1 && s_tagCount == 1);
        gevrSndSpatialVoice(&other.voice);
        CHECK(g_gevrSndSpatialSlot == -1);
        gevrSndSpatialVoice(&shot.voice);
        CHECK(g_gevrSndSpatialSlot == NET_SPATIAL_SFX_FIRST && g_gevrSndSpatialPositioned);
        CHECK(g_gevrSndSpatialDir[0] < -0.99f && g_gevrSndSpatialDir[2] > -0.01f && g_gevrSndSpatialDir[2] < 0.01f);
        /* a spectator's whole arena: heard from the table's middle, straight (the
         * roofs are cut), the distance times the view's scale, never round by the doors */
        s_specMode = 2;
        s_specAt[0] = 2500; s_specAt[1] = 100; s_specAt[2] = 500;
        s_specScale = 0.5f;
        CHECK(gevrSndPathVolume(&there, -1, 5000.0f, 6000.0f) == (s32)(500.0f * 0.5f));
        {
            coord3d mid = { { 2500, 100, 500 } };
            CHECK(gevrSndPathVolume(&here, 1, 5000.0f, 6000.0f) == (s32)(spDist(&mid, &here) * 0.5f));
        }
        /* ... from its direction off the table's middle, turned with the camera: looking
         * down +x, the sound (far to -x of the table) is behind */
        s_specFwd[0] = 1; s_specFwd[1] = 0; s_specFwd[2] = 0;
        gevrSndSpatialVoice(&shot.voice);
        CHECK(g_gevrSndSpatialPositioned && g_gevrSndSpatialDir[2] > 0.9f);
        /* the Diorama's figures' room: whoever is watched, by the head there, straight; it looks
         * down +x, so a sound to +z is on its right */
        {
            coord3d toy = { { 100000, 0, 700 } };
            CHECK(gevrSndPathVolume(&toy, 9, 5000.0f, 6000.0f) == 700);
            gevrSndSpatialPlace(&shot, &toy);
            gevrSndSpatialVoice(&shot.voice);
            CHECK(g_gevrSndSpatialPositioned && g_gevrSndSpatialDir[0] > 0.9f);
            gevrSndSpatialPlace(&shot, &left);
        }
        /* following a player: from where the body stands (here), turned with the camera */
        s_specMode = 1;
        CHECK(gevrSndPathVolume(&there, -1, 5000.0f, 6000.0f) == (s32)gevrSndPathDistance(1, &here, 3, &there));
        gevrSndSpatialVoice(&shot.voice);
        CHECK(g_gevrSndSpatialPositioned && g_gevrSndSpatialDir[2] > 0.99f);   /* 3 m to -x: behind */
        /* their eyes: the player's own hearing again (left, as the head looks down -z) */
        s_specMode = 0;
        gevrSndSpatialVoice(&shot.voice);
        CHECK(g_gevrSndSpatialDir[0] < -0.99f);
        s_specFwd[0] = 0; s_specFwd[2] = -1;
        /* couch co-op (#443): slots 0 and 2 play here, slot 1 is another machine's. Each hears what
         * is by them, the loudest counts, and no direction is taken: the two views face apart */
        {
            static struct player mate, remote;
            static PropRecord mateBody, remoteBody;

            mateBody.pos = there; mateBody.rooms[0] = 3; mate.prop = &mateBody;
            remoteBody.pos = nextdoor; remoteBody.rooms[0] = 2; remote.prop = &remoteBody;
            g_playerPointers[1] = &remote;
            g_playerPointers[2] = &mate;
            s_curve = 1;
            CHECK(gevrSndPathVolume(&there, 3, 400.0f, 1000.0f) == 0);   /* only the first here: too far */
            s_localHumans = 5;
            CHECK(gevrSndHasListener());
            CHECK(gevrSndPathVolume(&there, 3, 400.0f, 1000.0f) == 1000);   /* at the second player's feet */
            CHECK(gevrSndPathVolume(&here, 1, 400.0f, 1000.0f) == 1000);    /* and at the first's */
            CHECK(gevrSndPathVolume(&nextdoor, 2, 400.0f, 1000.0f) == 0);   /* the other machine's is not heard here */
            gevrSndSpatialVoice(&shot.voice);
            CHECK(g_gevrSndSpatialSlot == -1);
            s_localHumans = 1;
            /* offline split screen: four players in the level for its drop-ins, two seated (0 and 2).
             * An empty seat's body, by the sound, hears nothing; one player alone has directions */
            s_online = 0; s_players = 4; s_seated = 5;
            CHECK(gevrSndPathVolume(&nextdoor, 2, 400.0f, 1000.0f) == 0);
            CHECK(gevrSndPathVolume(&there, 3, 400.0f, 1000.0f) == 1000);
            s_seated = 1;
            CHECK(gevrSndPathVolume(&there, 3, 400.0f, 1000.0f) == 0);
            CHECK(spListener() == &body);
            s_online = 1; s_players = 1;
            s_curve = 0;
            g_playerPointers[1] = g_playerPointers[2] = NULL;
        }
        /* freed: the next sound in that state is not placed */
        gevrSndSpatialForget(&shot);
        gevrSndSpatialVoice(&shot.voice);
        CHECK(g_gevrSndSpatialSlot == -1 && s_tagCount == 0);
        g_playerPointers[0] = NULL;
    }
    /* title: the stage bank was reset and the previous portals were cleared */
    g_BgPortals = NULL;
    gevrSndPathStageLoaded();
    CHECK(s_count == 0);
    CHECK(gevrSndPathDistance(1, &here, 3, &there) == spDist(&here, &there));
    /* the next stage still builds its paths */
    rooms();
    gevrSndPathStageLoaded();
    CHECK(s_count == 2);
    d = gevrSndPathDistance(1, &here, 3, &there);
    CHECK(d > 2.0f * 1000.0f + 900.0f && d < 3000.0f + 2.0f * 1000.0f);
    /* not online: no table, straight */
    spFree();
    CHECK(gevrSndPathDistance(1, &here, 3, &there) == spDist(&here, &there));
    return 0;
}
