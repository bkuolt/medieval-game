"""Generate High-Poly Windmill with animated SailWheel node -> assets/models/gebaeude/windmill.glb."""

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


def build_windmill(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["stone_cobble"],   # 0
        pal["stone_dark"],     # 1
        pal["plaster_cream"],  # 2
        pal["oak_dark"],       # 3
        pal["wood_warm"],      # 4
        pal["roof_tile_a"],    # 5
        pal["roof_tile_b"],    # 6
        pal["roof_moss"],      # 7
        pal["iron_dark"],      # 8
        pal["brass"],          # 9
        pal["window_glow"],    # 10
        pal["sail_linen"],     # 11
        pal["sack_linen"],     # 12
        pal["flower_leaf"],    # 13
        pal["flower_red"],     # 14
    ]

    bm = bmesh.new()
    rng = random.Random(311)

    # 1. Octagonal tapered stone base (0.0 -> 2.05m) with individual masonry stone rings
    kit.add_cylinder(bm, 1.92, 1.68, 2.05, 8, (0, 0, 1.025), mat_idx=1, smooth=False)
    for tier in range(6):
        z = 0.17 + tier * 0.33
        r_ring = 1.94 - tier * 0.04
        stones_in_ring = 18
        for s in range(stones_in_ring):
            ang = s * (math.tau / stones_in_ring) + (tier % 2) * 0.17
            sx, sy = math.cos(ang) * r_ring, math.sin(ang) * r_ring
            # Leave doorway gap at front (-Y, ang near -pi/2) on bottom 4 tiers
            if tier < 4 and abs(sx) < 0.65 and sy < -1.1:
                continue
            kit.add_box(bm, (0.58, 0.28, 0.29), (sx, sy, z), (0, 0, ang + math.pi * 0.5),
                        mat_idx=0 if rng.random() > 0.28 else 1, bevel=0.03)

    # Front stone step + arched oak door + lantern
    kit.add_box(bm, (1.45, 0.65, 0.16), (0, -2.02, 0.08), mat_idx=1, bevel=0.025)
    kit.add_arched_door(bm, (0.0, -1.80, 0.16), 0.0, 3, 4, 8, 9)
    kit.add_box(bm, (0.06, 0.32, 0.06), (0.72, -1.96, 1.82), mat_idx=8)
    kit.add_box(bm, (0.18, 0.18, 0.26), (0.72, -2.08, 1.64), mat_idx=10, bevel=0.02)

    # 2. Tapered octagonal half-timbered tower (2.05m -> 5.65m)
    kit.add_cylinder(bm, 1.68, 1.32, 3.60, 8, (0, 0, 3.85), mat_idx=2, smooth=False)
    for ring_z, rr in ((2.12, 1.72), (3.30, 1.59), (4.48, 1.46), (5.58, 1.35)):
        for k in range(8):
            ang = k * (math.tau / 8.0) + math.pi / 8.0
            nx, ny = math.cos(ang) * rr, math.sin(ang) * rr
            side_len = 2.0 * rr * math.tan(math.pi / 8.0) + 0.08
            kit.add_box(bm, (side_len, 0.16, 0.16), (nx, ny, ring_z), (0, 0, ang + math.pi * 0.5), mat_idx=3, bevel=0.015)

    for k in range(8):
        ang = k * (math.tau / 8.0)
        p0 = Vector((math.cos(ang) * 1.71, math.sin(ang) * 1.71, 2.05))
        p1 = Vector((math.cos(ang) * 1.34, math.sin(ang) * 1.34, 5.65))
        kit.add_branch_segment(bm, p0, p1, 0.11, 0.09, segs=6, mat_idx=3, smooth=False)

    # Glowing windows on tower faces
    kit.add_glowing_window(bm, (0.0, -1.52, 3.85), 0.0, 0.68, 0.72, 3, 10, 4, 13, 14, flower_box=True)
    kit.add_glowing_window(bm, (1.52, 0.0, 3.85), math.pi * 0.5, 0.62, 0.66, 3, 10, 4, 13, 14, flower_box=False)

    # 3. High-Poly tiled conical mill cap (5.60 -> 7.95m) with individual beveled shingle rings
    kit.add_cylinder(bm, 1.66, 0.14, 2.30, 24, (0, 0, 6.75), mat_idx=3, smooth=True)
    for r_idx in range(8):
        rz = 5.66 + r_idx * 0.28
        r_ring = 1.68 - r_idx * 0.20
        shingles = max(8, int(round(math.tau * r_ring / 0.30)))
        for s in range(shingles):
            ang = s * (math.tau / shingles) + (r_idx % 2) * (math.pi / shingles)
            sx, sy = math.cos(ang) * r_ring, math.sin(ang) * r_ring
            m = 7 if rng.random() < 0.06 else (5 if (r_idx + s) % 2 == 0 else 6)
            kit.add_box(bm, (0.31, 0.045, 0.33), (sx, sy, rz), (-0.56, 0, ang + math.pi * 0.5), mat_idx=m, bevel=0.008)
    kit.add_cylinder(bm, 0.22, 0.04, 0.48, 16, (0, 0, 7.95), mat_idx=3, smooth=True)

    # Axle housing projecting forward (-Y)
    kit.add_box(bm, (0.68, 1.15, 0.68), (0.0, -1.18, 5.62), mat_idx=3, bevel=0.025)
    kit.add_box(bm, (0.76, 0.16, 0.76), (0.0, -1.68, 5.62), mat_idx=5, bevel=0.02)

    # 4. Rear/side timber storage shed + flour sacks + barrel + firewood
    kit.add_box(bm, (1.85, 1.55, 0.12), (1.95, 0.25, 0.06), mat_idx=1, bevel=0.02)
    kit.add_box(bm, (1.75, 1.55, 0.10), (1.95, 0.25, 1.75), (0, 0.28, 0), mat_idx=4, bevel=0.015)
    for py in (-0.42, 0.92):
        kit.add_box(bm, (0.12, 0.12, 1.52), (2.72, py, 0.76), mat_idx=3, bevel=0.01)
    for lx in range(4):
        for ly in range(3 - lx // 2):
            kit.add_cylinder(bm, 0.10, 0.10, 0.95, 8, (1.85 + ly * 0.21, 0.35, 0.20 + lx * 0.18), (math.pi * 0.5, 0, 0), mat_idx=4)
    kit.add_barrel(bm, (-1.85, -1.15, 0.0), 4, 8, scale=0.95)
    kit.add_flour_sack(bm, (-1.32, -1.65, 0.0), 0.3, 12, 3)
    kit.add_flour_sack(bm, (-1.68, -1.78, 0.0), -0.4, 12, 3)

    body_obj = kit.bmesh_to_object(bm, "WindmillBody", mats)

    # 5. Separate rotatable SailWheel node! (High-Poly hub & lattice)
    bm_sails = bmesh.new()
    kit.add_cylinder(bm_sails, 0.26, 0.22, 0.65, 24, (0, -0.18, 0), (math.pi * 0.5, 0, 0), mat_idx=3)
    kit.add_cylinder(bm_sails, 0.29, 0.29, 0.12, 24, (0, -0.35, 0), (math.pi * 0.5, 0, 0), mat_idx=8)

    for arm_i in range(4):
        ang = arm_i * (math.pi * 0.5) + math.radians(18)
        temp = bmesh.new()
        # Long main spar (3.35m)
        kit.add_box(temp, (0.14, 0.14, 3.35), (0.0, -0.18, 1.72), mat_idx=3, bevel=0.015)
        # Lattice wooden frame & 10 cross slats
        kit.add_box(temp, (0.07, 0.07, 2.45), (0.78, -0.18, 2.15), mat_idx=4, bevel=0.008)
        for s in range(9):
            sz = 1.02 + s * 0.28
            kit.add_box(temp, (0.82, 0.05, 0.06), (0.39, -0.18, sz), mat_idx=4, bevel=0.005)
        # Stretched linen sail cloth slightly angled for wind
        kit.add_box(temp, (0.74, 0.025, 2.38), (0.40, -0.12, 2.16), (0.0, 0.12, 0.0), mat_idx=11, bevel=0.005)

        rot = Euler((0, ang, 0), "XYZ").to_matrix().to_4x4()
        bmesh.ops.transform(temp, matrix=rot, verts=temp.verts)
        vmap = {v: bm_sails.verts.new(v.co) for v in temp.verts}
        for f in temp.faces:
            nf = bm_sails.faces.new([vmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        temp.free()

    sails_obj = kit.bmesh_to_object(bm_sails, "SailWheel", mats)
    sails_obj.location = Vector((0.0, -1.78, 5.62))
    sails_obj.parent = body_obj

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    kit.finalize_and_export(out_path, include_animations=False)
    tris = sum(len(p.vertices) - 2 for o in (body_obj, sails_obj) for p in o.data.polygons)
    print(f"Exported {out_path} with {tris} tris")


if __name__ == "__main__":
    build_windmill(os.path.join(ROOT_DIR, "assets", "models", "gebaeude", "windmill.glb"))
