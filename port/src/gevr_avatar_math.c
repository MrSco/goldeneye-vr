/* Analytic two-bone geometry follows PD CE's wound-clutch solve:
 * Chesluk-Industries/Perfect-Dark-CE e985acc, ragdoll/motion.c:856-895 (MIT).
 * Network interpolation, validation and degeneracy handling are GoldenEye VR's. */
#include "gevr_avatar_math.h"
#include <math.h>
#include <string.h>

static float dot3(const float *a, const float *b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static int norm(float *v, int n) {
    float d=0; for(int i=0;i<n;i++)d+=v[i]*v[i];
    if(!isfinite(d) || d<1e-10f)return 0;
    d=1/sqrtf(d); for(int i=0;i<n;i++)v[i]*=d; return 1;
}
static float clamp(float x,float lo,float hi) { return fmaxf(lo,fminf(x,hi)); }
static float angle(float d) { return remainderf(d,360.0f); }
/* GoldenEye's own atan2f (src/game/math_atan2f.c) replaces the C library's in
 * the linked game: 0..2pi, through a 16-bit acosf table. A small turn one way
 * read as nearly a whole turn the other, so the remote elbows spun the long
 * way round and the forearms flipped to their twist limit (#423, the PC
 * watching the Quest player, 2026-12-19). Angles here take libm's double atan2. */
static float arc(float y,float x) { return (float)atan2((double)y,(double)x); }

int gevrPoseValidate(GevrAvatarPose *p) {
    if(p->flags & ~15u)return 0;
    if(!(p->flags & GEVR_POSE_HEAD) && (p->flags & 6u))return 0;
    /* Untracked parts carry no data: clear them so nothing unchecked
     * (NaN included) reaches the history or the renderer. */
    if(!(p->flags & GEVR_POSE_HEAD))p->body_yaw=0;
    if(!isfinite(p->body_yaw) || fabsf(p->body_yaw)>3600)return 0;
    for(int j=0;j<3;j++) {
        GevrTrackedPose *t=j?&p->hand[j-1]:&p->head;
        if(!(p->flags & (1u<<j))) {memset(t,0,sizeof(*t));t->q[3]=1;if(j)p->hand_gesture[j-1]=0;continue;}
        float d=0;
        for(int k=0;k<3;k++) {
            if(!isfinite(t->pos[k]))return 0;
            d+=t->pos[k]*t->pos[k];
        }
        if(d>(j?250.0f*250.0f:120.0f*120.0f))return 0;
        float qd=0;for(int k=0;k<4;k++)qd+=t->q[k]*t->q[k];
        if(!isfinite(qd) || qd<0.5f || qd>1.5f || !norm(t->q,4))return 0;
    }
    p->body_yaw=angle(p->body_yaw);
    return 1;
}

void gevrPoseQuatLerp(const float a[4],const float b[4],float t,float out[4]) {
    float d=0;for(int k=0;k<4;k++)d+=a[k]*b[k];
    float sign=d<0?-1.0f:1.0f;
    for(int k=0;k<4;k++)out[k]=a[k]*(1-t)+sign*b[k]*t;
    if(!norm(out,4)) { memset(out,0,4*sizeof(float));out[3]=1; }
}
void gevrPoseQuatMatrix(const float q[4],float m[3][3]) {
    float x=q[0],y=q[1],z=q[2],w=q[3];
    m[0][0]=1-2*(y*y+z*z);m[0][1]=2*(x*y+w*z);m[0][2]=2*(x*z-w*y);
    m[1][0]=2*(x*y-w*z);m[1][1]=1-2*(x*x+z*z);m[1][2]=2*(y*z+w*x);
    m[2][0]=2*(x*z+w*y);m[2][1]=2*(y*z-w*x);m[2][2]=1-2*(x*x+y*y);
}
void gevrPoseMatrixQuat(const float m[3][3],float q[4]) {
    float t=m[0][0]+m[1][1]+m[2][2];
    if(t>0) {
        float s=sqrtf(t+1)*2;
        q[3]=s/4;q[0]=(m[1][2]-m[2][1])/s;q[1]=(m[2][0]-m[0][2])/s;q[2]=(m[0][1]-m[1][0])/s;
    } else {
        int i=m[1][1]>m[0][0]?1:0;if(m[2][2]>m[i][i])i=2;
        int j=(i+1)%3,k=(i+2)%3;
        float s=sqrtf(fmaxf(0,1+m[i][i]-m[j][j]-m[k][k]))*2;
        if(s<1e-6f) { memset(q,0,4*sizeof(float));q[3]=1;return; }
        q[i]=s/4;q[j]=(m[i][j]+m[j][i])/s;q[k]=(m[i][k]+m[k][i])/s;
        q[3]=(m[j][k]-m[k][j])/s;
    }
    norm(q,4);
}

void gevrPosePush(GevrPoseHistory *h,const GevrAvatarPose *input,const float anchor[3],
                  uint64_t epoch,uint32_t life,uint64_t now) {
    GevrAvatarPose p=*input;
    float delta[3];for(int k=0;k<3;k++)delta[k]=anchor[k]-h->anchor[k];
    if(h->epoch!=epoch || h->life!=life || (h->count &&
       (now<h->time[h->count-1] || now-h->time[h->count-1]>500000 || dot3(delta,delta)>10000 ||
        ((p.flags^h->pose[h->count-1].flags)&GEVR_POSE_LEFT_HANDED))))memset(h,0,sizeof(*h));
    h->epoch=epoch;h->life=life;memcpy(h->anchor,anchor,sizeof(h->anchor));
    if(!gevrPoseValidate(&p))memset(&p,0,sizeof(p));
    for(int j=0;j<3;j++) {
        if(p.flags & (1u<<j))h->valid_time[j]=now;
        else if(h->count) {
            const GevrAvatarPose *last=&h->pose[h->count-1];
            if(j) {p.hand[j-1]=last->hand[j-1];p.hand_gesture[j-1]=last->hand_gesture[j-1];}
            else {p.head=last->head;p.body_yaw=last->body_yaw;}
        }
    }
    if(h->count && h->time[h->count-1]==now) {h->pose[h->count-1]=p;return;}
    if(h->count==GEVR_POSE_HISTORY) {
        memmove(h->pose,h->pose+1,(GEVR_POSE_HISTORY-1)*sizeof(*h->pose));
        memmove(h->time,h->time+1,(GEVR_POSE_HISTORY-1)*sizeof(*h->time));h->count--;
    }
    h->pose[h->count]=p;h->time[h->count++]=now;
}
/*
 * A late packet is not a lost hand (owner, 2026-12-22, after test_remote_ik_sweep_play.py under a
 * full test run: 40 of 40 of its jumps were this). The connection pausing a tenth of a second let go
 * of a tracked hand, the arm sinking towards the body's own animation, and the next packet
 * snapped it back, most of the way to its new place in one frame. Now:
 * - a hand tracked in the last packet to come is held for POSE_STALL and then let go, gone as the
 *   history starts over (500 ms, gevrPosePush); one the packets say is not tracked goes as before;
 * - after a pause the pose glides from where it stood to the new one over the presentation delay,
 *   its hold on the arm with it.
 */
#define POSE_DELAY 50000    /* presentation delay, local receive timeline */
#define POSE_STALL 300000
#define POSE_LOST  100000
#define POSE_FADE  200000
static float poseHold(uint64_t age,uint64_t grace) {
    return clamp(1-((float)age-(float)grace)/POSE_FADE,0,1);
}
int gevrPoseSample(const GevrPoseHistory *h,uint64_t now,GevrAvatarPose *out,float weight[3]) {
    memset(weight,0,3*sizeof(float));
    if(!h->count || now<h->time[h->count-1])return 0;
    uint64_t at=now>POSE_DELAY?now-POSE_DELAY:0;
    int a=0;while(a+1<h->count && h->time[a+1]<=at)a++;
    int b=a+1<h->count?a+1:a;
    const uint64_t gap=h->time[b]-h->time[a],from=gap>POSE_DELAY?h->time[b]-POSE_DELAY:h->time[a];
    float t=a==b?0:clamp((float)(at>from?at-from:0)/(h->time[b]-from),0,1);
    *out=h->pose[a];
    for(int j=0;j<3;j++) {
        const GevrTrackedPose *pa=j?&h->pose[a].hand[j-1]:&h->pose[a].head;
        const GevrTrackedPose *pb=j?&h->pose[b].hand[j-1]:&h->pose[b].head;
        GevrTrackedPose *o=j?&out->hand[j-1]:&out->head;
        /* First acquisition has no valid endpoint to interpolate from. */
        if(!(h->pose[a].flags & (1u<<j)) && (h->pose[b].flags & (1u<<j)))pa=pb;
        for(int k=0;k<3;k++)o->pos[k]=pa->pos[k]*(1-t)+pb->pos[k]*t;
        gevrPoseQuatLerp(pa->q,pb->q,t,o->q);
        if(j) {
            int role=j-1;
            uint8_t ga=(!(h->pose[a].flags & (1u<<j)) && (h->pose[b].flags & (1u<<j)))
                ? h->pose[b].hand_gesture[role] : h->pose[a].hand_gesture[role];
            uint8_t gb=h->pose[b].hand_gesture[role];
            float grip=gevrPoseGestureGrip(ga)*(1-t)+gevrPoseGestureGrip(gb)*t;
            float trig=gevrPoseGestureTrigger(ga)*(1-t)+gevrPoseGestureTrigger(gb)*t;
            out->hand_gesture[role]=gevrPosePackGesture(grip,trig);
        }
        if(h->valid_time[j] && now>=h->valid_time[j]) {
            const float was=poseHold(gap,POSE_STALL);   /* let go of in the pause before b */
            weight[j]=poseHold(now-h->valid_time[j],h->valid_time[j]==h->time[h->count-1]?POSE_STALL:POSE_LOST)*(was+(1-was)*t);
        }
    }
    /* The torso yaw rides with the head: no interpolation from an untracked start. */
    float ya=h->pose[b].body_yaw;
    if((h->pose[a].flags & GEVR_POSE_HEAD) || !(h->pose[b].flags & GEVR_POSE_HEAD))ya=h->pose[a].body_yaw;
    out->body_yaw=angle(ya+angle(h->pose[b].body_yaw-ya)*t);
    out->flags=h->pose[h->count-1].flags;
    return weight[0]>0;
}

static float foldedReach(float upper,float lower) {
    return sqrtf(upper*upper+lower*lower-1.7320508f*upper*lower);
}

int gevrArmSolve(const float shoulder[3],const float target[3],float upper,float lower,
                 const float pole[3],const float previous[3],float elbow[3],float wrist[3]) {
    if(!isfinite(upper) || !isfinite(lower) || upper<0.01f || lower<0.01f)return 0;
    float u[3],n[3],d=0;
    for(int k=0;k<3;k++) {if(!isfinite(shoulder[k]) || !isfinite(target[k]))return 0;u[k]=target[k]-shoulder[k];d+=u[k]*u[k];}
    d=sqrtf(d);
    if(!norm(u,3)) {u[0]=0;u[1]=-1;u[2]=0;}
    /* Keep a small bend at extension and stop flexion at 150 degrees.
     * A fully folded arm has no well-defined hinge and clips the biceps. */
    float folded=foldedReach(upper,lower);
    d=clamp(d,folded,(upper+lower)*0.9999f);
    float a=(upper*upper-lower*lower+d*d)/(2*d),h=sqrtf(fmaxf(0,upper*upper-a*a));
    float dot=dot3(pole,u);for(int k=0;k<3;k++)n[k]=pole[k]-u[k]*dot;
    if(!norm(n,3)) {
        dot=dot3(previous,u);for(int k=0;k<3;k++)n[k]=previous[k]-u[k]*dot;
        if(!norm(n,3)) {
            int axis=fabsf(u[0])<fabsf(u[1])?0:1;if(fabsf(u[2])<fabsf(u[axis]))axis=2;
            for(int k=0;k<3;k++)n[k]=(k==axis?1.0f:0)-u[k]*u[axis];
            norm(n,3);
        }
    }
    for(int k=0;k<3;k++) {elbow[k]=shoulder[k]+u[k]*a+n[k]*h;wrist[k]=shoulder[k]+u[k]*d;}
    return 1;
}

static void cross3(const float a[3],const float b[3],float out[3]) {
    out[0]=a[1]*b[2]-a[2]*b[1];
    out[1]=a[2]*b[0]-a[0]*b[2];
    out[2]=a[0]*b[1]-a[1]*b[0];
}

static float project(float v[3],const float axis[3]) {
    float d=dot3(v,axis);
    for(int k=0;k<3;k++)v[k]-=d*axis[k];
    return sqrtf(dot3(v,v));
}

/* Rotate an orthogonal pair in its own plane. */
static void turn(float a[3],float b[3],float radians) {
    float c=cosf(radians),s=sinf(radians);
    for(int k=0;k<3;k++) {
        float x=a[k],y=b[k];
        a[k]=c*x+s*y;
        b[k]=c*y-s*x;
    }
}

int gevrArmTrack(const float reach[3],float upper,float lower,int right,
                 const float grip[3][3],int armed,float dt,
                 GevrArmState *state,GevrArmPose *pose) {
    float distance=sqrtf(dot3(reach,reach));
    if(!isfinite(distance))return 0;
    float dir[3],old[3],tangent[3],side=right?1.f:-1.f;
    memcpy(dir,reach,sizeof(dir));
    if(!norm(dir,3)) {dir[0]=dir[2]=0;dir[1]=-1;}
    /* Inside the unreachable inner sphere, tiny tracking errors can reverse
     * the shoulder-to-hand vector. Keep the last direction at the centre
     * and turn toward the measurement as it approaches the boundary. */
    float target[3],minimum=foldedReach(upper,lower);
    if(state->valid && distance<minimum) {
        float next[3];
        memcpy(next,dir,sizeof(next));
        memcpy(dir,state->direction,sizeof(dir));
        float cosine=dot3(next,dir);
        float error=arc(project(next,dir),cosine);
        if(!norm(next,3))memcpy(next,state->pole,sizeof(next));
        turn(dir,next,fminf(error,15*clamp(dt,0,.05f)*distance/minimum));
    }
    for(int k=0;k<3;k++)target[k]=dir[k]*fmaxf(distance,minimum);
    /* Tuck elbows when aiming, fan them out as hands rise, and trail
     * behind the wrist at the hip. Cross-body reaches need more clearance. */
    float high=clamp(dir[1],0,1),across=clamp(-side*dir[0],0,1);
    float pole[3]={side*(.38f+.65f*high+.45f*across),-1,.24f-.65f*fminf(dir[1],0)};
    float confidence=project(pole,dir);
    memcpy(old,state->pole,sizeof(old));
    if(state->valid && project(old,dir)>.01f) {
        norm(old,3);
        cross3(dir,old,tangent);
        /* A projected pole vanishes and changes sign at parallel reach.
         * Ease out its influence there and steer along the circle, so even
         * opposite poles cannot cancel or flip in a single sample. */
        float error=arc(dot3(pole,tangent),dot3(pole,old));
        float speed=clamp(error*16,-7,7)*clamp(confidence*4,0,1);
        turn(old,tangent,speed*clamp(dt,0,.05f));
        memcpy(pole,old,sizeof(old));
    } else if(confidence<.01f) {
        pole[0]=side;pole[1]=pole[2]=0;
        project(pole,dir);
    }
    norm(pole,3);
    float origin[3]={0},elbow[3],wrist[3],hinge[3];
    if(!gevrArmSolve(origin,target,upper,lower,pole,pole,elbow,wrist))return 0;
    cross3(pole,dir,hinge);
    for(int k=0;k<3;k++) {
        pose->axis[0][k]=elbow[k];
        pose->axis[1][k]=wrist[k]-elbow[k];
    }
    for(int i=0;i<2;i++) {
        if(!norm(pose->axis[i],3))return 0;
        cross3(hinge,pose->axis[i],pose->up[i]);
        norm(pose->up[i],3);
    }

    /* Express the controller's swing in the forearm tangent plane. Undo
     * that swing on its up axis to isolate pronation from wrist flexion. */
    float *fore=pose->axis[1],*up=pose->up[1],forward[3],palm[3];
    for(int k=0;k<3;k++) {forward[k]=-grip[1][k];palm[k]=-grip[2][k];}
    float x=dot3(forward,up),y=dot3(forward,hinge),z=dot3(forward,fore);
    float radius=sqrtf(x*x+y*y),bend=arc(radius,z);
    if(radius>.0001f) {x/=radius;y/=radius;}
    else {x=1;y=0;}
    float lift[3],flat[3];
    for(int k=0;k<3;k++)lift[k]=x*up[k]+y*hinge[k];
    float along=dot3(palm,lift),depth=dot3(palm,fore);
    for(int k=0;k<3;k++)flat[k]=palm[k]+((z-1)*along-radius*depth)*lift[k];
    float roll=arc(dot3(flat,hinge),dot3(flat,up));
    float swing[2]={x*fminf(bend,1.22f),y*fminf(bend,1.22f)};
    float measured=roll;
    if(state->valid) {
        float step=clamp(dt,0,.05f)*12;
        /* One wrist read either side of the roll's +-pi seam: unwrap it next to
         * the last reading, and only 40 degrees past the seam (further than a
         * wrist turns) take the short way round. Grip jitter at the seam then
         * never sends the forearm from one twist limit to the other. */
        roll=state->measured+remainderf(roll-state->measured,6.28318531f);
        if(fabsf(roll)>3.14159265f+.7f)roll-=copysignf(6.28318531f,roll);
        measured=roll;
        roll=state->roll+clamp(clamp(roll,-2,2)-state->roll,-step,step);
        float dx=swing[0]-state->swing[0],dy=swing[1]-state->swing[1];
        float scale=fminf(1,step/fmaxf(.00001f,sqrtf(dx*dx+dy*dy)));
        swing[0]=state->swing[0]+dx*scale;
        swing[1]=state->swing[1]+dy*scale;
    }
    state->valid=1;
    memcpy(state->direction,dir,sizeof(dir));
    memcpy(state->pole,pole,sizeof(old));
    memcpy(state->swing,swing,sizeof(swing));
    state->measured=measured;
    state->roll=clamp(roll,-2,2);
    if(armed) {
        /* This frame also drives the barrel. Preserve exact captured aim. */
        memcpy(pose->forward,forward,sizeof(forward));
        memcpy(pose->palmUp,palm,sizeof(palm));
    } else {
        bend=sqrtf(swing[0]*swing[0]+swing[1]*swing[1]);
        x=bend>.00001f?swing[0]/bend:1;
        y=bend>.00001f?swing[1]/bend:0;
        float c=cosf(bend),s=sinf(bend),a=cosf(state->roll),b=sinf(state->roll);
        for(int k=0;k<3;k++) {
            lift[k]=x*up[k]+y*hinge[k];
            pose->forward[k]=c*fore[k]+s*lift[k];
            pose->palmUp[k]=a*up[k]+b*hinge[k]+(a*x+b*y)*((c-1)*lift[k]-s*fore[k]);
        }
    }
    /* Limit humeral twist to 14 degrees and forearm roll to 86 degrees.
     * The remaining 29 degrees at maximum roll are carried by the hand. */
    float lateral[3];
    memcpy(lateral,hinge,sizeof(lateral));
    turn(pose->up[0],lateral,.12f*state->roll);
    turn(pose->up[1],hinge,.75f*state->roll);
    return 1;
}

uint8_t gevrPosePackGesture(float grip,float trigger) {
    float g=isfinite(grip)?clamp(grip,0.0f,1.0f):0.0f;
    float tr=isfinite(trigger)?clamp(trigger,0.0f,1.0f):0.0f;
    unsigned gi=(unsigned)(g*15.0f+0.5f)&0x0Fu;
    unsigned ti=(unsigned)(tr*15.0f+0.5f)&0x0Fu;
    return (uint8_t)(gi|(ti<<4));
}
float gevrPoseGestureGrip(uint8_t packed) { return (float)(packed&0x0Fu)/15.0f; }
float gevrPoseGestureTrigger(uint8_t packed) { return (float)((packed>>4)&0x0Fu)/15.0f; }
float gevrAvatarChestTwist(const float left[3],const float right[3],float bodyYaw) {
    /* a body at yaw y has its right at (-cos y, 0, -sin y) (gevr_avatar.c's level frame) */
    float x=right[0]-left[0],z=right[2]-left[2];
    if(!isfinite(x) || !isfinite(z) || x*x+z*z<1e-6f)return 0;
    return angle(arc(-z,-x)*(180.0f/3.14159265358979323846f)-bodyYaw);
}

/* The scripted sweep's keys: the hand relative to the head (cm, torso axes),
 * the controller's aim turned left (yaw), raised (pitch) and rolled, degrees,
 * held for some seconds, then eased to the next key. */
static const struct SweepKey {float pos[3],yaw,pitch,roll,hold,move;} s_sweep[]={
    {{20,-30,-35},0,0,0,.5f,1.2f},      /* ready, ahead of the chest */
    {{26,-62,-8},0,-55,0,0,1.2f},       /* lowered to the side */
    {{22,-58,4},0,-80,90,0,1.2f},       /* at the hip, palm in */
    {{18,-50,18},0,-60,0,.3f,1.2f},     /* behind the hip */
    {{20,-30,-35},0,0,0,0,1.2f},
    {{-14,-38,-28},55,-10,0,0,1.2f},    /* across the body, low */
    {{-12,-12,-26},45,25,0,.3f,1.2f},   /* across the chest */
    {{20,-30,-35},0,0,0,0,2.0f},
    {{20,-30,-35},0,0,180,.3f,2.0f},    /* the wrist rolled half a turn */
    {{20,-30,-35},0,0,-180,.3f,2.0f},   /* and half a turn the other way */
    {{20,-30,-35},0,0,0,0,1.2f},
    {{14,22,-10},0,80,0,.3f,1.2f},      /* above the head */
    {{10,10,12},0,60,0,.3f,1.2f},       /* behind the head */
};
float gevrPoseTestSweep(float t,int right,float hand[3],float grip[3][3]) {
    const int n=(int)(sizeof(s_sweep)/sizeof(*s_sweep));
    float length=0;
    for(int i=0;i<n;i++)length+=s_sweep[i].hold+s_sweep[i].move;
    t=fmodf(fmaxf(t,0),length);
    int i=0;float u=0;
    for(;i<n;i++) {
        if(t<s_sweep[i].hold) {u=0;break;}
        t-=s_sweep[i].hold;
        if(t<s_sweep[i].move) {u=t/s_sweep[i].move;break;}
        t-=s_sweep[i].move;
    }
    if(i>=n) {i=n-1;u=1;}
    const struct SweepKey *a=&s_sweep[i],*b=&s_sweep[(i+1)%n];
    float s=u*u*(3-2*u),mirror=right?1.f:-1.f;
    for(int k=0;k<3;k++)hand[k]=a->pos[k]+(b->pos[k]-a->pos[k])*s;
    hand[0]*=mirror;
    float rad=3.14159265f/180;
    float yaw=mirror*(a->yaw+(b->yaw-a->yaw)*s)*rad,pitch=(a->pitch+(b->pitch-a->pitch)*s)*rad;
    float roll=mirror*(a->roll+(b->roll-a->roll)*s)*rad;
    /* the controller's +X right, +Y back, +Z down (gevr_avatar.c capture), rolled
     * about its aim (-Z), raised about +X, turned about +Y */
    static const float rest[3][3]={{1,0,0},{0,0,1},{0,-1,0}};
    for(int r=0;r<3;r++) {
        float v[3],w[3];
        float c=cosf(roll),sn=sinf(roll);
        v[0]=c*rest[r][0]-sn*rest[r][1];v[1]=sn*rest[r][0]+c*rest[r][1];v[2]=rest[r][2];
        c=cosf(pitch);sn=sinf(pitch);
        w[0]=v[0];w[1]=v[1]*c-v[2]*sn;w[2]=v[1]*sn+v[2]*c;
        c=cosf(yaw);sn=sinf(yaw);
        grip[r][0]=w[0]*c+w[2]*sn;grip[r][1]=w[1];grip[r][2]=-w[0]*sn+w[2]*c;
    }
    return length;
}
