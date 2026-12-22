"""Generate High-Poly Watermill / Sawmill with WaterWheel node -> assets/models/gebaeude/watermill.glb."""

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


def build_watermill(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["stone_cobble"],  # 0
        pal["stone_dark"],    # 1
        pal["oak_dark"],      # 2
        pal["wood_warm"],     # 3
        pal["wood_light"],    # 4
        pal["roof_moss"],     # 5
        pal["iron_dark"],     # 6
        pal["bark_brown"],    # 7
    ]

    bm = bmesh.new()
    rng = random.Random(512)

    # 1. Heavy stone stream-bank wall on left (-X) + timber deck floor
    kit.add_box(bm, (1.15, 4.9, 1.35), (-1.75, 0.0, 0.675), mat_idx=1, bevel=0.04)
    for row in range(4):
        for j in range(10):
            sy = -2.25 + j * 0.50 + rng.uniform(-0.03, 0.03)
            sz = 0.20 + row * 0.32
            kit.add_box(bm, (0.35, 0.44, 0.28), (-2.30, sy, sz), (0, 0, rng.uniform(-0.05, 0.05)),
                        mat_idx=0 if rng.random() > 0.3 else 1, bevel=0.03)
    # Raised timber sawmill floor
    for i in range(14):
        py = -2.20 + i * 0.34
        kit.add_box(bm, (3.65, 0.31, 0.14), (0.65, py, 0.10), mat_idx=3 if i % 2 == 0 else 4, bevel=0.015)

    # 2. Open timber-frame sawmill pavilion (6 heavy oak posts + knee braces + trusses)
    for px in (-1.20, 2.35):
        for py in (-2.05, 0.0, 2.05):
            kit.add_box(bm, (0.20, 0.20, 2.75), (px, py, 1.42), mat_idx=2, bevel=0.02)
    for py in (-2.05, 0.0, 2.05):
        kit.add_box(bm, (3.85, 0.18, 0.20), (0.58, py, 2.75), mat_idx=2, bevel=0.02)
        kit.add_box(bm, (0.16, 0.16, 1.45), (0.58, py, 3.48), mat_idx=2, bevel=0.015)
        for sx in (-1.0, 1.0):
            kit.add_box(bm, (2.35, 0.16, 0.16), (0.58 + sx * 0.98, py, 3.45), (0, sx * 0.70, 0), mat_idx=2, bevel=0.015)
            # Knee braces
            kit.add_box(bm, (0.85, 0.11, 0.11), ((1.95 if sx > 0 else -0.80), py, 2.35), (0, sx * 0.78, 0), mat_idx=2, bevel=0.01)

    for px in (-1.20, 2.35):
        kit.add_box(bm, (0.18, 4.55, 0.20), (px, 0.0, 2.75), mat_idx=2, bevel=0.02)
    kit.add_box(bm, (0.18, 4.85, 0.20), (0.58, 0.0, 4.20), mat_idx=2, bevel=0.02)

    # 3. High-Poly split wooden shingle gable roof (individual varied planks!)
    pitch = math.atan2(1.48, 1.85)
    slope_len = math.hypot(1.85, 1.48) + 0.55
    for sx in (-1.0, 1.0):
        mid = slope_len * 0.5
        cx = 0.58 + sx * (mid * math.cos(pitch))
        cz = 4.22 - mid * math.sin(pitch) - 0.04
        kit.add_box(bm, (slope_len, 4.80, 0.08), (cx, 0.0, cz), (0.0, sx * pitch, 0.0), mat_idx=2)
        for row in range(6):
            d_r = (row + 0.5) * (slope_len / 6.0)
            rx = 0.58 + sx * (d_r * math.cos(pitch))
            rz = 4.24 - d_r * math.sin(pitch) + 0.03
            cols = 12
            for c in range(cols):
                ry = -2.25 + (c + 0.5) * (4.50 / cols)
                m = 5 if rng.random() < 0.09 else (3 if rng.random() > 0.35 else 4)
                kit.add_box(
                    bm,
                    ((slope_len / 6.0) * 1.15, (4.50 / cols) * 0.94, 0.045),
                    (rx, ry, rz),
                    (rng.uniform(-0.03, 0.03), sx * (pitch - 0.04) + rng.uniform(-0.02, 0.02), rng.uniform(-0.02, 0.02)),
                    mat_idx=m,
                    bevel=0.008,
                )

    # 4. Interior sawmill bench, clamped log, steel saw blade, planks & axe stump
    kit.add_box(bm, (1.15, 2.55, 0.14), (0.65, 0.0, 0.85), mat_idx=2, bevel=0.015)
    for lx in (0.20, 1.10):
        for ly in (-1.05, 1.05):
            kit.add_box(bm, (0.12, 0.12, 0.82), (lx, ly, 0.42), mat_idx=2)
    kit.add_cylinder(bm, 0.22, 0.20, 2.65, 12, (0.65, 0.0, 1.12), (math.pi * 0.5, 0, 0), mat_idx=7)
    # Iron saw blade & frame
    kit.add_box(bm, (0.02, 1.35, 0.22), (0.65, 0.15, 1.35), (0.12, 0, 0), mat_idx=6)
    kit.add_box(bm, (0.08, 1.55, 0.08), (0.65, 0.15, 1.50), (0.12, 0, 0), mat_idx=3)
    # Stack of freshly sawn planks
    for p in range(5):
        kit.add_box(bm, (0.48, 2.10, 0.06), (1.72, -0.25, 0.22 + p * 0.07), (0, 0, 0.04 * (p % 2)), mat_idx=4, bevel=0.008)

    # Chopping stump + axe outside front
    kit.add_cylinder(bm, 0.30, 0.26, 0.58, 12, (1.75, -2.65, 0.29), mat_idx=7)
    kit.add_box(bm, (0.05, 0.22, 0.14), (1.75, -2.65, 0.64), (0.35, 0, 0.2), mat_idx=6, bevel=0.008)
    kit.add_cylinder(bm, 0.025, 0.022, 0.68, 8, (1.75, -2.42, 0.88), (1.15, 0, 0.2), mat_idx=3)

    # Exterior pyramid log stacks on right (+X) and front-left
    for stack_x, stack_y in ((3.15, -0.45), (-0.45, -3.15)):
        for row, count in ((0, 3), (1, 2), (2, 1)):
            for idx in range(count):
                lx = stack_x + (idx - (count - 1) * 0.5) * 0.38
                lz = 0.18 + row * 0.31
                kit.add_cylinder(bm, 0.17, 0.16, 2.25, 10, (lx, stack_y, lz), (math.pi * 0.5, 0, 0), mat_idx=7)

    body_obj = kit.bmesh_to_object(bm, "WatermillBody", mats)

    # 5. Separate rotatable WaterWheel node! (High-Poly smooth spoked wheel + 16 paddles)
    bm_wheel = bmesh.new()
    kit.add_cylinder(bm_wheel, 0.18, 0.18, 1.25, 24, (0.0, 0.0, 0.0), (0.0, math.pi * 0.5, 0.0), mat_idx=2)
    # Twin spoked rims + iron outer bands
    for wx in (-0.34, 0.34):
        segs = 32
        r_rim = 1.42
        for s in range(segs):
            a0 = s * (math.tau / segs)
            a1 = (s + 1) * (math.tau / segs)
            p0 = Vector((wx, math.cos(a0) * r_rim, math.sin(a0) * r_rim))
            p1 = Vector((wx, math.cos(a1) * r_rim, math.sin(a1) * r_rim))
            kit.add_branch_segment(bm_wheel, p0, p1, 0.075, 0.075, segs=12, mat_idx=2, smooth=True)
            kit.add_branch_segment(bm_wheel, p0 * 1.03, p1 * 1.03, 0.025, 0.025, segs=12, mat_idx=6, smooth=True)
        for sp in range(8):
            sa = sp * (math.tau / 8.0)
            kit.add_branch_segment(
                bm_wheel,
                Vector((wx, 0, 0)),
                Vector((wx, math.cos(sa) * r_rim, math.sin(sa) * r_rim)),
                0.055,
                0.045,
                segs=12,
                mat_idx=3,
                smooth=True,
            )
    # 16 wooden paddles
    for p in range(16):
        pa = p * (math.tau / 16.0)
        py, pz = math.cos(pa) * 1.46, math.sin(pa) * 1.46
        kit.add_box(bm_wheel, (0.76, 0.06, 0.36), (0.0, py, pz), (pa + 0.35, 0, 0), mat_idx=4, bevel=0.01)

    wheel_obj = kit.bmesh_to_object(bm_wheel, "WaterWheel", mats)
    wheel_obj.location = Vector((-2.65, 0.0, 1.56))
    wheel_obj.parent = body_obj

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    kit.finalize_and_export(out_path, include_animations=False)
    tris = sum(len(p.vertices) - 2 for o in (body_obj, wheel_obj) for p in o.data.polygons)
    print(f"Exported {out_path} with {tris} tris")


if __name__ == "__main__":
    build_watermill(os.path.join(ROOT_DIR, "assets", "models", "gebaeude", "watermill.glb"))
