"""Generate high-detail stylized Bakery -> assets/models/gebaeude/bakery.glb."""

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


def add_bread_loaf(bm, pos, rot_z: float, style: str, mat_crust: int, mat_flour: int):
    x, y, z = pos
    if style == "boule":
        kit.add_icosphere(bm, 0.13, 3, (x, y, z + 0.08), (1.15, 1.0, 0.72), jitter=0.04, seed=int(abs(x * 13 + y * 7)) + 2, mat_idx=mat_crust, smooth=True)
        kit.add_box(bm, (0.10, 0.025, 0.02), (x, y, z + 0.16), (0, 0, rot_z), mat_idx=mat_flour, bevel=0.004)
    else:
        # Elongated baguette / batard
        kit.add_box(bm, (0.30, 0.12, 0.09), (x, y, z + 0.05), (0, 0, rot_z), mat_idx=mat_crust, bevel=0.035)
        for s in (-0.06, 0.0, 0.06):
            kit.add_box(bm, (0.02, 0.08, 0.02), (x + s, y, z + 0.095), (0, 0, rot_z + 0.35), mat_idx=mat_flour)


def add_crate_with_bread(bm, pos, rot_z: float, mat_wood: int, mat_crust: int, mat_flour: int):
    temp = bmesh.new()
    # Box sides + bottom
    kit.add_box(temp, (0.58, 0.42, 0.04), (0, 0, 0.02), mat_idx=mat_wood)
    for sy in (-0.19, 0.19):
        kit.add_box(temp, (0.58, 0.04, 0.24), (0, sy, 0.14), mat_idx=mat_wood, bevel=0.006)
    for sx in (-0.27, 0.27):
        kit.add_box(temp, (0.04, 0.42, 0.24), (sx, 0, 0.14), mat_idx=mat_wood, bevel=0.006)
    add_bread_loaf(temp, (-0.14, 0.0, 0.14), 0.3, "boule", mat_crust, mat_flour)
    add_bread_loaf(temp, (0.14, -0.05, 0.14), -0.4, "batard", mat_crust, mat_flour)
    add_bread_loaf(temp, (0.10, 0.09, 0.16), 0.2, "boule", mat_crust, mat_flour)

    xform = Matrix.Translation(Vector(pos)) @ Euler((0, 0, rot_z), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def add_bread_display_rack(bm, pos, rot_z: float, mat_wood: int, mat_oak: int, mat_crust: int, mat_flour: int):
    temp = bmesh.new()
    # Two-tier sloped wooden baker's shelf
    for sx in (-0.65, 0.65):
        kit.add_box(temp, (0.08, 0.08, 1.05), (sx, 0.18, 0.52), mat_idx=mat_oak, bevel=0.01)
        kit.add_box(temp, (0.08, 0.08, 0.72), (sx, -0.22, 0.36), mat_idx=mat_oak, bevel=0.01)
    for tier_z, tier_y in ((0.42, -0.04), (0.82, 0.02)):
        kit.add_box(temp, (1.42, 0.52, 0.05), (0.0, tier_y, tier_z), (0.16, 0, 0), mat_idx=mat_wood, bevel=0.01)
        for lx in (-0.42, 0.0, 0.42):
            style = "boule" if (lx == 0.0) else "batard"
            add_bread_loaf(temp, (lx, tier_y - 0.02, tier_z + 0.03), lx * 0.25, style, mat_crust, mat_flour)

    xform = Matrix.Translation(Vector(pos)) @ Euler((0, 0, rot_z), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def build_bakery(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"],  # 0
        pal["oak_dark"],       # 1
        pal["wood_warm"],      # 2
        pal["stone_cobble"],   # 3
        pal["stone_dark"],     # 4
        pal["roof_tile_a"],    # 5
        pal["roof_tile_b"],    # 6
        pal["roof_tile_c"],    # 7
        pal["roof_moss"],      # 8
        pal["brick_oven"],     # 9
        pal["iron_dark"],      # 10
        pal["brass"],          # 11
        pal["window_glow"],    # 12
        pal["oven_embers"],    # 13
        pal["awning_cream"],   # 14
        pal["awning_ochre"],   # 15
        pal["sack_linen"],     # 16
        pal["bread_crust"],    # 17
        pal["bread_flour"],    # 18
        pal["flower_leaf"],    # 19
        pal["flower_red"],     # 20
        pal["flower_yellow"],  # 21
    ]

    bm = bmesh.new()

    # 1. Plinth & front cobblestone patio
    kit.add_stone_plinth(bm, 5.8, 4.6, h=0.45, mat_cobble=3, mat_dark=4, seed=42)
    rng = random.Random(101)
    for ix in range(9):
        for iy in range(3):
            px = -2.6 + ix * 0.65 + rng.uniform(-0.04, 0.04)
            py = -2.55 - iy * 0.42 + rng.uniform(-0.03, 0.03)
            kit.add_box(bm, (0.56, 0.36, 0.05), (px, py, 0.025), (0, 0, rng.uniform(-0.06, 0.06)), mat_idx=3 if (ix + iy) % 2 == 0 else 4, bevel=0.015)

    # 2. Main half-timbered body
    kit.add_fachwerk_box(bm, 5.6, 4.4, h=2.45, base_z=0.45, bays_x=3, bays_y=2, mat_plaster=0, mat_oak=1)

    # 3. Tiled gable roof
    kit.add_gable_roof_tiled(
        bm,
        5.6,
        4.4,
        ridge_h=2.45,
        base_z=2.90,
        overhang_x=0.44,
        overhang_y=0.46,
        tile_rows=6,
        mat_plaster=0,
        mat_oak=1,
        mat_tiles=(5, 6, 7),
        mat_moss=8,
        seed=22,
    )

    # 4. Front roof dormer (centered over front slope at y=-1.35)
    kit.add_box(bm, (1.18, 1.10, 0.85), (0.0, -1.25, 3.65), mat_idx=0)
    kit.add_box(bm, (1.24, 0.14, 0.90), (0.0, -1.80, 3.65), mat_idx=1, bevel=0.015)
    kit.add_glowing_window(bm, (0.0, -1.85, 3.65), 0.0, 0.62, 0.54, 1, 12, 2, 19, 20, flower_box=False)
    for sy in (-1.0, 1.0):
        kit.add_box(bm, (0.82, 1.32, 0.12), (sy * 0.36, -1.32, 4.22), (0.0, sy * 0.58, 0.0), mat_idx=5, bevel=0.015)

    # 5. Masonry chimney + SmokeAnchor
    smoke_pos = kit.add_stone_chimney(bm, (1.55, 0.45, 3.65), height=2.15, mat_cobble=3, mat_dark=4)

    # 6. Front facade: arched door (left-center), glowing window + flower box (center), lantern
    kit.add_arched_door(bm, (-1.05, -2.22, 0.45), 0.0, 1, 2, 10, 11)
    kit.add_glowing_window(bm, (0.75, -2.22, 1.72), 0.0, 0.92, 0.82, 1, 12, 2, 19, 20, flower_box=True)
    kit.add_glowing_window(bm, (-2.82, 0.0, 1.72), -math.pi * 0.5, 0.85, 0.78, 1, 12, 2, 19, 21, flower_box=True)
    # Iron lantern next to door
    kit.add_box(bm, (0.06, 0.34, 0.06), (-0.28, -2.35, 2.25), mat_idx=10)
    kit.add_box(bm, (0.20, 0.20, 0.28), (-0.28, -2.48, 2.04), mat_idx=12, bevel=0.02)
    kit.add_box(bm, (0.24, 0.24, 0.06), (-0.28, -2.48, 2.20), mat_idx=10)

    # 7. Left-front striped awning + barrels + table
    awning_w = 2.25
    stripes = 10
    sw = awning_w / stripes
    for i in range(stripes):
        sx = -1.75 - awning_w * 0.5 + (i + 0.5) * sw
        kit.add_box(bm, (sw * 0.98, 1.25, 0.05), (sx, -2.80, 2.28), (0.34, 0, 0), mat_idx=14 if i % 2 == 0 else 15, bevel=0.008)
    for px in (-2.75, -0.75):
        kit.add_box(bm, (0.11, 0.11, 2.08), (px, -3.32, 1.04), mat_idx=1, bevel=0.01)
    kit.add_barrel(bm, (-2.45, -2.75, 0.04), 2, 10, scale=0.95)
    kit.add_barrel(bm, (-1.85, -2.68, 0.04), 2, 10, scale=0.88)

    # 8. Right-side domed brick bread oven + side timber canopy (signature silhouette!)
    oven_cx, oven_cy = 3.25, -0.35
    kit.add_box(bm, (1.65, 1.85, 0.95), (oven_cx, oven_cy, 0.475), mat_idx=3, bevel=0.04)
    # Firewood niche under oven
    kit.add_box(bm, (0.85, 0.65, 0.52), (oven_cx + 0.15, oven_cy - 0.65, 0.30), mat_idx=4)
    for lx in (-0.22, 0.0, 0.22):
        kit.add_cylinder(bm, 0.08, 0.08, 0.52, 7, (oven_cx + 0.15 + lx, oven_cy - 0.72, 0.16), (math.pi * 0.5, 0, 0), mat_idx=2)
    # Brick dome & glowing hearth opening facing -Y (front) - High Poly subdiv=3
    kit.add_icosphere(bm, 0.84, 3, (oven_cx, oven_cy + 0.05, 1.12), (0.95, 1.05, 0.95), jitter=0.015, seed=88, mat_idx=9, smooth=True)
    kit.add_box(bm, (0.72, 0.35, 0.54), (oven_cx, oven_cy - 0.68, 1.16), mat_idx=9, bevel=0.03)
    kit.add_box(bm, (0.50, 0.12, 0.36), (oven_cx, oven_cy - 0.82, 1.14), mat_idx=13)
    # Timber canopy over oven & prep bench
    kit.add_box(bm, (2.15, 2.55, 0.10), (3.45, -0.45, 2.65), (0.0, 0.28, 0.0), mat_idx=2, bevel=0.015)
    for py in (-1.58, 0.68):
        kit.add_box(bm, (0.14, 0.14, 2.38), (4.35, py, 1.19), mat_idx=1, bevel=0.015)
    # Prep table + dough/flour sack under canopy
    kit.add_box(bm, (0.95, 1.25, 0.08), (3.72, -1.25, 0.84), mat_idx=2, bevel=0.01)
    for lx in (3.32, 4.12):
        for ly in (-1.78, -0.72):
            kit.add_box(bm, (0.08, 0.08, 0.82), (lx, ly, 0.41), mat_idx=1)
    add_bread_loaf(bm, (3.65, -1.20, 0.89), 0.2, "boule", 17, 18)
    kit.add_flour_sack(bm, (4.05, -0.55, 0.0), 0.4, 16, 1)

    # 9. Front bread display stands, bread crates, and flour sacks
    add_bread_display_rack(bm, (0.85, -2.72, 0.04), 0.0, 2, 1, 17, 18)
    add_bread_display_rack(bm, (2.25, -2.85, 0.04), -0.35, 2, 1, 17, 18)
    add_crate_with_bread(bm, (1.55, -3.28, 0.04), 0.15, 2, 17, 18)
    kit.add_flour_sack(bm, (0.02, -2.95, 0.04), 0.2, 16, 1)
    kit.add_flour_sack(bm, (0.38, -3.12, 0.04), -0.5, 16, 1)

    obj = kit.bmesh_to_object(bm, "Bakery", mats)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z

    # SmokeAnchor Empty node on top of chimney (exported cleanly in glTF!)
    anchor = bpy.data.objects.new("SmokeAnchor", None)
    anchor.empty_display_type = "PLAIN_AXES"
    anchor.location = Vector((smoke_pos[0], smoke_pos[1], smoke_pos[2] - min_z))
    kit.link_obj(anchor)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    kit.finalize_and_export(out_path, include_animations=False)
    print(f"Exported {out_path} with {sum(len(p.vertices)-2 for p in obj.data.polygons)} tris")


if __name__ == "__main__":
    build_bakery(os.path.join(ROOT_DIR, "assets", "models", "gebaeude", "bakery.glb"))
