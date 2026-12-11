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

/*
 * A player's feet: the floor under it. Its prop stands at the eye, eyeheight over its
 * ground, but a VR Bond's eye is the headset (house MR's Bond is the head): a head held
 * low read as feet under the floor (the 2026-12-07 headset round, a head at 84 with
 * eyeheight 167: -83, a caret short of a floor down). The ground under the player
 * (bondview2.c field_70; another machine's player, net_player_sync.c
 * gevrNetRemoteGround) holds the feet up.
 */
static inline float gevrRadarFeetOf(float eye, float eyeheight, float ground)
{
    const float feet = eye - eyeheight;
    return feet > ground ? feet : ground;
}
#endif
