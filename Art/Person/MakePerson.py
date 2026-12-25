"""Makes the person that comes with the Sandbox, as Art/Person/Person.glb

    "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" --background --factory-startup --python Art/Person/MakePerson.py

README.md says how it gets from there into Sandbox/assets/models/Person.
Add `-- --look <folder>` to draw pictures of the motions there instead.
"""

import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import Body      # noqa: E402
import Motions   # noqa: E402

TARGET = os.path.join(HERE, "Person.glb")

# sRGB, as they are seen. The shirt has a material of its own, so that every person can wear another one.
# All others share one material with a small picture of these colours.
COLOURS = {"skin": (226, 172, 140), "hair": (66, 46, 38), "eyes": (28, 26, 30), "mouth": (176, 98, 88),
           "trousers": (52, 62, 88), "shoes": (96, 64, 46), "soles": (218, 212, 200)}
SHIRT = (38, 148, 158)


def make_part(formula, box, cell, triangles):
    points, quads = Body.find_surface(formula, *box, cell)
    mesh = bpy.data.meshes.new("Part")
    mesh.from_pydata(points.tolist(), [], quads.tolist())
    part = bpy.data.objects.new("Part", mesh)
    bpy.context.collection.objects.link(part)
    fewer = part.modifiers.new("Fewer", 'DECIMATE')
    fewer.ratio = min(1.0, triangles / (2 * len(quads)))
    fewer.use_symmetry, fewer.symmetry_axis, fewer.use_collapse_triangulate = True, 'X', True
    small = part.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    points = np.array([vertex.co for vertex in small.vertices])
    triangles = np.array([list(face.vertices) for face in small.polygons])
    bpy.data.objects.remove(part)
    # Two triangles between the same points would be the front and back of nothing.
    _, first, times = np.unique(np.sort(triangles, axis=1), axis=0, return_index=True, return_counts=True)
    triangles = triangles[np.sort(first[times == 1])]
    # Leaving out triangles moves the points a little. Put them back on the surface.
    for _ in range(2):
        points -= Body.slope(formula, points) * np.clip(formula(points), -0.002, 0.002)[:, None]
    return points, triangles, Body.corner_normals(formula, points, triangles)


def make_armature():
    armature = bpy.data.objects.new("Skeleton", bpy.data.armatures.new("Skeleton"))
    bpy.context.collection.objects.link(armature)
    bpy.context.view_layer.objects.active = armature
    bpy.ops.object.mode_set(mode='EDIT')
    for name, (parent, start, end) in Motions.RIG.bones.items():
        bone = armature.data.edit_bones.new(name)
        bone.head, bone.tail = start, end
        # In every bone, Y runs along it and -Z points forward. In a foot, Z points up.
        bone.align_roll(Vector((0, 0, 1)) if name.startswith(("Foot", "Toes")) else Vector((0, -1, 0)))
        bone.parent = armature.data.edit_bones[parent] if parent else None
    bpy.ops.object.mode_set(mode='OBJECT')
    return armature


def find_weights(armature):
    """How much each point of the body follows each bone. Blender works this out as if every bone were
    warm. It is done for a body in one piece, so that skin and clothes move alike."""
    points, quads = Body.find_surface(Body.body, (-0.70, -0.16, -0.01), (0.70, 0.24, 1.80), 0.0095)
    mesh = bpy.data.meshes.new("Whole")
    mesh.from_pydata(points.tolist(), [], quads.tolist())
    whole = bpy.data.objects.new("Whole", mesh)
    bpy.context.collection.objects.link(whole)
    bpy.ops.object.select_all(action='DESELECT')
    whole.select_set(True)
    armature.select_set(True)
    bpy.context.view_layer.objects.active = armature
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')

    names = list(Motions.RIG.bones)
    groups = [names.index(group.name) for group in whole.vertex_groups]
    weights = np.zeros((len(points), len(names)))
    for vertex in mesh.vertices:
        for element in vertex.groups:
            weights[vertex.index, groups[element.group]] = element.weight
    print("Points that no bone warms:", int((weights.sum(1) < 0.01).sum()), "of", len(points))

    # Both sides alike, and a little softer
    mirrored = [names.index(name[:-1] + {"L": "R", "R": "L"}[name[-1]] if name[-2:] in (".L", ".R") else name) for name in names]
    others = KDTree(len(points))
    for i, point in enumerate(points):
        others.insert(point, i)
    others.balance()
    twin = np.array([others.find((-x, y, z))[1] for x, y, z in points])
    weights = (weights + weights[twin][:, mirrored]) / 2
    edges = np.concatenate([quads[:, [a, b]] for a, b in ((0, 1), (1, 2), (2, 3), (3, 0))])
    for _ in range(6):
        sums, counts = np.zeros_like(weights), np.zeros(len(points))
        for a, b in (edges.T, edges.T[::-1]):
            np.add.at(sums, a, weights[b])
            np.add.at(counts, a, 1)
        weights = 0.5 * weights + 0.5 * sums / counts[:, None]
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-9)
    tree = BVHTree.FromPolygons(points.tolist(), quads.tolist())
    bpy.data.objects.remove(whole)
    return names, points, quads, weights, tree


def follow(points, found):
    """The weights of the nearest place on the body."""
    names, body, quads, weights, tree = found
    result = np.zeros((len(points), len(names)))
    for i, point in enumerate(points):
        place, _, face, _ = tree.find_nearest(Vector(point))
        corners = quads[face]
        near = 1.0 / np.maximum(np.linalg.norm(body[corners] - np.array(place), axis=1), 1e-5) ** 2
        result[i] = (weights[corners] * near[:, None]).sum(0) / near.sum()
    return result


def make_material(name, colour=None, image=None):
    material = bpy.data.materials.new(name)
    if not material.node_tree:
        material.use_nodes = True
    shader = next(node for node in material.node_tree.nodes if node.type == 'BSDF_PRINCIPLED')
    shader.inputs["Roughness"].default_value = 0.65
    shader.inputs["Metallic"].default_value = 0.0
    if image:
        texture = material.node_tree.nodes.new('ShaderNodeTexImage')
        texture.image, texture.interpolation = image, 'Closest'
        material.node_tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    else:
        linear = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in (value / 255 for value in colour)]
        shader.inputs["Base Color"].default_value = (*linear, 1)
    material.use_backface_culling = True
    return material


def make_person(armature):
    found = find_weights(armature)
    names = found[0]
    colours = list(COLOURS)
    all_points, all_faces, all_normals, all_weights, all_uvs, all_materials = [], [], [], [], [], []
    count = 0
    for name, formula, box, cell, triangles, colour in Body.PARTS:
        points, faces, normals = make_part(formula, box, cell, triangles)
        if name in ("Hair", "Eyes", "Brows", "Mouth"):
            weights = np.zeros((len(points), len(names)))
            weights[:, names.index("Head")] = 1
        else:
            weights = follow(points, found)
        print(f"{name}: {len(faces)} triangles")
        all_points.append(points)
        all_faces.append(faces + count)
        all_normals.append(normals.reshape(-1, 3))
        all_weights.append(weights)
        all_uvs += [((colours.index(colour) + 0.5) / len(colours) if colour in colours else 0.5, 0.5)] * (3 * len(faces))
        all_materials += [0 if colour in colours else 1] * len(faces)
        count += len(points)
    points, faces, weights = np.concatenate(all_points), np.concatenate(all_faces), np.concatenate(all_weights)

    mesh = bpy.data.meshes.new("Person")
    mesh.from_pydata(points.tolist(), [], faces.tolist())
    mesh.uv_layers.new(name="Colours").data.foreach_set("uv", np.array(all_uvs).ravel())
    picture = bpy.data.images.new("PersonColours", len(colours), 1)
    picture.pixels = [value for colour in COLOURS.values() for value in (*[c / 255 for c in colour], 1.0)]
    picture.pack()
    mesh.materials.append(make_material("Person", image=picture))
    mesh.materials.append(make_material("Shirt", SHIRT))
    mesh.polygons.foreach_set("material_index", all_materials)
    mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
    mesh.update()
    mesh.normals_split_custom_set(np.concatenate(all_normals).tolist())

    person = bpy.data.objects.new("PersonMesh", mesh)
    bpy.context.collection.objects.link(person)
    person.parent = armature
    person.modifiers.new("Skeleton", 'ARMATURE').object = armature
    for i, name in enumerate(names):
        group = person.vertex_groups.new(name=name)
        strongest = np.sort(weights, axis=1)[:, -4]  # Four bones per point are all that Pillar uses.
        for vertex in np.nonzero((weights[:, i] > 0.004) & (weights[:, i] >= strongest))[0]:
            group.add([int(vertex)], float(weights[vertex, i]), 'REPLACE')
    print("Person:", len(faces), "triangles,", len(points), "points")
    return person


def add_motions(armature):
    scene = bpy.context.scene
    scene.render.fps = Motions.FRAMES_PER_SECOND
    rests = {bone.name: np.array(bone.matrix_local.to_3x3()) for bone in armature.data.bones}
    armature.animation_data_create()
    for bone in armature.pose.bones:
        bone.rotation_mode = 'QUATERNION'
    for name, frames, formula in Motions.MOTIONS:
        action = bpy.data.actions.new(name)
        armature.animation_data.action = action
        last = {}
        for frame in range(frames + 1):
            pose = formula(frame / frames)
            for bone in armature.pose.bones:
                parent = bone.parent.name if bone.parent else None
                made = rests[bone.name] if parent is None else rests[parent].T @ rests[bone.name]
                lies = pose.turns[bone.name] @ rests[bone.name]
                if parent:
                    lies = (pose.turns[parent] @ rests[parent]).T @ lies
                turned = Matrix((made.T @ lies).tolist()).to_quaternion()
                if bone.name in last and turned.dot(last[bone.name]) < 0:
                    turned.negate()
                last[bone.name] = turned.copy()
                bone.rotation_quaternion = turned
                bone.keyframe_insert("rotation_quaternion", frame=frame)
                if parent is None:
                    bone.location = rests[bone.name].T @ (pose.hips - Motions.RIG.start(bone.name))
                    bone.keyframe_insert("location", frame=frame)
        track = armature.animation_data.nla_tracks.new()
        track.name = name
        strip = track.strips.new(name, 0, action)
        strip.name = name
        track.mute = True
        armature.animation_data.action = None
    for bone in armature.pose.bones:
        bone.rotation_quaternion, bone.location = (1, 0, 0, 0), (0, 0, 0)


def export(target):
    os.makedirs(os.path.dirname(target), exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.export_scene.gltf(filepath=os.path.abspath(target), export_format='GLB', export_yup=True, export_animations=True,
                              export_animation_mode='ACTIONS', export_force_sampling=True, export_frame_range=False,
                              export_optimize_animation_size=True, export_skins=True, export_morph=False,
                              export_materials='EXPORT', export_image_format='AUTO')


def look(folder, armature):
    """Draws a few moments of every motion next to each other."""
    scene = bpy.context.scene
    scene.render.engine, scene.cycles.samples, scene.cycles.device = 'CYCLES', 6, 'CPU'
    scene.cycles.use_denoising = False
    scene.world = bpy.data.worlds.new("Sky")
    if not scene.world.node_tree:
        scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.7, 0.85, 1)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", 'SUN'))
    sun.data.energy, sun.rotation_euler = 3.0, (0.8, 0.2, 2.4)
    bpy.context.collection.objects.link(sun)
    bpy.ops.mesh.primitive_plane_add(size=20)
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(camera)
    scene.camera, camera.data.type, camera.data.ortho_scale = camera, 'ORTHO', 2.1
    scene.render.resolution_x = scene.render.resolution_y = 260
    wanted = sys.argv[sys.argv.index("--look") + 2:]
    for name, frames, _ in Motions.MOTIONS:
        if wanted and name not in wanted:
            continue
        for track in armature.animation_data.nla_tracks:
            track.mute = track.name != name
        pictures = []
        for view, eye in (("side", (5, 0.6, 1.4)), ("front", (2.2, 5, 1.6))):
            camera.location = eye
            camera.rotation_euler = (Vector((0, -0.05 if name[:5] != "GetUp" else -0.35, 0.86)) - Vector(eye)).to_track_quat('-Z', 'Y').to_euler()
            camera.location = Vector(eye) + Vector((0, 0 if name[:5] != "GetUp" else -0.3, 0))
            for i in range(8):
                scene.frame_set(round(frames * i / (8 if name[:5] != "GetUp" else 7)))
                scene.render.filepath = os.path.join(folder, "moment.png")
                bpy.ops.render.render(write_still=True)
                picture = bpy.data.images.load(scene.render.filepath, check_existing=False)
                pictures.append(np.array(picture.pixels[:], dtype=np.float32).reshape(260, 260, 4))
                bpy.data.images.remove(picture)
        rows = [np.concatenate(pictures[i:i + 8], 1) for i in (0, 8)]
        sheet = bpy.data.images.new("Sheet", 260 * 8, 520)
        sheet.pixels = np.concatenate(rows[::-1], 0).ravel()
        sheet.filepath_raw, sheet.file_format = os.path.join(folder, name + ".png"), 'PNG'
        sheet.save()


if __name__ == "__main__":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    skeleton = make_armature()
    make_person(skeleton)
    add_motions(skeleton)
    if "--look" in sys.argv:
        look(sys.argv[sys.argv.index("--look") + 1], skeleton)
    else:
        export(TARGET)
