#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "net/net_protocol.h"

void sysLogPrintf(s32 level,const char *fmt,...) {(void)level;(void)fmt;}
static void near(float a,float b) {assert(isfinite(a)&&isfinite(b)&&fabsf(a-b)<.002f);}
static float distance(const float *a,const float *b) {float d=0;for(int k=0;k<3;k++)d+=(a[k]-b[k])*(a[k]-b[k]);return sqrtf(d);}
static GevrAvatarPose identity(void) {
    GevrAvatarPose p={0};p.flags=7;p.head.q[3]=p.hand[0].q[3]=p.hand[1].q[3]=1;
    p.hand[0].pos[0]=20;p.hand[1].pos[0]=-20;return p;
}
static void arms(void) {
    float shoulder[3]={10,100,30},pole[3]={1,-1,-.3f},prev[3]={0,-1,0},el[3],wr[3];
    const float targets[][3]={{30,70,50},{10,100,30},{10000,100,30},{-10000,100,30},{10,90,30},{10,100,30.00001f}};
    for(unsigned i=0;i<sizeof(targets)/sizeof(*targets);i++)for(int side=0;side<2;side++) {
        pole[0]=side?1:-1;
        assert(gevrArmSolve(shoulder,targets[i],30,25,pole,prev,el,wr));
        near(distance(shoulder,el),30);near(distance(el,wr),25);
        if(i==0)near(distance(wr,targets[i]),0);
    }
    float equal[3]={0,0,0},parallel[3]={0,-1,0};
    assert(gevrArmSolve(equal,equal,30,30,parallel,parallel,el,wr));
    near(distance(equal,el),30);near(distance(el,wr),30);
    assert(!gevrArmSolve(equal,equal,0,30,pole,prev,el,wr));
    equal[0]=NAN;assert(!gevrArmSolve(equal,equal,30,30,pole,prev,el,wr));
    /* Reach sweep across the body: finite results and fixed segment lengths. */
    for(int i=0;i<5000;i++) {
        float t=i*.013f,target[3]={10+60*sinf(t),100+60*cosf(t*2),30+60*sinf(t*3)};
        assert(gevrArmSolve(shoulder,target,30,25,pole,prev,el,wr));
        near(distance(shoulder,el),30);near(distance(el,wr),25);
    }
}
static float dotArm(const float a[3],const float b[3]) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
static void frame(const float axis[3],const float up[3]) {
    near(dotArm(axis,axis),1);near(dotArm(up,up),1);near(dotArm(axis,up),0);
}
static void gestures(void) {
    /* Torso-local right-hand path, mirrored below. Include both the old
     * fixed pole and a near-parallel reach behind the hip. */
    static const float path[][3]={
        {0,0,-47},{-15,12,-34},{-35,-8,-21},{-15,-24,-22}, /* point, ADS, support, reload */
        {0,-47,0},{16,-36,18},{14,-36,27},{5,-28,32}, /* holster and behind */
        {20,-15,-12},{22,20,-16},{0,49,0},{-15,42,-6},{15,42,-6},{-15,42,-6}
    };
    for(int side=0;side<2;side++) {
        GevrArmState state={0};
        GevrArmPose arm,prev;
        float sign=side?1:-1,prior[3];
        for(unsigned j=1;j<sizeof(path)/sizeof(*path);j++)for(int i=0;i<=100;i++) {
            float reach[3],t=i*.01f;
            for(int k=0;k<3;k++)reach[k]=path[j-1][k]*(1-t)+path[j][k]*t;
            reach[0]*=sign;
            float roll=3.14f*sinf((100*j+i)*.018f),c=cosf(roll),s=sinf(roll);
            float grip[3][3]={{c,s,0},{0,0,1},{s,-c,0}};
            int armed=j<4;
            assert(gevrArmTrack(reach,30,25,side,grip,armed,1.f/90,&state,&arm));
            for(int b=0;b<2;b++)frame(arm.axis[b],arm.up[b]);
            frame(arm.forward,arm.palmUp);
            for(int k=0;k<3;k++) {
                near(30*arm.axis[0][k]+25*arm.axis[1][k],reach[k]);
                if(armed) {near(arm.forward[k],-grip[1][k]);near(arm.palmUp[k],-grip[2][k]);}
            }
            if(!armed)assert(dotArm(arm.forward,arm.axis[1])>.34f);
            if(j==1 && !i) {
                assert(sign*arm.axis[0][0]>0 && arm.axis[0][1]<-.35f);
            } else {
                assert(dotArm(prior,state.pole)>.98f);
                for(int b=0;b<2;b++) {
                    assert(dotArm(prev.axis[b],arm.axis[b])>.98f);
                    assert(dotArm(prev.up[b],arm.up[b])>.95f);
                }
            }
            if(j==10 && i==100)assert(sign*arm.axis[0][0]>.2f);
            memcpy(prior,state.pole,sizeof(prior));prev=arm;
        }
    }
}
static void rollLimits(void) {
    float reach[3]={0,0,-10000},grip[3][3]={{1,0,0},{0,0,1},{0,-1,0}};
    GevrArmState state={0};
    GevrArmPose arm;
    assert(gevrArmTrack(reach,30,25,1,grip,0,.01f,&state,&arm));
    near(-30*arm.axis[0][2]-25*arm.axis[1][2],54.9945f);
    /* Rotate through the seam repeatedly. Compare to the untwisted hinge
     * instead of only checking that the solver's internal roll was clamped. */
    float prior=0;
    for(int i=0;i<600;i++) {
        float angle=i*.025f;
        grip[0][0]=cosf(angle);grip[0][1]=sinf(angle);
        grip[2][0]=sinf(angle);grip[2][1]=-cosf(angle);
        assert(gevrArmTrack(reach,30,25,1,grip,0,.01f,&state,&arm));
        float hinge[3]={-state.pole[1],state.pole[0],0};
        float upper=dotArm(hinge,arm.up[0]),lower=dotArm(hinge,arm.up[1]);
        assert(fabsf(upper)<.239f && fabsf(lower)<.998f);
        assert(fabsf(lower-prior)<.1f || !i);
        prior=lower;
    }
    GevrArmPose extended=arm;
    float zero[3]={0};
    assert(gevrArmTrack(zero,30,25,1,grip,0,.01f,&state,&arm));
    near(dotArm(arm.axis[0],arm.axis[1]),-.8660254f);
    near(state.direction[2],-1);
    assert(dotArm(extended.axis[0],arm.axis[0])>0);
    for(int i=0;i<100;i++) {
        GevrArmPose previous=arm;
        float jitter[3]={0,0,(i&1)?.01f:-.01f};
        assert(gevrArmTrack(jitter,30,25,1,grip,0,.01f,&state,&arm));
        assert(dotArm(previous.axis[0],arm.axis[0])>.999f);
    }
}
/* The angle between two rotations (rows are their axes). */
static float turned(const float a[3][3],const float b[3][3]) {
    float trace=0;for(int i=0;i<3;i++)trace+=dotArm(a[i],b[i]);
    return acos(fmax(-1,fmin(1,(trace-1)*.5)));
}
static void boneRows(const float axis[3],const float up[3],float out[3][3]) {
    memcpy(out[0],axis,3*sizeof(float));memcpy(out[1],up,3*sizeof(float));
    out[2][0]=axis[1]*up[2]-axis[2]*up[1];out[2][1]=axis[2]*up[0]-axis[0]*up[2];out[2][2]=axis[0]*up[1]-axis[1]*up[0];
}
/* The scripted sweep (gevrPoseTestSweep, the fake avatar's GEVR_TEST_FAKE_AVATAR_SWEEP)
 * at the game's 60 Hz: hands lowering to the sides, hips and behind them, crossing,
 * the wrist rolled half a turn each way, above and behind the head, all smooth.
 * Neither the elbow nor either bone's twist may move much more in a frame than
 * the tracked hand did: an elbow swinging round on its own, or a forearm flipping
 * from one twist limit to the other, is the #423 spinning (PC watching the Quest,
 * 2026-12-19). Built twice by test_avatar.py: with libm and with the game's own
 * atan2f/acosf (0..2pi), which replace libm's in the linked game. */
static void sweep(void) {
    const float upper=30,lower=25,dt=1.f/60;
    float length=gevrPoseTestSweep(0,1,(float[3]){0},(float[3][3]){{0}});
    assert(length>15 && length<40);
    for(int armed=0;armed<2;armed++)for(int side=0;side<2;side++) {
        GevrArmState state={0};GevrArmPose arm;
        float shoulder[3]={side?17.f:-17.f,-24,4};
        float prevReach[3],prevGrip[3][3],prevElbow[3],prevBone[2][3][3];
        float worst=-1,worstAt=0,worstIn=0,worstOut=0,most[3]={0};
        int frames=(int)(2*length/dt); /* twice round: the loop's seam is smooth too */
        for(int f=0;f<=frames;f++) {
            float hand[3],grip[3][3],reach[3],elbow[3],bone[2][3][3];
            gevrPoseTestSweep(f*dt,side,hand,grip);
            for(int k=0;k<3;k++)reach[k]=hand[k]+grip[1][k]*4-shoulder[k];
            assert(gevrArmTrack(reach,upper,lower,side,grip,armed,dt,&state,&arm));
            for(int k=0;k<3;k++)elbow[k]=upper*arm.axis[0][k];
            for(int b=0;b<2;b++) {frame(arm.axis[b],arm.up[b]);boneRows(arm.axis[b],arm.up[b],bone[b]);}
            if(f) {
                /* the hand's motion this frame as an angle: its travel over the arm's
                 * length plus the controller's turn */
                float in=distance(prevReach,reach)/(upper+lower)+turned(prevGrip,grip);
                float out[3]={distance(prevElbow,elbow)/upper,turned(prevBone[0],bone[0]),turned(prevBone[1],bone[1])};
                for(int j=0;j<3;j++) {
                    if(out[j]>most[j])most[j]=out[j];
                    /* three times the hand's motion, plus a degree a frame for
                     * the pole and roll easing */
                    float excess=out[j]-(3*in+.0175f);
                    if(excess>worst) {worst=excess;worstAt=f*dt;worstIn=in;worstOut=out[j];}
                }
            }
            memcpy(prevReach,reach,sizeof(reach));memcpy(prevGrip,grip,sizeof(grip));
            memcpy(prevElbow,elbow,sizeof(elbow));memcpy(prevBone,bone,sizeof(bone));
        }
        printf("avatar sweep: %s %s arm, most a frame: elbow %.4f, upper twist %.4f, forearm %.4f rad; closest to the limit %+.4f at %.2f s (hand %.4f, arm %.4f)\n",
               armed?"armed":"empty",side?"right":"left",most[0],most[1],most[2],worst,worstAt,worstIn,worstOut);
        fflush(stdout);
        assert(worst<=0);
    }
}
static void rotations(void) {
    for(int i=0;i<500;i++) {
        float q[4]={sinf(i*.1f),cosf(i*.2f),sinf(i*.3f),cosf(i*.4f)},m[3][3],q2[4],n[3][3];
        float d=0;for(int k=0;k<4;k++)d+=q[k]*q[k];for(int k=0;k<4;k++)q[k]/=sqrtf(d);
        gevrPoseQuatMatrix(q,m);gevrPoseMatrixQuat(m,q2);gevrPoseQuatMatrix(q2,n);
        for(int r=0;r<3;r++)for(int k=0;k<3;k++)near(m[r][k],n[r][k]);
        for(int k=0;k<4;k++)q2[k]=-q[k];
        gevrPoseQuatLerp(q,q2,.5f,q2);gevrPoseQuatMatrix(q2,n);
        for(int r=0;r<3;r++)for(int k=0;k<3;k++)near(m[r][k],n[r][k]);
    }
}
static void protocol(void) {
    uint8_t raw[NET_PLAYER_STATE_BUF];struct netbuf b={.data=raw,.size=sizeof(raw)};
    struct netplayermove m={0},r={0};m.avatar=identity();m.tick=123;m.epoch=123456;m.life_id=8;
    m.avatar.flags|=GEVR_POSE_LEFT_HANDED;m.avatar.head.pos[1]=25;m.avatar.hand[0].q[2]=.6f;m.avatar.hand[0].q[3]=.8f;
    m.avatar.body_yaw=-179;m.aimdir.z=1;m.weaponnum=4;
    m.avatar.hand_gesture[0]=gevrPosePackGesture(1.0f,0.2f);
    m.avatar.hand_gesture[1]=gevrPosePackGesture(0.4f,0.8f);
    /* The real 8-byte transport header plus the real serializer: NET_PLAYER_STATE_BYTES, which
     * net_core.c's send buffer holds with headroom (_Static_assert there, checked below too). */
    netbufStartWrite(&b);netbufWriteU32(&b,GEVR_NET_MAGIC);netbufWriteU16(&b,GEVR_NET_VERSION);
    netbufWriteU8(&b,NET_MSG_PLAYER_STATE);netbufWriteU8(&b,3);netbufWritePlayerMove(&b,&m);
    assert(!b.error && b.wp==NET_PLAYER_STATE_BYTES);unsigned total=b.wp;
    assert(NET_PLAYER_STATE_BYTES+128<=NET_PLAYER_STATE_BUF);
    netbufStartReadData(&b,raw+8,total-8);netbufReadPlayerMove(&b,&r);
    assert(!b.error && !netbufReadLeft(&b));assert(r.avatar.flags==15 && r.tick==123 && r.life_id==8);
    assert(r.avatar.hand_gesture[0]==m.avatar.hand_gesture[0] && r.avatar.hand_gesture[1]==m.avatar.hand_gesture[1]);
    near(r.avatar.head.pos[1],25);near(r.avatar.hand[0].q[2],.6f);near(r.avatar.hand[1].pos[0],-20);
    for(unsigned size=0;size<total-8;size++) {
        netbufStartReadData(&b,raw+8,size);netbufReadPlayerMove(&b,&r);assert(b.error);
    }
    m.avatar.hand[1].q[0]=NAN;
    b.data=raw;b.size=sizeof(raw);netbufStartWrite(&b);netbufWritePlayerMove(&b,&m);
    netbufStartReadData(&b,raw,b.wp);netbufReadPlayerMove(&b,&r);assert(b.error);
    GevrAvatarPose p=identity();p.flags=0;assert(gevrPoseValidate(&p)); /* bots/flat */
    p=identity();p.hand[0].pos[0]=1000;assert(!gevrPoseValidate(&p));
    p=identity();memset(p.head.q,0,sizeof(p.head.q));assert(!gevrPoseValidate(&p));
    p=identity();p.flags=16;assert(!gevrPoseValidate(&p));
    p=identity();p.flags=2;assert(!gevrPoseValidate(&p));
}
static void history(void) {
    GevrPoseHistory h={0};GevrAvatarPose p=identity(),out;float anchor[3]={0},w[3];
    p.body_yaw=179;p.hand_gesture[0]=gevrPosePackGesture(0.0f,0.0f);p.hand_gesture[1]=gevrPosePackGesture(1.0f,0.0f);
    gevrPosePush(&h,&p,anchor,1,1,1000000);
    p.hand[0].pos[0]=40;p.body_yaw=-179;p.hand_gesture[0]=gevrPosePackGesture(1.0f,1.0f);p.hand_gesture[1]=gevrPosePackGesture(0.0f,1.0f);
    gevrPosePush(&h,&p,anchor,1,1,1100000);
    assert(gevrPoseSample(&h,1125000,&out,w));near(out.hand[0].pos[0],30);near(fabsf(out.body_yaw),180);
    assert(fabsf(gevrPoseGestureGrip(out.hand_gesture[0])-0.5f)<0.08f && fabsf(gevrPoseGestureTrigger(out.hand_gesture[0])-0.5f)<0.08f);
    assert(fabsf(gevrPoseGestureGrip(out.hand_gesture[1])-0.5f)<0.08f && fabsf(gevrPoseGestureTrigger(out.hand_gesture[1])-0.5f)<0.08f);
    /* One lost controller fades independently while the other keeps tracking. */
    p.flags=GEVR_POSE_HEAD|GEVR_POSE_LEFT;
    gevrPosePush(&h,&p,anchor,1,1,1250000);
    assert(gevrPoseSample(&h,1300000,&out,w));near(w[1],.5f);near(w[2],1);
    assert(!gevrPoseSample(&h,1750000,&out,w));
    {
        /* the connection pauses 200 ms: the tracked hand is held where it was; the next packet
         * glides it to its new place, no more than a third of the way in any frame (it was
         * three quarters in one, after sinking half way to the body's own animation) */
        GevrPoseHistory s={0};GevrAvatarPose q=identity();float a2[3]={0},v[3],last=0;
        q.flags=GEVR_POSE_HEAD|GEVR_POSE_LEFT|GEVR_POSE_RIGHT;
        q.hand[0].pos[0]=10;
        for(int i=0;i<4;i++)gevrPosePush(&s,&q,a2,1,1,1000000+i*16667);
        const uint64_t stop=1000000+3*16667;
        for(uint64_t at2=stop;at2<stop+200000;at2+=16667) {
            assert(gevrPoseSample(&s,at2,&out,v));near(v[0],1);near(v[1],1);near(v[2],1);near(out.hand[0].pos[0],10);
        }
        last=10;q.hand[0].pos[0]=40;gevrPosePush(&s,&q,a2,1,1,stop+200000);
        for(int i=0;i<=4;i++) {
            assert(gevrPoseSample(&s,stop+200000+i*16667,&out,v));near(v[1],1);
            assert(out.hand[0].pos[0]>=last-1e-3f && out.hand[0].pos[0]-last<=30.0f/3+.1f);last=out.hand[0].pos[0];
        }
        near(last,40);
        /* 400 ms: let go of half way, and taken up again as gently, from there */
        assert(gevrPoseSample(&s,stop+600000,&out,v));near(v[1],.5f);
        gevrPosePush(&s,&q,a2,1,1,stop+600000);
        assert(gevrPoseSample(&s,stop+600000,&out,v));near(v[1],.5f);
        assert(gevrPoseSample(&s,stop+625000,&out,v));near(v[1],.75f);
        assert(gevrPoseSample(&s,stop+650000,&out,v));near(v[1],1);
        /* gone for good: the arm is the animation's */
        assert(!gevrPoseSample(&s,stop+1100000,&out,v));
    }
    /* Death/respawn/round/teleport don't interpolate through an old pose. */
    gevrPosePush(&h,&p,anchor,1,2,1650000);assert(h.count==1);
    gevrPosePush(&h,&p,anchor,2,2,1660000);assert(h.count==1);
    anchor[0]=300;gevrPosePush(&h,&p,anchor,2,2,1670000);assert(h.count==1);
    p.flags|=GEVR_POSE_LEFT_HANDED;gevrPosePush(&h,&p,anchor,2,2,1680000);assert(h.count==1);
    for(int i=0;i<30;i++)gevrPosePush(&h,&p,anchor,2,2,1690000+i*16000);
    assert(h.count==GEVR_POSE_HISTORY);
    gevrPosePush(&h,&p,anchor,2,2,h.time[h.count-1]);assert(h.count==GEVR_POSE_HISTORY);
    /* An untracked start carries no yaw: neither a NaN nor a 0 reaches the torso. */
    GevrPoseHistory fresh={0};GevrAvatarPose flat={0};
    flat.body_yaw=NAN;flat.head.pos[0]=NAN;assert(gevrPoseValidate(&flat) && flat.body_yaw==0 && flat.head.pos[0]==0);
    flat.body_yaw=NAN;gevrPosePush(&fresh,&flat,anchor,3,1,2000000);
    p=identity();p.body_yaw=90;gevrPosePush(&fresh,&p,anchor,3,1,2040000);
    assert(gevrPoseSample(&fresh,2070000,&out,w));near(out.body_yaw,90);
}
static void chestTwist(void) {
    /* a body at yaw y has its right at (-cos y, 0, -sin y): yaw 0 faces +Z, right is -X */
    const float l0[3]={20,0,0},r0[3]={-20,5,0},l90[3]={0,0,20},r90[3]={0,0,-20},up[3]={0,40,0};
    assert(fabsf(gevrAvatarChestTwist(l0,r0,0))<1e-4f);
    assert(fabsf(gevrAvatarChestTwist(l90,r90,90))<1e-4f);
    assert(fabsf(gevrAvatarChestTwist(l90,r90,0)-90)<1e-3f);
    assert(fabsf(gevrAvatarChestTwist(l0,r0,350)-10)<1e-3f);
    assert(fabsf(fabsf(gevrAvatarChestTwist(r0,l0,0))-180)<1e-3f);
    assert(gevrAvatarChestTwist(l0,l0,0)==0 && gevrAvatarChestTwist(l0,(float[3]){20,40,0},0)==0 && up[1]>0);
}
int main(void) {chestTwist();arms();gestures();sweep();rollLimits();rotations();protocol();history();puts("avatar: solver, rotations, protocol, interpolation/reset checks passed");return 0;}
