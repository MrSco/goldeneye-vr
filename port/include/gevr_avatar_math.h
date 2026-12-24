#ifndef GEVR_AVATAR_MATH_H
#define GEVR_AVATAR_MATH_H
#include <stdint.h>

/* Protocol 22. World axes, centimetres (= game world units), xyzw quaternions.
 * Head position is relative to move.pos; wrists are relative to the head.
 * Hands are weapon roles (0 right weapon, 1 offhand), even when empty. */
enum { GEVR_POSE_HEAD = 1, GEVR_POSE_RIGHT = 2, GEVR_POSE_LEFT = 4,
       GEVR_POSE_LEFT_HANDED = 8 };
typedef struct GevrTrackedPose { float pos[3], q[4]; } GevrTrackedPose;
typedef struct GevrAvatarPose {
    GevrTrackedPose head, hand[2];
    float body_yaw; /* game's yaw in degrees */
    uint8_t flags;
    uint8_t hand_gesture[2]; /* #423, PLAYER_STATE (the next protocol bump): [role] low 4b grip 0..15, high 4b trigger 0..15 */
} GevrAvatarPose;

#define GEVR_POSE_HISTORY 8
typedef struct GevrPoseHistory {
    GevrAvatarPose pose[GEVR_POSE_HISTORY];
    uint64_t time[GEVR_POSE_HISTORY], valid_time[3];
    uint64_t epoch;
    uint32_t life;
    float anchor[3];
    int count;
} GevrPoseHistory;

#ifdef __cplusplus
extern "C" {
#endif
int gevrPoseValidate(GevrAvatarPose *pose);
void gevrPosePush(GevrPoseHistory *h, const GevrAvatarPose *pose,
                  const float anchor[3], uint64_t epoch, uint32_t life, uint64_t now);
int gevrPoseSample(const GevrPoseHistory *h, uint64_t now, GevrAvatarPose *out, float weight[3]);
void gevrPoseQuatMatrix(const float q[4], float m[3][3]);
void gevrPoseMatrixQuat(const float m[3][3], float q[4]);
void gevrPoseQuatLerp(const float a[4], const float b[4], float t, float out[4]);
/* Tracked arm in torso coordinates (+X right, +Y up, +Z back).
 * Keep one zero-initialized state per physical arm, independent of the camera. */
typedef struct GevrArmState {
    float direction[3], pole[3], roll, swing[2];
    float measured; /* the last wrist roll read, unwrapped across the +-pi seam */
    int valid;
} GevrArmState;
typedef struct GevrArmPose {
    float axis[2][3], up[2][3]; /* unit upper/forearm frames */
    float forward[3], palmUp[3];
} GevrArmPose;
int gevrArmTrack(const float reach[3], float upper, float lower, int right,
                 const float grip[3][3], int armed, float dt,
                 GevrArmState *state, GevrArmPose *pose);
/* Returns elbow and reachable wrist; lengths are never stretched. */
int gevrArmSolve(const float shoulder[3], const float target[3], float upper, float lower,
                 const float pole[3], const float previous[3], float elbow[3], float wrist[3]);
/* #423: quantized 4-bit grip (low) + 4-bit trigger (high) per hand. */
uint8_t gevrPosePackGesture(float grip, float trigger);
float gevrPoseGestureGrip(uint8_t packed);
float gevrPoseGestureTrigger(uint8_t packed);
/* #423: how far the animation turns a body's chest from its heading, degrees
 * (-180..180): the anatomical shoulder line, left to right in the world, against
 * the right a body at bodyYaw has. 0 when the line is vertical. */
float gevrAvatarChestTwist(const float left[3], const float right[3], float bodyYaw);
/* Tests (avatar_math_native.c, GEVR_TEST_FAKE_AVATAR_SWEEP): a smooth scripted
 * hand path at t seconds, looping. The hand relative to the head in torso axes
 * (+X right, +Y up, +Z back), the grip's rows its +X right, +Y back, +Z down;
 * the left hand mirrored. Hands lower to the sides, hips and behind them,
 * cross the body, roll the wrist half a turn each way and go above and behind
 * the head. Returns the loop's length in seconds. */
float gevrPoseTestSweep(float t, int right, float hand[3], float grip[3][3]);
#ifdef __cplusplus
}
#endif
#endif
