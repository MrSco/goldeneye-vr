#ifndef GEVR_COLLISION_H
#define GEVR_COLLISION_H
#include <math.h>

/* Signed distance to a convex door perimeter, independent of winding. */
static inline float gevrPolygonClearance(const float *points, int count, float x, float z) {
    float closest = 1e30f;
    int positive = 0, negative = 0;
    for (int i=0;i<count;i++) {
        int j=(i+1)%count;
        float ax=points[2*i], az=points[2*i+1];
        float dx=points[2*j]-ax, dz=points[2*j+1]-az;
        float cross=dx*(z-az)-dz*(x-ax);
        positive |= cross > 0.001f; negative |= cross < -0.001f;
        float length=dx*dx+dz*dz;
        if (length < 0.0001f) continue;
        float t=((x-ax)*dx+(z-az)*dz)/length;
        t=fmaxf(0,fminf(1,t));
        float ex=x-ax-t*dx, ez=z-az-t*dz;
        closest=fminf(closest,sqrtf(ex*ex+ez*ez));
    }
    return positive && negative ? closest : -closest;
}
static inline int gevrDoorEscape(const float *points, int count, float radius,
                                float x, float z, float dest_x, float dest_z) {
    if (!points || count < 3 || count > 8 || radius <= 0) return 0;
    float before=gevrPolygonClearance(points,count,x,z)-radius;
    float after=gevrPolygonClearance(points,count,dest_x,dest_z)-radius;
    /* Only escape an existing overlap. Approaching or traversing a door
     * from outside still goes through the normal collision tests. */
    return before < -0.01f && after > before + 0.01f;
}
/* How deep a player and a guard are in each other (0 or less: not), dx, dz from the guard to the
 * player. A walk tests the mover's circle against the other's diamond (its radius to each corner),
 * so the two disagree on the diagonal: a guard who walked up to a standing player and stopped is
 * already 2.9 units inside by the player's own test. Only what both tests call an overlap is one. */
static inline float gevrGuardOverlap(float player_radius, float guard_radius, float dx, float dz) {
    const float p=player_radius, g=guard_radius;
    if (p <= 0 || g <= 0) return 0;
    const float guard[8]={g,0, 0,g, -g,0, 0,-g}, player[8]={p,0, 0,p, -p,0, 0,-p};
    return fminf(p-gevrPolygonClearance(guard,4,dx,dz), g-gevrPolygonClearance(player,4,-dx,-dz));
}
#endif
