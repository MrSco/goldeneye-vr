/* Where a floating hand's own forearm gives way to the shared sleeve
 * (Discussion #423): the plane gevrBeanSetArmCut() takes, in the hand model's
 * own coordinates (s_raHandFit's), from tools/gevr_remote_hands.py's numbers.
 * Shared with port/tests' Bean check, which lays the release's hands out with it. */
#ifndef GEVR_REMOTE_ARMS_CUT_H
#define GEVR_REMOTE_ARMS_CUT_H

#include "gevr_remote_hands_data.h"

/* how far into the shared sleeve a hand may still reach: its mouth is wider than a wrist */
#define RA_ARM_CUT_INTO (RA_SLEEVE_RADIUS * 0.3f)

/* a point's distance up the sleeve's axis from the PP7 hand's wrist end is
 * p . M . axis + (M[3] - wrist) . axis, M the hand's fit: keep it within
 * s_raSleeveStart[fit] + RA_ARM_CUT_INTO */
static inline void gevrRemoteArmsCutPlane(int fit, float plane[4])
{
    const float (*m)[3] = s_raHandFit[fit];
    float d = s_raSleeveStart[fit] + RA_ARM_CUT_INTO;

    for (int i = 0; i < 3; i++) {
        plane[i] = m[i][0] * s_raSleeveAxis[0] + m[i][1] * s_raSleeveAxis[1] + m[i][2] * s_raSleeveAxis[2];
        d -= (m[3][i] - s_raSleeveWrist[i]) * s_raSleeveAxis[i];
    }
    plane[3] = d;
}

#endif
