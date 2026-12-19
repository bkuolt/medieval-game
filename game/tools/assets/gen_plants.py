"""Generate 11 High-Poly stylized medieval plants -> assets/models/natur/*.glb."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector
import medieval_kit as kit

OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "natur")


def _export_bm(bm: bmesh.types.BMesh, name: str, mats: list, filename: str):
    obj = kit.bmesh_to_object(bm, name, mats)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, filename)
    kit.finalize_and_export(path, include_animations=False)
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    print(f"Exported {filename}: {tris} tris")


def gen_oak_tree():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["foliage_a"], pal["foliage_b"], pal["foliage_c"]]
    bm = bmesh.new()

    trunk = [
        (Vector((0.0, 0.0, 0.0)), 0.56),
        (Vector((0.05, -0.04, 0.85)), 0.42),
        (Vector((0.10, 0.03, 1.85)), 0.34),
        (Vector((0.04, 0.05, 2.75)), 0.27),
        (Vector((0.0, 0.0, 3.45)), 0.18),
    ]
    for i in range(len(trunk) - 1):
        kit.add_branch_segment(bm, trunk[i][0], trunk[i + 1][0], trunk[i][1], trunk[i + 1][1], segs=24, mat_idx=0)

    for i in range(6):
        ang = i * (math.tau / 6.0) + 0.15
        p0 = Vector((math.cos(ang) * 0.28, math.sin(ang) * 0.28, 0.68))
        p1 = Vector((math.cos(ang) * 0.92, math.sin(ang) * 0.92, 0.02))
        kit.add_branch_segment(bm, p0, p1, 0.22, 0.07, segs=14, mat_idx=0)

    limbs = [
        (Vector((0.06, 0.04, 2.45)), Vector((1.35, -0.75, 3.85)), 0.19, 0.08),
        (Vector((0.04, 0.03, 2.55)), Vector((-1.32, -0.62, 3.95)), 0.19, 0.08),
        (Vector((0.02, 0.05, 2.65)), Vector((0.55, 1.38, 4.05)), 0.18, 0.07),
        (Vector((-0.02, 0.04, 2.70)), Vector((-0.85, 1.15, 4.15)), 0.17, 0.07),
        (Vector((0.05, -0.02, 2.85)), Vector((0.15, -1.35, 3.92)), 0.16, 0.06),
        (Vector((0.0, 0.0, 3.25)), Vector((0.05, 0.15, 4.85)), 0.15, 0.06),
    ]
    for p0, p1, r0, r1 in limbs:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=10, mat_idx=0)
        mid = p0.lerp(p1, 0.65)
        twig = mid + Vector((p1.y * 0.35, -p1.x * 0.35, 0.65))
        kit.add_branch_segment(bm, mid, twig, r1 * 1.1, 0.035, segs=7, mat_idx=0)

    clusters = [
        ((0.0, 0.0, 4.65), 1.65, (1.20, 1.15, 0.85), 1, 201),
        ((1.45, -0.72, 4.05), 1.25, (1.15, 1.10, 0.82), 2, 202),
        ((-1.42, -0.65, 4.12), 1.28, (1.12, 1.15, 0.84), 1, 203),
        ((0.62, 1.42, 4.22), 1.22, (1.10, 1.12, 0.82), 3, 204),
        ((-0.92, 1.18, 4.30), 1.20, (1.12, 1.08, 0.86), 2, 205),
        ((0.15, -1.42, 4.08), 1.18, (1.15, 1.08, 0.84), 2, 206),
        ((0.95, 0.85, 4.85), 1.10, (1.08, 1.08, 0.80), 2, 207),
        ((-0.88, -0.15, 5.05), 1.05, (1.10, 1.05, 0.82), 1, 208),
        ((0.05, 0.12, 5.55), 1.12, (1.08, 1.08, 0.80), 2, 209),
        ((1.95, 0.15, 3.85), 0.92, (1.05, 1.05, 0.85), 3, 210),
        ((-1.85, 0.35, 3.92), 0.94, (1.05, 1.05, 0.85), 2, 211),
    ]
    for c, r, sc, m, s in clusters:
        kit.add_icosphere(bm, r, 4, c, sc, jitter=0.10, seed=s, mat_idx=m, smooth=True)

    _export_bm(bm, "OakTree", mats, "oak_tree.glb")


def gen_pine_tree():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["foliage_pine_a"], pal["foliage_pine_b"]]
    bm = bmesh.new()

    kit.add_branch_segment(bm, Vector((0, 0, 0)), Vector((0, 0, 6.2)), 0.30, 0.04, segs=12, mat_idx=0)
    for i in range(5):
        ang = i * (math.tau / 5.0)
        kit.add_branch_segment(bm, Vector((math.cos(ang) * 0.18, math.sin(ang) * 0.18, 0.45)),
                               Vector((math.cos(ang) * 0.55, math.sin(ang) * 0.55, 0.02)), 0.13, 0.04, segs=8, mat_idx=0)

    rng = random.Random(303)
    tiers = [
        (1.65, 1.75, 12),
        (2.45, 1.52, 11),
        (3.25, 1.28, 10),
        (4.05, 1.05, 9),
        (4.80, 0.82, 8),
        (5.45, 0.58, 7),
        (6.05, 0.35, 6),
    ]
    for t_idx, (tz, spread, boughs) in enumerate(tiers):
        for b in range(boughs):
            ang = b * (math.tau / boughs) + t_idx * 0.35 + rng.uniform(-0.1, 0.1)
            dx, dy = math.cos(ang), math.sin(ang)
            b_len = spread * rng.uniform(0.92, 1.08)
            p_mid = Vector((dx * b_len * 0.52, dy * b_len * 0.52, tz - 0.14))
            p_tip = Vector((dx * b_len, dy * b_len, tz - 0.32))
            mat_i = 1 if (t_idx + b) % 2 == 0 else 2
            kit.add_icosphere(bm, b_len * 0.36, 3, tuple(p_mid), (1.1, 0.75, 0.55), jitter=0.12, seed=t_idx * 30 + b, mat_idx=mat_i, smooth=True)
            kit.add_icosphere(bm, b_len * 0.25, 3, tuple(p_tip), (1.0, 0.72, 0.48), jitter=0.14, seed=t_idx * 70 + b, mat_idx=mat_i, smooth=True)
    # Top needle spire
    kit.add_icosphere(bm, 0.30, 3, (0, 0, 6.42), (0.85, 0.85, 1.65), jitter=0.10, seed=999, mat_idx=2, smooth=True)

    _export_bm(bm, "PineTree", mats, "pine_tree.glb")


def gen_birch_tree():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_birch"], pal["oak_dark"], pal["foliage_birch"], pal["foliage_b"]]
    bm = bmesh.new()

    pts = [
        (Vector((0.0, 0.0, 0.0)), 0.20),
        (Vector((0.06, -0.02, 1.2)), 0.15),
        (Vector((-0.03, 0.04, 2.5)), 0.12),
        (Vector((0.04, 0.02, 3.8)), 0.08),
        (Vector((0.0, 0.0, 4.9)), 0.04),
    ]
    for i in range(len(pts) - 1):
        kit.add_branch_segment(bm, pts[i][0], pts[i + 1][0], pts[i][1], pts[i + 1][1], segs=20, mat_idx=0)
    # Dark birch bark lenticel rings/patches
    rng = random.Random(404)
    for z in [0.4, 0.85, 1.35, 1.85, 2.35, 2.9, 3.45]:
        ang = rng.uniform(0, math.tau)
        kit.add_box(bm, (0.28, 0.08, 0.06), (math.cos(ang) * 0.04, math.sin(ang) * 0.04, z), (0, 0, ang), mat_idx=1, bevel=0.01)

    limbs = [
        (Vector((0.0, 0.03, 2.65)), Vector((0.85, -0.45, 3.85)), 0.07, 0.025),
        (Vector((0.0, 0.03, 2.95)), Vector((-0.82, 0.35, 4.15)), 0.07, 0.025),
        (Vector((0.03, 0.02, 3.35)), Vector((0.45, 0.82, 4.65)), 0.06, 0.02),
        (Vector((0.02, 0.02, 3.65)), Vector((-0.55, -0.68, 4.95)), 0.055, 0.02),
    ]
    for p0, p1, r0, r1 in limbs:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=8, mat_idx=0)

    clusters = [
        ((0.0, 0.0, 5.15), 0.92, (1.05, 1.05, 0.95), 2, 410),
        ((0.88, -0.45, 4.05), 0.78, (1.08, 1.02, 0.88), 3, 411),
        ((-0.85, 0.38, 4.30), 0.80, (1.05, 1.08, 0.90), 2, 412),
        ((0.48, 0.85, 4.75), 0.76, (1.02, 1.05, 0.92), 2, 413),
        ((-0.58, -0.68, 5.05), 0.74, (1.05, 1.02, 0.90), 3, 414),
        ((0.25, -0.35, 5.65), 0.72, (1.0, 1.0, 0.95), 2, 415),
        ((-0.25, 0.42, 5.55), 0.68, (1.0, 1.0, 0.92), 3, 416),
    ]
    for c, r, sc, m, s in clusters:
        kit.add_icosphere(bm, r, 4, c, sc, jitter=0.12, seed=s, mat_idx=m, smooth=True)

    _export_bm(bm, "BirchTree", mats, "birch_tree.glb")


def gen_apple_tree_high_poly():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["foliage_a"], pal["foliage_b"], pal["foliage_c"], pal["apple_red"], pal["oak_dark"]]
    bm = bmesh.new()

    trunk_pts = [
        (Vector((0.0, 0.0, 0.0)), 0.38),
        (Vector((0.04, -0.02, 0.75)), 0.30),
        (Vector((0.08, 0.03, 1.55)), 0.25),
        (Vector((0.02, 0.04, 2.25)), 0.21),
        (Vector((0.0, 0.0, 2.75)), 0.14),
    ]
    for i in range(len(trunk_pts) - 1):
        kit.add_branch_segment(bm, trunk_pts[i][0], trunk_pts[i + 1][0], trunk_pts[i][1], trunk_pts[i + 1][1], segs=24, mat_idx=0)
    for ang in (0.2, 1.75, 3.3, 4.85):
        kit.add_branch_segment(bm, Vector((math.cos(ang) * 0.20, math.sin(ang) * 0.20, 0.50)),
                               Vector((math.cos(ang) * 0.60, math.sin(ang) * 0.60, 0.02)), 0.16, 0.05, segs=14, mat_idx=0)
    for p0, p1, r0, r1 in [
        (Vector((0.04, 0.03, 2.05)), Vector((0.92, -0.45, 3.05)), 0.14, 0.06),
        (Vector((0.02, 0.03, 2.15)), Vector((-0.86, -0.35, 3.15)), 0.14, 0.06),
        (Vector((0.01, 0.04, 2.20)), Vector((0.28, 0.88, 3.25)), 0.13, 0.05),
        (Vector((0.0, 0.02, 2.35)), Vector((-0.32, 0.48, 3.55)), 0.12, 0.05),
    ]:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=14, mat_idx=0)

    clusters = [
        ((0.0, 0.0, 3.65), 1.25, (1.15, 1.15, 0.88), 1, 101),
        ((0.92, -0.42, 3.20), 0.92, (1.10, 1.05, 0.86), 2, 102),
        ((-0.88, -0.38, 3.28), 0.95, (1.08, 1.08, 0.88), 1, 103),
        ((0.22, 0.88, 3.35), 0.92, (1.05, 1.10, 0.85), 3, 104),
        ((-0.45, 0.68, 3.48), 0.86, (1.05, 1.02, 0.90), 2, 105),
        ((0.15, -0.78, 3.30), 0.85, (1.12, 1.02, 0.85), 2, 106),
        ((0.05, 0.05, 4.35), 0.88, (1.05, 1.05, 0.82), 2, 107),
    ]
    for c, r, sc, m, s in clusters:
        kit.add_icosphere(bm, r, 4, c, sc, jitter=0.10, seed=s, mat_idx=m, smooth=True)

    apples = [
        (1.18, -1.12, 3.05), (1.72, -0.45, 3.30), (0.65, -1.48, 3.18),
        (-1.05, -1.12, 3.10), (-1.62, -0.32, 3.40), (-0.42, -1.42, 3.48),
        (1.38, 0.42, 3.18), (0.92, 1.28, 3.22), (0.18, 1.65, 3.40),
        (-0.92, 1.32, 3.28), (-1.42, 0.62, 3.38), (0.62, -0.62, 4.25),
        (-0.72, -0.48, 4.22), (0.72, 0.68, 4.18), (-0.35, 0.88, 4.28),
        (1.48, -0.92, 2.95), (-1.38, -0.82, 2.98), (1.05, 0.88, 3.62),
        (-1.18, 0.18, 3.75), (0.10, -1.48, 3.02), (0.42, 1.35, 3.82),
    ]
    for idx, (ax, ay, az) in enumerate(apples):
        kit.add_icosphere(bm, 0.095, 3, (ax, ay, az), (1.0, 1.0, 0.92), jitter=0.03, seed=idx + 500, mat_idx=4, smooth=True)
        kit.add_cylinder(bm, 0.010, 0.008, 0.05, 8, (ax, ay, az + 0.09), (0.15, -0.1, 0.0), mat_idx=5)

    _export_bm(bm, "AppleTree", mats, "apple_tree.glb")


def gen_wheat_field():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["soil_dark"], pal["wheat_stalk"], pal["wheat_gold"]]
    bm = bmesh.new()

    # Fenced 4x4m bed with soil furrows
    kit.add_box(bm, (4.0, 4.0, 0.08), (0, 0, 0.04), mat_idx=2, bevel=0.015)
    for row_x in range(-3, 4):
        kit.add_cylinder(bm, 0.14, 0.10, 3.7, 8, (row_x * 0.5, 0, 0.07), (math.pi * 0.5, 0, 0), mat_idx=2)
    for a, b in (((-2, -2, 0), (2, -2, 0)), ((2, -2, 0), (2, 2, 0)), ((2, 2, 0), (-2, 2, 0)), ((-2, 2, 0), (-2, -2, 0))):
        kit.add_wooden_fence_run(bm, a, b, 0, 1, height=0.62, post_spacing=1.33)

    rng = random.Random(505)
    for gx in range(14):
        for gy in range(14):
            cx = -1.72 + gx * 0.265 + rng.uniform(-0.04, 0.04)
            cy = -1.72 + gy * 0.265 + rng.uniform(-0.04, 0.04)
            for s in range(2):
                sx = cx + rng.uniform(-0.06, 0.06)
                sy = cy + rng.uniform(-0.06, 0.06)
                h = rng.uniform(0.78, 1.08)
                lean_x, lean_y = rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18)
                p0 = Vector((sx, sy, 0.06))
                p1 = Vector((sx + lean_x * 0.5, sy + lean_y * 0.5, 0.06 + h * 0.65))
                p2 = Vector((sx + lean_x * 1.1, sy + lean_y * 1.1, 0.06 + h))
                kit.add_branch_segment(bm, p0, p1, 0.025, 0.018, segs=7, mat_idx=3)
                kit.add_branch_segment(bm, p1, p2, 0.042, 0.015, segs=8, mat_idx=4)

    _export_bm(bm, "WheatField", mats, "wheat_field.glb")


def gen_vegetable_patch():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["soil_dark"], pal["cabbage_outer"], pal["cabbage_inner"], pal["pumpkin_orange"], pal["foliage_a"]]
    bm = bmesh.new()

    kit.add_box(bm, (4.0, 4.0, 0.08), (0, 0, 0.04), mat_idx=2, bevel=0.015)
    for a, b in (((-2, -2, 0), (2, -2, 0)), ((2, -2, 0), (2, 2, 0)), ((2, 2, 0), (-2, 2, 0)), ((-2, 2, 0), (-2, -2, 0))):
        kit.add_wooden_fence_run(bm, a, b, 0, 1, height=0.60, post_spacing=1.33)

    # 8 Multi-layered cabbages on left half (High Poly subdiv=3)
    for i in range(2):
        for j in range(4):
            cx, cy = -1.35 + i * 0.72, -1.25 + j * 0.82
            kit.add_icosphere(bm, 0.19, 3, (cx, cy, 0.18), (1.05, 1.05, 0.88), jitter=0.04, seed=i * 10 + j, mat_idx=4, smooth=True)
            for k in range(6):
                ang = k * (math.tau / 6.0) + i * 0.4
                lx, ly = cx + math.cos(ang) * 0.16, cy + math.sin(ang) * 0.16
                kit.add_icosphere(bm, 0.13, 3, (lx, ly, 0.16), (0.85, 1.15, 0.72), jitter=0.05, seed=k + 50, mat_idx=3, smooth=True)

    # 5 Ribbed pumpkins on right half (8 lobes, subdiv=3)
    pumpkins = [(0.55, -1.15, 0.28), (1.25, -0.65, 0.34), (0.68, 0.15, 0.31), (1.28, 0.95, 0.26), (0.55, 1.25, 0.32)]
    for idx, (px, py, pr) in enumerate(pumpkins):
        for lobe in range(8):
            ang = lobe * (math.tau / 8.0)
            kit.add_icosphere(bm, pr * 0.76, 3, (px + math.cos(ang) * pr * 0.28, py + math.sin(ang) * pr * 0.28, pr * 0.75 + 0.06),
                              (0.85, 0.85, 0.88), mat_idx=5, smooth=True)
        kit.add_branch_segment(bm, Vector((px, py, pr * 1.4)), Vector((px + 0.04, py + 0.03, pr * 1.4 + 0.14)), 0.035, 0.015, segs=10, mat_idx=6)

    _export_bm(bm, "VegetablePatch", mats, "vegetable_patch.glb")


def gen_berry_bush():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["foliage_a"], pal["foliage_b"], pal["foliage_c"], pal["berry_red"], pal["flower_white"]]
    bm = bmesh.new()

    rng = random.Random(606)
    for i in range(6):
        ang = i * (math.tau / 6.0)
        kit.add_branch_segment(bm, Vector((0, 0, 0)), Vector((math.cos(ang) * 0.45, math.sin(ang) * 0.45, 0.55)), 0.06, 0.02, segs=7, mat_idx=0)
    mounds = [
        ((0.0, 0.0, 0.58), 0.58, (1.15, 1.15, 0.85), 1, 61),
        ((0.42, -0.25, 0.48), 0.45, (1.05, 1.05, 0.88), 2, 62),
        ((-0.40, -0.22, 0.50), 0.46, (1.08, 1.02, 0.85), 3, 63),
        ((0.12, 0.45, 0.48), 0.45, (1.05, 1.08, 0.85), 2, 64),
        ((-0.28, 0.35, 0.52), 0.42, (1.02, 1.05, 0.90), 1, 65),
        ((0.02, 0.02, 0.92), 0.42, (1.0, 1.0, 0.82), 2, 66),
    ]
    for c, r, sc, m, s in mounds:
        kit.add_icosphere(bm, r, 4, c, sc, jitter=0.12, seed=s, mat_idx=m, smooth=True)

    for i in range(44):
        ang = rng.uniform(0, math.tau)
        elev = rng.uniform(0.15, 1.1)
        rad = rng.uniform(0.55, 0.82) * math.cos(elev * 0.6)
        bx, by, bz = math.cos(ang) * rad, math.sin(ang) * rad, 0.38 + math.sin(elev) * 0.58
        is_blossom = (i % 5 == 0)
        kit.add_icosphere(bm, 0.038 if not is_blossom else 0.042, 3, (bx, by, bz), (1, 1, 0.9), mat_idx=5 if is_blossom else 4, smooth=True)

    _export_bm(bm, "BerryBush", mats, "berry_bush.glb")


def gen_wildflower_cluster():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["flower_red"], pal["flower_blue"], pal["flower_white"], pal["flower_yellow"]]
    bm = bmesh.new()

    rng = random.Random(707)
    # Lush grass tufts
    for i in range(28):
        ang = rng.uniform(0, math.tau)
        dist = rng.uniform(0.05, 0.62)
        gx, gy = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(0.28, 0.52)
        kit.add_branch_segment(bm, Vector((gx, gy, 0.0)), Vector((gx + math.cos(ang) * 0.14, gy + math.sin(ang) * 0.14, h)),
                               0.035, 0.004, segs=5, mat_idx=0 if i % 2 == 0 else 1)

    # 20 Multi-petal flowers (red poppies, blue cornflowers, white daisies) - High Poly
    for i in range(20):
        ang = i * (math.tau / 20.0) + rng.uniform(-0.15, 0.15)
        dist = rng.uniform(0.14, 0.62)
        fx, fy = math.cos(ang) * dist, math.sin(ang) * dist
        fz = rng.uniform(0.32, 0.58)
        kit.add_branch_segment(bm, Vector((fx, fy, 0.0)), Vector((fx, fy, fz)), 0.016, 0.010, segs=8, mat_idx=0)
        petal_mat = 2 + (i % 3)
        kit.add_icosphere(bm, 0.036, 2, (fx, fy, fz + 0.01), (1, 1, 0.6), mat_idx=5, smooth=True)
        for p in range(7):
            pa = p * (math.tau / 7.0)
            kit.add_icosphere(bm, 0.045, 2, (fx + math.cos(pa) * 0.055, fy + math.sin(pa) * 0.055, fz),
                              (1.1, 0.75, 0.35), mat_idx=petal_mat, smooth=True)

    _export_bm(bm, "WildflowerCluster", mats, "wildflower_cluster.glb")


def gen_forest_fern():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["foliage_c"]]
    bm = bmesh.new()

    kit.add_icosphere(bm, 0.12, 2, (0, 0, 0.06), (1.2, 1.2, 0.7), mat_idx=2, smooth=True)
    rng = random.Random(808)
    for f in range(14):
        ang = f * (math.tau / 14.0) + rng.uniform(-0.1, 0.1)
        dx, dy = math.cos(ang), math.sin(ang)
        frond_len = rng.uniform(0.75, 1.05)
        arch_h = rng.uniform(0.45, 0.68)
        segs = 8
        prev = Vector((0, 0, 0.06))
        for s in range(1, segs + 1):
            t = s / segs
            r = t * frond_len
            z = 0.06 + math.sin(t * math.pi * 0.72) * arch_h
            cur = Vector((dx * r, dy * r, z))
            kit.add_branch_segment(bm, prev, cur, 0.022 * (1.1 - t * 0.7), 0.015 * (1.1 - t * 0.7), segs=7, mat_idx=2)
            # Paired leaflets (pinnae)
            perp = Vector((-dy, dx, 0.0))
            leaf_w = 0.18 * math.sin(t * math.pi) + 0.03
            for side in (-1.0, 1.0):
                lp = cur + perp * (side * leaf_w * 0.55)
                kit.add_icosphere(bm, leaf_w * 0.45, 2, tuple(lp), (1.2, 0.55, 0.22), mat_idx=0 if f % 2 == 0 else 1, smooth=True)
            prev = cur

    _export_bm(bm, "ForestFern", mats, "forest_fern.glb")


def gen_river_reeds():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_cobble"], pal["foliage_a"], pal["foliage_b"], pal["reed_head"]]
    bm = bmesh.new()

    rng = random.Random(909)
    for p in range(8):
        ang = p * (math.tau / 8.0)
        kit.add_icosphere(bm, rng.uniform(0.10, 0.18), 3, (math.cos(ang) * 0.28, math.sin(ang) * 0.28, 0.06),
                          (1.2, 0.9, 0.65), jitter=0.10, seed=p + 90, mat_idx=0, smooth=True)
    for i in range(32):
        ang = rng.uniform(0, math.tau)
        dist = rng.uniform(0.05, 0.45)
        rx, ry = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(0.95, 1.55)
        bend = Vector((math.cos(ang) * 0.22, math.sin(ang) * 0.22, 0))
        p0 = Vector((rx, ry, 0.02))
        p1 = Vector((rx, ry, h * 0.55)) + bend * 0.35
        p2 = Vector((rx, ry, h)) + bend
        kit.add_branch_segment(bm, p0, p1, 0.024, 0.016, segs=10, mat_idx=1 if i % 2 == 0 else 2)
        kit.add_branch_segment(bm, p1, p2, 0.016, 0.004, segs=10, mat_idx=1 if i % 2 == 0 else 2)
        if i < 11:
            c0 = p1.lerp(p2, 0.35)
            c1 = p1.lerp(p2, 0.72)
            kit.add_branch_segment(bm, c0, c1, 0.044, 0.040, segs=16, mat_idx=3)

    _export_bm(bm, "RiverReeds", mats, "river_reeds.glb")


def gen_sunflower_clump():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["sunflower_petal"], pal["sunflower_center"]]
    bm = bmesh.new()

    rng = random.Random(1010)
    for i in range(8):
        ang = i * (math.tau / 8.0) + 0.2
        dist = 0.08 if i == 0 else rng.uniform(0.24, 0.48)
        sx, sy = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(1.25, 1.75)
        kit.add_branch_segment(bm, Vector((sx, sy, 0.0)), Vector((sx * 1.15, sy * 1.15, h)), 0.038, 0.022, segs=14, mat_idx=0)
        # Broad stem leaves
        for lz in (h * 0.35, h * 0.62):
            la = ang + lz * 2.0
            kit.add_icosphere(bm, 0.16, 3, (sx + math.cos(la) * 0.14, sy + math.sin(la) * 0.14, lz),
                              (1.25, 0.85, 0.25), mat_idx=1, smooth=True)
        # Sunflower disc tilted slightly toward sun (-Y)
        hx, hy, hz = sx * 1.15, sy * 1.15, h + 0.04
        kit.add_icosphere(bm, 0.16, 3, (hx, hy - 0.03, hz), (1.0, 0.45, 1.0), mat_idx=3, smooth=True)
        for p in range(16):
            pa = p * (math.tau / 16.0)
            px = hx + math.cos(pa) * 0.21
            pz = hz + math.sin(pa) * 0.21
            kit.add_icosphere(bm, 0.075, 2, (px, hy - 0.04, pz), (1.2, 0.35, 0.65), mat_idx=2, smooth=True)

    _export_bm(bm, "SunflowerClump", mats, "sunflower_clump.glb")


if __name__ == "__main__":
    gen_oak_tree()
    gen_pine_tree()
    gen_birch_tree()
    gen_apple_tree_high_poly()
    gen_wheat_field()
    gen_vegetable_patch()
    gen_berry_bush()
    gen_wildflower_cluster()
    gen_forest_fern()
    gen_river_reeds()
    gen_sunflower_clump()
