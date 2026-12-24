"""Port code that calls atan2f, acosf or asinf gets GoldenEye's, not the C library's.

The game links src/game/math_atan2f.c and math_asinfacosf.c, which define those
names, so every port file in the game's library calls them: atan2f returns
0..2 pi, not -pi..pi, and acosf/asinf read a 16-bit table. Native tests linking
libm pass while the game goes wrong:

  - body slots (2026-10-08): a small turn one way read as 359 degrees, the torso
    reset every tick;
  - #423 remote VR arms (2026-12-19): gevrArmTrack's pole error and wrist roll,
    so the elbows spun the long way round and the forearms flipped to their twist
    limit (the PC watching the Quest player). It takes libm's double atan2 now.

a. every call in port code is one reviewed below, with why its range is fine
   (a new one fails here until someone has checked it, and added it with the reason);
b. the avatar's arm solver and adapter call none of them (test_avatar.py also
   builds the solver's checks with the game's maths linked).
"""
import re
import sys

from gevr_sources import ROOT, repo_files

CALL = re.compile(r'\b(atan2f|acosf|asinf)\s*\(')
COMMENT = re.compile(r'^\s*(/\*|\*|//)')

# (file, the line's code, stripped): why the game's range or precision is fine there
REVIEWED = {
    ('port/fast3d/gfx_pc.cpp', 'dotx = acosf(-dotx)  / 4.0f;'):
        'linear texgen: acosf is 0..pi either way, the table a fraction of a texel',
    ('port/fast3d/gfx_pc.cpp', 'doty = acosf(-doty)  / 4.0f;'):
        'linear texgen: acosf is 0..pi either way, the table a fraction of a texel',
    ('port/src/gevr_bean_armseal.inc.h',
     'const int k = (int)((atan2f(z, x) + 3.14159265f) / 6.2831853f * ARMSEAL_SECTORS) % ARMSEAL_SECTORS;'):
        'a sector index taken modulo the count: 0..2 pi only turns the sectors, the same way at both calls',
    ('port/src/gevr_bean_tree.inc.h',
     'v[k].uv[0] = onaxis[k] ? 0 : atan2f(dz, dx) / (2 * 3.14159265358979323846f) + 0.5f;'):
        'a repeating texture coordinate: one seam either way, only where it falls moves',
    ('port/src/gevr_modblood.c', 'const float angle = atan2f(direction[2], direction[0]);'):
        'fragment headings add fixed offsets and feed only cosf and sinf, so a full turn has no effect',
    ('port/src/gevr_modblood.c', 'angle += atan2f(heading.y, heading.x);'):
        'sprite roll feeds only cosf and sinf for its axes and centre offset, with no angle interpolation',
    ('port/src/gevr_photo.c', 'fit->turn = atan2f(b, a) * (180.0f / 3.14159265f);'):
        'fitClamp, called next, folds the turn into -180..180',
    ('port/src/gevr_ragdoll.c',
     'float angle=atan2f(cross[0]*y[0]+cross[1]*y[1]+cross[2]*y[2],n1[0]*n2[0]+n1[1]*n2[1]+n1[2]*n2[2]);'):
        'folded past pi into -pi..pi on the next line',
    ('port/src/gevr_ragdoll.c', 'const float angle=atan2f(sinang,n1[0]*n2[0]+n1[1]*n2[1]+n1[2]*n2[2]);'):
        'sinang > 0.15 here: 0..pi with either atan2f',
    ('port/src/gevr_ragdoll_rise.c', 'if(up[0]*up[0]+up[2]*up[2]>0.09f)*yaw=atan2f(-up[0],-up[2]);'):
        'the heading he gets up with goes through sinf and cosf alone (figureToPlay, riseBase)',
    ('port/src/gevr_ragdoll_rise.c', 'else *yaw=fwd[0]*fwd[0]+fwd[2]*fwd[2]>1e-6f ? atan2f(fwd[0],fwd[2]) : 0;'):
        'the heading he gets up with goes through sinf and cosf alone (figureToPlay, riseBase)',
    ('port/src/gevr_ragdoll.c', 'if(yaw)*yaw=f[0]*f[0]+f[2]*f[2]>1e-6f ? atan2f(f[0],f[2]) : 0.0f;'):
        'a held figure\'s turn folds its difference into -pi..pi; the house (figureToPlay) takes its sinf and cosf',
    ('port/src/gevr_speedboat.c', 'ride->yaw = atan2f(dx, dz);'):
        'a heading used through sinf/cosf and kept in 0..2 pi, as the game keeps it',
    ('port/src/net/net_player_sync.c',
     's_remote_barrel_pitch[playernum] = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) * (180.0f / M_PI_F);'):
        'logged only',
    ('port/src/net/net_player_sync.c',
     's_remote_barrel_yaw[playernum] = atan2f(d.x * fz - d.z * fx, d.x * fx + d.z * fz) * (180.0f / M_PI_F);'):
        'logged only',
    ('port/src/net/net_player_sync.c', 'move.handrot.x = asinf(sin_p) * (180.0f / (float)M_PI);'):
        'handrot is sent and stored, never read back into a pose',
    ('port/src/net/net_player_sync.c',
     'move.handrot.y = atan2f(2.0f * (hqw * hqy + hqx * hqz), 1.0f - 2.0f * (hqx * hqx + hqy * hqy)) * (180.0f / (float)M_PI);'):
        'handrot is sent and stored, never read back into a pose',
    ('port/src/net/net_player_sync.c',
     'move.handrot.z = atan2f(2.0f * (hqw * hqz + hqx * hqy), 1.0f - 2.0f * (hqx * hqx + hqz * hqz)) * (180.0f / (float)M_PI);'):
        'handrot is sent and stored, never read back into a pose',
    ('port/vr/vr_openxr.cpp', 'if (atan2f(r * sinf(phi), r * cosf(phi) - (r - d)) < half) lo = phi; else hi = phi;'):
        'phi is in 0..pi, so y >= 0: 0..pi with either atan2f',
}
NONE = ('port/src/gevr_avatar_math.c', 'port/src/gevr_avatar.c')

fails = 0


def check(name, ok, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + name + (f': {detail}' if detail else ''))
    fails += not ok


found = set()
for path in repo_files('port/**/*.c', 'port/**/*.h', 'port/**/*.cpp'):
    rel = path.relative_to(ROOT).as_posix()
    if rel.startswith('port/tests/') or '/imgui/' in rel:
        continue
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        code = re.sub(r'/\*.*?\*/', '', line).split('//')[0]
        if CALL.search(code) and not COMMENT.match(code):
            found.add((rel, code.strip()))

new = sorted(found - REVIEWED.keys())
check('a. every call of the game\'s atan2f/acosf/asinf in port code is reviewed', not new,
      '; '.join(f'{f}: {code}' for f, code in new))
gone = sorted(REVIEWED.keys() - found)
check('a. every reviewed call is still there (drop the ones that went)', not gone,
      '; '.join(f'{f}: {code}' for f, code in gone))
hits = sorted(f for f, _ in found if f in NONE)
check('b. the avatar\'s arm solver and adapter call none of them', not hits, ', '.join(hits))
print('PASS' if not fails else f'FAIL: {fails} check(s)')
sys.exit(1 if fails else 0)
