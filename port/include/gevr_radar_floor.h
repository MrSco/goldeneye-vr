#ifndef GEVR_RADAR_FLOOR_H
#define GEVR_RADAR_FLOOR_H
/*
 * A floor up or down on the radar (owner 2026-12-07: "an up or down arrow caret on the dot
 * to indicate if enemy or teammate is above or below you", in every multiplayer mode, since
 * GoldenEye's maps have upstairs and downstairs too; GoldenEye's radar has no height).
 * Feet to feet, world units (centimetres): more than GEVR_RADAR_FLOOR_CM higher is a floor
 * above (+1), as much lower a floor below (-1); a stair's step or a crouch is neither.
 */
#define GEVR_RADAR_FLOOR_CM 200.0f

static inline int gevrRadarFloorStep(float theirFeet, float myFeet)
{
    const float up = theirFeet - myFeet;
    return up > GEVR_RADAR_FLOOR_CM ? 1 : up < -GEVR_RADAR_FLOOR_CM ? -1 : 0;
}
#endif
