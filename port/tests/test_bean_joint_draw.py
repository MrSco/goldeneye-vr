"""Execute both production joint walkers and body-instance deduplication."""
from pathlib import Path
import os,shutil,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[2]
def extract(source,name,start=0):
 a=source.index(name+'(',start);a=source.rindex('\n',0,a)+1;b=source.index('{',a);depth=1;e=b+1
 while depth:
  depth+=(source[e]=='{')-(source[e]=='}');e+=1
 return source[a:e]
source=(ROOT/'src/game/objecthandler.c').read_text()
body_draw=extract((ROOT/'src/game/model.c').read_text(),'void modelDrawBeanBody')
pose=(ROOT/'port/src/gevr_bean_pose.inc.h').read_text()
helper=extract(pose,'gevrBeanWholeJointGdl')
prelude='''#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <assert.h>
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "gevr_interp.h"
#define return_null() return
static int bodyCalls[2],nativeCalls;
static Model models[2];static Gfx body[1];
void *gevrBeanWholeModelGdl(Model *model){bodyCalls[model-models]++;return body;}
static int fadeMarks,fadeAlpha[8];
void *gevrBeanFadeMark(void *gdl,int alpha){Gfx *g=gdl;if(fadeMarks<8)fadeAlpha[fadeMarks]=alpha;fadeMarks++;g->words.w0=0x6Du<<24;g->words.w1=alpha;return g+1;}
static int nodeMode,nodeApplied,nodeMarks[8],nodeMarkCount;
int gevrBeanNodeMode(void){return nodeMode;}
void *gevrBeanNodeMark(void *gdl,int on){Gfx *g=gdl;if(nodeMarkCount<8)nodeMarks[nodeMarkCount]=on;nodeMarkCount++;g->words.w0=0x68u<<24|on;g->words.w1=0;return g+1;}
void modelApplyRenderModeType3(ModelRenderData *d,int primary){assert(primary);nodeApplied++;}
uintptr_t osVirtualToPhysical(void *p){return (uintptr_t)p;}
#define osSyncPrintf printf
float getjointsize(Model *m,ModelNode *n){return 1;}
void sub_GAME_7F074534(ModelRenderData *d,Model *m,ModelNode *n){nativeCalls++;}
int gevrPullHeldGlow(Model *m,unsigned *fog){return 0;}
static int s_gevrPullNode;   /* model.c: VR_DEPTH_PULL_NEXT's node rule */
static const Mtxf *cappedPalette;   /* gevr_remote_arms.c: a remote VR player's body, floating arms (#423) */
static Mtxf capped[4];
const Mtxf *gevrRemoteArmsArmPalette(const Model *m){return m==models ? cappedPalette : NULL;}
'''
main='''int main(void){
 ModelFileHeader header={0};
#if defined(VERSION_US) || defined(VERSION_JP)
 header.isLoaded=1;
#endif
 models[0].obj=models[1].obj=&header;
 ModelNode nodes[4]={0};ModelHitEntry entries[4]={0};Gfx commands[64];
 for(int i=0;i<4;i++){
  nodes[i].Opcode=MODELNODE_OPCODE_HEADER;entries[i].rootnode=nodes+i;
  entries[i].model=models+(i==1);entries[i].next=i<3 ? entries+i+1:NULL;
 }
 for(int flags=1;flags<=3;flags++){
  ModelRenderData data={0};data.gdl=commands;data.flags=flags;
  bodyCalls[0]=bodyCalls[1]=nativeCalls=0;drawjointlist(&data,entries);
  assert(nativeCalls==4);
  assert(bodyCalls[0]==(flags&1) && bodyCalls[1]==(flags&1));
  /* each entry: its model's tag (frames between ticks, gevr_interp.h), then its segment 3 */
  assert(data.gdl-commands==4+4+2*(flags&1));
  int tags=0;
  for(Gfx *g=commands;g<data.gdl;g++){
   if((g->words.w1&0xFFFFE000u)!=(GEVR_INTERP_TAG_PREFIX|0x2000u))continue;
   tags++;
   assert((g+1)->words.w0>>24==(uint8_t)G_MOVEWORD);   /* the model's segment 3 next */
  }
  assert(tags==4 && commands[0].words.w1==GEVR_INTERP_TAG_MODEL(gevrInterpModelId(models)));
 }
 /* a fading chr (chrRenderProp: PropType 8, fade in env alpha): each Bean body
    bracketed by G_GEVR_BEAN_FADE, the fade then 255; an opaque one never */
 {
  ModelRenderData data={0};data.gdl=commands;data.flags=1;
  data.PropType=PROP_TYPE_EXPLOSION+1;data.envcolour.word=0x11223380;
  fadeMarks=0;bodyCalls[0]=bodyCalls[1]=nativeCalls=0;drawjointlist(&data,entries);
  assert(nativeCalls==4 && bodyCalls[0]==1 && bodyCalls[1]==1);
  assert(fadeMarks==4 && fadeAlpha[0]==0x80 && fadeAlpha[1]==255 && fadeAlpha[2]==0x80 && fadeAlpha[3]==255);
  assert(data.gdl-commands==4+4+2+4);
  data.gdl=commands;data.PropType=PROP_TYPE_VIEWER+1;fadeMarks=0;drawjointlist(&data,entries);
  assert(!fadeMarks);
 }
 /* node mode: each Bean body under the chr's own type-3 state, bracketed by
    G_GEVR_NODE_STATE ON/OFF; the fade is the node's, so no G_GEVR_BEAN_FADE */
 {
  ModelRenderData data={0};data.gdl=commands;data.flags=1;
  data.PropType=PROP_TYPE_EXPLOSION+1;data.envcolour.word=0x11223380;
  nodeMode=1;nodeApplied=nodeMarkCount=fadeMarks=0;bodyCalls[0]=bodyCalls[1]=nativeCalls=0;drawjointlist(&data,entries);
  assert(nativeCalls==4 && bodyCalls[0]==1 && bodyCalls[1]==1 && nodeApplied==2 && !fadeMarks);
  assert(nodeMarkCount==4 && nodeMarks[0]==1 && nodeMarks[1]==0 && nodeMarks[2]==1 && nodeMarks[3]==0);
  assert(data.gdl-commands==4+4+2+4);
  nodeMode=0;
 }
 /* floating arms (#423): every joint of the remote player's body still draws, its
    segment 3 the capped palette (arms closed into the shoulders, never cut off);
    the other model's joints keep their own matrices */
 {
  ModelRenderData data={0};data.gdl=commands;data.flags=1;
  cappedPalette=capped;bodyCalls[0]=bodyCalls[1]=nativeCalls=0;drawjointlist(&data,entries);
  assert(nativeCalls==4 && bodyCalls[0]==1 && bodyCalls[1]==1);
  int segments=0,cappedSegments=0;
  for(Gfx *g=commands;g<data.gdl;g++){
   if((g->words.w1&0xFFFFE000u)!=(GEVR_INTERP_TAG_PREFIX|0x2000u))continue;
   Gfx *s=g+1;assert(s->words.w0>>24==(uint8_t)G_MOVEWORD);
   segments++;cappedSegments+=s->words.w1==(uintptr_t)capped;
  }
  assert(segments==4 && cappedSegments==3);
  cappedPalette=NULL;
 }
 ModelRenderData data={0};data.gdl=commands;data.flags=1;data.unk18=1;
 bodyCalls[0]=bodyCalls[1]=nativeCalls=0;drawjointlist(&data,entries);
 assert(!nativeCalls && !bodyCalls[0] && !bodyCalls[1] && data.gdl==commands);
 puts("Production joint walker: interleaved instances, OPA/XLU gates, fading bodies and native visibility preserved");
}'''
with tempfile.TemporaryDirectory() as temp:
 p=Path(temp)
 for branch,start in [('US',0),('EU',source.index('#if defined(VERSION_EU)\nvoid drawjointlist('))]:
  f=p/'test.c';f.write_text(prelude+helper+body_draw+extract(source,'drawjointlist',start)+main)
  exe=p/'test.exe'
  subprocess.run([shutil.which('gcc') or 'cc','-std=c11','-O2','-fms-extensions','-DPLATFORM_64BIT=1','-D_LANGUAGE_C','-DGEVR','-DVERSION_'+branch,*['-I'+str(ROOT/x) for x in ['.','include','src','src/game','port/include']],str(f),'-o',str(exe)],check=True)
  subprocess.run([str(exe)],check=True)
