"""Generate high-detail stylized apple tree -> assets/models/natur/apple_tree.glb."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Matrix, Vector
import medieval_kit as kit


def add_branch_segment(bm, p0: Vector, p1: Vector, r0: float, r1: float, segs: int, mat_idx: int):
    vec = p1 - p0
    length = vec.length
    if length < 1e-4:
        return
    mid = (p0 + p1) * 0.5
    quat = Vector((0, 0, 1)).rotation_difference(vec.normalized())
    temp = bmesh.new()
    bmesh.ops.create_cone(
        temp,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=r0,
        radius2=r1,
        depth=length,
    )
    bmesh.ops.transform(temp, matrix=Matrix.Translation(mid) @ quat.to_matrix().to_4x4(), verts=temp.verts)
    for f in temp.faces:
        f.material_index = mat_idx
        f.smooth = True
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def build_apple_tree(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["bark_brown"],   # 0
        pal["foliage_a"],    # 1
        pal["foliage_b"],    # 2
        pal["foliage_c"],    # 3
        pal["apple_red"],    # 4
        pal["oak_dark"],     # 5 (apple stems)
    ]

    bm = bmesh.new()

    # 1. Organic curved main trunk (0.0 -> 2.75 m)
    trunk_pts = [
        (Vector((0.0, 0.0, 0.0)), 0.36),
        (Vector((0.04, -0.02, 0.75)), 0.28),
        (Vector((0.08, 0.03, 1.55)), 0.24),
        (Vector((0.02, 0.04, 2.25)), 0.20),
        (Vector((0.0, 0.0, 2.75)), 0.14),
    ]
    for i in range(len(trunk_pts) - 1):
        p0, r0 = trunk_pts[i]
        p1, r1 = trunk_pts[i + 1]
        add_branch_segment(bm, p0, p1, r0, r1, 10, 0)

    # 2. Flared roots gripping ground at z=0
    root_angles = [0.2, 1.75, 3.3, 4.85]
    for ang in root_angles:
        rx, ry = math.cos(ang), math.sin(ang)
        p0 = Vector((rx * 0.20, ry * 0.20, 0.48))
        p1 = Vector((rx * 0.58, ry * 0.58, 0.02))
        add_branch_segment(bm, p0, p1, 0.15, 0.05, 7, 0)

    # 3. Four primary limbs into the canopy
    limbs = [
        (Vector((0.04, 0.03, 2.05)), Vector((0.88, -0.45, 3.05)), 0.13, 0.06),
        (Vector((0.02, 0.03, 2.15)), Vector((-0.82, -0.35, 3.15)), 0.13, 0.06),
        (Vector((0.01, 0.04, 2.20)), Vector((0.25, 0.85, 3.25)), 0.12, 0.05),
        (Vector((0.0, 0.02, 2.35)), Vector((-0.30, 0.45, 3.55)), 0.11, 0.05),
    ]
    for p0, p1, r0, r1 in limbs:
        add_branch_segment(bm, p0, p1, r0, r1, 7, 0)

    # 4. Layered stylized foliage clusters (7 overlapping sculpted blobs)
    clusters = [
        # (center, radius, scale_xyz, mat_idx, seed)
        ((0.0, 0.0, 3.65), 1.25, (1.15, 1.15, 0.88), 1, 101),
        ((0.92, -0.42, 3.20), 0.92, (1.10, 1.05, 0.86), 2, 102),
        ((-0.88, -0.38, 3.28), 0.95, (1.08, 1.08, 0.88), 1, 103),
        ((0.22, 0.88, 3.35), 0.92, (1.05, 1.10, 0.85), 3, 104),
        ((-0.45, 0.68, 3.48), 0.86, (1.05, 1.02, 0.90), 2, 105),
        ((0.15, -0.78, 3.30), 0.85, (1.12, 1.02, 0.85), 2, 106),
        ((0.05, 0.05, 4.35), 0.88, (1.05, 1.05, 0.82), 2, 107),
    ]
    for center, rad, sc, midx, seed in clusters:
        kit.add_icosphere(bm, rad, 2, center, sc, jitter=0.14, seed=seed, mat_idx=midx, smooth=False)

    # 5. Glossy red apples positioned clearly on outer canopy surface
    rng = random.Random(77)
    apple_anchors = [
        (1.18, -1.12, 3.05), (1.72, -0.45, 3.30), (0.65, -1.48, 3.18),
        (-1.05, -1.12, 3.10), (-1.62, -0.32, 3.40), (-0.42, -1.42, 3.48),
        (1.38, 0.42, 3.18), (0.92, 1.28, 3.22), (0.18, 1.65, 3.40),
        (-0.92, 1.32, 3.28), (-1.42, 0.62, 3.38), (0.62, -0.62, 4.25),
        (-0.72, -0.48, 4.22), (0.72, 0.68, 4.18), (-0.35, 0.88, 4.28),
        (1.48, -0.92, 2.95), (-1.38, -0.82, 2.98), (1.05, 0.88, 3.62),
        (-1.18, 0.18, 3.75), (0.10, -1.48, 3.02), (0.42, 1.35, 3.82),
    ]
    for idx, (ax, ay, az) in enumerate(apple_anchors):
        r_apple = rng.uniform(0.085, 0.105)
        kit.add_icosphere(bm, r_apple, 1, (ax, ay, az), (1.0, 1.0, 0.92), jitter=0.04, seed=idx + 500, mat_idx=4, smooth=True)
        # Tiny stem on top
        kit.add_cylinder(bm, 0.010, 0.008, 0.05, 5, (ax, ay, az + r_apple * 0.95), (0.15, -0.1, 0.0), mat_idx=5)

    obj = kit.bmesh_to_object(bm, "AppleTree", mats)
    # Clamp min.z to exactly 0.0
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    kit.finalize_and_export(out_path, include_animations=False)
    print(f"Exported {out_path} with {sum(len(p.vertices)-2 for p in obj.data.polygons)} tris")


if __name__ == "__main__":
    build_apple_tree(os.path.join(ROOT_DIR, "assets", "models", "natur", "apple_tree.glb"))
