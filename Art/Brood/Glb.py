"""Writes .glb files (glTF 2.0): meshes that bend with bones, their materials and their pictures."""

import json
import math
import struct
from pathlib import Path

import numpy as np

from Sculpt import unit


def turned(points):
    """From X right, Y ahead, Z up to glTF's X right, Y up, -Z ahead"""
    points = np.asarray(points, float)
    return np.stack([points[..., 0], points[..., 2], -points[..., 1]], -1)


def quaternion(m):
    """x, y, z, w of a rotation matrix whose columns are the axes"""
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1.0) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, 0.25 * s]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(max(1.0 + m[i, i] - m[j, j] - m[k, k], 1e-12)) * 2
        q = [0.0] * 4
        q[i], q[j], q[k], q[3] = 0.25 * s, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s, (m[k, j] - m[j, k]) / s
    return np.array(q) / np.linalg.norm(q)


def bone_matrix(bone):
    """Where a bone is: it begins at its start, Y runs along it, and Z points to its back."""
    start, end, up = turned(bone['start']), turned(bone['end']), turned(bone['up'])
    y = unit(end - start)
    z = up - y * np.dot(up, y)
    if np.linalg.norm(z) < 1e-4:
        z = np.cross(y, [1.0, 0.0, 0.0] if abs(y[0]) < 0.9 else [0.0, 0.0, 1.0])
    z = unit(z)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(y, z), y, z, start
    return m


class Glb:
    def __init__(self, name):
        self.data = bytearray()
        self.json = dict(asset=dict(version="2.0", generator="Pillar Art/Brood"), scene=0, scenes=[dict(name=name, nodes=[0])],
                         nodes=[dict(name=name, children=[])], meshes=[], accessors=[], bufferViews=[], buffers=[dict(byteLength=0)])
        self.places = {}     # The matrix of every bone
        self.numbers = {}    # The node of every bone

    def _view(self, raw, target=None):
        self.data += b"\0" * (-len(self.data) % 4)
        view = dict(buffer=0, byteOffset=len(self.data), byteLength=len(raw))
        if target:
            view["target"] = target
        self.data += raw
        self.json["bufferViews"].append(view)
        return len(self.json["bufferViews"]) - 1

    def _accessor(self, array, kind, target=None, limits=False, normalized=False):
        array = np.ascontiguousarray(array)
        component = {"float32": 5126, "uint32": 5125, "uint16": 5123, "uint8": 5121}[array.dtype.name]
        accessor = dict(bufferView=self._view(array.tobytes(), target), componentType=component, count=len(array), type=kind)
        if limits:
            accessor["min"], accessor["max"] = array.min(0).tolist(), array.max(0).tolist()
        if normalized:
            accessor["normalized"] = True
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def picture(self, path):
        path = Path(path)
        view = self._view(path.read_bytes())
        self.json.setdefault("images", []).append(dict(name=path.stem, mimeType="image/png" if path.suffix == ".png" else "image/jpeg", bufferView=view))
        self.json.setdefault("samplers", [dict(magFilter=9729, minFilter=9987, wrapS=10497, wrapT=10497)])
        self.json.setdefault("textures", []).append(dict(sampler=0, source=len(self.json["images"]) - 1))
        return len(self.json["textures"]) - 1

    def material(self, name, color=(1, 1, 1, 1), roughness=1.0, picture=None, surface=None, normal=None, glow=(0, 0, 0), glow_strength=1.0, glow_picture=None,
                 blend=False, two_sided=False, extras=None, cutoff=None):
        def linear(c):
            return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
        look = dict(baseColorFactor=[linear(c) for c in color[:3]] + [color[3]], metallicFactor=0.0, roughnessFactor=roughness)
        material = dict(name=name, pbrMetallicRoughness=look)
        if picture is not None:
            look["baseColorTexture"] = dict(index=picture)
        if surface is not None:
            look["metallicRoughnessTexture"] = dict(index=surface)
            material["occlusionTexture"] = dict(index=surface)
        if normal is not None:
            material["normalTexture"] = dict(index=normal)
        if max(glow) > 0:
            material["emissiveFactor"] = [linear(c) for c in glow]
            if glow_strength != 1.0:
                material["extensions"] = dict(KHR_materials_emissive_strength=dict(emissiveStrength=glow_strength))
                self.json["extensionsUsed"] = ["KHR_materials_emissive_strength"]
        if glow_picture is not None:
            material["emissiveTexture"] = dict(index=glow_picture)
        if blend:
            material["alphaMode"] = "BLEND"
        if cutoff:                      # Where the picture has less alpha than this, there is nothing
            material["alphaMode"], material["alphaCutoff"] = "MASK", cutoff
        if two_sided:
            material["doubleSided"] = True
        if extras:
            material["extras"] = extras
        self.json.setdefault("materials", []).append(material)
        return len(self.json["materials"]) - 1

    def skeleton(self, bones, rename=lambda name: name):
        """Adds the bones as nodes below the root. bones: as in Skeleton, parents first."""
        for name, bone in bones.items():
            new = rename(name)
            place = bone_matrix(bone)
            parent = self.numbers[rename(bone['parent'])] if bone['parent'] else 0
            local = np.linalg.inv(self.places[rename(bone['parent'])]) @ place if bone['parent'] else place
            self.json["nodes"].append(dict(name=new, translation=local[:3, 3].tolist(), rotation=quaternion(local[:3, :3]).tolist()))
            number = len(self.json["nodes"]) - 1
            self.json["nodes"][parent].setdefault("children", []).append(number)
            self.places[new], self.numbers[new] = place, number

    def empty(self, name, parent, place):
        """A node without a mesh that marks a place. place: a matrix in glTF's axes"""
        local = np.linalg.inv(self.places[parent]) @ place if parent else place
        self.json["nodes"].append(dict(name=name, translation=local[:3, 3].tolist(), rotation=quaternion(local[:3, :3]).tolist()))
        number = len(self.json["nodes"]) - 1
        self.json["nodes"][self.numbers[parent] if parent else 0].setdefault("children", []).append(number)
        self.places[name], self.numbers[name] = place, number

    def mesh(self, name, parts, names=None):
        """parts: (points, normals, uv, triangles, weights, material), all in the workshop's axes. uv is measured from
        the bottom of the picture. weights: a table with a column for each of names."""
        primitives, joints = [], []
        if names is not None:
            used = np.flatnonzero(np.any([part[4].max(0) > 0 for part in parts], axis=0))
            joints = [names[i] for i in used]
        for points, normals, uv, triangles, weights, material in parts:
            attributes = dict(POSITION=self._accessor(turned(points).astype(np.float32), "VEC3", 34962, limits=True),
                              NORMAL=self._accessor(unit(turned(normals)).astype(np.float32), "VEC3", 34962),
                              TEXCOORD_0=self._accessor(np.stack([uv[:, 0], 1 - uv[:, 1]], 1).astype(np.float32), "VEC2", 34962))
            if names is not None:
                own = np.pad(weights[:, used], ((0, 0), (0, max(4 - len(used), 0))))
                order = np.argsort(-own, axis=1)[:, :4]
                best = np.take_along_axis(own, order, 1)
                best /= best.sum(1, keepdims=True)
                attributes["JOINTS_0"] = self._accessor(np.where(best > 0, order, 0).astype(np.uint16), "VEC4", 34962)
                attributes["WEIGHTS_0"] = self._accessor(best.astype(np.float32), "VEC4", 34962)
            primitives.append(dict(attributes=attributes, indices=self._accessor(triangles.astype(np.uint32).ravel(), "SCALAR", 34963), material=material))
        self.json["meshes"].append(dict(name=name, primitives=primitives))
        node = dict(name=name, mesh=len(self.json["meshes"]) - 1)
        if names is not None:
            matrices = np.array([np.linalg.inv(self.places[joint]).T for joint in joints], np.float32)
            self.json.setdefault("skins", []).append(dict(name=name, joints=[self.numbers[joint] for joint in joints], inverseBindMatrices=self._accessor(matrices.reshape(-1, 16), "MAT4")))
            node["skin"] = len(self.json["skins"]) - 1
        self.json["nodes"].append(node)
        self.json["nodes"][0]["children"].append(len(self.json["nodes"]) - 1)
        return len(joints)

    def shape(self, name, parts):
        """A mesh that several objects can show. parts: (points, normals, uv, triangles, material), already in glTF's axes. Gives its number."""
        primitives = []
        for points, normals, uv, triangles, material in parts:
            attributes = dict(POSITION=self._accessor(points.astype(np.float32), "VEC3", 34962, limits=True),
                              NORMAL=self._accessor(unit(normals).astype(np.float32), "VEC3", 34962),
                              TEXCOORD_0=self._accessor(np.stack([uv[:, 0], 1 - uv[:, 1]], 1).astype(np.float32), "VEC2", 34962))
            primitives.append(dict(attributes=attributes, indices=self._accessor(triangles.astype(np.uint32).ravel(), "SCALAR", 34963), material=material))
        self.json["meshes"].append(dict(name=name, primitives=primitives))
        return len(self.json["meshes"]) - 1

    def thing(self, name, place, shape=None, size=None):
        """An object with an origin of its own, directly below the root. place: a matrix in glTF's axes. Without a shape it only marks
        a place, and size can say how large that is."""
        node = dict(name=name, translation=place[:3, 3].tolist(), rotation=quaternion(place[:3, :3]).tolist())
        if shape is not None:
            node["mesh"] = shape
        if size is not None:
            node["scale"] = [float(value) for value in size]
        self.json["nodes"].append(node)
        self.json["nodes"][0]["children"].append(len(self.json["nodes"]) - 1)

    def write(self, path):
        self.data += b"\0" * (-len(self.data) % 4)
        self.json["buffers"][0]["byteLength"] = len(self.data)
        text = json.dumps(self.json, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        size = 12 + 8 + len(text) + 8 + len(self.data)
        Path(path).write_bytes(struct.pack("<III", 0x46546C67, 2, size) + struct.pack("<II", len(text), 0x4E4F534A) + text +
                               struct.pack("<II", len(self.data), 0x004E4942) + bytes(self.data))
        return size
