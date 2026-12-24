#include <algorithm>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cassert>
#include <cstdio>
#include <map>
#include "gfx_rendering_api.h"
using GLint=int; using GLuint=unsigned; using GLenum=unsigned;
using GLsizei=int; using GLboolean=bool; using GLfloat=float; using GLsizeiptr=long;
enum { GL_FALSE=0, GL_TRUE=1, GL_LEQUAL=2, GL_ONE=3, GL_ZERO=4,
    GL_VERTEX_ARRAY_BINDING=5, GL_DEPTH_FUNC, GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB,
    GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA, GL_POLYGON_OFFSET_FACTOR,
    GL_POLYGON_OFFSET_UNITS, GL_DEPTH_WRITEMASK, GL_DEPTH_TEST, GL_BLEND,
    GL_POLYGON_OFFSET_FILL, GL_ARRAY_BUFFER, GL_TEXTURE_2D, GL_TEXTURE0=100 };
struct ShaderProgram {
    GLuint opengl_program_id; bool is_mesh=false;
    GLint reprojLocation=20, scopeHeadPLocation=21, reprojVPLocation=22;
    bool used_textures[2]={true,true};
    GLint three_point_filter_locations[2]={30,31};
    /* gfx_opengl.cpp: Mixed Reality's diorama cutaway, set per draw by the replay */
    GLint mrClipOnLocation=40, mrOccCamLocation=41, mrOccBondLocation=42, mrRoofHeightLocation=43;
};
/* INSERT_DRAW_STRUCT */
static std::vector<GevrEyeDraw> s_eyeDraws;
struct GevrEyeMesh {GLuint vao; GfxMeshDrawParams params;};
static std::vector<GevrEyeMesh> s_eyeMeshes;
struct GevrEyeOptic {};
static std::vector<GevrEyeOptic> s_eyeOptics;
struct GevrVolRecordedBatch {};
static std::vector<GevrVolRecordedBatch> s_eyeVolBatches;
struct Framebuffer { bool invert_y = false; };
static Framebuffer framebuffers[1];
static int current_framebuffer = 0;
static bool s_flatRec = false, use_multiview = true, gVrFlatPass = false;
/* gfx_opengl.cpp: Mixed Reality state (off here: no diorama in these replays) */
static bool s_mrClipOn = false, s_mrRoomPass = false;
static int s_mrOccOn = 0;
static float s_mrOccCam[4], s_mrOccBond[4], s_mrRoofHeight = 2.5f;
static float s_eyeProj[16] = {};
static void gfx_opengl_diorama_room(ShaderProgram*, bool) {}   /* a flat screen's Diorama: its roofs' cut */
static void gevr_vol_draw_recorded(const GevrVolRecordedBatch*, const float*, const float*, bool, bool, const float*, bool, bool) {}
// gfx_opengl.cpp dynamic lights (#386): the replay puts back each draw's set and mask
struct GevrDlightSet;
static const GevrDlightSet* gevr_dl_set(int, uint32_t) { return nullptr; }
static void gevr_dl_apply(ShaderProgram*, const GevrDlightSet*, uint8_t) {}
#include "gevr_envdepth.h"   // the replay picks each draw's room-depth rule and margin (gevrEnvDepthPortalRule)
static void gevr_env_apply(ShaderProgram*, int, float = GEVR_ENVDEPTH_MARGIN) {}   // the house's room depth: none here
static bool s_drawElements,clip;
static GLuint boundVao; static int cull,vaoCalls,attribCalls;
static std::map<GLuint,std::vector<bool>> attributes;
static void glEnableVertexAttribArray(GLuint a) {attributes[boundVao].resize(16);attributes[boundVao][a]=true;attribCalls++;}
static void gevr_mesh_clip(bool b) {clip=b;}
static void gevr_mesh_cull(int v) {cull=v;}
static void gevr_mesh_uniforms(const ShaderProgram*,const GfxMeshDrawParams*,bool *bound) {*bound=true;}
static bool s_eyeReady=true, s_uniCacheValid=true;
static GLfloat s_eyeHeadP[2];
static ShaderProgram *s_curPrg;
static bool s_depthArgs[4], s_alphaArgs[2], current_depth_mask, s_isDecal, s_decalZ, s_opaqueDepthWrite;
static uint8_t gevrFadeDepthAlpha = 255;   /* gfx_opengl.cpp: VR_FADE_DEPTH */
static uint8_t s_portalMode;   /* gfx_opengl.cpp: a house breach's stencil mode, kept with each draw */
static bool s_issueGunDecal; /* gfx_opengl.cpp: a hand-held model's decal band */
static uint16_t s_depthZmode;
static float s_painterReach;   /* gfx_opengl.cpp: GEVR_ZMODE_PAINTER's push, kept with each draw */
struct GevrPainterReachKeep { float live = s_painterReach; ~GevrPainterReachKeep() { s_painterReach = live; } };
static GLint s_curViewport[4],s_curScissor[4];
static GLuint opengl_vao=7,opengl_vbo=9,s_boundTex[2]={777,888};
/* gfx_opengl.cpp: the mapped ring here, so replays draw from fast3d's own buffer */
static int s_eyeSeg=-1; static long s_eyeNeed;
static GLuint gevr_ring_replay_vbo(int,long) { return opengl_vbo; }
static void gevr_ring_replay_done(void) {}
/* gfx_opengl.cpp, frames between ticks (gevr_interp.h): one view, nothing moving here */
#define GEVR_VIEW_NONE 8
static bool s_viewMode;
static float s_viewProj[GEVR_VIEW_NONE + 1][16], s_viewVP[GEVR_VIEW_NONE + 1][16], s_viewMove[GEVR_VIEW_NONE + 1][16];
static std::vector<GLint> s_interpFirst;
static GLsizeiptr gevr_interp_rewrite(void) { s_interpFirst.assign(s_eyeDraws.size(), -1); return s_eyeNeed; }
static int VrShowStats;   /* the replay's per-replay counts (Show stats) */
static int gevrFrameTimingTracing(void) { return 0; }
static void vr_log(const char*, ...) {}
static const float* gevrInterpRedrawFix(uint16_t) { return nullptr; }
static const float* gevrInterpRedrawSkin(int) { return nullptr; }
static void gevr_interp_fix_mesh(GfxMeshDrawParams*, uint16_t, const float*, int) {}
static int gCurIsMenuLoc=23,gevrZDebugMode=0,s_activeTexUnit=1;
static GLuint boundTex[2]={777,888},boundProgram;
static int activeTexture=1,textureCalls,filterCalls,issued,depthClears;
static void gevr_replay_clear_depth(void) { depthClears++; }
static int filters[3][2];
static void drawModLens(const GevrEyeOptic&, const float *, bool)
{
    assert(s_eyeDraws[issued].optic == 1);
    issued++;
}
static void gevr_eye_proj_times(const float *d,float m[16]) { if(d)std::memcpy(m,d,64); else std::memset(m,0,64); }
static void glGetIntegerv(GLenum,GLint *v){*v=0;}
static void glGetFloatv(GLenum,GLfloat *v){*v=0;}
static void glGetBooleanv(GLenum,GLboolean *v){*v=true;}
static GLboolean glIsEnabled(GLenum){return false;}
static void glBindVertexArray(GLuint v){boundVao=v;vaoCalls++;}
static void glBindBuffer(GLenum,GLuint){}
static void glUniform1i(GLint loc,GLint value){
    if(loc==30||loc==31){filters[boundProgram][loc-30]=value;filterCalls++;}
}
static void glUniform2f(GLint,GLfloat,GLfloat){}
static int mrUniforms;   /* the diorama's cutaway switched on: never while it is off (a reset to 0 is fine) */
static void glUniform1f(GLint,GLfloat){mrUniforms++;}
static void glUniform4f(GLint,GLfloat,GLfloat,GLfloat,GLfloat){}
static void glUniform4fv(GLint,GLsizei,const GLfloat*){mrUniforms++;}
static void glUniformMatrix4fv(GLint,GLsizei,GLboolean,const GLfloat*){}
static void glActiveTexture(GLenum t){activeTexture=t-GL_TEXTURE0;}
static void glBindTexture(GLenum,GLuint t){boundTex[activeTexture]=t;textureCalls++;}
static void glViewport(GLint,GLint,GLint,GLint){}
static GLint lastScissor[4];
static void glScissor(GLint x,GLint y,GLint w,GLint h){lastScissor[0]=x;lastScissor[1]=y;lastScissor[2]=w;lastScissor[3]=h;}
static void glUseProgram(GLuint p){boundProgram=p;}
static void glEnable(GLenum){} static void glDisable(GLenum){}
static void glDepthMask(GLboolean){} static void glDepthFunc(GLenum){}
static void glPolygonOffset(GLfloat,GLfloat){}
static void glBlendFuncSeparate(GLenum,GLenum,GLenum,GLenum){}
static void gfx_opengl_unload_shader(ShaderProgram *p){
    if(p && !p->is_mesh) {attributes[boundVao].resize(16);for(int i=0;i<3;i++)attributes[boundVao][i]=false;}
}
static void gfx_opengl_load_shader(ShaderProgram *p){
    s_curPrg=p;glUseProgram(p->opengl_program_id);
    if(!p->is_mesh)for(int i=0;i<3;i++)glEnableVertexAttribArray(i);
    /* Production program loading restores frontend uniforms before replay
     * overrides them. This forces reupload even on A -> B -> A switches. */
    filters[boundProgram][0]=filters[boundProgram][1]=-9;
}
static void gfx_opengl_set_depth_mode(bool,bool,bool,bool,uint16_t){}
static void gfx_opengl_set_use_alpha(bool,bool){}
static void gevr_zdebug_apply(ShaderProgram*,bool){}
static void gfx_opengl_set_viewport(GLint,GLint,GLint,GLint){}
static void gfx_opengl_set_scissor(GLint,GLint,GLint,GLint){}
static void gevr_issue_draw(GLint first,GLsizei count,bool,bool,float,bool){
    const GevrEyeDraw& d=s_eyeDraws[issued++];
    assert(first==d.first&&count==d.count);
    assert(s_drawElements==bool(d.mesh) && clip==bool(d.mesh));
    if(d.mesh) {
        const auto &m=s_eyeMeshes[d.mesh-1];assert(boundVao==m.vao && cull==m.params.cull);
        for(int i=0;i<(m.params.skinned?15:3);i++)assert(attributes[boundVao][i]);
    } else assert(boundVao==opengl_vao && cull==0);
    for(int t=0;t<2;t++)if(d.prg->used_textures[t]) {
        assert(boundTex[t]==d.tex[t]);
        assert(filters[boundProgram][t]==(int)d.linear[t]);
    }
}
/* INSERT_BINDINGS */
static void gevr_mesh_settle(void) {}   /* gfx_opengl.cpp: no mesh run is left bound here */
/* INSERT_REPLAY */
int main(){
    ShaderProgram a,b;a.opengl_program_id=1;b.opengl_program_id=2;
    b.used_textures[1]=false;
    s_curPrg=&a;boundProgram=1;
    GevrEyeDraw d={};d.prg=&a;d.first=12;d.count=18;d.hand=-1;
    d.tex[0]=42;d.tex[1]=43;d.linear[0]=true;d.linear[1]=false;
    for(int i=0;i<100;i++)s_eyeDraws.push_back(d);
    d.prg=&b;s_eyeDraws.push_back(d);s_eyeDraws.push_back(d);
    d.prg=&a;s_eyeDraws.push_back(d);
    d.tex[1]=45;d.linear[0]=false;s_eyeDraws.push_back(d);
    float delta[16]={};delta[0]=delta[5]=delta[10]=delta[15]=1;
    gfx_vr_eye_replay(delta,nullptr,nullptr,nullptr);
    assert(issued==104);
    /* 3 changed texture bindings + 2 restores, rather than 208 bindings.
     * Program-local filtering is refreshed on switches and value changes. */
    assert(textureCalls==5 && filterCalls==6);
    assert(boundTex[0]==777&&boundTex[1]==888&&activeTexture==1);
    assert(s_curPrg==&a&&boundProgram==1&&!s_uniCacheValid);
    s_eyeReady=false;gfx_vr_eye_replay(delta,nullptr,nullptr,nullptr);assert(issued==104);
    // Real binding helpers: 100 identical rigid/skinned draws bind once and
    // enable their attributes once, then restore the frontend array/program.
    s_eyeReady=true;
    ShaderProgram mesh=a;mesh.is_mesh=true;
    for(bool skin : {false,true}) {
        s_eyeDraws.clear();s_eyeMeshes.clear();issued=0;vaoCalls=attribCalls=0;
        GevrEyeMesh m={};m.vao=42;m.params.skinned=skin;m.params.cull=-1;
        s_eyeMeshes.push_back(m);d.prg=&mesh;d.mesh=1;
        for(int i=0;i<100;i++)s_eyeDraws.push_back(d);
        gfx_vr_eye_replay(delta,nullptr,nullptr,nullptr);
        assert(issued==100 && attribCalls==(skin?15:3)+3 && vaoCalls==4);
        assert(!s_drawElements && !clip && cull==0);
    }
    // Ring -> skin -> another skin program -> ring -> skin, plus a new VAO:
    // unloading the ring program damages the destination array's attributes.
    // Every indexed draw must repair them; each pass starts with no cache.
    ShaderProgram other=mesh;other.opengl_program_id=2;
    s_eyeDraws.clear();issued=0;
    d.prg=&a;d.mesh=0;s_eyeDraws.push_back(d);
    d.prg=&mesh;d.mesh=1;s_eyeDraws.push_back(d);
    d.prg=&other;s_eyeDraws.push_back(d);
    d.prg=&a;d.mesh=0;s_eyeDraws.push_back(d);
    d.prg=&mesh;d.mesh=1;s_eyeDraws.push_back(d);
    auto second=s_eyeMeshes[0];second.vao=43;second.params.cull=2;s_eyeMeshes.push_back(second);
    d.mesh=2;d.clearDepthBefore=true;s_eyeDraws.push_back(d);
    GevrEyeDraw lens = {};
    lens.optic = 1;
    lens.hand = 1;
    s_eyeOptics.resize(1);
    s_eyeDraws.insert(s_eyeDraws.begin() + 1, lens);
    depthClears=0;
    gfx_vr_eye_replay(delta,nullptr,nullptr,nullptr);assert(issued==7 && depthClears==1);
    issued=0;depthClears=0;gfx_vr_eye_replay(delta,nullptr,nullptr,nullptr);assert(issued==7 && depthClears==1);
    assert(boundTex[0]==777 && boundTex[1]==888 && activeTexture==1);
    // Flat high-refresh replay: sub-viewport portal scissors shift with the
    // camera turn (Ms[0]), while screen-locked viewmodels (hand==3) stay put.
    use_multiview=false; s_eyeHeadP[0]=1.0f; s_eyeHeadP[1]=1.0f;
    s_eyeDraws.clear(); issued=0;
    GevrEyeDraw fd={}; fd.prg=&a; fd.first=0; fd.count=3; fd.hand=-1;
    fd.viewport[0]=0; fd.viewport[1]=0; fd.viewport[2]=1000; fd.viewport[3]=1000;
    fd.scissor[0]=450; fd.scissor[1]=450; fd.scissor[2]=100; fd.scissor[3]=100;
    s_eyeDraws.push_back(fd);
    // Small yaw right: camera-space -z projects toward +x in clip space (Ms[0][8] = -0.2 => -Ms[0][8] = +0.2)
    float yawProj[16]={}; yawProj[0]=1.0f; yawProj[5]=1.0f; yawProj[8]=-0.2f; yawProj[11]=-1.0f;
    gfx_vr_eye_replay(yawProj,nullptr,nullptr,nullptr);
    assert(issued==1 && lastScissor[0]>500 && lastScissor[2]>=100);
    // Screen-locked viewmodel draw keeps its recorded scissor unchanged.
    s_eyeDraws.clear(); issued=0; fd.hand=3; s_eyeDraws.push_back(fd);
    gfx_vr_eye_replay(yawProj,nullptr,nullptr,nullptr);
    assert(issued==1 && lastScissor[0]==450 && lastScissor[1]==450 && lastScissor[2]==100 && lastScissor[3]==100);
    use_multiview=true;
    assert(mrUniforms==0);   /* no diorama: its cutaway is never switched on */
    std::puts("PASS: real redraw preserves draw order, shader-local filtering, texture changes, mixed texture usage and frontend restoration while removing redundant calls");
}
