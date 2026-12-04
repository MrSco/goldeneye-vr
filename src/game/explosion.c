#include <ultra64.h>
#include <PR/os.h>
#include <PR/gbi.h>
#include <gbi_extension.h>
#include <bondconstants.h>
#include <bondtypes.h>
#include <limits.h>
#include "bg.h"
#include "bondview.h"
#include "cheat.h"
#include "chrai.h"
#include "chraction.h"
#include "propobj.h"
#include "dyn.h"
#include "explosion.h"
#include "fr.h"
#include "image_bank.h"
#include "othermodemicrocode.h"
#include "lv.h"
#include "matrixmath.h"
#include "music.h"
#include "player.h"
#ifdef GEVR
#include "net_coop.h"
#include "gevr_ragdoll.h"
#include "gevr_volumetric.h"
#include "gevr_dlight.h"
#include "gevr_dlights.h"
#include "gevr_blood.h"
#include "gevr_interp.h"
#include "gevr_house_level.h"
#include "gevr_house_setup.h"
#endif
#include "random.h"
#include "snd.h"
#include "stan.h"
#include "bgroomtrans.h"
#include <assets/oddtextures.h>

// bss
//CODE.bss:8007A100
// possibly   printf("Allocating %d bytes for glass data (%d bits)\n",DAT_83bd5fb0 * 0x88 + 0xf & 0xfffffff0,         DAT_83bd5fb0);
Mtx dword_CODE_bss_8007A100;

/**
 * g_SmokeBuffer = mempAllocBytesInBank(0x1FE0, MEMPOOL_STAGE);
 * printf("Allocating %d bytes for smoke data\n",0x9f60);
 * Address 0x8007A140.
*/
struct Smoke *g_SmokeBuffer;

/**
 * g_ExplosionBuffer = mempAllocBytesInBank(0x1740, MEMPOOL_STAGE);
 * printf("Allocating %d bytes for explosion data\n",0x2e80);
 * Address 0x8007A144.
*/
struct Explosion *g_ExplosionBuffer;

//CODE.bss:8007A148
s32 max_particles;
//CODE.bss:8007A14C
// printf("Allocating %d bytes for debris data (%d bits)\n", DAT_83bd2af0 * 0xa4, DAT_83bd2af0);
struct FlyingParticles *g_FlyingParticlesBuffer;

/**
 * g_ScorchBuffer = mempAllocBytesInBank(0x6E0, MEMPOOL_STAGE);
 * printf("Allocating %d bytes for scorch data\n",0xa50);
 * sizeof each entry == 0x58
 * Address 0x8007A150.
*/
struct Scorch *g_ScorchBuffer;

/**
 * g_BulletImpactBuffer = mempAllocBytesInBank(0x1F40, MEMPOOL_STAGE);
 * printf("Allocating %d bytes for wallhit data\n",0x3070);
 * Address 0x8007A154.
 * cannonically wallhitlist
*/
struct BulletImpact *g_BulletImpactBuffer;

// data
//D:80040170
s32 g_NumExplosionEntries = 0;
//D:80040174
s32 g_NumSmokeEntries = 0;
//D:80040178
f32 g_SpExplosionDamageMult = 1.0;

#if defined(VERSION_EU)
s_smoketype g_SmokeTypes[] = {
   // dur, appr, dis, size, bgrate,    r,  g,    b, fgrate, propclouds
    {   1,   50,  99,    0,   0.0f, 128, 128, 128,   0.3f,     150 },
    { 400,   50,  37,   60,  0.02f,  80,  80,  96,   0.3f,     150 },
    { 400,   50,  42,   20,  0.01f, 128, 128, 128,   0.3f,     150 },
    { 525,   50, 100,  100,  0.01f, 192, 192, 192,   0.3f,     150 },
    { 525,   50,  50,   80,  0.02f,  64,  64,  64,   0.3f,     150 },
    { 640,   50,  42,  190,  0.15f,  64,  64,  64,   0.3f,     150 },
    { 750,   50,  58,  300,  0.01f,  64,  64,  64,   0.3f,     150 },
    {  50,   50,   7,   15,  0.03f, 255, 255, 255,   0.3f,     150 },
    {  17,    1,   5,   30,  0.03f, 255, 255, 255,   2.0f,      25 },
    {  21,    1,   6,   16,  0.03f, 224, 224, 224,   3.0f,      25 },
    { 750,   50,  58,  900,  0.01f,  64,  64,  64,   0.3f,     150 }
};
#else
//D:8004017C
s_smoketype g_SmokeTypes[] = {
   // dur, appr, dis,size, bgrate,   r,  g,    b, fgrate, propclouds
    {   1,   60,  99,   0,   0.0f, 128, 128, 128,   0.3f,     180},
    { 480,   60,  45,  60,  0.02f,  80,  80,  96,   0.3f,     180},
    { 480,   60,  50,  20,  0.01f, 128, 128, 128,   0.3f,     180},
    { 640,   60, 120, 100,  0.01f, 192, 192, 192,   0.3f,     180},
    { 640,   60,  60,  80,  0.02f,  64,  64,  64,   0.3f,     180},
    { 770,   60,  50, 190,  0.15f,  64,  64,  64,   0.3f,     180},
    { 900,   60,  70, 300,  0.01f,  64,  64,  64,   0.3f,     180},
    {  60,   60,   8,  15,  0.03f, 255, 255, 255,   0.3f,     180},
    {  20,    1,   6,  30,  0.03f, 255, 255, 255,   2.0f,      30},
    {  25,    1,   7,  16,  0.03f, 224, 224, 224,   3.0f,      30},
    { 900,   60,  70, 900,  0.01f,  64,  64,  64,   0.3f,     180}
};
#endif

#if defined(VERSION_EU)
s_explosiontype g_ExplosionTypes[] = {
   //hrange, vrange,    hchg,               vchg,           expsize, exprang, dmgrang,   dur, proprate, flarespd, nbits,  bitsize, bitdist, bithvel, bitvvel, smoketype,             sndid, damage
    {  0.1f,   0.1f,    0.0f,               0.0f,                   0.1f,    0.0f,    0.0f,     1,        1,     1.0f,     0,     0.1f,    0.0f,    0.0f,    0.0f,         0,              0x00,   0.0f},
    {  1.0f,   1.0f,    0.0f,               0.0f,                   1.0f,    0.0f,    0.0f,    25,        1,     1.0f,    10,     5.0f,    0.0f,    2.0f,    6.0f,         7,              0x00,   0.0f},
    { 20.0f,  20.0f,    0.0f,               0.0f,                  30.0f,   50.0f,   50.0f,    67,        1,     3.0f,    40,     6.0f,    5.0f,    0.7f,    6.0f,         2,  EXPLOSION_1B_SFX, 0.125f},
    { 50.0f,  50.0f,    0.0f,               0.0f,                  50.0f,  100.0f,  100.0f,    75,        1,     4.0f,    50,     6.0f,   10.0f,    1.0f,    6.0f,         2,  EXPLOSION_1C_SFX,   0.5f},
    { 60.0f,  80.0f,    1.20000004768f,     0.360000014305f,      100.0f,  150.0f,  280.0f,   100,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   1.0f},
    { 60.0f, 120.0f,    1.20000004768f,     0.360000014305f,      150.0f,  200.0f,  310.0f,   100,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 20.0f,  20.0f,    0.0f,               0.0f,                  22.0f,   40.0f,   40.0f,    67,        1,     3.0f,    40,     6.0f,    5.0f,    0.7f,    6.0f,         2,  EXPLOSION_1B_SFX,   0.5f},
    { 35.0f,  40.0f,    0.0f,               0.0f,                  35.0f,   70.0f,   70.0f,    75,        1,     4.0f,    50,     6.0f,   10.0f,    1.0f,    6.0f,         2,  EXPLOSION_1C_SFX,   1.0f},
    { 50.0f,  80.0f,    1.20000004768f,     0.360000014305f,       50.0f,  100.0f,  220.0f,   100,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 60.0f, 120.0f,    1.20000004768f,     0.360000014305f,       50.0f,  130.0f,  230.0f,   100,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 40.0f,  40.0f,    0.5f,               0.239999994635582f,    70.0f,  100.0f,  180.0f,   162,        4,     5.0f,   120,     6.0f,   30.0f,    2.5f,    6.0f,         4,  EXPLOSION_5A_SFX,   1.0f},
    { 50.0f,  50.0f,    0.699999988079071f, 0.5f,                 100.0f,  150.0f,  260.0f,   150,        1,     4.0f,   150,     6.0f,   30.0f,    3.0f,    6.0f,         4,  EXPLOSION_4A_SFX,   2.0f},
    { 70.0f,  60.0f,    1.20000004768372f,  0.699999988079071f,   150.0f,  225.0f,  320.0f,   150,        2,     5.0f,   150,     6.0f,   30.0f,    4.0f,   12.0f,         5,  EXPLOSION_4A_SFX,   4.0f},
    /* standard explosion for grenades and mines */
    { 80.0f,  60.0f,    2.40000009536743f,  0.899999976158142f,   200.0f,  300.0f,  480.0f,   150,        2,     5.0f,   200,     6.0f,   30.0f,    6.0f,   15.0f,         6,  EXPLOSION_4B_SFX,   4.0f},
    { 50.0f,  50.0f,    0.0f,               0.0f,                 120.0f,  200.0f,  400.0f,   125,        4,     4.0f,   150,     6.0f,   30.0f,    3.0f,    6.0f,         4,  EXPLOSION_4B_SFX,   4.0f},
    {  1.0f,   1.0f,    0.0f,               0.0f,                   1.0f,    0.0f,    0.0f,     1,        1,     1.0f,   150,     6.0f,   30.0f,    2.5f,    6.0f,         7,  EXPLOSION_2B_SFX,   0.0f},
    {  1.0f,   1.0f,    0.0f,               0.0f,                   1.0f,    0.0f,    0.0f,     1,        1,     1.0f,   100,     6.0f,   30.0f,    2.5f,    6.0f,         7,  EXPLOSION_2B_SFX,   0.0f},
    { 80.0f,  60.0f,   18.0f,               6.0f,                1500.0f, 2200.0f, 3600.0f,   250,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
    { 80.0f,  60.0f,    3.59999990463257f,  1.20000004768372f,    300.0f,  450.0f,  640.0f,    50,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
    /* facility remote mine */
    { 90.0f,  75.0f,    3.0f,               1.0f,                 250.0f,  375.0f,  600.0f,   150,        2,     5.0f,   200,     6.0f,   30.0f,    6.0f,   15.0f,         6,  EXPLOSION_4B_SFX,   4.0f},
    {160.0f, 120.0f,    7.19999980926514f,  2.40000009536743f,    600.0f,  450.0f,  640.0f,    50,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
};
#else
s_explosiontype g_ExplosionTypes[] = {
   //hrange, vrange,    hchg,  vchg,  expsize, exprang, dmgrang,   dur, proprate, flarespd, nbits,  bitsize, bitdist, bithvel, bitvvel, smoketype,             sndid, damage
    {  0.1f,   0.1f,    0.0f,  0.0f,     0.1f,    0.0f,    0.0f,     1,        1,     1.0f,     0,     0.1f,    0.0f,    0.0f,    0.0f,         0,       NOTHING_SFX,   0.0f},
    {  1.0f,   1.0f,    0.0f,  0.0f,     1.0f,    0.0f,    0.0f,    30,        1,     1.0f,    10,     5.0f,    0.0f,    2.0f,    6.0f,         7,       NOTHING_SFX,   0.0f},
    { 20.0f,  20.0f,    0.0f,  0.0f,    30.0f,   50.0f,   50.0f,    80,        1,     3.0f,    40,     6.0f,    5.0f,    0.7f,    6.0f,         2,  EXPLOSION_1B_SFX, 0.125f},
    { 50.0f,  50.0f,    0.0f,  0.0f,    50.0f,  100.0f,  100.0f,    90,        1,     4.0f,    50,     6.0f,   10.0f,    1.0f,    6.0f,         2,  EXPLOSION_1C_SFX,   0.5f},
    { 60.0f,  80.0f,    1.0f,  0.3f,   100.0f,  150.0f,  280.0f,   120,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   1.0f},
    { 60.0f, 120.0f,    1.0f,  0.3f,   150.0f,  200.0f,  310.0f,   120,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 20.0f,  20.0f,    0.0f,  0.0f,    22.0f,   40.0f,   40.0f,    80,        1,     3.0f,    40,     6.0f,    5.0f,    0.7f,    6.0f,         2,  EXPLOSION_1B_SFX,   0.5f},
    { 35.0f,  40.0f,    0.0f,  0.0f,    35.0f,   70.0f,   70.0f,    90,        1,     4.0f,    50,     6.0f,   10.0f,    1.0f,    6.0f,         2,  EXPLOSION_1C_SFX,   1.0f},
    { 50.0f,  80.0f,    1.0f,  0.3f,    50.0f,  100.0f,  220.0f,   120,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 60.0f, 120.0f,    1.0f,  0.3f,    50.0f,  130.0f,  230.0f,   120,        2,     5.0f,    80,     8.0f,   30.0f,    2.0f,    6.0f,         1,  EXPLOSION_4A_SFX,   2.0f},
    { 40.0f,  40.0f,    0.4f,  0.2f,    70.0f,  100.0f,  180.0f,   170,        4,     5.0f,   120,     6.0f,   30.0f,    2.5f,    6.0f,         4,  EXPLOSION_5A_SFX,   1.0f},
    { 50.0f,  50.0f,    0.6f,  0.4f,   100.0f,  150.0f,  260.0f,   180,        1,     4.0f,   150,     6.0f,   30.0f,    3.0f,    6.0f,         4,  EXPLOSION_4A_SFX,   2.0f},
    { 70.0f,  60.0f,    1.0f,  0.6f,   150.0f,  225.0f,  320.0f,   180,        2,     5.0f,   150,     6.0f,   30.0f,    4.0f,   12.0f,         5,  EXPLOSION_4A_SFX,   4.0f},
    { 80.0f,  60.0f,    2.0f,  0.7f,   200.0f,  300.0f,  480.0f,   180,        2,     5.0f,   200,     6.0f,   30.0f,    6.0f,   15.0f,         6,  EXPLOSION_4B_SFX,   4.0f},
    { 50.0f,  50.0f,    0.0f,  0.0f,   120.0f,  200.0f,  400.0f,   150,        4,     4.0f,   150,     6.0f,   30.0f,    3.0f,    6.0f,         4,  EXPLOSION_4B_SFX,   4.0f},
    {  1.0f,   1.0f,    0.0f,  0.0f,     1.0f,    0.0f,    0.0f,     1,        1,     1.0f,   150,     6.0f,   30.0f,    2.5f,    6.0f,         7,  EXPLOSION_2B_SFX,   0.0f},
    {  1.0f,   1.0f,    0.0f,  0.0f,     1.0f,    0.0f,    0.0f,     1,        1,     1.0f,   100,     6.0f,   30.0f,    2.5f,    6.0f,         7,  EXPLOSION_2B_SFX,   0.0f},
    { 80.0f,  60.0f,   15.0f,  5.0f,  1500.0f, 2200.0f, 3600.0f,   300,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
    { 80.0f,  60.0f,    3.0f,  1.0f,   300.0f,  450.0f,  640.0f,    60,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
    { 90.0f,  75.0f,    2.5f, 0.87f,   250.0f,  375.0f,  600.0f,   180,        2,     5.0f,   200,     6.0f,   30.0f,    6.0f,   15.0f,         6,  EXPLOSION_4B_SFX,   4.0f},
    {160.0f, 120.0f,    6.0f,  2.0f,   600.0f,  450.0f,  640.0f,    60,        1,     2.0f,     0,     0.0f,    0.0f,    0.0f,    0.0f,         0,  EXPLOSION_4B_SFX,   4.0f},
};
#endif

Gfx * g_ExplosionDisplayLists[] = {
    &globalDL_0x078,
    &globalDL_0x120,
    &globalDL_0x1c8,
    &globalDL_0x270,
    &globalDL_0x318,
    &globalDL_0x3c0,
    &globalDL_0x468,
    &globalDL_0x510,
    &globalDL_0x5b8,
    &globalDL_0x660,
    &globalDL_0x708,
    &globalDL_0x7b0,
    &globalDL_0x858,
    &globalDL_0x900,
    &globalDL_0x9a8
};

s32 g_NumParticleEntries = 0;
s32 g_NumScorchEntries = 0;
// canonically nextwallhit
s32 g_NumImpactEntries = 0;

//D:8004080C
s_impacttype g_ImpactTypes[] = {
    {10.0f, 10.0f, 1, 2, 8},
    { 6.0f,  6.0f, 1, 2, 8},
    { 8.0f,  8.0f, 0, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    { 6.0f,  6.0f, 1, 2, 8},
    { 8.0f,  8.0f, 1, 2, 8},
    {12.0f, 12.0f, 1, 2, 8},
    { 6.0f,  6.0f, 1, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    {20.0f, 20.0f, 1, 2, 8},
    {24.0f, 24.0f, 1, 2, 8},
    { 6.0f,  6.0f, 1, 2, 1},
    { 6.0f,  6.0f, 1, 2, 1},
    {24.0f, 24.0f, 2, 2, 8},
    { 6.0f,  6.0f, 1, 2, 1},
    { 8.0f,  8.0f, 1, 2, 1},
    {12.0f, 12.0f, 1, 2, 1},
};

// unused / unreferenced (padding)
u32 D_800408FC = 0;

Vtx g_ExplosionRenderPartDefaultVertex = {0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff };
Vtx g_SmokeRenderPartDefaultVertex = {0, 0, 0, 0, 0, 0, 0x0, 0x0, 0x0, 0x0 };
Vtx g_ScorchDefaultVertex = {0, 0, 0, 0, 0, 0, 0x0, 0x0, 0x0, 0xDC };
#ifdef GEVR
#define GEVR_IMPACT_FINE_MAX 8   /* a hole's corners in eighths of a unit (explosionCreateBulletImpact) */
#define GEVR_IMPACT_BLOOD 0x4244   /* BulletImpact.unk4E: a Blood patch splat (gevrExplosionCreateDecalOnProp) */
#endif
Vtx g_BulletImpactDefaultVertex = {0, 0, 0, 0, 0, 0, 0x0, 0x0, 0x0, 0xDC };


// rodata

/*** prototypes */

void explosionInitFlyingParticles(coord3d *spawnpos, f32 spawn_rand_scale, f32 spawn_horiz_drift_scale, f32 spawn_vert_drift_scale, f32 spawn_tex_scale);
s32 explosionRoundFloat(f32 arg0);
void explosionSetBulletImpactAlpha(s32 arg0);
void explosionInflictDamage(PropRecord *arg0, f32 arg1, f32 arg2);
void explosionInflictDamage(struct PropRecord *arg0, f32 arg1, f32 arg2);
void explosionScorchTick(struct coord3d *pos, f32 explosion_size, s16 room);
Gfx *explosionRenderPart(struct ExplosionPart *arg0, Gfx *gdl, struct coord3d *coord);
#ifdef GEVR
#define GEVR_HIT_PULL 4.0f              /* stereo pull for the bullet hit (explosionRenderPart) */
#define GEVR_HIT_SMOKE_PULL 16.0f       /* ... and its smoke, which grows: at 4 it cut into the wall (user) */
static s32 s_gevrPartExplosionType;
f32 g_gevrVolumetricTimeSec = 0.0f;     /* advanced once per lvlRender from g_ClockTimer */

/*
 * Frames between game ticks (docs/high-refresh.md). A flare, a puff or a spark
 * (glass2.c) is a quad the game builds around its place each tick, under the room's matrix,
 * so nothing but its corners says where it is and a faster screen showed it
 * still between ticks. Each quad is drawn instead under a matrix of its own,
 * the room's moved to the quad's centre and scaled to its size, tagged with
 * the part: paired with itself a tick earlier, it moves and grows on every
 * refresh. The corners become their offsets from that centre at a fixed
 * radius (GEVR_FX_RADIUS units: the shape within 1/8192 of its size). Its
 * flipbook frame and fade still change on ticks.
 * tagIndex: the part's (GEVR_INTERP_FLARE_BASE..), 0 for none. fresh: the
 * part's slot was filled again since it was last drawn here (GEVR_INTERP_TAG_FRESH).
 * An explosion's flares and a smoke's puffs are never drawn on the tick their
 * slot is filled, so they pass 0.
 * s_gevrPartTag: the part explosionRenderPart and explosionSmokeRenderPart draw.
 */
#define GEVR_FX_RADIUS 4096.0f
static u32 s_gevrPartTag;
static s32 s_gevrQuadOpen;   /* gevrEffectQuadBegin moved the quad under a matrix of its own */
/* the flecks drawn since each slot was filled (gevrInterpFirstShow) */
static u16 s_gevrFleckShown[MAX_FLYING_PARTICLES];
typedef char gevr_flares_fit[(EXPLOSION_BUFFER_LEN * EXPLOSION_PARTS_LEN
                              <= GEVR_INTERP_PUFF_BASE - GEVR_INTERP_FLARE_BASE) ? 1 : -1];
typedef char gevr_puffs_fit[(SMOKE_BUFFER_LEN * SMOKE_PARTS_LEN
                             <= GEVR_INTERP_FLECK_BASE - GEVR_INTERP_PUFF_BASE) ? 1 : -1];
typedef char gevr_flecks_fit[(MAX_FLYING_PARTICLES <= GEVR_INTERP_FLECK_END - GEVR_INTERP_FLECK_BASE) ? 1 : -1];

Gfx *gevrEffectQuadBegin(Gfx *gdl, Vtx *vertices, u32 tagIndex, s32 fresh)
{
    Mtxf mf;
    Mtx *m;
    s32 centre[3];
    f32 off[4][3];
    f32 radius = 0.0f, k1;
    s32 k, v;

    /* not interpolating (high refresh off, 60 Hz, a server): the quad as the game
     * built it, and no matrix taken from the frame's pool */
    s_gevrQuadOpen = tagIndex != 0 && gevrInterpEnabled();
    if (!s_gevrQuadOpen)
    {
        return gdl;
    }
    for (k = 0; k < 3; k++)
    {
        s32 sum = 0;
        for (v = 0; v < 4; v++)
        {
            sum += vertices[v].v.ob[k];
        }
        centre[k] = sum / 4;
        for (v = 0; v < 4; v++)
        {
            off[v][k] = (f32)(vertices[v].v.ob[k] - centre[k]);
        }
    }
    for (v = 0; v < 4; v++)
    {
        const f32 r = sqrtf(off[v][0] * off[v][0] + off[v][1] * off[v][1] + off[v][2] * off[v][2]);
        if (r > radius) radius = r;
    }
    if (radius < 1.0f)
    {
        radius = 1.0f;   /* a point: drawn as the game had it */
    }
    k1 = GEVR_FX_RADIUS / radius;
    for (v = 0; v < 4; v++)
    {
        for (k = 0; k < 3; k++)
        {
            const f32 x = off[v][k] * k1;
            vertices[v].v.ob[k] = (s16)(x >= 0.0f ? x + 0.5f : x - 0.5f);
        }
    }
    matrix_4x4_set_identity(&mf);
    mf.m[0][0] = mf.m[1][1] = mf.m[2][2] = radius / GEVR_FX_RADIUS;
    mf.m[3][0] = (f32)centre[0];
    mf.m[3][1] = (f32)centre[1];
    mf.m[3][2] = (f32)centre[2];
    m = dynAllocateMatrix();
    matrix_4x4_7F058C64();   /* the quad's own: not scaled by the level (matrix_4x4_f32_to_s32) */
    matrix_4x4_f32_to_s32(mf.m, (s32 (*)[4])m);
    matrix_4x4_7F058C88();
    gDPNoOpTag(gdl++, GEVR_INTERP_TAG_EFFECT(tagIndex));
    if (fresh)
    {
        gDPNoOpTag(gdl++, GEVR_INTERP_TAG_FRESH);
    }
    gSPMatrix(gdl++, osVirtualToPhysical((void*)m), G_MTX_PUSH | G_MTX_MUL | G_MTX_MODELVIEW);
    return gdl;
}

Gfx *gevrEffectQuadEnd(Gfx *gdl, u32 tagIndex)
{
    if (tagIndex != 0 && s_gevrQuadOpen)
    {
        s_gevrQuadOpen = 0;
        gSPPopMatrix(gdl++, G_MTX_MODELVIEW);
        gDPNoOpTag(gdl++, GEVR_INTERP_TAG_NONE);
    }
    return gdl;
}

/*
 * Extract an orthonormal column-major 3x3 view->world rotation matrix from
 * GoldenEye's row-vector view-to-world matrix so 3D noise stays locked to
 * world axes regardless of camera rotation, head tilt, or stick turn (#249).
 */
static void gevrVolumetricViewToWorld3x3(f32 out[9])
{
    Mtxf *v2w = currentPlayerGetViewToWorldMtxf();
    s32 r;
    if (v2w == NULL) {
        out[0] = 1.0f; out[1] = 0.0f; out[2] = 0.0f;
        out[3] = 0.0f; out[4] = 1.0f; out[5] = 0.0f;
        out[6] = 0.0f; out[7] = 0.0f; out[8] = 1.0f;
        return;
    }
    for (r = 0; r < 3; r++) {
        f32 x = v2w->m[r][0];
        f32 y = v2w->m[r][1];
        f32 z = v2w->m[r][2];
        f32 len = sqrtf(x * x + y * y + z * z);
        if (len > 0.0001f) {
            x /= len;
            y /= len;
            z /= len;
        }
        out[r * 3 + 0] = x;
        out[r * 3 + 1] = y;
        out[r * 3 + 2] = z;
    }
}

static void gevrWorldToGameView(const Mtxf *w2s, f32 wx, f32 wy, f32 wz, f32 viewScale, f32 out[3])
{
    /* GoldenEye's camera view space (g_viProjectionMatrixF, Z-buffer, stereo IPD
     * and VR head-move replay delta) is scaled by D_800364CC, while cam64 is in
     * unscaled world units (bondview2.c bondviewUpdateCameraMatrices). */
    out[0] = (wx * w2s->m[0][0] + wy * w2s->m[1][0] + wz * w2s->m[2][0] + w2s->m[3][0]) * viewScale;
    out[1] = (wx * w2s->m[0][1] + wy * w2s->m[1][1] + wz * w2s->m[2][1] + w2s->m[3][1]) * viewScale;
    out[2] = (wx * w2s->m[0][2] + wy * w2s->m[1][2] + wz * w2s->m[2][2] + w2s->m[3][2]) * viewScale;
}

/*
 * The view's right and up for a flame or smoke billboard, without the head's
 * roll (#249). The headset rolls the view, and a sprite drawn square to it
 * turned as the head tilted. Right is level (the world's up crossed with the
 * view's axis), up is square to both, each pointing the way the view's own
 * does and as long; looking straight up or down keeps the view's.
 */
static Mtxf *gevrBillboardAxis(Mtxf *v2w, f32 bx, f32 by, f32 bz)
{
    extern s32 g_gevrStereo;
    static Mtxf m;
    f32 b = sqrtf(bx * bx + by * by + bz * bz);
    f32 rx = bz, rz = -bx;   /* (0,1,0) x the view's axis */
    f32 r = sqrtf(rx * rx + rz * rz);
    f32 rlen, ulen, ux, uy, uz, u;

    if (!g_gevrStereo || b < 0.0001f || r < 0.0001f * b) {
        return v2w;
    }
    rlen = sqrtf(v2w->m[0][0] * v2w->m[0][0] + v2w->m[0][1] * v2w->m[0][1] + v2w->m[0][2] * v2w->m[0][2]);
    ulen = sqrtf(v2w->m[1][0] * v2w->m[1][0] + v2w->m[1][1] * v2w->m[1][1] + v2w->m[1][2] * v2w->m[1][2]);
    rx /= r;
    rz /= r;
    if (rx * v2w->m[0][0] + rz * v2w->m[0][2] < 0.0f) {
        rx = -rx;
        rz = -rz;
    }
    /* the view's axis x right */
    ux = by * rz;
    uy = bz * rx - bx * rz;
    uz = -by * rx;
    u = sqrtf(ux * ux + uy * uy + uz * uz);
    if (u < 0.0001f) {
        return v2w;
    }
    if (ux * v2w->m[1][0] + uy * v2w->m[1][1] + uz * v2w->m[1][2] < 0.0f) {
        u = -u;
    }
    m = *v2w;
    m.m[0][0] = rx * rlen;
    m.m[0][1] = 0.0f;
    m.m[0][2] = rz * rlen;
    m.m[1][0] = ux / u * ulen;
    m.m[1][1] = uy / u * ulen;
    m.m[1][2] = uz / u * ulen;
    return &m;
}
static Mtxf *gevrBillboardMtx(Mtxf *v2w)
{
    return gevrBillboardAxis(v2w, v2w->m[2][0], v2w->m[2][1], v2w->m[2][2]);
}
/*
 * ...and facing the eye from where the sprite is (owner, 2026-11-30, after Mario 64 MR's
 * unity_billboard): square to the line from the sprite to the head, not to the view, so a
 * flame, a puff or a spark stays turned toward you as you look round it or past it, and
 * does not swing with the head's turn. Off stereo, the view's (the N64's).
 */
static Mtxf *gevrBillboardFacing(Mtxf *v2w, const coord3d *eye, f32 x, f32 y, f32 z)
{
    f32 bx = eye->f[0] - x, by = eye->f[1] - y, bz = eye->f[2] - z;
    if (bx * bx + by * by + bz * bz < 1.0f)
    {
        return gevrBillboardMtx(v2w);
    }
    return gevrBillboardAxis(v2w, bx, by, bz);
}
#endif

/*** *************************************************************************************************************/

#ifdef GEVR
/* set while explosionCreate runs for an explosion received from its owner */
static s32 g_gevrNetExplosionRx = 0;
/* the object propobj.c propExplode is blowing up (its explosion has no source prop) */
ObjectRecord *g_gevrExplodingObj = NULL;
#endif

/**
 * Named same as Perfect Dark.
 * NTSC 0x7F09C250
*/
#if defined(VERSION_JP) || defined(VERSION_EU)
s32
#else
void
#endif
explosionCreate(PropRecord *arg0, struct coord3d *target_pos, StandTile *target_stan, s16 explosion_type, s32 arg4, s32 player, u8 *rooms, s32 arg7)
{
    s_explosiontype *sp44;
    struct Explosion *sp40;
    f32 sp3C;
    f32 sp38;
    s32 var_v0;
    PropRecord *sp30;

    sp44 = &g_ExplosionTypes[explosion_type];
    sp40 = NULL;

#ifdef GEVR
    /*
     * Online, an explosion that can hurt comes from the player who caused it
     * (Perfect Dark port-net's server decides; here the owner does, as for
     * hits). The local player's are sent; one caused here by another player's
     * copy - its grenade's fuse, its rocket's impact, its mine - is dropped,
     * and the owner's arrives instead, where and when it really happened.
     * Bullet puffs (no damage) stay local; the co-op host sends world blasts.
     */
    /*
     * Co-op (#94): a guard's grenade or rocket goes off on the host, the only
     * headset that has it. It is nobody's explosion, as the world's are: the
     * host reports its hits on players (explosionInflictDamage). Every other
     * headset is sent it to see, as the host's, which hurts no player there.
     */
    /* Script effects are replayed on clients to update the source object.
     * Their damaging blasts arrive separately from the host, exactly once. */
    /* protocol 26: a client's copy of a host guard's grenade or rocket (net_coop.c) goes
     * off by its fuse or impact here too; the host's blast arrives instead */
    if (!g_gevrNetExplosionRx && gevrCoopGuardCopy(arg0 != NULL ? arg0->obj : g_gevrExplodingObj))
    {
#if defined(VERSION_JP) || defined(VERSION_EU)
        return 0;
#else
        return;
#endif
    }
    if (sp44->damage > 0.0f && !g_gevrNetExplosionRx && player < 0 && gevrCoopPuppets())
    {
#if defined(VERSION_JP) || defined(VERSION_EU)
        return 0;
#else
        return;
#endif
    }
    if (sp44->damage > 0.0f && !g_gevrNetExplosionRx &&
        (gevrCoopGuardExplosive(arg0 != NULL ? arg0->obj : g_gevrExplodingObj) || gevrCoopGuardBlastNow() ||
         (player < 0 && gevrCoopHostGuards())))
    {
        extern void netSendExplosion(s32 type, const coord3d *pos, const u8 *rooms, s32 ground, s32 flag8);

        player = -1;
        netSendExplosion(explosion_type, target_pos, rooms, arg4, arg7);
    }

    if (sp44->damage > 0.0f && !g_gevrNetExplosionRx)
    {
        extern bool netIsActive(void);
        extern int netGetLocalSlot(void);
        extern bool netSlotOccupied(int slot);
        extern void netSendExplosionAs(s32 owner, s32 type, const coord3d *pos, const u8 *rooms, s32 ground, s32 flag8);
        extern int gevrNetOwnsSlot(int slot);

        if (netIsActive())
        {
            /* the owner's headset sends it: the local player's, or the host's bot's */
            if (player >= 0 && gevrNetOwnsSlot(player))
            {
                netSendExplosionAs(player, explosion_type, target_pos, rooms, arg4, arg7);
            }
            else if (player >= 0 && player < MAX_PLAYER_COUNT && netSlotOccupied(player))
            {
#if defined(VERSION_JP) || defined(VERSION_EU)
                return 0;
#else
                return;
#endif
            }
        }
    }
#endif

#if defined(VERSION_US)
    if ((explosion_type != 0x10) && (explosion_type != 1))
    {
        g_NumExplosionEntries = 6;
    }
#endif

    for (var_v0 = 0; var_v0 < EXPLOSION_BUFFER_LEN; var_v0++)
    {
        if (g_ExplosionBuffer[var_v0].prop == NULL)
        {
            sp40 = &g_ExplosionBuffer[var_v0];
            break;
        }
    }

    if (sp40 != NULL)
    {
        sp30 = chrpropAllocate();

#if defined(VERSION_JP) || defined(VERSION_EU)
        if ((explosion_type != 0x10) && (explosion_type != 1))
        {
            g_NumExplosionEntries = 6;
        }
#endif

        if ((s32) sp44->sndID > 0)
        {
            chrobjSndCreatePostEventDefault(sndPlaySfx((struct ALBankAlt_s *) g_musicSfxBufferPtr, (s16) sp44->sndID, NULL), target_pos);
        }

        if (sp30 != NULL)
        {
            sp30->type = PROP_TYPE_EXPLOSION;
            sp30->flags |= PROPFLAG_ONSCREEN;
            sp30->explosion = sp40;
            var_v0 = 0;
            sp30->stan = target_stan;
            sp30->pos.f[0] = target_pos->f[0];
            sp30->pos.f[1] = target_pos->f[1];
            sp30->pos.f[2] = target_pos->f[2];

            while (rooms[var_v0] != 0xff && var_v0 < PROPRECORD_STAN_ROOM_LEN - 1)
            {
                sp30->rooms[var_v0] = rooms[var_v0];
                var_v0++;
            }

            sp30->rooms[var_v0] = 0xFF;

            if (arg7 != 0)
            {
                sp30->flags |= PROPFLAG_00000008;
            }

            chrpropActivateThisFrame(sp30);
            chrpropEnable(sp30);

            sp40->explosion_type = explosion_type;
            sp40->age = 0;
            sp40->unk3CA = -1;
            sp40->unk3CD = (u8) arg4;
            sp40->prop = sp30;
            sp40->source = arg0;
            sp40->player = (s8) player;

            if (arg4 != 0)
            {
                if ((arg0 != NULL) && (arg0->stan != NULL))
                {
                    sp40->pos.f[0] = arg0->pos.f[0];
                    sp40->pos.f[1] = stanGetPositionYValue(arg0->stan, arg0->pos.f[0], arg0->pos.f[2]) + 4.0f;
                    sp40->pos.f[2] = arg0->pos.f[2];
                    sp40->room = getTileRoom(arg0->stan);
                }
                else
                {
                    sp40->pos.f[0] = target_pos->f[0];
                    sp40->pos.f[1] = stanGetPositionYValue(target_stan, target_pos->f[0], target_pos->f[2]) + 4.0f;
                    sp40->pos.f[2] = target_pos->f[2];
                    sp40->room = getTileRoom(target_stan);
                }
            }
            else
            {
                sp40->pos.f[0] = 999999.9f;
            }

            sp3C = ((RANDOMFRAC() * 0.5f) + 1.0f) * sp44->explosion_size;
            sp38 = RANDOMFRAC() * M_TAU_F;

            sp40->parts[0].size = cosf(sp38) * sp3C;
            sp40->parts[0].rot = sinf(sp38) * sp3C;
            sp40->parts[0].frame = 1;
            sp40->parts[0].pos.f[0] = target_pos->f[0];
            sp40->parts[0].pos.f[1] = target_pos->f[1];
            sp40->parts[0].pos.f[2] = target_pos->f[2];

            for (var_v0 = 0; var_v0 < sp44->numshrapnelbits; var_v0++)
            {
                explosionInitFlyingParticles(target_pos, sp44->shrapnel_scatter_dist, sp44->shrapnel_hvel, sp44->shrapnel_vvel, sp44->shrapnel_size);
            }

            if (getPlayerCount() >= 2)
            {
                for (var_v0 = 0; var_v0 < SMOKE_BUFFER_LEN; var_v0++)
                {
                    if (g_SmokeBuffer[var_v0].prop != NULL)
                    {
                        struct Smoke *smoke = &g_SmokeBuffer[var_v0];

                        if (smoke->smoke_type != 7 && smoke->smoke_type != 8 && smoke->smoke_type != 9)
                        {
                            smoke->duration = g_SmokeTypes[smoke->smoke_type].duration;
                        }
                    }
                }
            }
        }
    }

#if defined(VERSION_JP) || defined(VERSION_EU)
    return sp40 != 0;
#endif
}


#ifdef GEVR
static s32 gevrIsExplosiveItem(s32 item)
{
    switch (item)
    {
        case ITEM_GRENADE:
        case ITEM_GRENADEROUND:
        case ITEM_ROCKETROUND:
        case ITEM_REMOTEMINE:
        case ITEM_PROXIMITYMINE:
        case ITEM_TIMEDMINE:
            return TRUE;
        default:
            return FALSE;
    }
}

/*
 * An explosion caused by another player, sent by that player's headset
 * (net_core.c NET_MSG_EXPLOSION). It is created as that player's: objects
 * near it are damaged here too, while hits on players come only from the
 * owner (explosionInflictDamage). The copy's own explosive nearest to it -
 * the grenade, rocket or mine this headset was carrying for that player,
 * flying, settled or stuck - goes, so nothing is left lying past its
 * explosion to be set off again here.
 */
void gevrNetExplosionReceive(s32 slot, s32 type, coord3d *pos, u8 room, s32 ground, s32 flag8, s32 world)
{
    struct player *pl;
    StandTile *tile;
    coord3d probe;
    f32 y;
    u8 rooms[2];
    PropRecord *prop;
    PropRecord *closest = NULL;
    f32 closestdist = 300.0f * 300.0f;

    if (slot < 0 || slot >= MAX_PLAYER_COUNT || type < 0 || type >= (s32)ARRAYCOUNT(g_ExplosionTypes))
    {
        return;
    }
    pl = g_playerPointers[slot];
    if (pl == NULL || pl->prop == NULL)
    {
        return;
    }

    if (world)
    {
        gevrCoopGuardCopyBlast(pos);   /* the host's guard's: this headset's copy of it goes (net_coop.c) */
    }
    for (prop = world ? NULL : chrpropGetActiveTail(); prop != NULL; prop = prop->prev)
    {
        WeaponObjRecord *wobj;
        f32 dx, dy, dz, d2;

        if (prop->type != PROP_TYPE_WEAPON || prop->weapon == NULL)
        {
            continue;
        }
        wobj = prop->weapon;
        /* That player's thrown or fired explosive, flying, settled or stuck:
         * from the weapon pool (a pickup from the setup is nobody's) and
         * carrying the owner's slot. */
        if (wobj < &g_WeaponSlots[0] || wobj >= &g_WeaponSlots[MAX_WEAPON_SLOTS]
            || RUNTIME_OWNER(wobj->runtime_bitflags) != slot
            || !gevrIsExplosiveItem(wobj->weaponnum))
        {
            continue;
        }
        dx = prop->pos.x - pos->x;
        dy = prop->pos.y - pos->y;
        dz = prop->pos.z - pos->z;
        d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < closestdist)
        {
            closestdist = d2;
            closest = prop;
        }
    }
    if (closest != NULL)
    {
        objFreePermanently((ObjectRecord *) closest->weapon, TRUE);
    }

    probe = *pos;
    probe.y += 30.0f;
    tile = stanFindTileBelowPos(&probe, NULL, &y);
    if (tile == NULL)
    {
        tile = pl->prop->stan;
        ground = FALSE;
    }
    if (tile == NULL)
    {
        return;
    }
    if (room == 0xff || (s32) room >= g_MaxNumRooms)
    {
        room = (u8) getTileRoom(tile);
    }
    rooms[0] = room;
    rooms[1] = 0xff;

    g_gevrNetExplosionRx = TRUE;
    explosionCreate(NULL, pos, tile, (s16) type, ground, world ? -1 : slot, rooms, flag8);
    g_gevrNetExplosionRx = FALSE;
}
#endif

void setSixExplosionAndSmokeEntries(void) {
        g_NumExplosionEntries = 6;
        g_NumSmokeEntries = 6;
}


void explosionScreenShake(coord3d* source_pos, coord3d* source_mag, coord3d* result)
{
    PropRecord* explosion_prop;
    f32 angle;
    f32 diff_x;
    f32 diff_z;
    f32 mag_scalar_x;
    f32 mag_scalar_z;
    f32 diff_y;
    f32 explosion_mag;

    s32 i;
    f32 dist;
    f32 dist2;

    if (g_NumExplosionEntries == 0)
    {
        viShake(0.0f);
        return;
    }

    angle = 0.8f;
    mag_scalar_x = (cosf(angle) * source_mag->x) - (sinf(angle) * source_mag->f[2]);
    mag_scalar_z = (sinf(angle) * source_mag->x) + (cosf(angle) * source_mag->f[2]);

    explosion_mag = 0.0f;

    for (i = 0; i < EXPLOSION_BUFFER_LEN; i++)
    {
        explosion_prop = g_ExplosionBuffer[i].prop;
        if (explosion_prop != NULL)
        {
            diff_x = explosion_prop->pos.x - source_pos->x;
            diff_y = explosion_prop->pos.y - source_pos->y;
            diff_z = explosion_prop->pos.z - source_pos->z;
#ifndef VERSION_US
            dist = sqrtf((diff_x * diff_x) + (diff_y * diff_y) + (diff_z * diff_z));
            if (dist == 0.0f) { dist = 0.0001f; }
            dist2 = g_ExplosionTypes[g_ExplosionBuffer[i].explosion_type].explosion_size / dist;
#else
            dist = (diff_x * diff_x) + (diff_y * diff_y) + (diff_z * diff_z);
            dist2 = g_ExplosionTypes[g_ExplosionBuffer[i].explosion_type].explosion_size / sqrtf(dist);
#endif
            explosion_mag += dist2 * 15.0f;
        }
    }

    if (g_NumSmokeEntries > 0)
    {
        g_NumSmokeEntries--;
        explosion_mag++;
    }

    g_NumExplosionEntries--;
    if (g_NumExplosionEntries & 2)
    {
        result->y = explosion_mag;
        explosion_mag = -explosion_mag;
    }
    else
    {
        result->y = -explosion_mag;
    }

    result->x = explosion_mag * mag_scalar_x;
    result->z = explosion_mag * mag_scalar_z;

    viShake((f32) g_NumExplosionEntries * explosion_mag);
}

/***
 * see Perfect Dark void explosionInflictDamage(struct prop *expprop)
 * Address 0x7F09C9D8 (NTSC)
*/
void explosionInflictDamage(PropRecord *arg0, f32 horiz_range, f32 vert_range)
{
    s32 spE0[8];
    PropRecord *temp_s0;
    s16 *var_s3;
    s_explosiontype *temp_s6;
    struct Explosion *temp_s2;

    temp_s2 = arg0->explosion;
    temp_s6 = &g_ExplosionTypes[temp_s2->explosion_type];

    if (temp_s2->age >= temp_s2->unk3CA)
    {
#ifdef GEVR
        /* Cosmetic ragdolls: the first pulse throws bodies already down */
        if (temp_s2->unk3CA < 0)
        {
            gevrRagdollBlast(&arg0->pos, temp_s6->dmg_range, temp_s6->damage);
        }
#endif
        chraiGetPropRoomIds(arg0, &spE0[0]);
        roomGetProps(&spE0[0]);

        for (var_s3 = ptr_list_object_lookup_indices; *var_s3 >= 0; var_s3++)
        {
            temp_s0 = &g_Props[*var_s3];

            if ((temp_s0 != temp_s2->source) && (temp_s0->timetoregen == 0))
            {
                if (temp_s0->type == PROP_TYPE_OBJ || temp_s0->type == PROP_TYPE_WEAPON || temp_s0->type == PROP_TYPE_DOOR)
                {
                    struct ObjectRecord *spCC;
                    f32 xdist;
                    f32 ydist;
                    f32 zdist;

                    spCC = temp_s0->obj;
                    xdist = spCC->runtime_pos.f[0] - arg0->pos.f[0];
                    ydist = spCC->runtime_pos.f[1] - arg0->pos.f[1];
                    zdist = spCC->runtime_pos.f[2] - arg0->pos.f[2];

                    if ((xdist <= horiz_range)
                        && (-horiz_range <= xdist)
                        && (ydist <= vert_range)
                        && (-vert_range <= ydist)
                        && (zdist <= horiz_range)
                        && (-horiz_range <= zdist))
                    {
                        f32 xfrac;
                        f32 yfrac;
                        f32 zfrac;
                        f32 minfrac;

                        xfrac = xdist / horiz_range;
                        yfrac = ydist / vert_range;
                        zfrac = zdist / horiz_range;

                        if (xfrac < 0.0f)
                        {
                            xfrac = -xfrac;
                        }

                        if (yfrac < 0.0f)
                        {
                            yfrac = -yfrac;
                        }

                        if (zfrac < 0.0f)
                        {
                            zfrac = -zfrac;
                        }

                        xfrac = 1.0f - xfrac;
                        yfrac = 1.0f - yfrac;
                        zfrac = 1.0f - zfrac;

                        minfrac = xfrac;

                        if (yfrac < minfrac)
                        {
                            minfrac = yfrac;
                        }

                        if (zfrac < minfrac)
                        {
                            minfrac = zfrac;
                        }

                        minfrac = minfrac * EXPLOSION_DAMAGE_SCALER * temp_s6->damage;

                        if (!(spCC->runtime_bitflags & 0x1000) && !(spCC->flags2 & 0x200400))
                        {
                            maybe_detonate_object_and_its_children(
                                temp_s0,
                                ((RANDOMFRAC() * 0.5f) + 1.0f) * minfrac,
                                &spCC->runtime_pos,
                                0x1D,
                                (s32) temp_s2->player);
                        }
                    }

                }
                else if (temp_s0->type == PROP_TYPE_CHR || temp_s0->type == PROP_TYPE_VIEWER)
                {
                    f32 xdist;
                    f32 ydist;
                    f32 zdist;

                    xdist = temp_s0->pos.f[0] - arg0->pos.f[0];
                    ydist = temp_s0->pos.f[1] - arg0->pos.f[1];
                    zdist = temp_s0->pos.f[2] - arg0->pos.f[2];

                    if ((xdist <= horiz_range)
                        && (-horiz_range <= xdist)
                        && (ydist <= vert_range)
                        && (-vert_range <= ydist)
                        && (zdist <= horiz_range)
                        && (-horiz_range <= zdist))
                    {
                        f32 xfrac;
                        f32 yfrac;
                        f32 zfrac;
                        f32 minfrac;

                        xfrac = xdist / horiz_range;
                        yfrac = ydist / vert_range;
                        zfrac = zdist / horiz_range;

                        if (xfrac < 0.0f)
                        {
                            xfrac = -xfrac;
                        }

                        if (yfrac < 0.0f)
                        {
                            yfrac = -yfrac;
                        }

                        if (zfrac < 0.0f)
                        {
                            zfrac = -zfrac;
                        }

                        xfrac = 1.0f - xfrac;
                        yfrac = 1.0f - yfrac;
                        zfrac = 1.0f - zfrac;

                        minfrac = xfrac;

                        if (yfrac < minfrac)
                        {
                            minfrac = yfrac;
                        }

                        if (zfrac < minfrac)
                        {
                            minfrac = zfrac;
                        }

                        minfrac *= minfrac;
                        minfrac = minfrac * EXPLOSION_DAMAGE_SCALER * temp_s6->damage;
#ifdef GEVR
                        gevrRagdollExplosionChr(temp_s0->chr, &arg0->pos, temp_s6->dmg_range, temp_s6->damage);
#endif

                        if (temp_s0->type == PROP_TYPE_CHR)
                        {
                            chrlvExplosionDamage(temp_s0->chr, &arg0->pos, minfrac, 1);
                        }
                        else
                        {
                            s32 sp90;

                            if ((xdist != 0.0f) || (zdist != 0.0f))
                            {
                                f32 temp_f2_3 = sqrtf((xdist * xdist) + (zdist * zdist));
                                xdist *= 1.0f / temp_f2_3;
                                zdist *= 1.0f / temp_f2_3;
                            }

                            sp90 = get_cur_playernum();
                            s32 targetIndex = getPlayerPointerIndex(temp_s0);
#ifdef GEVR
                            extern bool netIsActive(void);
                            extern int netGetLocalSlot(void);
                            extern bool netIsHost(void);
                            extern void netSendHitReport(uint8_t target_slot, uint8_t weapon_id, uint8_t hit_part, float hit_x, float hit_y, float hit_z, float dmg);
                            extern void netSendWorldHitReport(uint8_t target_slot, uint8_t weapon_id, float hit_x, float hit_y, float hit_z, float dmg);
                            extern void netSendHitReportAs(int shooter, uint8_t target_slot, uint8_t weapon_id, uint8_t hit_part, float hit_x, float hit_y, float hit_z, float dmg);
                            extern int gevrNetOwnsSlot(int slot);
                            if (netIsActive())
                            {
                                /* the thrower's owner reports: the local player's blast, or the host's bot's */
                                bool should_report = (temp_s2->player >= 0 && gevrNetOwnsSlot(temp_s2->player)) ||
                                                     (temp_s2->player < 0 && netIsHost());
                                if (should_report)
                                {
#ifdef GEVR
                                    if (gevrSoloRules())
#else
                                    if (getPlayerCount() == 1)
#endif
                                    {
                                        minfrac *= g_SpExplosionDamageMult;
                                    }
                                    if (isBondInTank() == 1)
                                    {
                                        minfrac *= 2.0f;
                                    }
                                    if (temp_s2->player < 0)
                                    {
                                        netSendWorldHitReport((uint8_t)targetIndex, ITEM_GRENADE, xdist, 0.0f, zdist, minfrac);
                                    }
                                    else
                                    {
                                        netSendHitReportAs(temp_s2->player, (uint8_t)targetIndex, ITEM_GRENADE, 0, xdist, 0.0f, zdist, minfrac);
                                    }
                                }
                                continue;
                            }
#endif
                            set_cur_player(targetIndex);

#ifdef GEVR
                            if (gevrSoloRules())
#else
                            if (getPlayerCount() == 1)
#endif
                            {
                                minfrac *= g_SpExplosionDamageMult;
                            }

                            if (isBondInTank() == 1)
                            {
                                minfrac *= 2.0f;
                            }

                            extern s32 s_gevrExplosionDamage;
                            s_gevrExplosionDamage = 1;
                            record_damage_kills(minfrac, xdist, zdist, (s32) temp_s2->player, 1);
                            s_gevrExplosionDamage = 0;
                            set_cur_player(sp90);
                        }
                    }
                }
            }
        }

        temp_s2->unk3CA = temp_s2->age + (temp_s6->duration >> 2);
    }
}





/***
 * see Perfect Dark u32 explosionTick(struct prop *prop)
 *
 * NTSC address 0x7F09CEE8.
*/
s32 explosionTick(PropRecord* arg0)
{
    s32 var_s4;
    s32 j;
    s32 k;

    f32 hrange;
    f32 vrange;
    f32 temp_f20;
    f32 temp_f12;

    struct Explosion *exp;
    s_explosiontype *explosiontype;

    f32 lvupdate;
    s32 sp9C;
    struct coord3d sp90;
    struct coord3d sp84;


    exp = arg0->explosion;
    explosiontype = &g_ExplosionTypes[exp->explosion_type];

    if (g_ClockTimer == 0)
    {
        return TICKOP_NONE;
    }

    lvupdate = (g_ClockTimer < 15) ? (f32) g_ClockTimer : 15.0f;

    if ((exp->age >= 8) && (exp->age < explosiontype->duration))
    {
        hrange = explosiontype->hrange + (explosiontype->hchange * exp->age);
        vrange = explosiontype->vrange + (explosiontype->vchange * exp->age);

        if (exp->explosion_type == 0xE)
        {
            if (exp->age < 0x20)
            {
                arg0->pos.f[1] += 10.0f * lvupdate;
            }

            if (exp->age >= 0x21)
            {
                hrange = (exp->age * 3.0f) + 40.0f;

                if (hrange > 300.0f)
                {
                    hrange = 300.0f;
                }

                vrange = 20.0f;
            }
        }

        sp9C = (s32) (((f32)explosiontype->propagationrate * (f32)exp->age) / (f32)explosiontype->duration) + 1;
        for (var_s4 = 0; var_s4 < sp9C; var_s4++)
        {
            for (j=0; j<EXPLOSION_PARTS_LEN; j++)
            {
                if (exp->parts[j].frame == 0)
                {
                    exp->parts[j].frame = 1;

                    exp->parts[j].pos.f[0] = arg0->pos.f[0] + ((RANDOMFRAC() - 0.5f) * hrange);
                    exp->parts[j].pos.f[1] = arg0->pos.f[1] + ((RANDOMFRAC() - 0.5f) * vrange);
                    exp->parts[j].pos.f[2] = arg0->pos.f[2] + ((RANDOMFRAC() - 0.5f) * hrange);

                    temp_f20 = ((RANDOMFRAC() * 0.5f) + 1.0f) * explosiontype->explosion_size;
                    temp_f12 = RANDOMFRAC() * M_TAU_F;

                    exp->parts[j].size = cosf(temp_f12) * temp_f20;
                    exp->parts[j].rot = sinf(temp_f12) * temp_f20;

                    break;
                }
            }
        }

        // see Perfect Dark void explosionGetBboxAtFrame(struct coord *lower, struct coord *upper, s32 frame, struct prop *prop)

        hrange = (hrange * 0.5f) + explosiontype->explosion_size * 1.5f;
        vrange = (vrange * 0.5f) + explosiontype->explosion_size * 1.5f;

        sp90.f[0] = arg0->pos.f[0] - hrange;
        sp90.f[1] = arg0->pos.f[1] - vrange;
        sp90.f[2] = arg0->pos.f[2] - hrange;

        sp84.f[0] = arg0->pos.f[0] + hrange;
        sp84.f[1] = arg0->pos.f[1] + vrange;
        sp84.f[2] = arg0->pos.f[2] + hrange;

        // end explosionGetBboxAtFrame.

        chrpropUpdateRoomList(arg0, &sp90, &sp84, hrange);

        vrange = explosiontype->explosion_range + (((explosiontype->dmg_range - explosiontype->explosion_range) * (f32) exp->age) / (f32) explosiontype->duration);
        explosionInflictDamage(arg0, vrange, vrange);
    }

    for (k = 0; k < (s32) lvupdate; k++)
    {
        exp->age++;

        for (j=0; j<EXPLOSION_PARTS_LEN; j++)
        {
            if (exp->parts[j].frame > 0)
            {
                exp->parts[j].frame++;
            }
        }

        if (((exp->age == 0xF) && (exp->explosion_type == 0xE))
            || (((exp->age + 0x14) == (s16) explosiontype->duration) && (exp->explosion_type != 0xE)))
        {
            if ((exp->source != NULL) && (exp->source->stan != NULL))
            {
                if (exp->source->type == PROP_TYPE_OBJ)
                {
                    struct ObjectRecord *obj = exp->source->obj;
                    explosionCreateSmoke(&obj->runtime_pos, exp->source->stan, (s16) explosiontype->smoketype, exp->source->rooms, (arg0->flags & 8) != 0);
                }
                else
                {
                    explosionCreateSmoke(&exp->source->pos, exp->source->stan, (s16) explosiontype->smoketype, exp->source->rooms, (arg0->flags & 8) != 0);
                }
            }
            else
            {
                explosionCreateSmoke(&arg0->pos, arg0->stan, (s16) explosiontype->smoketype, arg0->rooms, (arg0->flags & 8) != 0);
            }
        }

        if ((exp->age == ((s16) explosiontype->duration >> 1)) && (exp->unk3CD != 0))
        {
            explosionScorchTick(&exp->pos, explosiontype->explosion_size * 4.0f, exp->room);
        }
    }

    if (exp->age >= explosiontype->duration + (s32) (16.0f * explosiontype->flareanimspeed))
    {
        exp->prop = NULL;

        return TICKOP_FREE;
    }

    return TICKOP_NONE;
}


/*
* Address: 0x7F09D4EC
*/
u8 explosionChrpropExplosionTick(PropRecord* prop)
{
    Mtxf* player_matrix;

    player_matrix = camGetWorldToScreenMtxf();
    prop->zDepth = -((((player_matrix->m[0][2] * prop->pos.x) + (player_matrix->m[1][2] * prop->pos.y)) + (player_matrix->m[2][2] * prop->pos.z)) + player_matrix->m[3][2]);

    if (prop->zDepth < 100.0f)
    {
        prop->zDepth *= 0.5f;
    }
    else
    {
        prop->zDepth -= 100.0f;
    }

    if (g_ClockTimer == 0)
    {
        return TICKOP_NONE;
    }

    return TICKOP_NONE;
}


/***
 * Perfect Dark Gfx *explosionRender(struct prop *prop, Gfx *gdl, bool xlupass)
 *
 * NTSC address 0x7F09D5A0.
*/
Gfx *explosionRenderPropExplosion(PropRecord *prop, Gfx *gdl, s32 withalpha)
{
    s32 temp_s1;
    struct Explosion *temp_s5;
    struct coord3d *temp_s6;
    s32 var_s2;

    struct bbox2d sp70;

    s32 temp_f10;

    s32 i;

    temp_s1 = prop->rooms[0];
    temp_s5 = prop->explosion;
    temp_s6 = getRoomPositionByIndex((s32) temp_s1);

    if (withalpha == 0)
    {
        return gdl;
    }
    else
    {
#ifdef GEVR
        gdl = gevrDlightSuspend(gdl);   /* #386: the fire gives off light, it takes none */
#endif
        if (getPropCombinedRoomsBBox2D(prop, &sp70) > 0)
        {
            gdl = bgScissorCurrentPlayerViewF(gdl, sp70.min.f[0], sp70.min.f[1], sp70.max.f[0], sp70.max.f[1]);
        }
        else
        {
            gdl = bgScissorCurrentPlayerViewDefault(gdl);
        }

#ifdef GEVR
        {
            extern int VrVolumetricExplosions;
            extern f32 g_viProjectionMatrixF[4][4];
            if (VrVolumetricExplosions)
            {
                GevrVolumetricPuff puffs[EXPLOSION_PARTS_LEN];
                u32 count = 0;
                Mtxf *w2s = camGetWorldToScreenMtxf();
                f32 v2w9[9];
                f32 totalFrames = g_ExplosionTypes[temp_s5->explosion_type].flareanimspeed * 15.0f;
                s32 isSmall = (temp_s5->explosion_type == 1) ? 1 : 0;
                s32 expIdx = (s32)(temp_s5 - g_ExplosionBuffer);
                f32 viewScale = D_800364CC > 0.001f ? D_800364CC : 1.0f;

                if (totalFrames < 1.0f) {
                    totalFrames = 1.0f;
                }
                gevrVolumetricViewToWorld3x3(v2w9);

                for (i = 0; i < EXPLOSION_PARTS_LEN; i++)
                {
                    if (temp_s5->parts[i].frame > 0)
                    {
                        struct ExplosionPart *part = &temp_s5->parts[i];
                        f32 life = (f32)(part->frame - 1) / totalFrames;
                        /* Classic quad corner distance is baseR, half-width is baseR/sqrt(2),
                         * and the visible flame blob fills ~65% of the sprite (~0.48 * baseR). */
                        f32 baseR = sqrtf(part->size * part->size + part->rot * part->rot);
                        f32 worldRadius = isSmall ? (baseR * 1.6f) : (baseR * 0.48f);
                        f32 wx = part->pos.f[0];
                        f32 wy = part->pos.f[1];
                        f32 wz = part->pos.f[2];
                        f32 alpha;
                        u32 hash;

                        if (life < 0.0f) life = 0.0f;
                        if (life > 1.0f) life = 1.0f;
                        if (isSmall && worldRadius < 2.5f) worldRadius = 2.5f;
                        if (!isSmall && temp_s5->unk3CD != 0) {
                            /* Ground blast: slight lift keeps the floor intersection inside the soft outer skirt */
                            wy += worldRadius * 0.14f;
                        }
                        alpha = (life > 0.85f) ? ((1.0f - life) / 0.15f) : 1.0f;
                        if (alpha < 0.0f) alpha = 0.0f;

                        gevrWorldToGameView(w2s, wx, wy, wz, viewScale, puffs[count].viewPos);
                        puffs[count].radius = worldRadius * viewScale;
                        puffs[count].color[0] = 1.0f;
                        puffs[count].color[1] = 0.92f;
                        puffs[count].color[2] = 0.78f;
                        puffs[count].color[3] = alpha;
                        puffs[count].life = life;
                        hash = (u32)((expIdx * 41 + i + 1) * 2654435761u);
                        puffs[count].seed = (f32)(hash & 0xFFFFu) * (1.0f / 65536.0f);
                        puffs[count].swirl = (f32)((hash >> 16) & 0xFFFFu) * (M_TAU_F / 65536.0f) + life * 1.35f;
                        puffs[count].worldY = wy;
                        puffs[count].kind = GEVR_VOL_KIND_FIRE;
                        puffs[count].smallFx = (u8)isSmall;
                        puffs[count].detailTier = 1u;
                        puffs[count].inside = 0u;
                        count++;
                    }
                }

                if (count > 0)
                {
                    s32 batchId = gevrVolumetricPushBatch(puffs, count, &g_viProjectionMatrixF[0][0], v2w9,
                                                          g_gevrVolumetricTimeSec, 1, isSmall);
                    if (batchId >= 0)
                    {
                        gDPNoOpTag(gdl++, GEVR_VOL_DL_TAG_PREFIX | (u32)batchId);
                    }
                }

                temp_f10 = (s32)(g_ExplosionTypes[temp_s5->explosion_type].flareanimspeed * 15.0f);
                for (i = 0; i < EXPLOSION_PARTS_LEN; i++)
                {
                    if (temp_f10 < temp_s5->parts[i].frame)
                    {
                        temp_s5->parts[i].frame = 0;
                    }
                }
                return gdl;
            }
        }
#endif

        gSPClearGeometryMode(gdl++, G_CULL_BOTH | G_FOG);
        gSPMatrix(gdl++, osVirtualToPhysical((void*)get_BONDdata_field_10E0()), (G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION));

        gdl = applyRoomMatrixToDisplayList(gdl, temp_s1);

        gSPSegment(gdl++, SPSEGMENT_GETITLE, osVirtualToPhysical(pGlobalimagetable));

        for (var_s2 = 14;
            var_s2 >= 0;
            var_s2--)
        {
            gSPDisplayList(gdl++, g_ExplosionDisplayLists[var_s2]);

            for (i = 0; i < EXPLOSION_PARTS_LEN; i++)
            {
                if (temp_s5->parts[i].frame > 0
                    && var_s2 == (s32)( (f32)(temp_s5->parts[i].frame - 1) / g_ExplosionTypes[temp_s5->explosion_type].flareanimspeed ) )
                {
#ifdef GEVR
                    s_gevrPartExplosionType = temp_s5->explosion_type;
                    s_gevrPartTag = GEVR_INTERP_FLARE_BASE
                                  + (u32)(temp_s5 - g_ExplosionBuffer) * EXPLOSION_PARTS_LEN + (u32)i;
#endif
                    gdl = explosionRenderPart(&temp_s5->parts[i], gdl, temp_s6);
#ifdef GEVR
                    s_gevrPartTag = 0;
#endif
                }
            }
        }

        gSPMatrix(gdl++, osVirtualToPhysical((void*)currentPlayerGetProjectionMatrix()), (G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION));

        temp_f10 = (s32) (g_ExplosionTypes[temp_s5->explosion_type].flareanimspeed * 15.0f);

        for (i = 0; i < EXPLOSION_PARTS_LEN; i++)
        {
            if (temp_f10 < temp_s5->parts[i].frame)
            {
                temp_s5->parts[i].frame = 0;
            }
        }
    }

#ifdef GEVR
    gdl = gevrDlightResume(gdl);
#endif
    return gdl;
}



/***
 * Perfect Dark Gfx *explosionRenderPart(struct explosion *exp, struct explosionpart *part, Gfx *gdl, struct coord *coord, s32 arg4)
 *
 * NTSC address 0x7F09D82C.
*/
#ifdef GEVR
/*
 * Stereo: the game pulls its hit effects toward the camera (the explosion and
 * smoke billboards up to 100 units, the hit spark 26: chrprop.c) so the flat
 * quads don't cut into the wall. On a screen that depth can't be seen; with
 * two eyes the bullet hit's flash, puff and spark hung in mid-air in front of
 * the hole (user, 2026-10-02; logged 26 units off the wall in both modes). For
 * the bullet hit only (explosion type 1, its smoke type 7) the pull is this.
 */
#endif
Gfx *explosionRenderPart(struct ExplosionPart *arg0, Gfx *gdl, struct coord3d *coord)
{
    s32 padding1;
    f32 f2;

    Vtx spA0;
    Mtxf *sp9C;
    struct coord3d *sp98;
    struct coord3d sp8C;
    struct coord3d sp80;
    struct coord3d sp74;
    struct coord3d sp68;

    f32 sp64;
    f32 sp60;
    f32 sp5C;

    Vtx *vertices;

    f32 sp54;
    f32 sp50;

    f32 sp4c;
    f32 sp48;
    f32 sp44;

    f32 temp_f0;
    f32 var_f12;

    spA0 = g_ExplosionRenderPartDefaultVertex;

    sp9C = currentPlayerGetViewToWorldMtxf();
#ifdef GEVR
    sp9C = gevrBillboardMtx(sp9C);
    {
        extern coord3d *gevrEyePosition(void);   /* bondview2.c: stereo's eye, the head's rise included */
        sp98 = gevrEyePosition();
    }
#else
    sp98 = bondviewGetCurrentPlayersPosition();
#endif

    sp64 = arg0->pos.f[0] - sp98->f[0];
    sp60 = arg0->pos.f[1] - sp98->f[1];
    sp5C = arg0->pos.f[2] - sp98->f[2];

    temp_f0 = sqrtf((sp64 * sp64) + (sp60 * sp60) + (sp5C * sp5C));
    var_f12 = temp_f0 * 0.5f;
    if (var_f12 > 100.0f)
    {
        var_f12 = 100.0f;
    }
#ifdef GEVR
    {
        extern s32 g_gevrStereo;

        if (g_gevrStereo && s_gevrPartExplosionType == 1 && var_f12 > GEVR_HIT_PULL)
        {
            var_f12 = GEVR_HIT_PULL;
        }
    }
#endif

    if (temp_f0 == 0)
    {
        f2 = 0.0f;
    }
    else
    {
        f2 = (temp_f0 - var_f12) / temp_f0;
    }

    sp54 = arg0->size * f2;
    sp50 = arg0->rot * f2;

    sp4c = sp98->f[0] + (sp64 * f2);
    sp48 = sp98->f[1] + (sp60 * f2);
    sp44 = sp98->f[2] + (sp5C * f2);
#ifdef GEVR
    sp9C = gevrBillboardFacing(currentPlayerGetViewToWorldMtxf(), sp98, sp4c, sp48, sp44);
#endif

    vertices = dynAllocateVertices(4);

    vertices[0] = spA0;
    vertices[1] = spA0;
    vertices[2] = spA0;
    vertices[3] = spA0;
#ifndef GEVR
    /* retail writes a fifth vertex into this four-vertex allocation; it is never loaded (#95) */
    vertices[4] = spA0;
#endif

    sp8C.f[0] = sp9C->m[0][0] * sp54;
    sp8C.f[1] = sp9C->m[0][1] * sp54;
    sp8C.f[2] = sp9C->m[0][2] * sp54;

    sp80.f[0] = sp9C->m[0][0] * sp50;
    sp80.f[1] = sp9C->m[0][1] * sp50;
    sp80.f[2] = sp9C->m[0][2] * sp50;

    sp74.f[0] = sp9C->m[1][0] * sp54;
    sp74.f[1] = sp9C->m[1][1] * sp54;
    sp74.f[2] = sp9C->m[1][2] * sp54;

    sp68.f[0] = sp9C->m[1][0] * sp50;
    sp68.f[1] = sp9C->m[1][1] * sp50;
    sp68.f[2] = sp9C->m[1][2] * sp50;

    vertices[0].v.ob[0] = (sp4c - sp8C.f[0] - sp68.f[0]) * get_room_data_float1() - coord->f[0];
	vertices[0].v.ob[1] = (sp48 - sp8C.f[1] - sp68.f[1]) * get_room_data_float1() - coord->f[1];
	vertices[0].v.ob[2] = (sp44 - sp8C.f[2] - sp68.f[2]) * get_room_data_float1() - coord->f[2];
	vertices[0].v.tc[0] = 1760;
	vertices[0].v.tc[1] = 0;

	vertices[1].v.ob[0] = (sp4c + sp80.f[0] - sp74.f[0]) * get_room_data_float1() - coord->f[0];
	vertices[1].v.ob[1] = (sp48 + sp80.f[1] - sp74.f[1]) * get_room_data_float1() - coord->f[1];
	vertices[1].v.ob[2] = (sp44 + sp80.f[2] - sp74.f[2]) * get_room_data_float1() - coord->f[2];
	vertices[1].v.tc[0] = 0;
	vertices[1].v.tc[1] = 0;

	vertices[2].v.ob[0] = (sp4c + sp8C.f[0] + sp68.f[0]) * get_room_data_float1() - coord->f[0];
	vertices[2].v.ob[1] = (sp48 + sp8C.f[1] + sp68.f[1]) * get_room_data_float1() - coord->f[1];
	vertices[2].v.ob[2] = (sp44 + sp8C.f[2] + sp68.f[2]) * get_room_data_float1() - coord->f[2];
	vertices[2].v.tc[0] = 0;
	vertices[2].v.tc[1] = 1760;

	vertices[3].v.ob[0] = (sp4c - sp80.f[0] + sp74.f[0]) * get_room_data_float1() - coord->f[0];
	vertices[3].v.ob[1] = (sp48 - sp80.f[1] + sp74.f[1]) * get_room_data_float1() - coord->f[1];
	vertices[3].v.ob[2] = (sp44 - sp80.f[2] + sp74.f[2]) * get_room_data_float1() - coord->f[2];
	vertices[3].v.tc[0] = 1760;
	vertices[3].v.tc[1] = 1760;

#ifdef GEVR
    gdl = gevrEffectQuadBegin(gdl, vertices, s_gevrPartTag, 0);   /* never drawn on the tick its slot is filled */
#endif
    gSPVertex(gdl++, osVirtualToPhysical(vertices), 4, 0);

	gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
#ifdef GEVR
    gdl = gevrEffectQuadEnd(gdl, s_gevrPartTag);
#endif

	return gdl;
}



/***
 * Perfect Dark Gfx *smokeRenderPart(struct smoke *smoke, struct smokepart *part, Gfx *gdl, struct coord *coord, f32 size)
 *
 * NTSC address 0x7F09DDA4.
*/
Gfx *explosionSmokeRenderPart(struct Smoke *smoke, struct SmokePart *smoke_part, Gfx *gdl, struct coord3d *arg3)
{
    Vtx *vertices;
    Vtx spC0;
    Mtxf *mtx;
    struct coord3d spB0;
    struct coord3d spA4;
    struct coord3d sp98;
    struct coord3d sp8C;
    f32 sp88;
    f32 sp84;
    f32 sp80;
    f32 sp7C;
    f32 sp78;
    u8 sp77;
    struct coord3d *sp70;
    f32 sp6C;
    f32 sp68;
    f32 sp64;
    f32 temp_f0;
    f32 range;
    f32 mult;
    f32 sp54;
    f32 sp50;
    f32 sp4C;

    spC0 = g_SmokeRenderPartDefaultVertex;

    mtx = currentPlayerGetViewToWorldMtxf();
#ifdef GEVR
    mtx = gevrBillboardMtx(mtx);
    {
        extern coord3d *gevrEyePosition(void);   /* bondview2.c */
        sp70 = gevrEyePosition();
    }
#else
    sp70 = bondviewGetCurrentPlayersPosition();
#endif

    if (g_SmokeTypes[smoke->smoke_type].rateappear >= smoke_part->count)
    {
        sp77 = (smoke_part->alpha / (f32) g_SmokeTypes[smoke->smoke_type].rateappear) * smoke_part->count;
    }
    else
    {
        sp77 = smoke_part->alpha;
    }

    vertices = dynAllocateVertices(4);

    vertices[0] = spC0;
    vertices[1] = spC0;
    vertices[2] = spC0;
    vertices[3] = spC0;

    sp88 = cosf(smoke_part->rot) * smoke_part->size;
    sp84 = sinf(smoke_part->rot) * smoke_part->size;

    sp80 = smoke_part->pos.f[0] + (sinf(smoke_part->offset1) * 7.0f);
    sp7C = smoke_part->pos.f[1];
    sp78 = smoke_part->pos.f[2] + (sinf(smoke_part->offset2) * 7.0f);

    sp6C = sp80 - sp70->f[0];
    sp68 = sp7C - sp70->f[1];
    sp64 = sp78 - sp70->f[2];

    temp_f0 = sqrtf((sp6C * sp6C) + (sp68 * sp68) + (sp64 * sp64));

    if (temp_f0 > 30000.0f)
    {
        return gdl;
    }

    range = temp_f0 * 0.5f;

	if (range > 100.0f) {
		range = 100.0f;
	}
#ifdef GEVR
	{
		extern s32 g_gevrStereo;

		if (g_gevrStereo && smoke->smoke_type == 7 && range > GEVR_HIT_SMOKE_PULL) {
			range = GEVR_HIT_SMOKE_PULL;
		}
	}
#endif

	if (temp_f0 == 0.0f) {
		mult = 0.0f;
	} else {
		mult = (temp_f0 - range) / temp_f0;
	}

	sp88 = sp88 * mult;
	sp84 = sp84 * mult;

	sp80 = sp70->f[0] + sp6C * mult;
	sp7C = sp70->f[1] + sp68 * mult;
	sp78 = sp70->f[2] + sp64 * mult;
#ifdef GEVR
	mtx = gevrBillboardFacing(currentPlayerGetViewToWorldMtxf(), sp70, sp80, sp7C, sp78);
#endif

	spB0.f[0] = mtx->m[0][0] * sp88;
	spB0.f[1] = mtx->m[0][1] * sp88;
	spB0.f[2] = mtx->m[0][2] * sp88;
	spA4.f[0] = mtx->m[0][0] * sp84;
	spA4.f[1] = mtx->m[0][1] * sp84;
	spA4.f[2] = mtx->m[0][2] * sp84;
	sp98.f[0] = mtx->m[1][0] * sp88;
	sp98.f[1] = mtx->m[1][1] * sp88;
	sp98.f[2] = mtx->m[1][2] * sp88;
	sp8C.f[0] = mtx->m[1][0] * sp84;
	sp8C.f[1] = mtx->m[1][1] * sp84;
	sp8C.f[2] = mtx->m[1][2] * sp84;

    sp54 = ((sp80 - spB0.f[0] - sp8C.f[0]) * get_room_data_float1() - arg3->f[0]) * 10.0f;
	sp50 = ((sp7C - spB0.f[1] - sp8C.f[1]) * get_room_data_float1() - arg3->f[1]) * 10.0f;
	sp4C = ((sp78 - spB0.f[2] - sp8C.f[2]) * get_room_data_float1() - arg3->f[2]) * 10.0f;

    if (sp54 > 30000.0f
        || sp54 < -30000.0f
        || sp50 > 30000.0f
        || sp50 < -30000.0f
        || sp4C > 30000.0f
        || sp4C < -30000.0f)
    {
		return gdl;
	}

    vertices[0].v.ob[0] = sp54;
	vertices[0].v.ob[1] = sp50;
	vertices[0].v.ob[2] = sp4C;
	vertices[0].v.tc[0] = 1760;
	vertices[0].v.tc[1] = 0;
    vertices[0].v.cn[0] = g_SmokeTypes[smoke->smoke_type].r;
    vertices[0].v.cn[1] = g_SmokeTypes[smoke->smoke_type].g;
    vertices[0].v.cn[2] = g_SmokeTypes[smoke->smoke_type].b;
    vertices[0].v.cn[3] = sp77;

    vertices[1].v.ob[0] = ((((sp80 + spA4.f[0]) - sp98.f[0]) * get_room_data_float1()) - arg3->f[0]) * 10.0f;
    vertices[1].v.ob[1] = ((((sp7C + spA4.f[1]) - sp98.f[1]) * get_room_data_float1()) - arg3->f[1]) * 10.0f;
    vertices[1].v.ob[2] = ((((sp78 + spA4.f[2]) - sp98.f[2]) * get_room_data_float1()) - arg3->f[2]) * 10.0f;
    vertices[1].v.tc[0] = 0;
    vertices[1].v.tc[1] = 0;
    vertices[1].v.cn[0] = g_SmokeTypes[smoke->smoke_type].r;
    vertices[1].v.cn[1] = g_SmokeTypes[smoke->smoke_type].g;
    vertices[1].v.cn[2] = g_SmokeTypes[smoke->smoke_type].b;
    vertices[1].v.cn[3] = sp77;

    vertices[2].v.ob[0] = (((sp80 + spB0.f[0] + sp8C.f[0]) * get_room_data_float1()) - arg3->f[0]) * 10.0f;
    vertices[2].v.ob[1] = (((sp7C + spB0.f[1] + sp8C.f[1]) * get_room_data_float1()) - arg3->f[1]) * 10.0f;
    vertices[2].v.ob[2] = (((sp78 + spB0.f[2] + sp8C.f[2]) * get_room_data_float1()) - arg3->f[2]) * 10.0f;
    vertices[2].v.tc[0] = 0;
    vertices[2].v.tc[1] = 1760;
    vertices[2].v.cn[0] = g_SmokeTypes[smoke->smoke_type].r;
    vertices[2].v.cn[1] = g_SmokeTypes[smoke->smoke_type].g;
    vertices[2].v.cn[2] = g_SmokeTypes[smoke->smoke_type].b;
    vertices[2].v.cn[3] = sp77;

    vertices[3].v.ob[0] = ((((sp80 - spA4.f[0]) + sp98.f[0]) * get_room_data_float1()) - arg3->f[0]) * 10.0f;
    vertices[3].v.ob[1] = ((((sp7C - spA4.f[1]) + sp98.f[1]) * get_room_data_float1()) - arg3->f[1]) * 10.0f;
    vertices[3].v.ob[2] = ((((sp78 - spA4.f[2]) + sp98.f[2]) * get_room_data_float1()) - arg3->f[2]) * 10.0f;
    vertices[3].v.tc[0] = 1760;
    vertices[3].v.tc[1] = 1760;
    vertices[3].v.cn[0] = g_SmokeTypes[smoke->smoke_type].r;
    vertices[3].v.cn[1] = g_SmokeTypes[smoke->smoke_type].g;
    vertices[3].v.cn[2] = g_SmokeTypes[smoke->smoke_type].b;
    vertices[3].v.cn[3] = sp77;

#ifdef GEVR
    gdl = gevrEffectQuadBegin(gdl, vertices, s_gevrPartTag, 0);   /* never drawn on the tick its slot is filled */
#endif
    gSPVertex(gdl++, osVirtualToPhysical(vertices), 4, 0);

	gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
#ifdef GEVR
    gdl = gevrEffectQuadEnd(gdl, s_gevrPartTag);
#endif

	return gdl;
}


void explosionCreateSmoke(coord3d *pos, StandTile *stan, s16 smoke_type, u8 *rooms, s32 flags)
{
    struct Smoke *smoke;
    struct Smoke *smoke_tmp;
    s32 i;
    s32 player_count;
    PropRecord *prop;

    smoke = NULL;
    player_count = getPlayerCount();

    for (i = 0; i < SMOKE_BUFFER_LEN; i++)
    {
        if (g_SmokeBuffer[i].prop == NULL)
        {
            smoke = &g_SmokeBuffer[i];
            break;
        }
        else if (player_count >= 2)
        {
            smoke_tmp = (i + g_SmokeBuffer);
            if (((smoke_tmp->smoke_type != 7) && (smoke_tmp->smoke_type != 8)) && (smoke_tmp->smoke_type != 9))
            {
                smoke_tmp->duration = (s16) g_SmokeTypes[smoke_tmp->smoke_type].duration;
            }
        }
    }

    if (smoke == NULL) { return; }

    prop = chrpropAllocate();
    if (prop == NULL) { return; }

    prop->type = 8;
    prop->flags |= 2;
    prop->smoke = smoke;
    prop->stan = stan;
    prop->pos.x = pos->x;
    prop->pos.y = pos->y;
    prop->pos.z = pos->z;

    /* prop->rooms is PROPRECORD_STAN_ROOM_LEN bytes including terminator. */
    for (i = 0; (rooms[i] != 0xFF) && (i < PROPRECORD_STAN_ROOM_LEN - 1); i++)
    {
        prop->rooms[i] = rooms[i];
    }
    prop->rooms[i] = 0xFF;

    if (flags != 0)
    {
        prop->flags |= 8;
    }

    chrpropActivateThisFrame(prop);
    chrpropEnable(prop);
    smoke->prop = prop;
    smoke->duration = 0;
    smoke->smoke_type = smoke_type;
}


/***
 * Perfect Dark u32 smokeTick(struct prop *prop)
 *
 * NTSC address 0x7F09E8AC.
*/
s32 explosionSmokeTick(PropRecord *arg0)
{
    f32 temp_f2;
    s32 i;
    s32 j;
    s32 k;
    f32 lvupdate;
    struct Smoke *smoke;
    struct SmokePart *part;
    struct coord3d bbmin;
	struct coord3d bbmax;
    f32 var_f14;
    s32 var_v1;

    smoke = arg0->smoke;

	if (g_ClockTimer == 0)
    {
		return TICKOP_NONE;
	}

    lvupdate = (g_ClockTimer < 15) ? (f32) g_ClockTimer : 15.0f;

    for (i = 0; i < (s32) lvupdate; i++)
    {
        smoke->duration += 1;

		for (j = 0; j < SMOKE_PARTS_LEN; j++)
        {
            part = &smoke->parts[j];

			if (part->size != 0.0f)
            {
				part->pos.f[1] += 0.3f;
                part->size += 0.15f;

                part->alpha -= g_SmokeTypes[smoke->smoke_type].fg_rotrate;
                part->count++;
                part->rot += part->deltarot;

                part->offset1 += 0.02f + RANDOMFRAC() * 0.01f;
				part->offset2 += 0.02f + RANDOMFRAC() * 0.01f;

                if (part->alpha < 4.0f)
                {
                    part->size = 0.0f;
                }
			}
		}

        if (smoke->duration < g_SmokeTypes[smoke->smoke_type].duration)
        {
            if (smoke->duration % g_SmokeTypes[smoke->smoke_type].ratedissolve == 1)
            {
        		for (j = 0; j < SMOKE_PARTS_LEN; j++)
                {
                    if (smoke->parts[j].size == 0.0f)
                    {
                        part = &smoke->parts[j];

                        part->size = g_SmokeTypes[smoke->smoke_type].size * (RANDOMFRAC() * 0.5f + 1.0f);
                        part->alpha = (randomGetNext() % 70) + 110.0f;
						part->count = 0;
						part->rot = RANDOMFRAC() * M_TAU_F;
						part->deltarot = (0.5f - RANDOMFRAC()) * g_SmokeTypes[smoke->smoke_type].bg_rotrate;

						part->pos.x = arg0->pos.x;
                        part->pos.y = arg0->pos.y;
                        part->pos.z = arg0->pos.z;

						part->offset1 = RANDOMFRAC() * 0.5f;
						part->offset2 = RANDOMFRAC() * 0.5f;

						if (smoke->duration > g_SmokeTypes[smoke->smoke_type].duration - g_SmokeTypes[smoke->smoke_type].propagated_clouds)
                        {
							part->alpha *= (g_SmokeTypes[smoke->smoke_type].duration - smoke->duration) / (f32)g_SmokeTypes[smoke->smoke_type].propagated_clouds;
						}

						break;
                    }
                }
            }
        }
    }

    bbmin.x = arg0->pos.x - 1.0f;
	bbmin.y = arg0->pos.y - 1.0f;
	bbmin.z = arg0->pos.z - 1.0f;

	bbmax.x = arg0->pos.x + 1.0f;
	bbmax.y = arg0->pos.y + 1.0f;
	bbmax.z = arg0->pos.z + 1.0f;

    var_f14 = 0.0f;

    for (j = 0; j < SMOKE_PARTS_LEN; j++)
    {
		if (smoke->parts[j].size != 0.0f)
        {
			for (k = 0; k < 3; k++)
            {
				if (bbmin.f[k] > smoke->parts[j].pos.f[k] - smoke->parts[j].size)
                {
					bbmin.f[k] = smoke->parts[j].pos.f[k] - smoke->parts[j].size;
				}
                else if (bbmax.f[k] < smoke->parts[j].pos.f[k] - smoke->parts[j].size)
                {
					bbmax.f[k] = smoke->parts[j].pos.f[k] - smoke->parts[j].size;
				}
			}
		}
	}

    temp_f2 = arg0->pos.f[0] - bbmin.f[0];
    if (temp_f2 > 0.0f)
    {
        var_f14 = temp_f2;
    }

    if (var_f14 < arg0->pos.f[2] - bbmin.f[2])
    {
        var_f14 = arg0->pos.f[2] - bbmin.f[2];
    }

    if (var_f14 < bbmax.f[0] - arg0->pos.f[0])
    {
        var_f14 = bbmax.f[0] - arg0->pos.f[0];
    }

    if (var_f14 < bbmax.f[2] - arg0->pos.f[2])
    {
        var_f14 = bbmax.f[2] - arg0->pos.f[2];
    }

    chrpropUpdateRoomList(arg0, &bbmin, &bbmax, var_f14);

    if (smoke->duration > g_SmokeTypes[smoke->smoke_type].ratedissolve)
    {
		var_v1 = 1;

		for (j = 0; j < SMOKE_PARTS_LEN; j++)
        {
			if (smoke->parts[j].size > 0.0f)
            {
				var_v1 = 0;
				break;
			}
		}
    }
    else
    {
		var_v1 = 0;
	}

    if (var_v1 != 0)
    {
        smoke->prop = NULL;
        return TICKOP_FREE;
    }

    return TICKOP_NONE;
}


/*
* Address: 0x7F09EF9C
*/
u8 explosionChrpropSmokeTick(PropRecord* prop)
{
    Mtxf* player_matrix;

    player_matrix = camGetWorldToScreenMtxf();
    prop->zDepth = -((((player_matrix->m[0][2] * prop->pos.x) + (player_matrix->m[1][2] * prop->pos.y)) + (player_matrix->m[2][2] * prop->pos.z)) + player_matrix->m[3][2]);

    if (prop->zDepth < 100.0f)
    {
        prop->zDepth *= 0.5f;
    }
    else
    {
        prop->zDepth -= 100.0f;
    }

    return TICKOP_NONE;
}


extern Gfx globalDL_0x000;

/***
 * NTSC address 0x7F09F03C.
*/
Gfx *explosionRenderPropSmoke(PropRecord *arg0, Gfx *gdl, s32 withalpha)
{
    struct Smoke *smoke;
    s32 i;
    struct bbox2d sp78;
    struct coord3d *temp_s5;
    s32 temp_s1;


    temp_s1 = arg0->rooms[0];
    smoke = arg0->smoke;
    temp_s5 = getRoomPositionByIndex(temp_s1);

    if (withalpha == 0)
    {
        return gdl;
    }

    if (getPropCombinedRoomsBBox2D(arg0, &sp78) > 0)
    {
        gdl = bgScissorCurrentPlayerViewF(gdl, sp78.min.f[0], sp78.min.f[1], sp78.max.f[0], sp78.max.f[1]);
    }
    else
    {
        gdl = bgScissorCurrentPlayerViewDefault(gdl);
    }

#ifdef GEVR
    {
        extern int VrVolumetricExplosions;
        extern f32 g_viProjectionMatrixF[4][4];
        if (VrVolumetricExplosions)
        {
            GevrVolumetricPuff puffs[SMOKE_PARTS_LEN];
            u32 count = 0;
            Mtxf *w2s = camGetWorldToScreenMtxf();
            f32 v2w9[9];
            s_smoketype *stype = &g_SmokeTypes[smoke->smoke_type];
            s32 isSmall = (smoke->smoke_type == 7 || smoke->smoke_type == 8 || smoke->smoke_type == 9) ? 1 : 0;
            s32 smokeIdx = (s32)(smoke - g_SmokeBuffer);
            f32 viewScale = D_800364CC > 0.001f ? D_800364CC : 1.0f;

            gevrVolumetricViewToWorld3x3(v2w9);

            for (i = 0; i < SMOKE_PARTS_LEN; i++)
            {
                if (smoke->parts[i].size > 0.0f)
                {
                    struct SmokePart *part = &smoke->parts[i];
                    f32 rawAlpha;
                    f32 alpha;
                    /* Classic smoke quad half-width is size/sqrt(2); 0.50 * size matches
                     * the visible cloud diameter while avoiding wasted outer-skirt overdraw. */
                    f32 worldRadius = part->size * 0.50f;
                    f32 wx = part->pos.f[0] + (sinf(part->offset1) * 7.0f);
                    f32 wy = part->pos.f[1] + (isSmall ? 0.0f : worldRadius * 0.08f);
                    f32 wz = part->pos.f[2] + (sinf(part->offset2) * 7.0f);
                    u32 hash;

                    if (stype->rateappear >= part->count && stype->rateappear > 0)
                    {
                        rawAlpha = (part->alpha / (f32)stype->rateappear) * (f32)part->count;
                    }
                    else
                    {
                        rawAlpha = part->alpha;
                    }
                    /* Match classic center-cloud sightline occlusion and late lingering visibility
                     * (gentle gamma lift compensates for Beer-Lambert rim attenuation). */
                    {
                        f32 aNorm = rawAlpha * (1.0f / 255.0f);
                        if (aNorm < 0.0f) aNorm = 0.0f;
                        if (aNorm > 1.0f) aNorm = 1.0f;
                        alpha = powf(aNorm, 0.85f) * 1.12f;
                        if (alpha > 1.0f) alpha = 1.0f;
                    }

                    gevrWorldToGameView(w2s, wx, wy, wz, viewScale, puffs[count].viewPos);
                    puffs[count].radius = worldRadius * viewScale;
                    puffs[count].color[0] = (f32)stype->r * (1.0f / 255.0f);
                    puffs[count].color[1] = (f32)stype->g * (1.0f / 255.0f);
                    puffs[count].color[2] = (f32)stype->b * (1.0f / 255.0f);
                    puffs[count].color[3] = alpha;
                    puffs[count].life = (stype->duration > 0) ? ((f32)part->count / (f32)stype->duration) : 0.0f;
                    if (puffs[count].life > 1.0f) puffs[count].life = 1.0f;
                    puffs[count].swirl = part->rot;
                    hash = (u32)((smokeIdx * 13 + i + 1) * 2654435761u);
                    puffs[count].seed = (f32)(hash & 0xFFFFu) * (1.0f / 65536.0f);
                    puffs[count].worldY = wy;
                    puffs[count].kind = GEVR_VOL_KIND_SMOKE;
                    puffs[count].smallFx = (u8)isSmall;
                    puffs[count].detailTier = 1u;
                    puffs[count].inside = 0u;
                    count++;
                }
                else
                {
                    smoke->parts[i].size = 0.0f;
                }
            }

            if (count > 0)
            {
                s32 batchId = gevrVolumetricPushBatch(puffs, count, &g_viProjectionMatrixF[0][0], v2w9,
                                                      g_gevrVolumetricTimeSec, 0, isSmall);
                if (batchId >= 0)
                {
                    gDPNoOpTag(gdl++, GEVR_VOL_DL_TAG_PREFIX | (u32)batchId);
                }
            }
            return gdl;
        }
    }
#endif

    gSPClearGeometryMode(gdl++, G_CULL_BOTH | G_FOG);

    gSPMatrix(gdl++, osVirtualToPhysical((void*)get_BONDdata_field_10E0()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);

    gdl = applyRoomMatrixToDisplayList(gdl, temp_s1);

    gSPMatrix(gdl++, osVirtualToPhysical((void*)&dword_CODE_bss_8007A100), G_MTX_NOPUSH | G_MTX_MUL | G_MTX_MODELVIEW);

    gSPSegment(gdl++, SPSEGMENT_GETITLE, osVirtualToPhysical((void*)pGlobalimagetable));

    gSPDisplayList(gdl++, &globalDL_0x000);

    gDPSetColorDither(gdl++, G_CD_NOISE);

    for (i = 0; i < SMOKE_PARTS_LEN; i++)
    {
        if (smoke->parts[i].size > 0.0f)
        {
#ifdef GEVR
            s_gevrPartTag = GEVR_INTERP_PUFF_BASE + (u32)(smoke - g_SmokeBuffer) * SMOKE_PARTS_LEN + (u32)i;
#endif
            gdl = explosionSmokeRenderPart(smoke, &smoke->parts[i], gdl, temp_s5);
#ifdef GEVR
            s_gevrPartTag = 0;
#endif
        }
        else
        {
            smoke->parts[i].size = 0.0f;
        }
    }

    gDPSetColorDither(gdl++, G_CD_BAYER);

    gSPMatrix(gdl++, osVirtualToPhysical((void*)currentPlayerGetProjectionMatrix()), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);

    return gdl;
}


// https://decomp.me/scratch/RT8eu
void explosionInitFlyingParticles(coord3d *spawnpos, f32 spawn_rand_scale, f32 spawn_horiz_drift_scale, f32 spawn_vert_drift_scale, f32 spawn_tex_scale)
{
    // these are gray rectangles of dust created from shooting walls with guns that fall down with gravity
    // a bullet will create a group of them flying off the wall

    f32 rand1;
    f32 rand2;
    f32 rand3;
    s16 unk08_upper;
    s16 unk0A_upper;
    s32 rand_s8;

    rand1 = (2.0f * (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX))) - 1.0f;
    rand2 = ((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 1.12f) - 0.12f;
    rand3 = (2.0f * (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX))) - 1.0f;

    g_FlyingParticlesBuffer[g_NumParticleEntries].unk00 = 1;
#ifdef GEVR
    s_gevrFleckShown[g_NumParticleEntries] = 0;   /* a new fleck in the slot (GEVR_INTERP_TAG_FRESH) */
#endif

    g_FlyingParticlesBuffer[g_NumParticleEntries].position.f[0] = spawnpos->f[0] + (spawn_rand_scale * rand1);
    g_FlyingParticlesBuffer[g_NumParticleEntries].position.f[1] = spawnpos->f[1] + (spawn_rand_scale * rand2);
    g_FlyingParticlesBuffer[g_NumParticleEntries].position.f[2] = spawnpos->f[2] + (spawn_rand_scale * rand3);

    g_FlyingParticlesBuffer[g_NumParticleEntries].position_drift.f[0] = rand1 * spawn_horiz_drift_scale;
    g_FlyingParticlesBuffer[g_NumParticleEntries].position_drift.f[1] = rand2 * spawn_vert_drift_scale;
    g_FlyingParticlesBuffer[g_NumParticleEntries].position_drift.f[2] = rand3 * spawn_horiz_drift_scale;

    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.ob[0] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * spawn_tex_scale));
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.ob[1] = 0;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.ob[2] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * spawn_tex_scale));

    if (1)
    {
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.ob[0] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * spawn_tex_scale));
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.ob[1] = 0;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.ob[2] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * (-spawn_tex_scale)));

        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.ob[0] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * (-spawn_tex_scale)));
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.ob[1] = 0;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.ob[2] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * (-spawn_tex_scale)));

        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.ob[0] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * (-spawn_tex_scale)));
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.ob[1] = 0;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.ob[2] = (s16) ((s32) ((((((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.75f) + 0.75f) * spawn_tex_scale));
    }

    if (1) {}

    unk08_upper = (randomGetNext() & 3) << 8;
    unk0A_upper = (randomGetNext() & 3) << 8;

    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.tc[0] = unk08_upper + 0xE0;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.tc[1] = unk0A_upper + 0xE0;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.tc[0] = unk08_upper + 0xE0;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.tc[1] = unk0A_upper;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.tc[0] = unk08_upper;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.tc[1] = unk0A_upper;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.tc[0] = unk08_upper;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.tc[1] = unk0A_upper + 0xE0;

    if (randomGetNext() & 1)
    {
        rand_s8 = 0xFF - (randomGetNext() & 0x3F);
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[0] = rand_s8;
        rand_s8 = 0xFF - (randomGetNext() & 0x3F);
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[0] = rand_s8;
        rand_s8 = 0xFF - (randomGetNext() & 0x3F);
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[0] = rand_s8;
        rand_s8 = 0xFF - (randomGetNext() & 0x3F);
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[0] = rand_s8;
    }
    else
    {
        rand_s8 = randomGetNext() & 0x3F;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[0] = rand_s8;
        rand_s8 = randomGetNext() & 0x3F;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[0] = rand_s8;
        rand_s8 = randomGetNext() & 0x3F;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[0] = rand_s8;
        rand_s8 = randomGetNext() & 0x3F;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[2] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[1] = rand_s8;
        g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[0] = rand_s8;
    }

    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[0].v.cn[3] = 0xdc;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[1].v.cn[3] = 0xdc;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[2].v.cn[3] = 0xdc;
    g_FlyingParticlesBuffer[g_NumParticleEntries].vertex_list[3].v.cn[3] = 0xdc;

    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation.f[0] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * M_TAU_F;
    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation.f[1] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * M_TAU_F;
    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation.f[2] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * M_TAU_F;

    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation_drift.f[0] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.1f;
    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation_drift.f[1] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.1f;
    g_FlyingParticlesBuffer[g_NumParticleEntries].rotation_drift.f[2] = (((f32) randomGetNext()) * (1.0f / (f32)UINT_MAX)) * 0.1f;

    g_NumParticleEntries++;
    if (g_NumParticleEntries >= max_particles)
    {
        g_NumParticleEntries = 0;
    }
}


void explosionUpdateFlyingParticles(void)
{
    f32 scalar;
    s32 i;
    s32 j;

    if (g_ClockTimer < 0xF)
    {
        scalar = g_ClockTimer;
    }
    else
    {
        scalar = 15.0f;
    }


    for (i = 0; i < max_particles; i++)
    {
        if (g_FlyingParticlesBuffer[i].unk00 > 0)
        {
            g_FlyingParticlesBuffer[i].unk00 += (s32) scalar;

            g_FlyingParticlesBuffer[i].rotation.f[0] += g_FlyingParticlesBuffer[i].rotation_drift.f[0] * scalar;
            g_FlyingParticlesBuffer[i].rotation.f[1] += g_FlyingParticlesBuffer[i].rotation_drift.f[1] * scalar;
            g_FlyingParticlesBuffer[i].rotation.f[2] += g_FlyingParticlesBuffer[i].rotation_drift.f[2] * scalar;

            g_FlyingParticlesBuffer[i].position.f[0] += g_FlyingParticlesBuffer[i].position_drift.f[0] * scalar;
            g_FlyingParticlesBuffer[i].position.f[2] += g_FlyingParticlesBuffer[i].position_drift.f[2] * scalar;

            for (j = 0; j < (s32)scalar; j++)
            {
                // initially sends particles flying up
                g_FlyingParticlesBuffer[i].position.f[1] += g_FlyingParticlesBuffer[i].position_drift.f[1];

                // applies gravity so particles fall down
                if (g_FlyingParticlesBuffer[i].position_drift.f[1] > -3.75f)
                {
                    g_FlyingParticlesBuffer[i].position_drift.f[1] -= 0.2f;
                }
            }

            // handles particles life time
            if ((g_FlyingParticlesBuffer[i].unk00 >= 0x65) && (!(randomGetNext() & 0x1F) || (g_FlyingParticlesBuffer[i].unk00 == 0x12C)))
            {
                g_FlyingParticlesBuffer[i].unk00 = 0;
            }

            // position-related. deletes particles that are too low or too high.
            if ((g_FlyingParticlesBuffer[i].position.f[1] < -30000.0f) || (g_FlyingParticlesBuffer[i].position.f[1] > 30000.0f))
            {
                g_FlyingParticlesBuffer[i].unk00 = 0;
            }
        }
    }
}


extern Gfx globalDL_0xa50;

/***
 * NTSC address 0x7F0A0034.
*/
Gfx *explosionRenderFlyingParticles(Gfx *gdl)
{
    Mtxf sp80;
    s32 i;
    Mtx *temp_v0_2;
    struct FlyingParticles *particles;

    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    gSPSegment(gdl++, SPSEGMENT_GETITLE, osVirtualToPhysical((void*)pGlobalimagetable));
    gSPDisplayList(gdl++, &globalDL_0xa50);
    gDPSetRenderMode(gdl++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);

    for (i = 0; i < max_particles; i++)
    {
        // HACK: regalloc has instructions backwards.
        /* g_FlyingParticlesBuffer is already a FlyingParticles *; the (u32)
         * truncated it. */
        particles = g_FlyingParticlesBuffer + i;

        if (particles->unk00 > 0)
        {
            matrix_4x4_set_position_and_rotation_around_xyz(&particles->position, &particles->rotation, &sp80);
            matrix_4x4_multiply_homogeneous_in_place(camGetWorldToScreenMtxf(), &sp80);

            if ((sp80.m[3][0] < 20000.0f)
                && (sp80.m[3][0] > -20000.0f)
                && (sp80.m[3][1] < 20000.0f)
                && (sp80.m[3][1] > -20000.0f)
                && (sp80.m[3][2] < 20000.0f)
                && (sp80.m[3][2] > -20000.0f))
            {
                temp_v0_2 = dynAllocateMatrix();
                matrix_4x4_f32_to_s32(&sp80, (Mtxf *)temp_v0_2);

#ifdef GEVR
                /* frames between ticks: this fleck, paired with itself a tick earlier */
                gDPNoOpTag(gdl++, GEVR_INTERP_TAG_EFFECT(GEVR_INTERP_FLECK_BASE + (u32)i));
                if (gevrInterpFirstShow(&s_gevrFleckShown[i], g_gevrInterpDrawView, 0))
                {
                    gDPNoOpTag(gdl++, GEVR_INTERP_TAG_FRESH);   /* the ring took the slot again */
                }
#endif
                gSPMatrix(gdl++, osVirtualToPhysical((void*)temp_v0_2), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
                gSPVertex(gdl++, osVirtualToPhysical((void*)g_FlyingParticlesBuffer[i].vertex_list), 4, 0)
                gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
            }
        }
    }
#ifdef GEVR
    gDPNoOpTag(gdl++, GEVR_INTERP_TAG_NONE);
#endif

    return gdl;
}




/***
 * NTSC address 0x7F0A027C.
*/
void explosionScorchTick(struct coord3d *pos, f32 explosion_size, s16 room)
{
    Vtx sp58;
    f32 sp54;
    f32 sp50;
    f32 sp4C;
    u8 sp4B;
    struct coord3d *temp_s0;
    u32 temp_hi;

#ifdef GEVR
    /* in the scanned home there is no level floor to scorch: the real one is marked */
    if (gevrHouseLevelIsRoom(room) && gevrHouseScorch(pos, explosion_size))
    {
        return;
    }
#endif
    sp58 = g_ScorchDefaultVertex;

    sp54 = RANDOMFRAC() * M_TAU_F;
    sp4B = 0xFF - (randomGetNext() % 80U);

    temp_s0 = getRoomPositionByIndex((s32) room);

    if (getPlayerCount() < 2)
    {
        if (explosion_size > 200.0f)
        {
            explosion_size = 200.0f;
        }

        explosion_size *= (0.8f + (0.2f * RANDOMFRAC()));

        pos->f[0] = (pos->f[0] * get_room_data_float1()) - temp_s0->f[0];
        pos->f[1] = (pos->f[1] * get_room_data_float1()) - temp_s0->f[1];
        pos->f[2] = (pos->f[2] * get_room_data_float1()) - temp_s0->f[2];

        explosion_size *= get_room_data_float1();

        sp50 = cosf(sp54) * explosion_size;
        sp4C = sinf(sp54) * explosion_size;

        g_ScorchBuffer[g_NumScorchEntries].roomid = room;
        g_ScorchBuffer[g_NumScorchEntries].pos.f[0] = pos->f[0];
        g_ScorchBuffer[g_NumScorchEntries].pos.f[1] = pos->f[1];
        g_ScorchBuffer[g_NumScorchEntries].pos.f[2] = pos->f[2];
        g_ScorchBuffer[g_NumScorchEntries].explosion_size = explosion_size;

        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0] = sp58;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1] = sp58;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2] = sp58;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3] = sp58;

        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.ob[0] = (s16) (s32) (pos->f[0] + sp50);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.ob[1] = (s16) (s32) (pos->f[1] + 0.5f);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.ob[2] = (s16) (s32) (pos->f[2] + sp4C);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.tc[0] = 0;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.tc[1] = genericimage->width << 5;
        temp_hi = randomGetNext() % 50U;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.cn[2] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.cn[1] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.cn[0] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[0].v.cn[3] = sp4B;

        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.ob[0] = (s16) (s32) (pos->f[0] + sp4C);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.ob[1] = (s16) (s32) (pos->f[1] + 0.5f);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.ob[2] = (s16) (s32) (pos->f[2] - sp50);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.tc[0] = 0;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.tc[1] = 0;
        temp_hi = randomGetNext() % 50U;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.cn[2] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.cn[1] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.cn[0] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[1].v.cn[3] = sp4B;

        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.ob[0] = (s16) (s32) (pos->f[0] - sp50);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.ob[1] = (s16) (s32) (pos->f[1] + 0.5f);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.ob[2] = (s16) (s32) (pos->f[2] - sp4C);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.tc[0] = genericimage->height << 5;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.tc[1] = 0;
        temp_hi = randomGetNext() % 50U;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.cn[2] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.cn[1] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.cn[0] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[2].v.cn[3] = sp4B;

        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.ob[0] = (s16) (s32) (pos->f[0] - sp4C);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.ob[1] = (s16) (s32) (pos->f[1] + 0.5f);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.ob[2] = (s16) (s32) (pos->f[2] + sp50);
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.tc[0] = genericimage->width << 5;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.tc[1] = genericimage->height << 5;
        temp_hi = randomGetNext() % 50U;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.cn[2] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.cn[1] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.cn[0] = (u8) temp_hi;
        g_ScorchBuffer[g_NumScorchEntries].vertex_list[3].v.cn[3] = sp4B;

        g_NumScorchEntries++;
        if (g_NumScorchEntries >= SCORCH_BUFFER_LEN)
        {
            g_NumScorchEntries = 0;
        }
    }
}




/**
 * Address 0x7F0A0AB4.
*/
Gfx *explosionRenderScorchBuffer(Gfx *arg0)
{
    //temp_t6 = arg0;
    s32 i;
    s32 phi_s3 = -1;

    if (getPlayerCount() >= 2)
    {
        return arg0;
    }
    else
    {
        gSPSetGeometryMode(arg0++, G_CULL_BACK);
        gSPClearGeometryMode(arg0++, G_CULL_FRONT | G_FOG);
        gDPSetColorDither(arg0++, G_CD_NOISE);

        texSelect(&arg0, genericimage, 4, 1, 2);

        for (i=0; i<20; i++)
        {
            if (g_ScorchBuffer[i].roomid >= 0 && getROOMID_isRendered(g_ScorchBuffer[i].roomid))
            {
                if (phi_s3 != g_ScorchBuffer[i].roomid)
                {
                    phi_s3 = g_ScorchBuffer[i].roomid;
                    arg0 = applyRoomMatrixToDisplayList(arg0, g_ScorchBuffer[i].roomid);
                }

                /**
                 * Loads into the RSP vertex buffer the vertices that will be used by the gSP1Triangle commands that generates polygons.
                 *
                 * param v: the segment address of vertex list.
                 * param n: the number of vertices (1~32)
                 * param v0: Starting index in vertex buffer where vertices are to be loaded
                 * gSPVertex(Gfx *gdl, Vtx *v, u32 n, u32 v0)
                */
                gSPVertex(arg0++, osVirtualToPhysical((void*)g_ScorchBuffer[i].vertex_list), 4, 0);
                gSP2Triangles(arg0++,
                                0, 1, 2, 0,
                                0, 2, 3, 0);
            }
        }

        gDPSetColorDither(arg0++, G_CD_BAYER);
    }

    return arg0;
}





s32 explosionRoundFloat(f32 arg0)
{
    if (arg0 >= 0.0f)
    {
        return (s32) (arg0 + 0.5f);
    }

    return (s32) (arg0 - 0.5f);
}



void explosionClearBulletImpactRoomByFlag(PropRecord* arg0, s8 arg1)
{
    s32 i;
    for (i = 0; i < BULLET_IMPACT_BUFFER_LEN; i++)
    {
        if ((arg0 == g_BulletImpactBuffer[i].prop) && (arg1 == g_BulletImpactBuffer[i].room_clear_flag))
        {
            g_BulletImpactBuffer[i].room = -1;
        }
    }
}



void explosionClearBulletImpactRoom(PropRecord* arg0)
{
    s32 i;
    for (i = 0; i < BULLET_IMPACT_BUFFER_LEN; i++)
    {
        if ((arg0 == g_BulletImpactBuffer[i].prop) && (g_ImpactTypes[g_BulletImpactBuffer[i].impact_type].unk1 == 2))
        {
            g_BulletImpactBuffer[i].room = -1;
        }
    }
}


void explosionSetBulletImpactAlpha(s32 arg0)
{
    u32 val;
    s32 i;
    for (i = 0; i < SMOKE_PARTS_LEN; i++)
    {
        val = (u32) (((f32) i / 10.0f) * 255.0f);
#ifdef GEVR
        /* a blood splat fades from its own alpha (glass's is low), never up to the ramp */
        if (g_BulletImpactBuffer[arg0].unk4E == GEVR_IMPACT_BLOOD)
        {
            const u32 own = g_BulletImpactBuffer[arg0].vertex_list[0].v.cn[3];
            if (own < val) val = own;
        }
#endif

        g_BulletImpactBuffer[arg0].vertex_list[3].v.cn[3] = val; // alpha
        g_BulletImpactBuffer[arg0].vertex_list[2].v.cn[3] = val; // alpha
        g_BulletImpactBuffer[arg0].vertex_list[1].v.cn[3] = val; // alpha
        g_BulletImpactBuffer[arg0].vertex_list[0].v.cn[3] = val; // alpha

        if (++arg0 >= BULLET_IMPACT_BUFFER_LEN)
        {
            arg0 = 0;
        }
    }
}


/***
 * NTSC address 0x7F0A108C.
*/
void explosionCreateBulletImpact(struct coord3d *pos, struct coord3d *arg1, s16 impact_type, s16 room, PropRecord *prop, s8 model_render_pos_index, s8 room_clear_flag)
{
    Vtx spE0;
    f32 spDC;
    f32 spD8;
    f32 spD4;
    f32 temp_f6;
    f32 temp_f2_2;
    f32 temp_f12;
    f32 spC4;
    struct coord3d *temp_s0_2;
    f32 spBC;
    f32 spB8;
    f32 spB4;
    f32 spB0;
    s32 temp_v1;
    struct coord3d spA0;
    f32 sp9C;
    f32 sp98;
    RenderPosView *temp_s1;
    ObjectRecord *temp_s0;
    f32 temp_f0;
    f32 sp88;
    s32 i;
    struct coord3d sp78;
    struct coord3d sp6C;
    f32 zero = 0.0f;
    s_impacttype *sp50;
    u8 var_s0;
    u8 sp62;
    u8 sp61;

    spE0 = g_BulletImpactDefaultVertex;

    if (cheatIsActive(CHEAT_PAINTBALL))
    {
        impact_type = 0x10;
    }

    spA0.f[0] = pos->f[0];
    spA0.f[1] = pos->f[1];
    spA0.f[2] = pos->f[2];

    sp50 = &g_ImpactTypes[impact_type];

    sp9C = sp50->width;
    sp98 = sp50->height;

    if ((arg1->f[0] == 0.0f) && (arg1->f[2] == 0.0f))
    {
        spB8 = 0.0f;
        spB4 = 0.0f;
        spBC = 0.0f;
        spB0 = 1.0f;
        spC4 = 1.0f;
    }
    else
    {
        temp_f0 = sqrtf((arg1->f[0] * arg1->f[0]) + (arg1->f[1] * arg1->f[1]) + (arg1->f[2] * arg1->f[2]));

        spDC = arg1->f[0] / temp_f0;
        spD8 = arg1->f[1] / temp_f0;
        spD4 = arg1->f[2] / temp_f0;

        temp_f0 = sqrtf((spDC * spDC) + (spD4 * spD4));

        temp_f2_2 = spDC / temp_f0;
        temp_f12 = spD4 / temp_f0;

        spBC = -temp_f2_2;
        spB8 = spD8 * temp_f2_2;
        spB4 = -temp_f0;
        spB0 = spD8 * temp_f12;
        spC4 = temp_f12;
    }

    if (prop != NULL)
    {
        temp_s0 = prop->obj;
        temp_s1 = &temp_s0->model->render_pos[model_render_pos_index];

        sp78.f[0] = spC4;
        sp78.f[1] = 0.0f;
        sp78.f[2] = spBC;

        sp6C.f[0] = spB8;
        sp6C.f[1] = spB4;
        sp6C.f[2] = spB0;

        mtx4RotateVecInPlace(&temp_s1->pos, &sp78);
        mtx4RotateVecInPlace(&temp_s1->pos, &sp6C);

        sp88 = sqrtf((sp78.f[0] * sp78.f[0]) + (sp78.f[1] * sp78.f[1]) + (sp78.f[2] * sp78.f[2]));
        temp_f6 = sqrtf((sp6C.f[0] * sp6C.f[0]) + (sp6C.f[1] * sp6C.f[1]) + (sp6C.f[2] * sp6C.f[2]));

        sp9C /= sp88;
        sp98 /= temp_f6;

        if ((sp50->unk2 < 2) && (sp50->unk1 == 2))
        {
            temp_s0->state |= PROPSTATE_2;
        }
        else
        {
            temp_s0->state |= PROPSTATE_DAMAGED;
        }
    }
    else
    {
        temp_s0_2 = getRoomPositionByIndex((s32) room);
        spA0.f[0] = (spA0.f[0] * get_room_data_float1()) - temp_s0_2->f[0];
        spA0.f[1] = (spA0.f[1] * get_room_data_float1()) - temp_s0_2->f[1];
        spA0.f[2] = (spA0.f[2] * get_room_data_float1()) - temp_s0_2->f[2];
        sp9C *= get_room_data_float1();
        sp98 *= get_room_data_float1();
    }

    g_BulletImpactBuffer[g_NumImpactEntries].prop = prop;
    g_BulletImpactBuffer[g_NumImpactEntries].model_render_pos_index = model_render_pos_index;
    g_BulletImpactBuffer[g_NumImpactEntries].room_clear_flag = room_clear_flag;
    g_BulletImpactBuffer[g_NumImpactEntries].room = room;
    g_BulletImpactBuffer[g_NumImpactEntries].impact_type = impact_type;
#ifdef GEVR
    g_BulletImpactBuffer[g_NumImpactEntries].unk4E = 0;   /* not the Blood patch's (GEVR_IMPACT_BLOOD) */
#endif

    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0] = spE0;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1] = spE0;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2] = spE0;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3] = spE0;

    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.ob[0] = explosionRoundFloat((spA0.f[0] - (sp9C * spC4)) - (sp98 * spB8));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.ob[1] = explosionRoundFloat((spA0.f[1] - zero) - (sp98 * spB4));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.ob[2] = explosionRoundFloat((spA0.f[2] - (sp9C * spBC)) - (sp98 * spB0));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.tc[0] = 0;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.tc[1] = impactimages[impact_type].height << 5;
#ifdef DEBUG
    assert(IsBadVec3d((vec3d *)g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[0].v.ob));
#endif

    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.ob[0] = explosionRoundFloat((spA0.f[0] - (sp9C * spC4)) + (sp98 * spB8));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.ob[1] = explosionRoundFloat((spA0.f[1] - zero) + (sp98 * spB4));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.ob[2] = explosionRoundFloat((spA0.f[2] - (sp9C * spBC)) + (sp98 * spB0));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.tc[0] = 0;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.tc[1] = 0;
#ifdef DEBUG
    assert(IsBadVec3d((vec3d *)g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[1].v.ob));
#endif

    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.ob[0] = explosionRoundFloat(spA0.f[0] + (sp9C * spC4) + (sp98 * spB8));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.ob[1] = explosionRoundFloat(spA0.f[1] + zero + (sp98 * spB4));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.ob[2] = explosionRoundFloat(spA0.f[2] + (sp9C * spBC) + (sp98 * spB0));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.tc[0] = impactimages[impact_type].width << 5;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.tc[1] = 0;
#ifdef DEBUG
    assert(IsBadVec3d((vec3d *)g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[2].v.ob));
#endif

    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.ob[0] = explosionRoundFloat((spA0.f[0] + (sp9C * spC4)) - (sp98 * spB8));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.ob[1] = explosionRoundFloat((spA0.f[1] + zero) - (sp98 * spB4));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.ob[2] = explosionRoundFloat((spA0.f[2] + (sp9C * spBC)) - (sp98 * spB0));
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.tc[0] = impactimages[impact_type].width << 5;
    g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.tc[1] = impactimages[impact_type].height << 5;
#ifdef DEBUG
    assert(IsBadVec3d((vec3d *)g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[3].v.ob));
#endif

#ifdef GEVR
    /*
     * A hole's corners are whole units of the room's (or the prop's) own
     * space, the N64's 16-bit vertex. On the levels drawn at a small scale a
     * hole is only a few units across (Dam's 2.8: a room unit is ~0.2 of a
     * world one), so rounding each corner turned the quad several degrees
     * off its wall (a 45 degree corner diagonal on a 37 degree wall) and up
     * to half a unit off it. The quad then crossed the wall: the decal band
     * kept the strip where the two planes met and plain depth the half in
     * front, the thin rectangles and half holes players saw on Apple TV,
     * stock and Bean (#269; the PC and Quest the same). The N64's coarse
     * depth hid it. The corners are kept in eighths (fewer when a big room
     * needs the range) and the draw scales them back
     * (explosionRenderBulletImpactOnProp), the factor in the vertex's unused
     * flag field.
     */
    {
        const f32 corners[4][3] = {
            { (spA0.f[0] - (sp9C * spC4)) - (sp98 * spB8), spA0.f[1] - (sp98 * spB4), (spA0.f[2] - (sp9C * spBC)) - (sp98 * spB0) },
            { (spA0.f[0] - (sp9C * spC4)) + (sp98 * spB8), spA0.f[1] + (sp98 * spB4), (spA0.f[2] - (sp9C * spBC)) + (sp98 * spB0) },
            { (spA0.f[0] + (sp9C * spC4)) + (sp98 * spB8), spA0.f[1] + (sp98 * spB4), (spA0.f[2] + (sp9C * spBC)) + (sp98 * spB0) },
            { (spA0.f[0] + (sp9C * spC4)) - (sp98 * spB8), spA0.f[1] - (sp98 * spB4), (spA0.f[2] + (sp9C * spBC)) - (sp98 * spB0) },
        };
        s32 j, k;
        s32 fine = GEVR_IMPACT_FINE_MAX;
        f32 most = 0.0f;

        for (j = 0; j < 4; j++)
        {
            for (k = 0; k < 3; k++)
            {
                const f32 a = corners[j][k] < 0.0f ? -corners[j][k] : corners[j][k];
                if (a > most) most = a;
            }
        }
        while (fine > 1 && most * fine > 32000.0f)
        {
            fine >>= 1;
        }
        for (j = 0; j < 4; j++)
        {
            for (k = 0; k < 3; k++)
            {
                g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[j].v.ob[k] = explosionRoundFloat(corners[j][k] * fine);
            }
            g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[j].v.flag = fine;
        }
    }
#endif

    for (i = 0; i < 4; i++)
    {
        switch (sp50->apptype)
        {
            default:
#ifdef DEBUG
                osSyncPrintf("Wallhit colour %d not implemented, substituting black\n", sp50->apptype);
#endif
                var_s0 = 0;
            break;

            case 1:
                temp_v1 = 0xFF - (randomGetNext() % 40U);
                sp61 = temp_v1;
                sp62 = temp_v1;
                var_s0 = temp_v1;
            break;

            case 0:
                temp_v1 = randomGetNext() % 40U;
                sp61 = temp_v1;
                sp62 = temp_v1;
                var_s0 = temp_v1;
            break;

            case 2:
                var_s0 = (randomGetNext() & 1) ? 0xff : 0;
                sp62 = (randomGetNext() & 1) ? 0xff : 0;
                sp61 = (randomGetNext() & 1) ? 0xff : 0;
            break;
        }

        g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[i].v.cn[0] = var_s0;
        g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[i].v.cn[1] = sp62;
        g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[i].v.cn[2] = sp61;
        g_BulletImpactBuffer[g_NumImpactEntries].vertex_list[i].v.cn[3] = 0xff; // alpha
    }

    g_NumImpactEntries++;
    if (g_NumImpactEntries >= BULLET_IMPACT_BUFFER_LEN)
    {
        g_NumImpactEntries = 0;
    }

    explosionSetBulletImpactAlpha(g_NumImpactEntries);

    g_BulletImpactBuffer[g_NumImpactEntries].room = -1;
}

#ifdef GEVR
/*
 * Mods: the Blood patch's splat on an object, door or gun (gevr_blood.c), as
 * a hole on one goes above: in the ring with the holes, on the prop's model
 * matrix mtxindex, in that matrix's own units. The caller lays the quad: its
 * centre and half sides (already divided by the matrix's scale, as the sizes
 * above are) and its colour; the corners and their eighths are these.
 */
void gevrExplosionCreateDecalOnProp(PropRecord *prop, s8 mtxindex, s16 impact_type, const f32 centre[3],
                                    const f32 across[3], const f32 up[3], const u8 rgba[4], s8 room_clear_flag)
{
    static const f32 sa[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
    static const f32 su[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
    struct BulletImpact *b = &g_BulletImpactBuffer[g_NumImpactEntries];
    const s_impacttype *type = &g_ImpactTypes[impact_type];
    f32 corners[4][3], most = 0.0f;
    s32 fine = GEVR_IMPACT_FINE_MAX;
    s32 j, k;

    for (j = 0; j < 4; j++)
    {
        for (k = 0; k < 3; k++)
        {
            corners[j][k] = centre[k] + sa[j] * across[k] + su[j] * up[k];
            if (fabsf(corners[j][k]) > most) most = fabsf(corners[j][k]);
        }
    }
    if (most > 32000.0f)
    {
        return;
    }
    while (fine > 1 && most * fine > 32000.0f)
    {
        fine >>= 1;
    }

    b->prop = prop;
    b->model_render_pos_index = mtxindex;
    b->room_clear_flag = room_clear_flag;
    b->room = 1;
    b->impact_type = impact_type;
    b->unk4E = GEVR_IMPACT_BLOOD;
    for (j = 0; j < 4; j++)
    {
        b->vertex_list[j] = g_BulletImpactDefaultVertex;
        for (k = 0; k < 3; k++)
        {
            b->vertex_list[j].v.ob[k] = explosionRoundFloat(corners[j][k] * fine);
        }
        b->vertex_list[j].v.flag = fine;
        b->vertex_list[j].v.tc[0] = sa[j] > 0.0f ? impactimages[impact_type].width << 5 : 0;
        b->vertex_list[j].v.tc[1] = (j == 0 || j == 3) ? impactimages[impact_type].height << 5 : 0;
        for (k = 0; k < 4; k++)
        {
            b->vertex_list[j].v.cn[k] = rgba[k];
        }
    }
    if ((type->unk2 < 2) && (type->unk1 == 2))
    {
        prop->obj->state |= PROPSTATE_2;
    }
    else
    {
        prop->obj->state |= PROPSTATE_DAMAGED;
    }

    g_NumImpactEntries++;
    if (g_NumImpactEntries >= BULLET_IMPACT_BUFFER_LEN)
    {
        g_NumImpactEntries = 0;
    }
    explosionSetBulletImpactAlpha(g_NumImpactEntries);
    g_BulletImpactBuffer[g_NumImpactEntries].room = -1;
}

/* The Blood patch turned off: its splats on objects go with it (gevr_blood.c). */
void gevrExplosionClearBlood(void)
{
    s32 i;

    for (i = 0; i < BULLET_IMPACT_BUFFER_LEN; i++)
    {
        if (g_BulletImpactBuffer[i].unk4E == GEVR_IMPACT_BLOOD)
        {
            g_BulletImpactBuffer[i].room = -1;
            g_BulletImpactBuffer[i].unk4E = 0;
        }
    }
}
#endif





/***
 * Perfect Dark Gfx *smokeRender(struct prop *prop, Gfx *gdl, bool xlupass)
 *
 * NTSC address 0x7F0A1A94.
*/
#ifdef GEVR
/* 1/fine for a hole's finer corners (explosionCreateBulletImpact): 1/2, 1/4, 1/8 */
static Mtx *gevrImpactFineMtx(s32 fine)
{
    static Mtx mtx[4];
    static s32 made;
    s32 n = fine >= 8 ? 3 : fine >= 4 ? 2 : 1;

    if (!(made & (1 << n)))
    {
        made |= 1 << n;
        guScale(&mtx[n], 1.0f / (f32)(1 << n), 1.0f / (f32)(1 << n), 1.0f / (f32)(1 << n));
    }
    return &mtx[n];
}
#endif

#ifdef GEVR
/* The Blood patch's splats on walls (floors 0) or on floors (floors 1), see below */
static Gfx *gevrBloodDecalsDraw(Gfx *gdl, s32 floors)
{
    const s32 count = gevrBloodDecals();
    s32 lastroom = -1, lastfine = 0, selected = 0, i;

    for (i = 0; i < count; i++)
    {
        s32 room, floor;
        const Vtx *vtx = gevrBloodDecal(i, &room, &floor);
        s32 fine;

        if (vtx == NULL || floor != floors || !getROOMID_isRendered(room))
        {
            continue;
        }
        fine = vtx[0].v.flag > 1 ? vtx[0].v.flag : 1;
        if (room != lastroom || fine != lastfine)
        {
            gdl = applyRoomMatrixToDisplayList(gdl, room);
            if (fine > 1)
            {
                gSPMatrix(gdl++, osVirtualToPhysical(gevrImpactFineMtx(fine)), G_MTX_NOPUSH | G_MTX_MUL | G_MTX_MODELVIEW);
            }
            lastroom = room;
            lastfine = fine;
        }
        if (!selected)
        {
            texSelect(&gdl, &impactimages[GEVR_BLOOD_IMPACT_TYPE], g_ImpactTypes[GEVR_BLOOD_IMPACT_TYPE].unk1, g_ImpactTypes[GEVR_BLOOD_IMPACT_TYPE].unk2, 2U);
            selected = 1;
        }
        gSPVertex(gdl++, osVirtualToPhysical(vtx), 4, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    }
    return gdl;
}
#endif

Gfx *explosionRenderBulletImpactOnProp(Gfx *gdl, PropRecord *arg1, s32 arg2)
{
    s32 padding1;
    s32 padding2;

    s32 i; // var_s4
    s32 sp50;
    struct Scorch *sp4C;
    s32 sp48;
    union RenderPosView *render_pos;
    s32 padding3;

    s16 var_s5;
    s32 impact_type;
    s32 var_v0;

    var_s5 = -1;
    sp50 = 0;
    sp4C = NULL;
    sp48 = -1;
#ifdef GEVR
    s32 gevrFineApplied = 1;   /* the factor the matrix in force scales by */
#endif

    if (arg1 != NULL)
    {
        sp4C = arg1->scorch;
    }

    gSPClearGeometryMode(gdl++, G_CULL_BOTH);
    gDPSetColorDither(gdl++, G_CD_NOISE);
#ifdef GEVR
    gDPNoOpTag(gdl++, 0x56610000);   /* VR_IMPACT_DL_BEGIN: these decals keep the stencil band */
#endif

    for (i = 0; i < BULLET_IMPACT_BUFFER_LEN; i++)
    {
        if (arg1 == g_BulletImpactBuffer[i].prop)
        {
            if (g_BulletImpactBuffer[i].room >= 0)
            {
                if (arg1 || getROOMID_isRendered(g_BulletImpactBuffer[i].room))
                {
                    impact_type = g_BulletImpactBuffer[i].impact_type;

                    if (arg2)
                    {
                        var_v0 = g_ImpactTypes[impact_type].unk2 < 2 && g_ImpactTypes[impact_type].unk1 == 2;
                    }
                    else
                    {
                        var_v0 = (g_ImpactTypes[impact_type].unk2 >= 2) || g_ImpactTypes[impact_type].unk1 != 2;
                    }

                    if (var_v0)
                    {
#ifdef GEVR
                        const u16 fineFlag = g_BulletImpactBuffer[i].vertex_list[0].v.flag;
                        const s32 fine = fineFlag > 1 ? fineFlag : 1;
                        const s16 baseBefore = (fine != gevrFineApplied) ? -1 : var_s5;
                        var_s5 = baseBefore;   /* a new factor: the base matrix again, then the scale */
#endif
                        sp50 = 1;

                        if (arg1 != NULL)
                        {
                            if (var_s5 != g_BulletImpactBuffer[i].model_render_pos_index)
                            {
                                render_pos = &sp4C->model->render_pos[g_BulletImpactBuffer[i].model_render_pos_index];
                                var_s5 = g_BulletImpactBuffer[i].model_render_pos_index;
                                gSPMatrix(gdl++, osVirtualToPhysical(render_pos), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
                            }
                        }
                        else
                        {
                            if (var_s5 != g_BulletImpactBuffer[i].room)
                            {
                                var_s5 = g_BulletImpactBuffer[i].room;
                                gdl = applyRoomMatrixToDisplayList(gdl, g_BulletImpactBuffer[i].room);
                            }
                        }
#ifdef GEVR
                        if (var_s5 != baseBefore)
                        {
                            gevrFineApplied = 1;
                            if (fine > 1)
                            {
                                gSPMatrix(gdl++, osVirtualToPhysical(gevrImpactFineMtx(fine)), G_MTX_NOPUSH | G_MTX_MUL | G_MTX_MODELVIEW);
                                gevrFineApplied = fine;
                            }
                        }
#endif

                        if (sp48 != impact_type)
                        {
                            texSelect(&gdl, &impactimages[impact_type], g_ImpactTypes[impact_type].unk1, g_ImpactTypes[impact_type].unk2, 2U);
                            sp48 = impact_type;
                        }

                        gSPVertex(gdl++, osVirtualToPhysical(g_BulletImpactBuffer[i].vertex_list), 4, 0);
                        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
                    }
                }
            }
        }
    }

    if ((arg1 != NULL) && (sp50 == 0))
    {
        sp4C->unk02 &= ~(1 << arg2);
    }

#ifdef GEVR
    /*
     * Mods: the Blood patch's splats (gevr_blood.c), on the level only, so
     * with the rooms' pass. They are wall hits of their own ring, drawn as
     * the ones above: the room's matrix, the corners' fine scale, the
     * Paintball splat's picture.
     *
     * Those on walls draw in the band with the bullet holes: a splat is flat
     * and a rock wall is not, and with the plain decal offset the wall cut
     * them off along a line that moved with the view (user, 2026-11-28).
     * Those on floors draw after it, with the plain offset a room's decals
     * take (gfx_opengl.cpp): the band draws a decal over anything within 3
     * view units (15 cm on the Dam), and a pool is broad and lies under a
     * body; it painted over the guard lying in it, its edge where his body
     * left the band sliding as the head moved (user, 2026-11-27).
     */
    if (arg1 == NULL && arg2 == 0)
    {
        gdl = gevrBloodDecalsDraw(gdl, 0);
    }
    gDPNoOpTag(gdl++, 0x56610001);   /* VR_IMPACT_DL_END */
    if (arg1 == NULL && arg2 == 0)
    {
        gdl = gevrBloodDecalsDraw(gdl, 1);
    }
#endif
    gDPSetColorDither(gdl++, G_CD_BAYER);

    return gdl;
}





Gfx * explosionCallRenderBulletImpactOnProp(Gfx *arg0)
{
    return explosionRenderBulletImpactOnProp(arg0, NULL, 0);
}



#ifdef GEVR
/*
 * Dynamic lights (#386, gevr_dlights.c): each burning explosion lights the
 * rooms round it, once a game frame. Brightest as it goes off, then cooling
 * from white-hot through orange as the fireball the volumetric pass draws
 * (gfx_opengl.cpp's fire ramp) burns out; its reach follows the blast's size.
 */
void explosionFeedDynamicLights(void)
{
    s32 i;

    if (g_ExplosionBuffer == NULL)
    {
        return;
    }
    for (i = 0; i < EXPLOSION_BUFFER_LEN; i++)
    {
        struct Explosion *exp = &g_ExplosionBuffer[i];
        const s_explosiontype *type;
        f32 total, t, gain, radius, pos[3], color[3], sum[3];
        s32 j, parts = 0, room;

        if (exp->prop == NULL || exp->explosion_type <= 1 || exp->explosion_type >= (s32)(sizeof(g_ExplosionTypes) / sizeof(g_ExplosionTypes[0])))
        {
            continue;   /* none, or a bullet's puff (sparks light those) */
        }
        type = &g_ExplosionTypes[exp->explosion_type];
        if (type->explosion_size < 10.0f)
        {
            continue;
        }
        /* where the flames are: their centre, else the blast's own point */
        sum[0] = sum[1] = sum[2] = 0.0f;
        for (j = 0; j < EXPLOSION_PARTS_LEN; j++)
        {
            if (exp->parts[j].frame > 0)
            {
                sum[0] += exp->parts[j].pos.f[0];
                sum[1] += exp->parts[j].pos.f[1];
                sum[2] += exp->parts[j].pos.f[2];
                parts++;
            }
        }
        if (parts > 0)
        {
            pos[0] = sum[0] / parts;
            pos[1] = sum[1] / parts;
            pos[2] = sum[2] / parts;
        }
        else
        {
            pos[0] = exp->prop->pos.f[0];
            pos[1] = exp->prop->pos.f[1];
            pos[2] = exp->prop->pos.f[2];
        }
        room = (exp->pos.f[0] < 999999.0f) ? exp->room : (exp->prop->rooms[0] != 0xFF ? exp->prop->rooms[0] : -1);

        total = (f32)type->duration + 16.0f * type->flareanimspeed;
        if (total < 1.0f)
        {
            total = 1.0f;
        }
        t = (f32)exp->age / total;
        if (t < 0.0f) t = 0.0f;
        if (t >= 1.0f) continue;
        /* a hard flash for the first eighth, then down to nothing */
        gain = (t < 0.12f) ? 1.0f : powf((1.0f - t) / 0.88f, 1.6f);
        gain *= gevrDlightStyle(GEVR_DL_KIND_EXPLOSION)->peak;
        radius = type->explosion_size * 4.0f;
        if (radius < 250.0f) radius = 250.0f;
        if (radius > 1400.0f) radius = 1400.0f;
        /* white-hot -> orange -> deep red-orange */
        if (t < 0.35f)
        {
            f32 k = t / 0.35f;
            color[0] = 1.0f;
            color[1] = 0.92f + (0.55f - 0.92f) * k;
            color[2] = 0.62f + (0.16f - 0.62f) * k;
        }
        else
        {
            f32 k = (t - 0.35f) / 0.65f;
            color[0] = 1.0f + (0.85f - 1.0f) * k;
            color[1] = 0.55f + (0.22f - 0.55f) * k;
            color[2] = 0.16f + (0.04f - 0.16f) * k;
        }
        gevrDlightSetSteady(GEVR_DL_KIND_EXPLOSION, 0x4000u + (u32)i, pos, room, radius, gain, color);
    }
}
#endif

#ifdef GEVR
/* ============================================================================
 * Mixed Reality Room-Space Blood Impact Puffs & Blood Patch Floor/Desk Splats
 * Reuses GoldenEye's authentic Paintball/Blood splat texture (impactimages[16])
 * and gBloodColour inside VR_MR_ROOM_PASS with proper depth testing.
 * ============================================================================ */
extern int VrBloodPatch;
extern rgba_u8 gBloodColour;
extern int vr_mr_room_space_to_view_mtx(float unitsPerPlayM, float outMtx[16]);
extern float vr_mr_scene_support_y(float x, float z, float footY, float maxStepUp);

#define MR_BLOOD_MAX_SPLATS 48
#define MR_BLOOD_MAX_PUFFS  24
#ifndef HIT_HEAD
#define HIT_HEAD 8
#endif

typedef struct MrBloodSplat {
    f32 x, y, z;
    f32 curRad, maxRad;
    f32 angle;
    f32 age, growTime;
    u8  active;
} MrBloodSplat;

typedef struct MrBloodPuff {
    f32 x, y, z;
    f32 vx, vy, vz;
    f32 rad0, rad1;
    f32 angle;
    f32 age, maxAge;
    u8  active;
} MrBloodPuff;

static MrBloodSplat s_mrBloodSplats[MR_BLOOD_MAX_SPLATS];
static MrBloodPuff  s_mrBloodPuffs[MR_BLOOD_MAX_PUFFS];
static s32          s_mrSplatNext = 0;
static s32          s_mrPuffNext  = 0;
static u32          s_mrBloodRng  = 0x7a2b491du;

static u32 mrBloodRand(void)
{
    s_mrBloodRng = s_mrBloodRng * 1664525u + 1013904223u;
    return s_mrBloodRng >> 8;
}

static f32 mrBloodFrac(void)
{
    return (f32)(mrBloodRand() & 0xffffu) / 65536.0f;
}

void gevrMrBloodReset(void)
{
    s32 i;
    for (i = 0; i < MR_BLOOD_MAX_SPLATS; i++) s_mrBloodSplats[i].active = 0;
    for (i = 0; i < MR_BLOOD_MAX_PUFFS;  i++) s_mrBloodPuffs[i].active  = 0;
    s_mrSplatNext = 0;
    s_mrPuffNext  = 0;
}

static void mrAddBloodSplat(f32 x, f32 footY, f32 z, f32 maxRad, f32 growTime)
{
    f32 supY = vr_mr_scene_support_y(x, z, footY + 0.12f, 0.12f);
    MrBloodSplat *s = &s_mrBloodSplats[s_mrSplatNext];
    s_mrSplatNext = (s_mrSplatNext + 1) % MR_BLOOD_MAX_SPLATS;
    s->x = x;
    s->y = supY + 0.0018f;
    s->z = z;
    s->curRad = maxRad * 0.18f;
    s->maxRad = maxRad;
    s->angle = mrBloodFrac() * 6.2831853f;
    s->age = 0.0f;
    s->growTime = growTime;
    s->active = 1;
}

void gevrMrBloodSpawnHit(const f32 woundPlay[3], const f32 shotDirPlay[3], s32 hitpart)
{
    s32 k, numPuffs;
    f32 dx, dy, dz;
    if (woundPlay == NULL) return;
    dx = (shotDirPlay != NULL) ? shotDirPlay[0] : 0.0f;
    dy = (shotDirPlay != NULL) ? shotDirPlay[1] : 0.0f;
    dz = (shotDirPlay != NULL) ? shotDirPlay[2] : 1.0f;

    /* Real GoldenEye impact blood puffs bursting from the wound */
    numPuffs = VrBloodPatch ? 3 : 2;
    for (k = 0; k < numPuffs; k++)
    {
        MrBloodPuff *p = &s_mrBloodPuffs[s_mrPuffNext];
        f32 spreadX = (mrBloodFrac() - 0.5f) * 0.45f;
        f32 spreadY = (mrBloodFrac() - 0.25f) * 0.40f;
        f32 spreadZ = (mrBloodFrac() - 0.5f) * 0.45f;
        f32 dirSign = (k == 0) ? -0.35f : 0.65f; /* entry mist + exit spray */
        s_mrPuffNext = (s_mrPuffNext + 1) % MR_BLOOD_MAX_PUFFS;
        p->x = woundPlay[0] + dx * 0.015f;
        p->y = woundPlay[1] + dy * 0.015f;
        p->z = woundPlay[2] + dz * 0.015f;
        p->vx = dx * dirSign + spreadX;
        p->vy = dy * dirSign + 0.18f + spreadY;
        p->vz = dz * dirSign + spreadZ;
        p->rad0 = (hitpart == HIT_HEAD) ? 0.018f : 0.014f;
        p->rad1 = (hitpart == HIT_HEAD) ? 0.058f : 0.045f;
        p->angle = mrBloodFrac() * 6.2831853f;
        p->age = 0.0f;
        p->maxAge = 0.26f + mrBloodFrac() * 0.12f;
        p->active = 1;
    }

    /* Mods: Blood Patch splats spraying onto your scanned desk/floor behind the wound */
    if (VrBloodPatch)
    {
        s32 nSplats = (hitpart == HIT_HEAD) ? 2 : 1;
        for (k = 0; k < nSplats; k++)
        {
            f32 dist = 0.06f + mrBloodFrac() * 0.24f;
            f32 side = (mrBloodFrac() - 0.5f) * 0.12f;
            f32 sx = woundPlay[0] + dx * dist - dz * side;
            f32 sz = woundPlay[2] + dz * dist + dx * side;
            f32 rad = (hitpart == HIT_HEAD ? 0.042f : 0.030f) + mrBloodFrac() * 0.025f;
            mrAddBloodSplat(sx, woundPlay[1] - 0.15f, sz, rad, 0.35f + mrBloodFrac() * 0.25f);
        }
    }
}

void gevrMrBloodSpawnPool(const f32 bodyPlay[3])
{
    f32 ox, oz, rad;
    if (!VrBloodPatch || bodyPlay == NULL) return;
    ox = (mrBloodFrac() - 0.5f) * 0.06f;
    oz = (mrBloodFrac() - 0.5f) * 0.06f;
    rad = 0.065f + mrBloodFrac() * 0.045f;
    mrAddBloodSplat(bodyPlay[0] + ox, bodyPlay[1], bodyPlay[2] + oz, rad, 1.35f);
}

void gevrMrBloodTick(f32 dt)
{
    s32 i;
    if (dt <= 0.0f) return;
    for (i = 0; i < MR_BLOOD_MAX_SPLATS; i++)
    {
        MrBloodSplat *s = &s_mrBloodSplats[i];
        if (!s->active) continue;
        s->age += dt;
        if (s->growTime > 0.01f)
        {
            f32 t = s->age / s->growTime;
            if (t > 1.0f) t = 1.0f;
            s->curRad = s->maxRad * (0.18f + 0.82f * t);
        }
        else
        {
            s->curRad = s->maxRad;
        }
    }
    for (i = 0; i < MR_BLOOD_MAX_PUFFS; i++)
    {
        MrBloodPuff *p = &s_mrBloodPuffs[i];
        if (!p->active) continue;
        p->age += dt;
        if (p->age >= p->maxAge)
        {
            p->active = 0;
            continue;
        }
        p->vy -= 1.8f * dt;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->z += p->vz * dt;
    }
}

Gfx *gevrMrBloodRender(Gfx *gdl)
{
    Mtxf mrToView;
    Mtx *mtx;
    s32 i, any = 0;
    const f32 U = 1000.0f; /* 1000 s16 units per real metre -> 1mm resolution */
    s16 tcW, tcH;
    u8 colR, colG, colB;

    for (i = 0; i < MR_BLOOD_MAX_SPLATS; i++) if (s_mrBloodSplats[i].active) { any = 1; break; }
    if (!any) { for (i = 0; i < MR_BLOOD_MAX_PUFFS; i++) if (s_mrBloodPuffs[i].active) { any = 1; break; } }
    if (!any) return gdl;

    if (!vr_mr_room_space_to_view_mtx(U, &mrToView.m[0][0])) return gdl;
    mtx = (Mtx *)dynAllocate(sizeof(Mtx));
    if (mtx == NULL) return gdl;
    matrix_4x4_f32_to_s32((f32 (*)[4])&mrToView, (s32 (*)[4])mtx);

    tcW = (s16)(impactimages[GEVR_BLOOD_IMPACT_TYPE].width  << 5);
    tcH = (s16)(impactimages[GEVR_BLOOD_IMPACT_TYPE].height << 5);
    colR = gBloodColour.r > 40 ? gBloodColour.r : 0x6a;
    colG = gBloodColour.g;
    colB = gBloodColour.b;

    gSPMatrix(gdl++, osVirtualToPhysical(mtx), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPClearGeometryMode(gdl++, G_CULL_BOTH | G_LIGHTING | G_FOG);
    gSPSetGeometryMode(gdl++, G_ZBUFFER | G_SHADE);
    gDPSetColorDither(gdl++, G_CD_NOISE);
    texSelect(&gdl, &impactimages[GEVR_BLOOD_IMPACT_TYPE],
              g_ImpactTypes[GEVR_BLOOD_IMPACT_TYPE].unk1,
              g_ImpactTypes[GEVR_BLOOD_IMPACT_TYPE].unk2, 2U);

    /* 1. Floor / desk blood splats & death pools */
    for (i = 0; i < MR_BLOOD_MAX_SPLATS; i++)
    {
        MrBloodSplat *s = &s_mrBloodSplats[i];
        Vtx *v;
        f32 c, sn, r;
        s16 cy;
        if (!s->active) continue;
        v = (Vtx *)dynAllocate(4 * sizeof(Vtx));
        if (v == NULL) break;
        r = s->curRad * U;
        c = cosf(s->angle) * r;
        sn = sinf(s->angle) * r;
        cy = (s16)(s->y * U);
        {
            const f32 cx = s->x * U, cz = s->z * U;
            const s16 xs[4] = { (s16)(cx - c - sn), (s16)(cx + c - sn), (s16)(cx + c + sn), (s16)(cx - c + sn) };
            const s16 zs[4] = { (s16)(cz - sn + c), (s16)(cz + sn + c), (s16)(cz + sn - c), (s16)(cz - sn - c) };
            const s16 us[4] = { 0, tcW, tcW, 0 };
            const s16 vs[4] = { tcH, tcH, 0, 0 };
            s32 j;
            for (j = 0; j < 4; j++)
            {
                v[j].v.ob[0] = xs[j]; v[j].v.ob[1] = cy; v[j].v.ob[2] = zs[j];
                v[j].v.flag  = 0;
                v[j].v.tc[0] = us[j]; v[j].v.tc[1] = vs[j];
                v[j].v.cn[0] = colR;  v[j].v.cn[1] = colG; v[j].v.cn[2] = colB; v[j].v.cn[3] = 215;
            }
        }
        gSPVertex(gdl++, osVirtualToPhysical(v), 4, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
    }

    /* 2. Animated 3D wound impact blood puffs (crossed quads so visible from any VR angle) */
    for (i = 0; i < MR_BLOOD_MAX_PUFFS; i++)
    {
        MrBloodPuff *p = &s_mrBloodPuffs[i];
        Vtx *v;
        f32 t, r, cx, cy, cz, c, sn;
        u8 a, pr, pg, pb;
        s32 j;
        if (!p->active) continue;
        v = (Vtx *)dynAllocate(8 * sizeof(Vtx));
        if (v == NULL) break;
        t = p->age / p->maxAge;
        r = (p->rad0 + (p->rad1 - p->rad0) * t) * U;
        a = (u8)((1.0f - t) * (VrBloodPatch ? 225.0f : 165.0f));
        pr = VrBloodPatch ? 0x98 : 0x7c;
        pg = VrBloodPatch ? 0x06 : 0x24;
        pb = VrBloodPatch ? 0x06 : 0x24;
        cx = p->x * U; cy = p->y * U; cz = p->z * U;
        c = cosf(p->angle) * r;
        sn = sinf(p->angle) * r;

        /* Quad 1: vertical plane along (cos, 0, sin) x (0, 1, 0) */
        v[0].v.ob[0] = (s16)(cx - c); v[0].v.ob[1] = (s16)(cy - r); v[0].v.ob[2] = (s16)(cz - sn);
        v[1].v.ob[0] = (s16)(cx + c); v[1].v.ob[1] = (s16)(cy - r); v[1].v.ob[2] = (s16)(cz + sn);
        v[2].v.ob[0] = (s16)(cx + c); v[2].v.ob[1] = (s16)(cy + r); v[2].v.ob[2] = (s16)(cz + sn);
        v[3].v.ob[0] = (s16)(cx - c); v[3].v.ob[1] = (s16)(cy + r); v[3].v.ob[2] = (s16)(cz - sn);
        /* Quad 2: perpendicular vertical plane along (-sin, 0, cos) x (0, 1, 0) */
        v[4].v.ob[0] = (s16)(cx + sn); v[4].v.ob[1] = (s16)(cy - r); v[4].v.ob[2] = (s16)(cz - c);
        v[5].v.ob[0] = (s16)(cx - sn); v[5].v.ob[1] = (s16)(cy - r); v[5].v.ob[2] = (s16)(cz + c);
        v[6].v.ob[0] = (s16)(cx - sn); v[6].v.ob[1] = (s16)(cy + r); v[6].v.ob[2] = (s16)(cz + c);
        v[7].v.ob[0] = (s16)(cx + sn); v[7].v.ob[1] = (s16)(cy + r); v[7].v.ob[2] = (s16)(cz - c);

        for (j = 0; j < 8; j++)
        {
            const s32 q = j & 3;
            v[j].v.flag  = 0;
            v[j].v.tc[0] = (q == 1 || q == 2) ? tcW : 0;
            v[j].v.tc[1] = (q == 0 || q == 1) ? tcH : 0;
            v[j].v.cn[0] = pr; v[j].v.cn[1] = pg; v[j].v.cn[2] = pb; v[j].v.cn[3] = a;
        }
        gSPVertex(gdl++, osVirtualToPhysical(v), 8, 0);
        gSP2Triangles(gdl++, 0, 1, 2, 0, 0, 2, 3, 0);
        gSP2Triangles(gdl++, 4, 5, 6, 0, 4, 6, 7, 0);
    }

    gDPSetColorDither(gdl++, G_CD_BAYER);
    return gdl;
}
#endif
