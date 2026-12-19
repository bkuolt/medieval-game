"""Generate High-Poly Stonemason Workshop & Walled Yard -> assets/models/gebaeude/stonemason.glb."""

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


def add_stone_wall_run(bm, p0, p1, h: float, mat_cobble: int, mat_dark: int, seed: int):
    rng = random.Random(seed)
    v0, v1 = Vector(p0), Vector(p1)
    delta = v1 - v0
    length = delta.length
    ang = math.atan2(delta.y, delta.x)
    # Core mortar wall + proud irregular stone blocks + beveled capstones
    mid = (v0 + v1) * 0.5
    kit.add_box(bm, (length, 0.34, h - 0.12), (mid.x, mid.y, (h - 0.12) * 0.5), (0, 0, ang), mat_idx=mat_dark)
    cols = max(2, int(round(length / 0.48)))
    step = length / cols
    for row in range(3):
        rz = 0.15 + row * 0.26
        for c in range(cols):
            t = (c + 0.5 + (0.15 if row % 2 == 1 else -0.15) * 0.2) / cols
            t = max(0.06, min(0.94, t))
            pt = v0.lerp(v1, t)
            kit.add_box(
                bm,
                (step * 0.90, rng.uniform(0.38, 0.44), 0.23),
                (pt.x, pt.y, rz),
                (0, 0, ang + rng.uniform(-0.04, 0.04)),
                mat_idx=mat_cobble if rng.random() > 0.25 else mat_dark,
                bevel=0.025,
            )
    # Capstones
    for c in range(cols):
        pt = v0.lerp(v1, (c + 0.5) / cols)
        kit.add_box(bm, (step * 0.96, 0.48, 0.11), (pt.x, pt.y, h - 0.04), (0, 0, ang), mat_idx=mat_cobble, bevel=0.02)


def add_carving_bench(bm, pos, rot_z: float, mat_oak: int, mat_wood: int, mat_quarry: int, mat_iron: int):
    temp = bmesh.new()
    kit.add_box(temp, (1.45, 0.78, 0.10), (0, 0, 0.76), mat_idx=mat_wood, bevel=0.015)
    for lx in (-0.60, 0.60):
        for ly in (-0.28, 0.28):
            kit.add_box(temp, (0.11, 0.11, 0.74), (lx, ly, 0.37), mat_idx=mat_oak, bevel=0.01)
    # Half-carved limestone block + mallet & chisel
    kit.add_box(temp, (0.62, 0.46, 0.34), (-0.12, 0, 0.98), (0, 0, 0.08), mat_idx=mat_quarry, bevel=0.03)
    kit.add_cylinder(temp, 0.06, 0.06, 0.16, 10, (0.42, -0.10, 0.87), (0, math.pi * 0.5, 0.3), mat_idx=mat_oak)
    kit.add_cylinder(temp, 0.015, 0.015, 0.24, 6, (0.34, 0.08, 0.83), (math.pi * 0.5, 0, 0.5), mat_idx=mat_wood)
    kit.add_box(temp, (0.18, 0.03, 0.02), (0.38, 0.18, 0.82), (0, 0, -0.4), mat_idx=mat_iron)

    xform = Matrix.Translation(Vector(pos)) @ Euler((0, 0, rot_z), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def build_stonemason(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"],  # 0
        pal["oak_dark"],       # 1
        pal["wood_warm"],      # 2
        pal["stone_cobble"],   # 3
        pal["stone_dark"],     # 4
        pal["stone_quarry"],   # 5
        pal["roof_tile_a"],    # 6
        pal["roof_tile_b"],    # 7
        pal["roof_tile_c"],    # 8
        pal["roof_moss"],      # 9
        pal["iron_dark"],      # 10
        pal["brass"],          # 11
        pal["window_glow"],    # 12
        pal["oven_embers"],    # 13
        pal["flower_leaf"],    # 14
        pal["flower_red"],     # 15
    ]

    bm = bmesh.new()
    rng = random.Random(614)

    # 1. Rear half-timbered workshop shifted to +Y (back of yard)
    ws_bm = bmesh.new()
    kit.add_stone_plinth(ws_bm, 5.4, 3.6, h=0.45, mat_cobble=3, mat_dark=4, seed=90)
    kit.add_fachwerk_box(ws_bm, 5.2, 3.4, h=2.35, base_z=0.45, bays_x=3, bays_y=2, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(
        ws_bm, 5.2, 3.4, ridge_h=2.15, base_z=2.80, overhang_x=0.40, overhang_y=0.42,
        tile_rows=6, mat_plaster=0, mat_oak=1, mat_tiles=(6, 7, 8), mat_moss=9, seed=31,
    )
    smoke_pos = kit.add_stone_chimney(ws_bm, (-1.45, 0.35, 3.35), height=2.05, mat_cobble=3, mat_dark=4)
    kit.add_arched_door(ws_bm, (1.25, -1.72, 0.45), 0.0, 1, 2, 10, 11)
    kit.add_glowing_window(ws_bm, (-0.15, -1.72, 1.72), 0.0, 0.85, 0.78, 1, 12, 2, 14, 15, flower_box=False)

    # Small side forge canopy on left (-X of workshop) for tempering chisels
    kit.add_box(ws_bm, (1.65, 2.25, 0.10), (-3.25, -0.35, 2.38), (0.0, -0.26, 0.0), mat_idx=2, bevel=0.015)
    for py in (-1.35, 0.65):
        kit.add_box(ws_bm, (0.14, 0.14, 2.16), (-3.95, py, 1.08), mat_idx=1, bevel=0.015)
    kit.add_box(ws_bm, (1.15, 1.25, 0.92), (-3.15, -0.15, 0.46), mat_idx=4, bevel=0.03)
    kit.add_box(ws_bm, (0.55, 0.25, 0.34), (-3.15, -0.78, 1.02), mat_idx=13)
    # Anvil next to forge
    kit.add_cylinder(ws_bm, 0.22, 0.20, 0.50, 10, (-3.45, -1.10, 0.25), mat_idx=1)
    kit.add_box(ws_bm, (0.44, 0.18, 0.22), (-3.45, -1.10, 0.62), mat_idx=10, bevel=0.02)

    # Shift workshop to back (Y = +1.45)
    bmesh.ops.transform(ws_bm, matrix=Matrix.Translation((0.45, 1.45, 0.0)), verts=ws_bm.verts)
    vmap = {v: bm.verts.new(v.co) for v in ws_bm.verts}
    for f in ws_bm.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    ws_bm.free()

    # 2. Yard stone pavers
    for ix in range(10):
        for iy in range(6):
            px = -2.8 + ix * 0.68 + rng.uniform(-0.04, 0.04)
            py = -2.85 + iy * 0.55 + rng.uniform(-0.04, 0.04)
            kit.add_box(bm, (0.58, 0.46, 0.05), (px, py, 0.025), (0, 0, rng.uniform(-0.06, 0.06)),
                        mat_idx=3 if (ix + iy) % 2 == 0 else 4, bevel=0.015)

    # 3. Enclosed dry-stone courtyard walls + wooden gate at front
    add_stone_wall_run(bm, (-4.1, -3.25, 0), (-0.95, -3.25, 0), 0.96, 3, 4, 1)
    add_stone_wall_run(bm, (0.95, -3.25, 0), (3.85, -3.25, 0), 0.96, 3, 4, 2)
    add_stone_wall_run(bm, (-4.1, -3.25, 0), (-4.1, 2.2, 0), 0.96, 3, 4, 3)
    add_stone_wall_run(bm, (3.85, -3.25, 0), (3.85, 2.2, 0), 0.96, 3, 4, 4)
    # Wooden gate leaves
    for sx in (-0.45, 0.45):
        kit.add_box(bm, (0.86, 0.08, 0.88), (sx, -3.25, 0.46), mat_idx=2, bevel=0.01)
        kit.add_box(bm, (0.86, 0.11, 0.10), (sx, -3.25, 0.68), mat_idx=1, bevel=0.008)

    # 4. Three stone-carving workbenches inside the courtyard
    add_carving_bench(bm, (-1.85, -1.65, 0.0), 0.25, 1, 2, 5, 10)
    add_carving_bench(bm, (-0.15, -1.95, 0.0), -0.18, 1, 2, 5, 10)
    add_carving_bench(bm, (1.75, -1.55, 0.0), 0.42, 1, 2, 5, 10)

    # 5. Tall wooden tool rack along left stone wall
    kit.add_box(bm, (0.46, 1.85, 1.55), (-3.55, -1.45, 0.78), mat_idx=1, bevel=0.015)
    for sz in (0.45, 0.95, 1.42):
        kit.add_box(bm, (0.50, 1.80, 0.06), (-3.55, -1.45, sz), mat_idx=2, bevel=0.008)
    for k in range(4):
        kit.add_cylinder(bm, 0.13, 0.11, 0.24, 10, (-3.50, -2.05 + k * 0.38, 0.60), mat_idx=2)

    # 6. Stacked cut limestone block pallets on right side of yard
    for row in range(2):
        for bx in (2.55, 3.12):
            for by in (-2.45, -1.85):
                kit.add_box(bm, (0.48, 0.48, 0.40), (bx, by, 0.22 + row * 0.42), (0, 0, rng.uniform(-0.05, 0.05)), mat_idx=5, bevel=0.025)

    obj = kit.bmesh_to_object(bm, "Stonemason", mats)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z

    anchor = bpy.data.objects.new("SmokeAnchor", None)
    anchor.empty_display_type = "PLAIN_AXES"
    anchor.location = Vector((smoke_pos[0] + 0.45, smoke_pos[1] + 1.45, smoke_pos[2] - min_z))
    kit.link_obj(anchor)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    kit.finalize_and_export(out_path, include_animations=False)
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    print(f"Exported {out_path} with {tris} tris")


if __name__ == "__main__":
    build_stonemason(os.path.join(ROOT_DIR, "assets", "models", "gebaeude", "stonemason.glb"))
