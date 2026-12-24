/*
 * A figure of the Diorama getting up again (owner, 2026-12-22: "if they ragdoll to fall down,
 * unless they're dead, they will eventually get back up and they should use their regular
 * animation, their getup animation... I think they have that in the original game"). They do:
 * ANIM_standing_up, flat on his back, over on to his knees and up.
 *
 * A figure's ragdoll body is his own model with its own animation state (rdCloneCore), so he
 * gets up as that body: its physics go, the animation plays on it, and his joints ease from
 * where the ragdoll left them. The live character is not touched, so Bond, a guard and a copy,
 * solo, online and spectating, all get up here (gevr_house_figures.c gevrHouseFigureBodies);
 * when he is up the live one stands in his place.
 */
#include "gevr_ragdoll_internal.h"
#include "gevr_bean.h"
#include "game/chr.h"
#include "game/model.h"
#include "game/objecthandler.h"
#include "game/initanitable.h"
#include "bondconstants.h"
#include "system.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RISERS 6              /* vr_mr.h VR_MR_COPY_SLOTS */
#define RISE_EASE_S   0.40f   /* from the ragdoll's pose into the animation */
#define RISE_SPEED    0.5f    /* frames a tick: the animation's own thirty a second */
#define RISE_FROM_BACK  34.0f /* he has lain long enough: about to roll over */
#define RISE_FROM_FRONT 66.0f /* face down: hands already under him */

typedef struct Riser {
    RdBody body;                 /* used 0: no physics; serial 0: free */
    Mtxf from[RD_MATRICES];      /* the ragdoll's last pose, about the spot he gets up on */
    Mtxf now[RD_MATRICES];       /* this tick's, in the world */
    float age;
    int last;                    /* the animation's last frame */
} Riser;
static Riser *s_riser[RISERS];

static Riser *riserOf(unsigned serial)
{
    for(int i=0;serial && i<RISERS;i++)if(s_riser[i] && s_riser[i]->body.serial==serial)return s_riser[i];
    return NULL;
}

static void riseBase(const float at[3], float yaw, Mtxf *m)
{
    const float c=cosf(yaw),s=sinf(yaw);
    memset(m,0,sizeof(*m));
    m->m[0][0]=c; m->m[0][2]=-s; m->m[1][1]=1; m->m[2][0]=s; m->m[2][2]=c; m->m[3][3]=1;
    memcpy(m->m[3],at,sizeof(float)*3);
}

/* a to b, t 0..1: rows turned the short way and their lengths kept (no limb shrinks half way) */
static void riseBlend(const Mtxf *a, const Mtxf *b, float t, Mtxf *out)
{
    float r[3][3],len[3];
    for(int i=0;i<3;i++) {
        const float la=sqrtf(a->m[i][0]*a->m[i][0]+a->m[i][1]*a->m[i][1]+a->m[i][2]*a->m[i][2]);
        const float lb=sqrtf(b->m[i][0]*b->m[i][0]+b->m[i][1]*b->m[i][1]+b->m[i][2]*b->m[i][2]);
        len[i]=la+(lb-la)*t;
        for(int k=0;k<3;k++)r[i][k]=(la>1e-9f ? a->m[i][k]/la : 0)*(1-t)+(lb>1e-9f ? b->m[i][k]/lb : 0)*t;
    }
    /* square again */
    for(int i=0;i<3;i++) {
        for(int j=0;j<i;j++) {
            const float d=r[i][0]*r[j][0]+r[i][1]*r[j][1]+r[i][2]*r[j][2];
            for(int k=0;k<3;k++)r[i][k]-=r[j][k]*d;
        }
        const float l=sqrtf(r[i][0]*r[i][0]+r[i][1]*r[i][1]+r[i][2]*r[i][2]);
        if(l<1e-4f) { *out=t<0.5f ? *a : *b; return; }   /* opposite ways: no way between */
        for(int k=0;k<3;k++)r[i][k]/=l;
    }
    memset(out,0,sizeof(*out));
    for(int i=0;i<3;i++)for(int k=0;k<3;k++)out->m[i][k]=r[i][k]*len[i];
    for(int k=0;k<3;k++)out->m[3][k]=a->m[3][k]+(b->m[3][k]-a->m[3][k])*t;
    out->m[3][3]=1;
}

/* his joints this tick, his spot at base */
static void risePose(Riser *r, const Mtxf *base)
{
    static Mtxf anim[RD_MATRICES];
    RdBody *b=&r->body;
    ModelRenderData rd=D_8002CC6C;
    float t=r->age/RISE_EASE_S;
    rd.basemtx=(Mtxf *)base;
    rd.mtxlist=anim;
    subcalcmatrices(&rd,&b->model);
    t=t>=1 ? 1 : t*t*(3-2*t);
    for(int j=0;j<b->matrices;j++) {
        if(t>=1) { r->now[j]=anim[j]; continue; }
        Mtxf was;
        rdMul(&r->from[j],base,&was);
        riseBlend(&was,&anim[j],t,&r->now[j]);
    }
}

/* where a lying figure's hips are and which way he would face, up: his feet end where they
 * point now, his head over them */
int gevrRagdollFigureLies(unsigned serial, float hips[3], float *yaw)
{
    RdBody *b=rdFigure(serial);
    float up[3],fwd[3];
    if(!b)return 0;
    memcpy(hips,b->joints[b->root].m[3],sizeof(float)*3);
    memcpy(up,b->figup,sizeof(up)); memcpy(fwd,b->figfwd,sizeof(fwd));
    rdTransform(&b->joints[b->root],up,0); rdTransform(&b->joints[b->root],fwd,0);
    if(up[0]*up[0]+up[2]*up[2]>0.09f)*yaw=atan2f(-up[0],-up[2]);
    else *yaw=fwd[0]*fwd[0]+fwd[2]*fwd[2]>1e-6f ? atan2f(fwd[0],fwd[2]) : 0;   /* sat up: as he looks */
    return 1;
}

/* the lying figure serial begins to get up on the spot at (world), his feet at the end facing
 * yaw: 0 when he can't. His body leaves the physics; its serial goes on. */
int gevrRagdollFigureRise(unsigned serial, const float at[3], float yaw)
{
    RdBody *b=rdFigure(serial);
    ModelAnimation *anim=(ModelAnimation *)animation_table_ptrs1[ANIM_standing_up];
    Mtxf base,inv;
    int i;
    if(!b || !at || !anim || (uintptr_t)anim==1)return 0;
    for(i=0;i<RISERS && s_riser[i] && s_riser[i]->body.serial;i++) {}
    if(i==RISERS)return 0;
    if(!s_riser[i] && !(s_riser[i]=calloc(1,sizeof(Riser))))return 0;
    riseBase(at,yaw,&base);
    if(!rdInverse(&base,&inv))return 0;
    Riser *r=s_riser[i];
    for(int j=0;j<b->matrices;j++) {
        Mtxf world;
        rdMul(&b->offset[j],&b->joints[b->owner[j]],&world);
        rdMul(&world,&inv,&r->from[j]);
    }
    /* face down, or on his back: which way his pelvis looks */
    float look[3],hip[3];
    memcpy(look,b->figfwd,sizeof(look));
    rdTransform(&b->joints[b->root],look,0);
    memcpy(hip,b->joints[b->root].m[3],sizeof(hip));
    rdTransform(&inv,hip,1);
    const int front=look[1]<-0.35f;
    /* the body and its memory are the riser's now; what is left of it goes with its physics */
    r->body=*b;
    b->memory=NULL;
    gevrBeanCopyWounds(&b->model,&r->body.model,(size_t)b->model.rwdatalen*4);
    rdRelease(b);
    b=&r->body;
    b->used=0; b->handle=-1; b->figure=1; b->alpha=255;
    b->risen=r->now;
    r->age=0;
    r->last=anim->unk04-1;
    {
        Model *m=&b->model;
        coord3d pos={{hip[0],hip[1],hip[2]}};
        m->unka0=0;      /* no floor of the level's under him: his spot's */
        m->chr=NULL;
        m->unk88=0; m->unk84=0; m->anim2=NULL; m->unkb0=0; m->timespeed=0;
        modelGetNodeRwData(m,m->obj->RootNode)->Header.ground=0;
        setsuboffset(m,&pos);
        setsubroty(m,0);
        modelSetAnimation(m,anim,0,front ? RISE_FROM_FRONT : RISE_FROM_BACK,RISE_SPEED,0);
        m->playspeed=1;
        subcalcpos(m);
    }
    risePose(r,&base);
    sysLogPrintf(LOG_NOTE,"ragdoll: figure %u gets up from his %s (frame %.0f of %d)",b->serial,front ? "front" : "back",
                 b->model.animframe1,r->last);
    return 1;
}

/* a tick of it, his spot at at facing yaw (a palm moves him): 1 when he is on his feet, 0 still
 * getting up, -1 no such figure. centre: he ends on the spot itself. feet, faces: where he stands now */
int gevrRagdollFigureRising(unsigned serial, const float at[3], float yaw, int ticks60, int centre, float feet[3], float *faces)
{
    Riser *r=riserOf(serial);
    Mtxf base;
    coord3d pos;
    float shift[3]={0,0,0};
    if(!r)return -1;
    if(ticks60>0) {
        modelTickAnim(&r->body.model,ticks60,1);
        subcalcpos(&r->body.model);
        r->age+=ticks60/60.0f;
    }
    riseBase(at,yaw,&base);
    getsuboffset(&r->body.model,&pos);
    if(centre) {
        /* on a palm he ends in the middle of it, wherever he lay */
        float t=r->body.model.animframe1/(float)r->last;
        t=t<0 ? 0 : t>1 ? 1 : t*t*(3-2*t);
        shift[0]=-pos.x*t; shift[2]=-pos.z*t;
        rdTransform(&base,shift,0);
        for(int k=0;k<3;k++)base.m[3][k]+=shift[k];
    }
    risePose(r,&base);
    if(feet) {
        feet[0]=pos.x; feet[1]=0; feet[2]=pos.z;
        rdTransform(&base,feet,1);
    }
    if(faces)*faces=yaw+getsubroty(&r->body.model);
    return r->body.model.animframe1>=r->last-1;
}

int gevrRagdollRiserFade(unsigned serial, float solid)
{
    Riser *r=riserOf(serial);
    if(r)r->body.alpha=255.0f*solid;
    return r!=NULL;
}

int gevrRagdollRiserRemove(unsigned serial)
{
    Riser *r=riserOf(serial);
    if(!r)return 0;
    rdRelease(&r->body);   /* used is 0: no physics to end */
    return 1;
}

int rdRisers(void)
{
    int n=0;
    for(int i=0;i<RISERS;i++)n+=s_riser[i] && s_riser[i]->body.serial;
    return n;
}

void rdRisersReset(void)
{
    for(int i=0;i<RISERS;i++)if(s_riser[i] && s_riser[i]->body.serial)rdRelease(&s_riser[i]->body);
}

Gfx *rdRisersDraw(Gfx *gdl, const Mtxf *worldToView, int *drawn)
{
    for(int i=0;i<RISERS;i++) {
        if(!s_riser[i] || !s_riser[i]->body.serial)continue;
        gdl=rdDrawBody(gdl,&s_riser[i]->body,RD_BODIES+i,worldToView,1);
        (*drawn)++;
    }
    return gdl;
}
