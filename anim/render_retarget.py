"""Headless Blender side-by-side renders of retargeted clips: MSM2 source (left figure) vs GTA target rebuilt from the
round-tripped .ycd (right figure), both in GTA ped space (Z up, facing +Y), camera in front of the pair.
Colours: left side blue, right side red, centre grey. Mapped bones only (anim/bonemap.tsv), drawn to their parents.

Usage: blender -b --factory-startup --python anim/render_retarget.py -- <out_dir> <frames per clip> <clip.npz>...
Writes <out_dir>/<clip>_f<frame>.png; anim/render_retarget.sh assembles labelled contact sheets.
"""
import math
import os
import sys

import bpy
import numpy as np

out_dir, per_clip, paths = sys.argv[sys.argv.index("--") + 1], int(sys.argv[sys.argv.index("--") + 2]), \
    sys.argv[sys.argv.index("--") + 3:]
GAP = 1.1


def material(name, rgb):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    return m


MATS = {}


def side(name):
    n = name.replace("SKEL_", "")
    if n.startswith(("L_", "LF_")):
        return "L"
    if n.startswith(("R_", "RT_")):
        return "R"
    return "C"


def stick(name, segments, offset):
    for key in MATS:
        segs = [(a, b) for a, b, s in segments if s == key]
        if not segs:
            continue
        cu = bpy.data.curves.new(f"{name}_{key}", "CURVE")
        cu.dimensions = "3D"
        cu.bevel_depth = 0.018
        cu.bevel_resolution = 2
        for a, b in segs:
            sp = cu.splines.new("POLY")
            sp.points.add(1)
            sp.points[0].co = (*(a + offset), 1)
            sp.points[1].co = (*(b + offset), 1)
        ob = bpy.data.objects.new(cu.name, cu)
        ob.data.materials.append(MATS[key])
        bpy.context.scene.collection.objects.link(ob)


def figure_segments(pos, names, parents, keep):
    idx = {n: i for i, n in enumerate(names)}
    segs = []
    for n in keep:
        j = idx[n]
        p = parents[j]
        while p >= 0 and names[p] not in keep:
            p = parents[p]
        if p >= 0:
            segs.append((pos[p], pos[j], side(n)))
    return segs


def setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MATS.update(L=material("left", (0.15, 0.35, 1.0)), R=material("right", (1.0, 0.2, 0.15)),
                C=material("centre", (0.4, 0.4, 0.4)))
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "MATERIAL"
    sc.render.resolution_x, sc.render.resolution_y = 900, 700
    sc.world = bpy.data.worlds.new("w")
    sc.world.color = (1, 1, 1)
    plane = bpy.data.meshes.new("ground")
    plane.from_pydata([(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)], [], [(0, 1, 2, 3)])
    g = bpy.data.objects.new("ground", plane)
    g.data.materials.append(material("ground", (0.9, 0.9, 0.85)))
    sc.collection.objects.link(g)
    return sc


def camera(sc, yaw):
    """Orthographic camera looking 10 degrees down at (0, 0, 1.2) from heading yaw (degrees about Z)."""
    rot = (math.radians(80), 0, math.radians(yaw))
    d = np.array([-math.sin(rot[2]) * math.sin(rot[0]), math.cos(rot[2]) * math.sin(rot[0]), -math.cos(rot[0])])
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 4.4
    cam.location = tuple(np.array([0, 0, 1.2]) - 10 * d)
    cam.rotation_euler = rot
    sc.collection.objects.link(cam)
    sc.camera = cam


# view name, camera yaw, offset of the source figure (target gets the negative); source appears on the left
VIEWS = [("front", 160, np.array([GAP, 0, 0])), ("side", 90, np.array([0, -GAP, 0]))]


for path in paths:
    z = np.load(path)
    clip = os.path.basename(path)[:-4]
    sp, tp = z["src_pos"], z["tgt_pos"].copy()
    tp[..., 2] -= float(z["tgt_ground"])
    frames = np.linspace(0, len(sp) - 1, per_clip).round().astype(int)
    for f in frames:
        for view, yaw, off in VIEWS:
            sc = setup()
            camera(sc, yaw)
            stick("src", figure_segments(sp[f], list(z["src_names"]), z["src_parent"], set(z["map_msm2"])), off)
            stick("tgt", figure_segments(tp[f], list(z["tgt_names"]), z["tgt_parent"], set(z["map_gta"])), -off)
            sc.render.filepath = os.path.join(out_dir, f"{clip}_f{f:03d}_{view}.png")
            bpy.ops.render.render(write_still=True)
