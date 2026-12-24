"""Visible front slots keep their item cues alongside hip reload guides."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


body = (ROOT / 'src/game/gevr_bodyslots.c').read_text()
video = (ROOT / 'src/fr.c').read_text()
fixture = r'''
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "gevr_bodyslot.h"
typedef int s32;typedef float f32;typedef uint32_t u32;typedef unsigned Gfx;
typedef struct {float m[4][4];} Mtxf;
typedef struct {int zbufferenabled,flags,PropType;union {u32 word;} envcolour;} ModelRenderData;
#define TRUE 1
#define FALSE 0
#define gDPNoOpTag(p,tag) ((void)(p))
#define gSPPerspNormalize(p,n) ((void)(p),(void)(n))
static int s_bodyLive=1,s_bodyFrameValid=1,VrBodySlotShow=1,g_gevrExtraPass;
static struct {struct {unsigned char r,g,b,a;} tileColor;} player;
static typeof(player) *g_CurrentPlayer=&player;
static struct {int slot;float ms;} s_bodyHand[2]={{-1,0},{-1,0}};
static f32 s_bodyCentre[GEVR_BODY_SLOTS][3],D_800364CC=1;
static int items[GEVR_BODY_SLOTS],visible=1,reload[2]={-1,-1},draws,roots,instances[4],drawn[4];
static Gfx *gevrReloadBeltDraw(Gfx*g){return g;}
/* gevr_modattach.c: a mod's models on the hands and the body (mod.attach): none here */
Gfx *gevrModAttachDrawBody(Gfx*g){return g;}
static int gevrBodyShownItem(int s,int*by){*by=-1;return items[s];}
static void gevrBodyToView(const float*p,float k,float*out){(void)k;for(int i=0;i<3;i++)out[i]=p[i];}
static int gevrBodyInView(const float*p){(void)p;return visible;}
static int gevrReloadBeltOffers(int ctrl){return reload[ctrl]>=0;}
static unsigned gevrBodyCategoryTint(int cat){(void)cat;return 0x80402000;}
static void gevrBodySlotRoot(int s,int item,Mtxf*m){(void)s;(void)item;(void)m;roots++;}
static int gevrBodyItemPosed(int item){return item==40;}
static int matrix_4x4_calc_depth_scale(float a,float b){(void)a;(void)b;return 1;}
static int viGetPerspNorm(void){return 1;}
static void matrix_4x4_7F058C64(void){}
static void matrix_4x4_7F058C88(void){}
// #441: each item's own model is asked for its floor shade (none on a model Bean draws)
static int shadeAsked=-1;
static void*gevrHeldGunHeader(int item){return (void*)(intptr_t)(1000+item);}
static u32 gevrPlayerFloorShade(const void*h){shadeAsked=(int)(intptr_t)h-1000;return 0x11223344;}
static Gfx*gevrHeldGunDrawPosed(int inst,int item,Mtxf*m,ModelRenderData*rd,Gfx*g){
    (void)m;assert(rd->zbufferenabled && rd->PropType==4);
    assert(shadeAsked==item && rd->envcolour.word==0x11223344);
    assert(draws<4 && inst>=0 && inst<4);instances[draws]=inst;drawn[draws++]=item;return g+1;
}
static int g_gevrStereo,g_ViShakeIntensity,g_ViShakeTimer;
enum {ITEM_WATCHLASER=23,ITEM_WATCHMAGNETATTRACT=60};
#define GEVR_ITEM_AS(i) (i)
/* PRODUCTION */
int main(void){
    Gfx commands[64];
    for(int s=0;s<GEVR_BODY_SLOTS;s++)items[s]=10+s;
    // Both shoulders have items, but front cues use exactly four model instances.
    gevrBodySlotsDraw(commands);
    assert(draws==4 && roots==4);
    assert(drawn[0]==10 && drawn[1]==11 && drawn[2]==14 && drawn[3]==15);
    for(int i=0;i<4;i++)assert(instances[i]==i);
    draws=roots=0;reload[0]=reload[1]=1;
    gevrBodySlotsDraw(commands);
    assert(draws==2 && roots==2 && drawn[0]==14 && drawn[1]==15);
    draws=roots=0;visible=0;
    gevrBodySlotsDraw(commands);assert(!draws && !roots);
    visible=1;VrBodySlotShow=0;gevrBodySlotsDraw(commands);assert(!draws);
    VrBodySlotShow=1;g_gevrExtraPass=1;gevrBodySlotsDraw(commands);assert(!draws);
    g_gevrExtraPass=0;items[GEVR_BS_CHEST]=items[GEVR_BS_BELT]=-1;
    gevrBodySlotsDraw(commands);assert(!draws);
    // The watch laser on the belt draws the watch alone, never its two-arm rig.
    items[GEVR_BS_BELT]=ITEM_WATCHLASER;draws=0;
    gevrBodySlotsDraw(commands);assert(draws==1 && drawn[0]==ITEM_WATCHMAGNETATTRACT);
    viShake(20);assert(g_ViShakeIntensity==14 && g_ViShakeTimer==10);
    g_gevrStereo=1;viShake(20);assert(!g_ViShakeIntensity && !g_ViShakeTimer);
    g_gevrStereo=0;viShake(-2);assert(!g_ViShakeIntensity);
    puts("PASS: chest/belt cues, the watch laser as the watch alone, four-instance bound, hip reload isolation, invisible/empty/disabled slots and VR screen-shake suppression");
}
'''
production = function(body, 'static s32 gevrBodySlotModel(') + '\n' + function(body, 'Gfx *gevrBodySlotsDraw(') + '\n' + function(video, 'void viShake(')
root_fixture = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include "gevr_bodyslot.h"
typedef int s32;typedef float f32;typedef struct {float m[4][4];} Mtxf;
enum {ITEM_KNIFE=2,ITEM_THROWKNIFE=3,ITEM_PP7=5,ITEM_WATCHMAGNETATTRACT=60,ITEM_MINE=40};
static GevrBodyFrame s_bodyFrame;static f32 s_bodyCentre[GEVR_BODY_SLOTS][3],D_800364CC=1;
static float VrGunOffX,VrGunOffY,VrGunOffZ;
static f32 gevrGunSizeNow(s32*s,s32*o){*s=*o=0;return 1;}
static void gevrBodyToView(const float*p,float k,float*out){for(int i=0;i<3;i++)out[i]=p[i]*k;}
static int posed;
static int gevrBodyItemPosed(int item){return posed && item==ITEM_MINE;}
static void gevrStereoItemPose(int item,Mtxf*m){(void)item;for(int i=0;i<3;i++)m->m[3][i]+=50;}
static const float model_mid[3]={10,-20,30};
static int gevrHeldGunCentre(int item,float c[3]){for(int i=0;i<3;i++)c[i]=model_mid[i];return item!=ITEM_PP7;}
/* PRODUCTION */
static float scale(int slot,int item){Mtxf m;gevrBodySlotRoot(slot,item,&m);
    return sqrtf(m.m[0][0]*m.m[0][0]+m.m[0][1]*m.m[0][1]+m.m[0][2]*m.m[0][2]);}
int main(void){
    for(int i=0;i<3;i++){s_bodyFrame.right[i]=i==0;s_bodyFrame.up[i]=i==1;s_bodyFrame.fwd[i]=i==2;}
    const float hip=scale(GEVR_BS_HIP_GUN,ITEM_PP7);
    assert(fabsf(hip-0.085f)<1e-6f && fabsf(scale(GEVR_BS_HIP_OFF,ITEM_PP7)-hip)<1e-6f);
    // Knives and thrown on the chest, gadgets on the belt: half size.
    assert(fabsf(scale(GEVR_BS_CHEST,ITEM_KNIFE)-hip/2)<1e-6f);
    assert(fabsf(scale(GEVR_BS_CHEST,ITEM_MINE)-hip/2)<1e-6f);
    assert(fabsf(scale(GEVR_BS_BELT,ITEM_MINE)-hip/2)<1e-6f);
    // The watch menu's watch model at the size of the watch on the arm.
    assert(fabsf(scale(GEVR_BS_BELT,ITEM_WATCHMAGNETATTRACT)-hip/10)<1e-6f);
    // Chest and belt: the model's own middle on the slot's centre, even with an
    // in-hand pose's offset; a hip keeps its grip placement.
    posed=1;
    for(int s=0;s<GEVR_BODY_SLOTS;s++)for(int i=0;i<3;i++)s_bodyCentre[s][i]=(float)(s+1)*(i+2);
    const int slots[]={GEVR_BS_CHEST,GEVR_BS_BELT,GEVR_BS_BELT};
    const int its[]={ITEM_KNIFE,ITEM_MINE,ITEM_WATCHMAGNETATTRACT};
    for(int t=0;t<3;t++){Mtxf m;gevrBodySlotRoot(slots[t],its[t],&m);
        for(int j=0;j<3;j++){float at=m.m[3][j];for(int i=0;i<3;i++)at+=model_mid[i]*m.m[i][j];
            assert(fabsf(at-s_bodyCentre[slots[t]][j])<1e-4f);}}
    Mtxf h;gevrBodySlotRoot(GEVR_BS_HIP_GUN,ITEM_KNIFE,&h);
    float at=h.m[3][2];for(int i=0;i<3;i++)at+=model_mid[i]*h.m[i][2];
    assert(fabsf(at-s_bodyCentre[GEVR_BS_HIP_GUN][2])>1);
    puts("PASS: hips full size, chest and belt half, the watch at the wrist's size; chest and belt models centred on their slots");
}
'''
with tempfile.TemporaryDirectory(prefix='gevr-slot-render-') as directory:
    temp = Path(directory)
    source, exe = temp / 'render.c', temp / 'render'
    source.write_text(fixture.replace('/* PRODUCTION */', production))
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-Wall', '-Werror',
                    '-DGEVR', '-I' + str(ROOT / 'port/include'), str(source),
                    str(ROOT / 'port/src/gevr_bodyslot.c'), '-lm', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    source, exe = temp / 'root.c', temp / 'root'
    source.write_text(root_fixture.replace('/* PRODUCTION */', function(body, 'static void gevrBodySlotRoot(')))
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O2', '-Wall', '-Werror',
                    '-DGEVR', '-I' + str(ROOT / 'port/include'), str(source), '-lm', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
