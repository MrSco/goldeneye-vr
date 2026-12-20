#ifndef GEVR_REMOTE_ARMS_H
#define GEVR_REMOTE_ARMS_H

#include <stdint.h>
#include <bondtypes.h>
#include "gevr_avatar_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pure decision & character-rig helpers (unit-testable standalone). */
int gevrRemoteArmsEligible(int setting, int isRemoteLivingViewer,
                           const GevrAvatarPose *pose, const float weight[3]);
int gevrRemoteArmsIsArmJoint(int jointId);
int gevrRemoteArmsNodeInArm(const ModelNode *node);
int gevrRemoteArmsCollectArmMatrices(const Model *model, uint8_t *isArm, int maxMatrices);
/* The rig's arms closed into the shoulders, not cut off (#423): each arm matrix's
 * hub, the primary matrix of the arm joint its arm hangs from (the shoulder,
 * joint 4 or 5), else -1. Returns the arm matrices found. */
int gevrRemoteArmsCollectArmHubs(const Model *model, int16_t *hubOf, int maxMatrices);
/* The capped palette: posed, every arm matrix shrunk (GEVR_REMOTE_ARMS_CAP_SCALE)
 * onto its hub's origin, the shoulder joint. An arm triangle then has no area, and
 * one that joins the torso (the sleeve's top on the torso's rim, Bean's shoulder
 * weights) becomes a fan from the rim to the shoulder: PD VR's HideArms seam rule
 * (keep a triangle unless all of it is on hidden matrices), closed as CE's cut caps
 * close a cut (a fan from the rim to a point just outside it). */
#define GEVR_REMOTE_ARMS_CAP_SCALE 1e-3f
void gevrRemoteArmsCapPalette(const Mtxf *posed, Mtxf *out, int count, const int16_t *hubOf);

/* Runtime hooks (chr.c, propobj.c, objecthandler.c, gevr_bean.c, bondview2.c).
 * The hands are first person's own: gevrRemoteArmsHandsDraw runs this machine's
 * stereo first-person draw for each floating player (gunfire.c
 * gevrRemoteHandsRender), its tracked grips the controllers. */
void gevrRemoteArmsPrepare(ChrRecord *chr);
/* A living remote VR player's body this frame (floating arms): the palette its
 * joints draw with, the arms capped (objecthandler.c segment 3, Bean's skin);
 * NULL for every other model. Floats until gevrRemoteArmsDraw's alpha pass. */
const Mtxf *gevrRemoteArmsArmPalette(const Model *model);
/* TRUE: the floating hand draws this hand's gun (first person's model), the held
 * one is not drawn; out places it on the tracked grip (force pull, the flash's light) */
int gevrRemoteArmsWeaponBaseMtx(ChrRecord *chr, GUNHAND hand, Mtxf *out, int *physicalLeft);
Gfx *gevrRemoteArmsDraw(ChrRecord *chr, ModelRenderData *body, Gfx *gdl, s32 withalpha);
/* bondview2.c maybe_mp_interface: the hands of every floating player drawn this frame */
Gfx *gevrRemoteArmsHandsDraw(Gfx *gdl);
void gevrRemoteArmsReset(void);
#ifdef GEVR_PC
struct player;
/* GEVR_TEST_FAKE_AVATAR=1: a flat PC copy sends a tracked VR pose (test_remote_arms_play.py) */
void gevrRemoteArmsTestPose(GevrAvatarPose *pose, struct player *pl);
#endif

#ifdef __cplusplus
}
#endif

#endif /* GEVR_REMOTE_ARMS_H */
