#ifndef GEVR_REMOTE_ARMS_H
#define GEVR_REMOTE_ARMS_H

#include <stdint.h>
#include <bondtypes.h>
#include "gevr_avatar_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Active viewer visual style for remote VR floating arms (#423). */
typedef enum GevrRemoteArmStyle {
    GEVR_RSTYLE_N64  = 0,
    GEVR_RSTYLE_BEAN = 1,
    GEVR_RSTYLE_GEX  = 2
} GevrRemoteArmStyle;

/* Selected hand/arm model for a tracked remote VR hand (#423). */
typedef enum GevrRemoteHandModel {
    GEVR_RHAND_NONE      = 0,
    GEVR_RHAND_WATCH_ARM = 1, /* Csuit_lf_handZ: relaxed off-hand watch arm */
    GEVR_RHAND_FIST      = 2, /* GfistZ: relaxed/open hand */
    GEVR_RHAND_GRIP      = 3, /* GtaserZ (N64) / GwppkZ hand (Bean): clenched or weapon-gripping hand */
    GEVR_RHAND_POINT     = 4, /* GwatchlaserZ: pointing hand with animated index finger */
    GEVR_RHAND_GEX       = 5  /* Ghand_jowetsuitZ: GE-X articulated hand */
} GevrRemoteHandModel;

/* Pure decision & character-rig helpers (unit-testable standalone). */
int gevrRemoteArmsEligible(int setting, int isRemoteLivingViewer,
                           const GevrAvatarPose *pose, const float weight[3]);
GevrRemoteArmStyle gevrRemoteArmsSelectStyle(int gexEnabled, int gexAvailable, int beanEnabled);
GevrRemoteHandModel gevrRemoteArmsSelectHandModel(GevrRemoteArmStyle style, int role,
                                                  int hasWeapon, uint8_t gesture);
int gevrRemoteArmsResolveCuff(int handsChoice, int bodyCuff, int isCoop, int missionBondType);
int gevrRemoteArmsIsArmJoint(int jointId);
int gevrRemoteArmsNodeInArm(const ModelNode *node);
int gevrRemoteArmsCollectArmMatrices(const Model *model, uint8_t *isArm, int maxMatrices);

/* Runtime hooks (chr.c, propobj.c, objecthandler.c, gevr_bean.c). */
void gevrRemoteArmsPrepare(ChrRecord *chr);
int gevrRemoteArmsHidesModel(const Model *model);
int gevrRemoteArmsHidesNode(const Model *model, const ModelNode *node);
int gevrRemoteArmsWeaponBaseMtx(ChrRecord *chr, GUNHAND hand, Mtxf *out, int *physicalLeft);
Gfx *gevrRemoteArmsDraw(ChrRecord *chr, ModelRenderData *body, Gfx *gdl, s32 withalpha);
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
