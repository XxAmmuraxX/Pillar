"""What Blender is good at: leaving out triangles, and laying a surface flat. Make.py starts it:

blender --background --factory-startup --python Flatten.py -- decimate <in.npz> <out.npz> <triangles>
blender --background --factory-startup --python Flatten.py -- unwrap <in.npz> <out.npz>
"""

import sys

import bpy
import numpy as np


def add_mesh(points, faces):
    mesh = bpy.data.meshes.new("Skin")
    sides = faces.shape[1]
    mesh.vertices.add(len(points))
    mesh.vertices.foreach_set("co", points.astype(np.float32).ravel())
    mesh.loops.add(len(faces) * sides)
    mesh.loops.foreach_set("vertex_index", faces.astype(np.int32).ravel())
    mesh.polygons.add(len(faces))
    mesh.polygons.foreach_set("loop_start", np.arange(len(faces), dtype=np.int32) * sides)
    mesh.update(calc_edges=True)
    item = bpy.data.objects.new("Skin", mesh)
    bpy.context.scene.collection.objects.link(item)
    bpy.context.view_layer.objects.active = item
    item.select_set(True)
    return item


def decimate(source, target, wanted):
    data = np.load(source)
    item = add_mesh(data["points"], data["faces"])
    triangles = len(data["faces"]) * (data["faces"].shape[1] - 2)
    modifier = item.modifiers.new("Fewer", 'DECIMATE')
    modifier.ratio = min(wanted / triangles, 1.0)
    modifier.use_collapse_triangulate = True
    if "weight" in data:
        group = item.vertex_groups.new(name="Weight")
        weight = data["weight"]
        for value in np.unique(weight):
            group.add(np.flatnonzero(weight == value).tolist(), float(value), 'REPLACE')
        modifier.vertex_group = "Weight"
        modifier.vertex_group_factor = float(data["factor"])
        modifier.invert_vertex_group = True
    mesh = item.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    points, faces = np.empty(len(mesh.vertices) * 3, np.float32), np.empty(len(mesh.loops), np.int32)
    mesh.vertices.foreach_get("co", points)
    mesh.loops.foreach_get("vertex_index", faces)
    np.savez(target, points=points.reshape(-1, 3), faces=faces.reshape(-1, 3))


def unwrap(source, target):
    data = np.load(source)
    points, faces, chart, share = data["points"], data["faces"], data["chart"], data["share"]
    item = add_mesh(points, faces)
    mesh = item.data
    pairs = np.empty(len(mesh.edges) * 2, np.int32)
    mesh.edges.foreach_get("vertices", pairs)
    pairs = np.sort(pairs.reshape(-1, 2), 1).astype(np.int64)
    count = len(points)
    keys = pairs[:, 0] * count + pairs[:, 1]
    sides = np.sort(np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]]), 1).astype(np.int64)
    side_keys, owner = sides[:, 0] * count + sides[:, 1], np.tile(chart, 3)
    order = np.argsort(side_keys, kind="stable")
    side_keys, owner = side_keys[order], owner[order]
    first = np.searchsorted(side_keys, keys)
    last = np.searchsorted(side_keys, keys, side="right") - 1
    mesh.edges.foreach_set("use_seam", owner[first] != owner[last])
    layer = mesh.uv_layers.new(name="UV")
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.unwrap(method='ANGLE_BASED', margin=0.0)
    bpy.ops.object.mode_set(mode='OBJECT')

    # Every chart as large as it is on the skin, times its own share
    layer = mesh.uv_layers[0]
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    layer.uv.foreach_get("vector", uv)
    uv = uv.reshape(-1, 3, 2).astype(np.float64)
    a, b, c = points[faces[:, 0]], points[faces[:, 1]], points[faces[:, 2]]
    real = 0.5 * np.linalg.norm(np.cross(b - a, c - a), axis=1)
    flat = 0.5 * np.abs((uv[:, 1, 0] - uv[:, 0, 0]) * (uv[:, 2, 1] - uv[:, 0, 1]) - (uv[:, 1, 1] - uv[:, 0, 1]) * (uv[:, 2, 0] - uv[:, 0, 0]))
    for number in np.unique(chart):
        mine = chart == number
        scale = np.sqrt(real[mine].sum() / max(flat[mine].sum(), 1e-12)) * share[number] * 0.01
        middle = uv[mine].mean((0, 1))
        uv[mine] = (uv[mine] - middle) * scale + middle
    layer.uv.foreach_set("vector", uv.astype(np.float32).ravel())
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.context.scene.tool_settings.use_uv_select_sync = True
    bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method='FRACTION', margin=0.0016, shape_method='CONCAVE')
    bpy.ops.object.mode_set(mode='OBJECT')
    layer = mesh.uv_layers[0]
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    layer.uv.foreach_get("vector", uv)
    np.savez(target, uv=uv.reshape(-1, 3, 2))


words = sys.argv[sys.argv.index("--") + 1:]
if words[0] == "decimate":
    decimate(words[1], words[2], int(words[3]))
else:
    unwrap(words[1], words[2])
