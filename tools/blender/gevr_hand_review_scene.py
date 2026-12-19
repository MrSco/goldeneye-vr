"""Build a local modelling scene from gevr_hand_review.py --blend."""

import sys

import bpy
import numpy as np


def main(data, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with np.load(data) as hands:
        for i, name in enumerate(hands["names"]):
            corners = hands[f"arr_{i}"].reshape(-1, 3)
            points, indices = np.unique(corners, axis=0, return_inverse=True)
            mesh = bpy.data.meshes.new(str(name))
            mesh.from_pydata(points.tolist(), [], indices.reshape(-1, 3).tolist())
            # Keep the lookup back to the decoded triangle stream even
            # where the same point is used on both sides of a UV seam.
            refs = mesh.attributes.new("review_corner", "INT", "CORNER")
            refs.data.foreach_set("value", np.arange(len(corners), dtype=np.int32))
            mesh.update()
            obj = bpy.data.objects.new(str(name), mesh)
            bpy.context.scene.collection.objects.link(obj)
            # Align for inspection while preserving source units in Edit Mode.
            centre = (points.min(0) + points.max(0)) / 2
            scale = 2.8 / np.ptp(points, axis=0).max()
            obj.scale = (scale,) * 3
            obj.location = np.array([(i - 1) * 3.25, 0, 0]) - centre * scale
            if i == 1:
                bpy.context.view_layer.objects.active = obj
                obj.select_set(True)
    bpy.ops.wm.save_as_mainfile(filepath=path)


if __name__ == "__main__":
    main(*sys.argv[-2:])
