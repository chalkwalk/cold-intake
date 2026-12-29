"""Renders a whole tree lit from four sides (run by Blender; make_plants.py drives it).

    blender -b --factory-startup -P race/assets/render_plants_light.py -- MODEL.gltf ALPHA.png MATERIAL OUT NAME:OBJECT[:...] ...

The tree is matt grey (0.5) with its leaves' cut-out, framed as render_plants.py frames it, under one soft lamp from the
left, the right, above and the viewer's side: OUTNAME_{l,r,u,f}.png, three times as bright as a lamp of irradiance pi would
make them. So its boughs shade each other as they do; the game blends the four by where the sun is (Render.cpp, kFoliageFs).
"""
import math, sys, bpy, numpy as np
from mathutils import Vector
gltf, alpha, mat, out, *shots = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=gltf)
sc = bpy.context.scene
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"
sc.render.threads_mode = "FIXED"; sc.render.threads = 4
sc.cycles.samples = 20; sc.cycles.use_denoising = False
sc.cycles.max_bounces = 3; sc.cycles.transparent_max_bounces = 48
sc.render.use_persistent_data = True
sc.render.film_transparent = True
sc.view_settings.view_transform = "Standard"
sc.render.image_settings.color_mode = "RGBA"; sc.render.image_settings.color_depth = "8"
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[1].default_value = 0.0
for m in bpy.data.materials:
    if not m.node_tree: continue
    t = m.node_tree; t.nodes.clear()
    o = t.nodes.new("ShaderNodeOutputMaterial"); d = t.nodes.new("ShaderNodeBsdfDiffuse"); d.inputs[0].default_value = (0.5, 0.5, 0.5, 1)
    last = d
    if m.name == mat:
        tr = t.nodes.new("ShaderNodeBsdfTranslucent"); tr.inputs[0].default_value = (0.5, 0.5, 0.5, 1)
        mx = t.nodes.new("ShaderNodeMixShader"); mx.inputs[0].default_value = 0.35  # (what a leaf lets through of what it scatters: a prior)
        t.links.new(d.outputs[0], mx.inputs[1]); t.links.new(tr.outputs[0], mx.inputs[2])
        im = t.nodes.new("ShaderNodeTexImage"); im.image = bpy.data.images.load(alpha); im.image.colorspace_settings.name = "Non-Color"
        cl = t.nodes.new("ShaderNodeBsdfTransparent"); m2 = t.nodes.new("ShaderNodeMixShader")
        t.links.new(im.outputs[0], m2.inputs[0]); t.links.new(cl.outputs[0], m2.inputs[1]); t.links.new(mx.outputs[0], m2.inputs[2]); last = m2
    t.links.new(last.outputs[0], o.inputs[0])
objs = [o for o in sc.objects if o.type == "MESH"]
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.type = "ORTHO"; cam.data.clip_end = 300
sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN")); sc.collection.objects.link(sun); sun.data.angle = math.radians(50); sun.data.energy = 3 * math.pi
for shot in shots:
    name, obj = shot.split(":")[:2]
    o = next(x for x in objs if obj in x.name)
    for x in objs: x.hide_render = x is not o
    v = np.empty(len(o.data.vertices) * 3, np.float32); o.data.vertices.foreach_get("co", v)
    M = np.array(o.matrix_world); v = v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
    lo, hi = v.min(0), v.max(0); mid = (lo + hi) / 2; W, H = hi[0] - lo[0], hi[2] - lo[2]
    cam.location, cam.rotation_euler = (mid[0], lo[1] - 20, mid[2]), (math.pi / 2, 0, 0)
    big = 560
    sc.render.resolution_x = max(8, int(big * W / max(W, H))); sc.render.resolution_y = max(8, int(big * H / max(W, H))); cam.data.ortho_scale = max(W, H)
    for k, d in (("l", (-1, 0, 0.0)), ("r", (1, 0, 0.0)), ("u", (0, 0, 1)), ("f", (0, -1, 0))):
        sun.rotation_euler = Vector(d).to_track_quat("Z", "Y").to_euler()
        sc.render.filepath = f"{out}{name}_{k}.png"; bpy.ops.render.render(write_still=True)
    print("SIXWAY", name, round(W, 2), round(H, 2))
