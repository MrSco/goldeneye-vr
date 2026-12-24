#ifndef GEVR_BEAN_FOG_H
#define GEVR_BEAN_FOG_H
#include <math.h>
#include <stdint.h>

/* An intro's cameras take the release's own rows for them, the level's number + 900 as in the
 * N64's table (ENVIRONMENTDATA_CINEMA): Dam 75000 in the night's blue, Surface 2 40000 (its
 * loader 0x82117c90, table 0x82858860; seen live in Xenia, 2026-12-21). It has no others. */
#define GEVR_BEAN_FOG_CINEMA 900

/* DAB retail/CE tables and transition rules, MIT (port/licenses/dabs-mod.txt).
 * Coordinates remain GoldenEye's: no Perfect Dark recentering offset.
 * "height" is Dab's name; the release's Dam rule reads the player prop's z in
 * world units (default.xex 0x82118168, player +0x5bc), not its height (#433). */
static inline int gevrBeanFogRange(int stage, float height, int community, float *end, uint8_t rgb[3])
{
    static const struct { int stage, end; uint32_t rgb; } rows[] = {
        {22,3500,0x000008},{23,10000,0},{24,3000,0},{25,1500,0x000008},
        {27,10000,0x100000},{28,15000,0},{29,7500,0x101820},{30,5000,0x000008},
        {31,5000,0x280000},{32,20000,0x103060},{33,15000,0x85adca},{34,5000,0x102010},
        {35,55000,0x85adca},{36,45000,0xa49682},{37,2500,0x182000},{38,6000,0x181828},
        {39,6000,0x080008},{41,30000,0x6080a0},{43,10000,0x201010},
        {33+GEVR_BEAN_FOG_CINEMA,75000,0x103060},{43+GEVR_BEAN_FOG_CINEMA,40000,0x201010}
    };
    if (!isfinite(height)) return 0;
    for (unsigned i=0;i<sizeof(rows)/sizeof(rows[0]);i++) if(rows[i].stage==stage) {
        *end=(float)rows[i].end;
        uint32_t c=rows[i].rgb;
        if(stage%GEVR_BEAN_FOG_CINEMA==33) {
            float t=(9161-height)/(9161-2782);
            *end+=65000*fminf(1,fmaxf(0,t));
        }
        /* The Community Edition's table (DAB gebeanstage.c fogTableLoad(),
         * beanFogsCe[], read off its patched default.xex): its distances on
         * every copy, retail too, as DAB builds them in (Surface 2's 6500
         * "to closer match N64"); its colours only with its own domes
         * (community: gevr_bean_ce.c, its sf2 dome), Surface 2's being that
         * dome's horizon (DAB gebeansky.c ceHorizons[]). */
        switch(stage) {
        case 22:*end=5000;break; case 24:case 25:case 37:*end=4500;break;
        case 38:*end=22500;break; case 43:*end=6500;break;
        }
        if(community) {
            switch(stage) {
            case 22:c=0x090708;break; case 37:c=0x797c79;break; case 38:c=0x103060;break;
            case 41:c=0x6e8196;break; case 43:c=0x575f5d;break;
            }
        }
        rgb[0]=(uint8_t)(c>>16);rgb[1]=(uint8_t)(c>>8);rgb[2]=(uint8_t)c;
        return 1;
    }
    /* an intro with no row of its own: the level's */
    return stage>GEVR_BEAN_FOG_CINEMA && gevrBeanFogRange(stage-GEVR_BEAN_FOG_CINEMA,height,community,end,rgb);
}
static inline int gevrBeanFogLineTransition(int stage, float height, float depth, int community,
        float share, float fraction, const uint8_t target[3], float line[2], uint8_t rgb[3])
{
    float end;
    if(!isfinite(depth) || depth<=0 || !isfinite(share) || share<=0 ||
       !gevrBeanFogRange(stage,height,community,&end,rgb)) return 0;
    end=-100+(end+100)*share;
    fraction=fminf(1,fmaxf(0,fraction));
    if(target) for(int i=0;i<3;i++) rgb[i]=(uint8_t)(rgb[i]+fraction*((float)target[i]-rgb[i]));
    line[0]=255/((end+100)*depth);line[1]=100*255/(end+100);
    return 1;
}
static inline int gevrBeanFogLine(int stage, float height, float depth, float line[2], uint8_t rgb[3])
{
    return gevrBeanFogLineTransition(stage,height,depth,0,1,0,0,line,rgb);
}
#endif
