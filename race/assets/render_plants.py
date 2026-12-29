"""Renders CC0 plant models to cut-out pictures for the foliage atlas (run by Blender).

    blender -b --factory-startup -P race/assets/render_plants.py -- MODEL.gltf ALPHA.png MATERIAL OUT.png SHOT ...

Uniform white light and no sky: what comes out is the plant's own colour with the soft
shade inside it, which the game then lights. SHOT is NAME:OBJECT:VIEW[:z0,z1[:az0,az1]]
with VIEW side or top; z (shares of the height) and azimuth (degrees) cut a piece out, a
bough or a crown. make_plants.py drives it.
"""
import math
import sys

import bpy
import mathutils
import numpy as np

gltf, alpha, mat, out, *shots = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=gltf)
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.render.threads_mode = "FIXED"
sc.render.threads = 3
sc.cycles.samples = 40
sc.cycles.use_denoising = False
sc.cycles.max_bounces = 5
sc.cycles.transparent_max_bounces = 48
sc.render.film_transparent = True
sc.view_settings.view_transform = "Standard"
sc.render.image_settings.color_mode = "RGBA"
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (1, 1, 1, 1)
# the leaves' cut-out, which the glTF leaves out
for m in bpy.data.materials:
    if m.name != mat:
        continue
    t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    im = t.nodes.new("ShaderNodeTexImage")
    im.image = bpy.data.images.load(alpha)
    im.image.colorspace_settings.name = "Non-Color"
    t.links.new(im.outputs[0], b.inputs["Alpha"])
for m in bpy.data.materials:  # matte: the game adds its own gloss
    for n in m.node_tree.nodes if m.node_tree else []:
        if n.type == "BSDF_PRINCIPLED":
            for k in ("Roughness", "Metallic"):
                for l in list(n.inputs[k].links):
                    m.node_tree.links.remove(l)
            n.inputs["Roughness"].default_value = 1.0
            n.inputs["Metallic"].default_value = 0.0
            n.inputs["Specular IOR Level"].default_value = 0.0
objs = [o for o in sc.objects if o.type == "MESH"]
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
sc.collection.objects.link(cam)
sc.camera = cam
cam.data.type = "ORTHO"
for shot in shots:
    name, obj, view, *cut = shot.split(":")
    o = next(x for x in objs if obj in x.name).copy()
    o.data = o.data.copy()
    sc.collection.objects.link(o)
    n = len(o.data.vertices)
    v = np.empty(n * 3, np.float32)
    o.data.vertices.foreach_get("co", v)
    M = np.array(o.matrix_world)
    v = v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
    lo, hi = v.min(0), v.max(0)
    keep = np.ones(n, bool)
    c = np.array([np.median(v[v[:, 2] < lo[2] + 0.1 * (hi[2] - lo[2])][:, i]) for i in (0, 1)])  # the stem
    if cut:
        z0, z1 = (float(x) for x in cut[0].split(","))
        h = (v[:, 2] - lo[2]) / (hi[2] - lo[2])
        keep &= (h >= z0) & (h <= z1)
    if len(cut) > 1:
        a0, a1 = (float(x) for x in cut[1].split(","))
        az = np.degrees(np.arctan2(v[:, 1] - c[1], v[:, 0] - c[0])) % 360
        keep &= (((az - a0) % 360) <= (a1 - a0)) & (np.hypot(v[:, 0] - c[0], v[:, 1] - c[1]) > 0.05)
        th = math.radians(90 - 0.5 * (a0 + a1))
        R = np.array([[math.cos(th), -math.sin(th), 0], [math.sin(th), math.cos(th), 0], [0, 0, 1]])
        o.matrix_world = mathutils.Matrix.Rotation(th, 4, "Z") @ o.matrix_world
        v = v @ R.T
    if not keep.all():
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bm.verts.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.verts[i] for i in np.nonzero(~keep)[0]], context="VERTS")
        bm.to_mesh(o.data)
        bm.free()
    p = v[keep]
    lo, hi = p.min(0), p.max(0)
    mid = (lo + hi) / 2
    for x in sc.objects:
        if x.type == "MESH":
            x.hide_render = x is not o
    if view == "top":
        W, H = hi[0] - lo[0], hi[1] - lo[1]
        cam.location, cam.rotation_euler = (mid[0], mid[1], hi[2] + 5), (0, 0, 0)
    else:
        W, H = hi[0] - lo[0], hi[2] - lo[2]
        cam.location, cam.rotation_euler = (mid[0], lo[1] - 20, mid[2]), (math.pi / 2, 0, 0)
    cam.data.clip_end = 300
    big = 1400
    sc.render.resolution_x = max(8, int(big * W / max(W, H)))
    sc.render.resolution_y = max(8, int(big * H / max(W, H)))
    cam.data.ortho_scale = max(W, H)
    sc.render.filepath = f"{out}{name}.png"
    bpy.ops.render.render(write_still=True)
    print(f"SHOT {name} {W:.2f} x {H:.2f} m, {keep.sum()} of {n} vertices")
    bpy.data.objects.remove(o)
