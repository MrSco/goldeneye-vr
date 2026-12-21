"""
The Xbox 360 gamepad's geometry for tools/gevr_pad360_model_gen.py, from the
STL the owner supplied (xbox-360-controller.zip: "xbox wired controller mm.stl").

  blender -b --factory-startup -P tools/blender/gevr_pad360_export.py -- <stl> <out.json> [budget, 4500]

The CAD export is one shell per moulded piece (body, back shell, bumper bar,
triggers, sticks, d-pad, face buttons, Back, Start, Guide, headset port).
Each loose piece is kept apart, the big ones voxel-remeshed first (the CAD
triangulation's slivers do not decimate), then decimated to its share of
the budget (every piece keeps at least 120 triangles; the Guide button
keeps all its own, the Xbox logo is relief on its dome), and written as
[{verts, tris}], biggest first, in the STL's space: x right, y out of the
face, z toward the player; centimetres.
"""

import json
import sys

import bpy

argv = sys.argv[sys.argv.index('--') + 1:]
stl, out = argv[0], argv[1]
budget = int(argv[2]) if len(argv) > 2 else 4500

bpy.ops.wm.stl_import(filepath=stl)
ob = bpy.context.selected_objects[0]
bpy.context.view_layer.objects.active = ob
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.mesh.remove_doubles(threshold=0.005)
bpy.ops.mesh.separate(type='LOOSE')
bpy.ops.object.mode_set(mode='OBJECT')
obs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
total = sum(len(o.data.polygons) for o in obs)
pieces = []
for o in obs:
    n = len(o.data.polygons)
    want = max(120, int(budget * n / total))
    c = sum((o.matrix_world @ v.co for v in o.data.vertices), o.matrix_world @ o.data.vertices[0].co * 0) / max(len(o.data.vertices), 1)
    keep = abs(c.x) < 0.3 and abs(c.z) < 0.3 and 0.4 < c.y < 1.0   # the Guide button: its logo is in the relief
    if n > 1000 and not keep:
        r = o.modifiers.new('rm', 'REMESH')
        r.mode = 'VOXEL'
        r.voxel_size = 0.04
        r.use_smooth_shade = True
        dg = bpy.context.evaluated_depsgraph_get()
        n = len(o.evaluated_get(dg).data.polygons)
        want //= 2   # the remesh is quads: two triangles a face
    if want < n and not keep:
        m = o.modifiers.new('dec', 'DECIMATE')
        m.ratio = want / n
        m.use_collapse_triangulate = True
    o.modifiers.new('tri', 'TRIANGULATE')
    dg = bpy.context.evaluated_depsgraph_get()
    me = o.evaluated_get(dg).to_mesh()
    mw = o.matrix_world
    pieces.append({'verts': [[round(c, 5) for c in (mw @ v.co)] for v in me.vertices],
                   'tris': [list(p.vertices) for p in me.polygons]})
    o.evaluated_get(dg).to_mesh_clear()
pieces.sort(key=lambda p: -len(p['tris']))
with open(out, 'w') as f:
    json.dump(pieces, f)
print('pieces', len(pieces), 'tris', sum(len(p['tris']) for p in pieces))
