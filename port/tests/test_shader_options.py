"""Run gfx_pc.cpp's own shader-option choice (gfx_sp_tri1's cc_options) natively.

A house round's draws ask for the room depth test variant (SHADER_OPT_ENVDEPTH,
gfx_opengl.cpp envShader). fast3d's mask for draws without alpha clears options
16 to 27, and the test's bit is 16: set before the mask, every opaque wall and
guard lost the test (a person in front of them did not hide them).
"""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'port/fast3d/gfx_pc.cpp').read_text()
alpha_start = source.index('static bool gfx_rdp_uses_combiner_alpha(')
alpha = source[alpha_start:source.index('\n}\n', alpha_start) + 3]
start = source.index('    uint64_t cc_options = 0;\n')
block = source[start:source.index('    ColorCombinerKey key;', start)]
header = (ROOT / 'port/fast3d/gfx_pc.h').read_text()
defines = '\n'.join(line for line in header.splitlines()
                    if line.startswith(('#define G_MODULATE_EXT', '#define G_TF_BLUR_EXT')))
assert defines.count('#define') == 2, defines

fixture = r"""
#include <cstdint>
#include <cstdio>
#include <cassert>
#include <PR/gbi.h>
#include "gfx_cc.h"
@DEFINES@
static struct { uint32_t other_mode_l, other_mode_h; bool grayscale; } rdp;
static struct { uint32_t geometry_mode, extra_geometry_mode; } rsp;
static bool s_beanReflectDiffuse, s_beanRoomFogLinear, s_beanAlphaCore, s_gevrMeshProbe, gevr_screen_pass;
static bool s_running, s_portalMark;
static int gfx_opengl_env_depth_running(void) { return s_running; }
static bool gevr_fog_on(void) { return false; }
@ALPHA@
static uint64_t options(uint32_t l, bool is_rect = false) {
    rdp.other_mode_l = l;
@BLOCK@
    return cc_options;
}
int main(void) {
    const uint32_t modes[] = {
        (uint32_t)(G_RM_AA_ZB_OPA_SURF | G_RM_AA_ZB_OPA_SURF2),   /* a wall, a guard: no alpha */
        (uint32_t)(G_RM_FOG_SHADE_A | G_RM_AA_ZB_OPA_SURF2),      /* the same, fogged */
        (uint32_t)(G_RM_AA_ZB_TEX_EDGE | G_RM_AA_ZB_TEX_EDGE2),   /* a cut-out */
        (uint32_t)(G_RM_AA_ZB_XLU_SURF | G_RM_AA_ZB_XLU_SURF2),   /* glass */
    };
    assert(!(options(modes[0]) & SHADER_OPT_ALPHA) && !(options(modes[1]) & SHADER_OPT_ALPHA));   /* the mask's case */
    for (uint32_t mode : modes) {
        s_running = false; s_portalMark = false;
        assert(!(options(mode) & SHADER_OPT_ENVDEPTH));   /* outside a house round: none */
        s_running = true;
        assert(options(mode) & SHADER_OPT_ENVDEPTH);      /* in one: every draw, opaque ones too */
    }
    std::puts("PASS: the room depth variant on opaque, cut-out and glass draws in a house round");
}
"""
fixture = fixture.replace('@DEFINES@', defines).replace('@ALPHA@', alpha).replace('@BLOCK@', block)
with tempfile.TemporaryDirectory(prefix='shader-options-') as directory:
    out = Path(directory)
    (out / 'options.cpp').write_text(fixture)
    subprocess.run([shutil.which('g++') or 'g++', '-std=c++20', '-D_LANGUAGE_C', '-I' + str(ROOT / 'include'),
                    '-I' + str(ROOT / 'port/fast3d'), str(out / 'options.cpp'), '-o', str(out / 'options.exe')],
                   check=True)
    subprocess.run([str(out / 'options.exe')], check=True)
