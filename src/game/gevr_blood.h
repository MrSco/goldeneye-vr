#ifndef GEVR_BLOOD_H
#define GEVR_BLOOD_H
/* Mods: the Blood patch's blood on the walls and floors (gevr_blood.c, #342) */
#include <ultra64.h>
#include <bondtypes.h>

/* the Paintball cheat's splat, bg/wallhit (explosion.c g_ImpactTypes) */
#define GEVR_BLOOD_IMPACT_TYPE 16
/* Ragdolls bodies looked at (gevr_ragdoll_internal.h RD_BODIES) */
#define GEVR_BLOOD_BODIES 24

/* chrHandleBulletHit: a shot that wounded chr at hitpos (world units) */
void gevrBloodChrHit(ChrRecord *chr, const coord3d *hitpos, const coord3d *shotdir);
/* chrHandleBulletHit, when a pack's blood (gevr_modblood.c) sprays the wound:
 * the wound counts for the drips; the spray's drops make the splats */
void gevrBloodChrWound(ChrRecord *chr);
/* gevr_modblood.c: a pack's drop landed at pos (world units) in room, on a
 * surface facing normal; one splat of half side radius */
void gevrBloodStamp(const float pos[3], const float normal[3], int room, float radius);
/* Accepted guard damage, locally or from the co-op host. Pose is sampled
 * only while the game's joint matrices are fresh floats. */
void gevrBloodWound(ChrRecord *chr, int part, int fatal, const coord3d *dir, const coord3d *offset, unsigned seed);
void gevrBloodForgetChr(ChrRecord *chr);
void gevrBloodPose(ChrRecord *chr);
void gevrBloodFlush(void);
Gfx *gevrBloodDraw(Gfx *gdl);
/* chraiFistAttackHandler, gevrChopHit: a blade's or a gun butt's blow (dir in world axes) */
void gevrBloodMeleeHit(ChrRecord *chr, s32 hitpart, const coord3d *dir);
/* lvlTick, once a frame: growth, drips and pools */
void gevrBloodTick(int ticks);
/* lvlStageLoad */
void gevrBloodReset(void);
/* explosionRenderBulletImpactOnProp: the splats to draw with the bullet holes,
 * in a pack's art while its blood runs (gevrModBloodSplatArt) */
int gevrBloodDecals(void);
const Vtx *gevrBloodDecal(int i, s32 *room, s32 *floor);
#endif
