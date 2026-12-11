/* The test house's scanned mesh (house_fixture.inc.h), shared by house_drop_native.c and
 * house_stan_native.c: the living room and kitchen floors and a table downstairs; the
 * bedroom's floor upstairs (2.8 m) with a stairwell open in it (x 3.5..4.5, z 0.7..3.3) and a
 * hole the scan missed (x 1..1.3, z 1..1.3); a stair of 13 treads (20 cm each) from the
 * living room up the stairwell, its top tread (2.6) at z 0.7..0.9, its first at z 3.1..3.3. */
static float s_meshV[3 * 4 * 64];
static unsigned s_meshI[6 * 64];
static int s_meshNv, s_meshNi;

/* a level rectangle at y, its faces up */
static void meshRect(float x0, float z0, float x1, float z1, float y)
{
    const unsigned b = (unsigned)s_meshNv;
    const float c[4][2] = { { x0, z0 }, { x0, z1 }, { x1, z1 }, { x1, z0 } };
    int k;
    for (k = 0; k < 4; k++) {
        s_meshV[3 * s_meshNv] = c[k][0]; s_meshV[3 * s_meshNv + 1] = y; s_meshV[3 * s_meshNv + 2] = c[k][1];
        s_meshNv++;
    }
    s_meshI[s_meshNi++] = b; s_meshI[s_meshNi++] = b + 1; s_meshI[s_meshNi++] = b + 2;
    s_meshI[s_meshNi++] = b; s_meshI[s_meshNi++] = b + 2; s_meshI[s_meshNi++] = b + 3;
}

/* the stair's treads no higher than clipY: a scan whose mesh stops at the living room's
 * ceiling (2.5) has nothing between it and the bedroom's floor (2.8), so no tread over 2.4 */
static inline int addStairMeshClipped(GevrHouse *h, float clipY)
{
    int k;
    s_meshNv = s_meshNi = 0;
    meshRect(0, 0, 5, 4, 0.0f);
    meshRect(5.12f, 0, 8, 4, 0.0f);
    meshRect(1, 1, 2, 2, 0.75f);
    meshRect(0, 0, 1, 4, 2.8f);
    meshRect(1, 0, 1.3f, 1, 2.8f);
    meshRect(1, 1.3f, 1.3f, 4, 2.8f);
    meshRect(1.3f, 0, 3.5f, 4, 2.8f);
    meshRect(3.5f, 0, 4.5f, 0.7f, 2.8f);
    meshRect(3.5f, 3.3f, 4.5f, 4, 2.8f);
    meshRect(4.5f, 0, 5, 4, 2.8f);
    for (k = 1; k <= 13; k++)
        if (0.2f * (float)k <= clipY) meshRect(3.5f, 3.3f - 0.2f * (float)k, 4.5f, 3.5f - 0.2f * (float)k, 0.2f * (float)k);
    return gevrHouseAddMesh(h, s_meshV, s_meshNv, s_meshI, s_meshNi);
}

static inline int addStairMesh(GevrHouse *h) { return addStairMeshClipped(h, 99.0f); }
