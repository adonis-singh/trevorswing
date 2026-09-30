"""Headless Blender import of exported .glb clips; dumps evaluated bone head positions.

Usage (run by assets/verify_glb.py): blender -b --factory-startup --python assets/blender_check.py -- <out.json> <fps> <clip.glb> [...]
The scene fps is set to the clip fps before import so Blender frame k is clip frame k. For each clip: bone
count, action frame range, and armature-space pose-bone heads at frames 0, F/4, F/2, 3F/4, F-1.
"""
import json
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
out, fps, result = args[0], int(args[1]), {}
for path in args[2:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = fps
    bpy.ops.import_scene.gltf(filepath=path)
    arm = next(o for o in scene.objects if o.type == "ARMATURE")
    f0, f1 = (int(round(x)) for x in arm.animation_data.action.frame_range)
    samples = {}
    for k in range(5):
        frame = f0 + (f1 - f0) * k // 4
        scene.frame_set(frame)
        samples[frame - f0] = {b.name: list(b.head) for b in arm.pose.bones}
    result[path] = {"bones": len(arm.data.bones), "frame_range": [f0, f1], "samples": samples}
with open(out, "w") as f:
    json.dump(result, f)
