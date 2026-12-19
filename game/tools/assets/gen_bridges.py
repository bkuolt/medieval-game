"""Generate wooden_bridge.glb and stone_bridge.glb -> game/assets/models/gebaeude/."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import medieval_kit as kit


def build_wooden_bridge(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["wood_light"], pal["iron_dark"]]

    bm = bmesh.new()
    length = 6.0
    width = 2.4
    planks = 22
    arch_h = 0.35

    # Two arched main stringer beams along X
    segs = 12
    for sy in (-width * 0.44, width * 0.44):
        for i in range(segs):
            t0 = i / segs
            t1 = (i + 1) / segs
            x0, x1 = (t0 - 0.5) * length, (t1 - 0.5) * length
            z0 = 0.12 + arch_h * math.sin(t0 * math.pi)
            z1 = 0.12 + arch_h * math.sin(t1 * math.pi)
            cx, cz = 0.5 * (x0 + x1), 0.5 * (z0 + z1)
            pitch = math.atan2(z1 - z0, x1 - x0)
            seg_len = math.hypot(x1 - x0, z1 - z0) + 0.04
            kit.add_box(bm, (seg_len, 0.22, 0.26), (cx, sy, cz), (0.0, -pitch, 0.0), mat_idx=0, bevel=0.015)

    # 22 deck planks
    for i in range(planks):
        t = (i + 0.5) / planks
        px = (t - 0.5) * (length - 0.15)
        pz = 0.26 + arch_h * math.sin(t * math.pi)
        slope = -math.atan2(arch_h * math.pi * math.cos(t * math.pi), length)
        kit.add_box(bm, (length / planks - 0.025, width, 0.08), (px, 0.0, pz), (0.0, slope, 0.0), mat_idx=1 if i % 2 == 0 else 2, bevel=0.01)

    # 8 railing posts + handrails
    post_xs = [-2.75, -0.95, 0.95, 2.75]
    for sy in (-width * 0.46, width * 0.46):
        prev_top = None
        for px in post_xs:
            t = (px / length) + 0.5
            base_z = 0.24 + arch_h * math.sin(t * math.pi)
            kit.add_box(bm, (0.14, 0.14, 0.95), (px, sy, base_z + 0.46), mat_idx=0, bevel=0.012)
            top = (px, sy, base_z + 0.92)
            if prev_top is not None:
                mx = 0.5 * (prev_top[0] + top[0])
                mz = 0.5 * (prev_top[2] + top[2])
                dx = top[0] - prev_top[0]
                dz = top[2] - prev_top[2]
                ang = -math.atan2(dz, dx)
                kit.add_box(bm, (math.hypot(dx, dz) + 0.08, 0.10, 0.09), (mx, sy, mz), (0.0, ang, 0.0), mat_idx=1, bevel=0.01)
                kit.add_box(bm, (math.hypot(dx, dz) + 0.08, 0.07, 0.07), (mx, sy, mz - 0.40), (0.0, ang, 0.0), mat_idx=0, bevel=0.008)
            prev_top = top

    # End ground anchor posts
    for sx in (-2.9, 2.9):
        for sy in (-width * 0.44, width * 0.44):
            kit.add_box(bm, (0.24, 0.24, 0.25), (sx, sy, 0.125), mat_idx=3, bevel=0.01)

    kit.bmesh_to_object(bm, "WoodenBridge", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_stone_bridge(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_cobble"], pal["stone_dark"], pal["stone_quarry"]]

    bm = bmesh.new()
    length = 7.0
    width = 3.0
    arch_h = 0.55

    # Abutment piers at both banks
    for sx in (-2.75, 2.75):
        kit.add_box(bm, (1.5, width + 0.2, 0.72), (sx, 0.0, 0.36), mat_idx=1, bevel=0.04)

    # Cobble deck & arch stones
    segs = 20
    for i in range(segs):
        t = (i + 0.5) / segs
        px = (t - 0.5) * length
        pz = 0.52 + arch_h * math.sin(t * math.pi)
        slope = -math.atan2(arch_h * math.pi * math.cos(t * math.pi), length)
        kit.add_box(bm, (length / segs + 0.02, width, 0.24), (px, 0.0, pz), (0.0, slope, 0.0), mat_idx=0 if i % 2 == 0 else 2, bevel=0.02)
        # Parapet stones along both sides
        for sy in (-width * 0.46, width * 0.46):
            kit.add_box(bm, (length / segs - 0.01, 0.26, 0.65), (px, sy, pz + 0.40), (0.0, slope, 0.0), mat_idx=1 if i % 3 == 0 else 0, bevel=0.02)

    kit.bmesh_to_object(bm, "StoneBridge", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "gebaeude")
    os.makedirs(out_dir, exist_ok=True)
    build_wooden_bridge(os.path.join(out_dir, "wooden_bridge.glb"))
    build_stone_bridge(os.path.join(out_dir, "stone_bridge.glb"))
