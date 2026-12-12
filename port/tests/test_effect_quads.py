"""Effects between ticks (explosion.c gevrEffectQuadBegin, docs/high-refresh.md),
the production helper run natively: interpolating, a flare, puff or spark quad is
drawn under a matrix of its own (one from the frame's pool), tagged, its corners
at a fixed radius round its centre; not interpolating (high refresh off, 60 Hz,
a server) it is drawn exactly as the game built it and takes no matrix, so heavy
fire cannot run the pool out for a feature that is off (review of PR #394)."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from gevr_testcc import host_libc

ROOT = Path(__file__).resolve().parents[2]


def extract(source, name):
    a = source.index(name + '(')
    a = source.rindex('\n', 0, a) + 1
    b = source.index('{', a)
    depth, e = 1, b + 1
    while depth:
        depth += (source[e] == '{') - (source[e] == '}')
        e += 1
    return source[a:e]


src = (ROOT / 'src/game/explosion.c').read_text(encoding='utf-8')
statics = src[src.index('#define GEVR_FX_RADIUS'):src.index('typedef char gevr_flares_fit')]
prelude = r'''
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include <ultra64.h>
#include <bondtypes.h>
#include "gevr_interp.h"
#define MAX_FLYING_PARTICLES 200
static int enabled, matrices, levelScaleOff;
static Mtx pool[8];
int gevrInterpEnabled(void){return enabled;}
Mtx *dynAllocateMatrix(void){return &pool[matrices++];}
void matrix_4x4_set_identity(Mtxf *m){memset(m,0,sizeof(*m));m->m[0][0]=m->m[1][1]=m->m[2][2]=m->m[3][3]=1;}
void matrix_4x4_7F058C64(void){levelScaleOff++;}
void matrix_4x4_7F058C88(void){levelScaleOff--;}
void matrix_4x4_f32_to_s32(f32 (*in)[4], s32 (*out)[4]){(void)in;(void)out;assert(levelScaleOff==1);}
uintptr_t osVirtualToPhysical(void *p){return (uintptr_t)p;}
'''
main = r'''
static void quad(Vtx *v){
    const short c[4][3]={{100,50,-20},{140,50,-20},{140,90,-20},{100,90,-20}};
    memset(v,0,sizeof(Vtx)*4);
    for(int i=0;i<4;i++)for(int k=0;k<3;k++)v[i].v.ob[k]=c[i][k];
}
int main(void){
    Gfx dl[16],*g;Vtx v[4],orig[4];
    /* off: as the game built it, nothing taken, nothing written */
    enabled=0;quad(v);memcpy(orig,v,sizeof(v));
    g=gevrEffectQuadBegin(dl,v,GEVR_INTERP_SPARK_BASE+3,1);
    g=gevrEffectQuadEnd(g,GEVR_INTERP_SPARK_BASE+3);
    assert(g==dl && matrices==0 && memcmp(v,orig,sizeof(v))==0);
    /* on: a tag, the fresh mark, a matrix pushed, the corners round the centre; then popped and closed */
    enabled=1;quad(v);
    g=gevrEffectQuadBegin(dl,v,GEVR_INTERP_SPARK_BASE+3,1);
    assert(matrices==1 && g==dl+3);
    assert(dl[0].words.w1==GEVR_INTERP_TAG_EFFECT(GEVR_INTERP_SPARK_BASE+3) && dl[1].words.w1==GEVR_INTERP_TAG_FRESH);
    for(int i=0;i<4;i++){
        const double r=sqrt((double)v[i].v.ob[0]*v[i].v.ob[0]+(double)v[i].v.ob[1]*v[i].v.ob[1]+(double)v[i].v.ob[2]*v[i].v.ob[2]);
        assert(fabs(r-4096.0)<1.0);
    }
    g=gevrEffectQuadEnd(g,GEVR_INTERP_SPARK_BASE+3);
    assert(g==dl+5 && dl[4].words.w1==GEVR_INTERP_TAG_NONE);
    /* no part (tag 0): as the game built it */
    quad(v);g=gevrEffectQuadBegin(dl,v,0,0);g=gevrEffectQuadEnd(g,0);
    assert(g==dl && matrices==1);
    puts("PASS: effect quads take a matrix and move only while interpolating; as built otherwise");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='gevr-effect-quads-') as temp:
    f, exe = Path(temp) / 'test.c', Path(temp) / 'test.exe'
    f.write_text(prelude + statics + extract(src, 'Gfx *gevrEffectQuadBegin') + '\n'
                 + extract(src, 'Gfx *gevrEffectQuadEnd') + main, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'cc', '-std=gnu11', '-O2', '-fms-extensions', '-DPLATFORM_64BIT=1',
                    '-D_LANGUAGE_C', '-DGEVR', '-DVERSION_US', *host_libc(),
                    *['-I' + str(ROOT / x) for x in ['.', 'include', 'src', 'src/game', 'port/include']],
                    str(f), '-o', str(exe), '-lm'], check=True)
    subprocess.run([str(exe)], check=True)
