"""Generate orchard.glb, sheep_pasture.glb, and fishery.glb -> game/assets/models/gebaeude/."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Vector
import medieval_kit as kit

OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "gebaeude")


def add_smoke_anchor(parent_obj, pos_blender):
    anchor = bpy.data.objects.new("SmokeAnchor", None)
    anchor.empty_display_type = "PLAIN_AXES"
    anchor.empty_display_size = 0.25
    anchor.location = Vector(pos_blender)
    kit.link_obj(anchor)
    anchor.parent = parent_obj


def _add_fence_perimeter(bm: bmesh.types.BMesh, hx: float, hy: float, mat_post: int, mat_rail: int,
                         gate_front: bool = True):
    """Add a rustic post-and-rail perimeter fence with an optional front entrance gap."""
    # Corners and intermediate posts
    xs = [-hx + i * (2.0 * hx / 4.0) for i in range(5)]
    ys = [-hy + i * (2.0 * hy / 4.0) for i in range(5)]
    posts = []
    for x in xs:
        if not (gate_front and abs(x) < 0.7):
            posts.append((x, -hy))
        posts.append((x, hy))
    for y in ys[1:-1]:
        posts.append((-hx, y))
        posts.append((hx, y))

    for px, py in posts:
        kit.add_box(bm, (0.11, 0.11, 0.92), (px, py, 0.46), mat_idx=mat_post, bevel=0.01)

    # Side & back rails
    for side_x in (-hx, hx):
        for rz in (0.34, 0.68):
            kit.add_box(bm, (0.05, 2.0 * hy, 0.08), (side_x, 0.0, rz), mat_idx=mat_rail, bevel=0.008)
    for rz in (0.34, 0.68):
        kit.add_box(bm, (2.0 * hx, 0.05, 0.08), (0.0, hy, rz), mat_idx=mat_rail, bevel=0.008)

    # Front rails (split for gate)
    if gate_front:
        seg_w = hx - 0.75
        if seg_w > 0.2:
            for sgn in (-1.0, 1.0):
                cx = sgn * (0.75 + seg_w * 0.5)
                for rz in (0.34, 0.68):
                    kit.add_box(bm, (seg_w, 0.05, 0.08), (cx, -hy, rz), mat_idx=mat_rail, bevel=0.008)
    else:
        for rz in (0.34, 0.68):
            kit.add_box(bm, (2.0 * hx, 0.05, 0.08), (0.0, -hy, rz), mat_idx=mat_rail, bevel=0.008)


def _add_mini_apple_tree(bm: bmesh.types.BMesh, pos: tuple[float, float, float], scale: float,
                         seed: int, mat_bark: int, mat_leaf: int, mat_leaf_warm: int, mat_apple: int):
    rng = random.Random(seed)
    px, py, pz = pos
    # Trunk & root flares
    kit.add_cylinder(bm, 0.14 * scale, 0.20 * scale, 1.35 * scale, 14, (px, py, pz + 0.67 * scale),
                     mat_idx=mat_bark, smooth=True)
    for i in range(4):
        ang = i * math.tau / 4.0 + rng.uniform(-0.2, 0.2)
        kit.add_cylinder(bm, 0.05 * scale, 0.11 * scale, 0.45 * scale, 8,
                         (px + math.cos(ang) * 0.16 * scale, py + math.sin(ang) * 0.16 * scale, pz + 0.15 * scale),
                         (math.sin(ang) * 0.5, -math.cos(ang) * 0.5, 0.0), mat_idx=mat_bark, smooth=True)
    # 3 primary branches
    for i in range(3):
        ang = i * math.tau / 3.0 + seed * 0.3
        kit.add_cylinder(bm, 0.06 * scale, 0.10 * scale, 0.85 * scale, 10,
                         (px + math.cos(ang) * 0.25 * scale, py + math.sin(ang) * 0.25 * scale, pz + 1.45 * scale),
                         (math.sin(ang) * 0.65, -math.cos(ang) * 0.65, 0.0), mat_idx=mat_bark, smooth=True)

    # Canopy clusters
    clusters = [
        ((0.0, 0.0, 2.25), 0.72, mat_leaf),
        ((0.48, 0.25, 1.95), 0.55, mat_leaf_warm),
        ((-0.45, 0.30, 2.00), 0.56, mat_leaf),
        ((0.15, -0.45, 1.92), 0.54, mat_leaf_warm),
        ((-0.25, -0.35, 2.15), 0.50, mat_leaf),
    ]
    for (cx, cy, cz), rad, m_idx in clusters:
        kit.add_icosphere(bm, rad * scale, 3,
                          (px + cx * scale, py + cy * scale, pz + cz * scale),
                          (1.08, 1.04, 0.86), jitter=0.12, seed=seed + int(abs(cx * 100)),
                          mat_idx=m_idx, smooth=True)

    # Apples hanging around outer canopy
    for i in range(10):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.50, 0.82) * scale
        az = rng.uniform(1.65, 2.45) * scale
        ax = px + math.cos(ang) * r
        ay = py + math.sin(ang) * r
        kit.add_icosphere(bm, 0.065 * scale, 2, (ax, ay, pz + az), (1.0, 1.0, 0.92),
                          mat_idx=mat_apple, smooth=True)


def build_orchard(out_path: str):
    """Build orchard.glb: 4 fruit-laden apple trees, fence, harvest shed, ladder & apple baskets."""
    kit.reset_scene()
    pal = kit.create_palette()
    cheese_gold = kit.make_pbr_material("mat_wicker_basket", "#B88A44", roughness=0.84, noise_scale=28.0)
    mats = [
        pal["oak_dark"],        # 0
        pal["wood_warm"],       # 1
        pal["bark_brown"],      # 2
        pal["foliage_a"],       # 3
        pal["foliage_b"],       # 4
        pal["berry_red"],       # 5
        pal["wheat_stalk"],     # 6
        pal["stone_cobble"],    # 7
        cheese_gold,            # 8
        pal["iron_dark"],       # 9
    ]

    bm = bmesh.new()
    _add_fence_perimeter(bm, 2.35, 2.35, mat_post=0, mat_rail=1, gate_front=True)

    # 4 apple trees in corners
    _add_mini_apple_tree(bm, (-1.25, 1.20, 0.0), 0.95, 101, 2, 3, 4, 5)
    _add_mini_apple_tree(bm, (1.25, 1.25, 0.0), 1.02, 102, 2, 3, 4, 5)
    _add_mini_apple_tree(bm, (-1.30, -1.05, 0.0), 0.90, 103, 2, 3, 4, 5)
    _add_mini_apple_tree(bm, (1.35, -0.85, 0.0), 0.92, 104, 2, 3, 4, 5)

    # Small harvest shelter in center-back
    kit.add_box(bm, (1.30, 1.00, 0.08), (0.0, 1.65, 0.04), mat_idx=7, bevel=0.015)
    for sx in (-0.58, 0.58):
        for sy in (1.22, 2.08):
            kit.add_box(bm, (0.09, 0.09, 1.55), (sx, sy, 0.80), mat_idx=0, bevel=0.01)
    # Sloped thatch roof
    kit.add_box(bm, (1.55, 1.25, 0.16), (0.0, 1.65, 1.65), (0.18, 0.0, 0.0), mat_idx=6, bevel=0.03)

    # Harvest wooden ladder leaning against front-right tree
    for lx in (-0.18, 0.18):
        kit.add_box(bm, (0.045, 0.045, 1.85), (0.95 + lx, -1.35, 0.86), (0.34, 0.0, 0.15), mat_idx=1, bevel=0.006)
    for r_idx in range(6):
        t = 0.22 + r_idx * 0.26
        kit.add_box(bm, (0.38, 0.035, 0.035), (0.95, -1.62 + t * 0.34, t * 0.94), (0.0, 0.0, 0.15), mat_idx=0)

    # Wooden crates & wicker baskets filled with apples near front gate
    for bx, by in ((-0.45, -1.75), (0.42, -1.80)):
        kit.add_cylinder(bm, 0.24, 0.19, 0.28, 14, (bx, by, 0.14), mat_idx=8, smooth=True)
        for ai in range(6):
            ang = ai * math.tau / 6.0
            kit.add_icosphere(bm, 0.055, 2, (bx + math.cos(ang) * 0.09, by + math.sin(ang) * 0.09, 0.28),
                              mat_idx=5, smooth=True)
        kit.add_icosphere(bm, 0.06, 2, (bx, by, 0.32), mat_idx=5, smooth=True)

    # Wooden barrel near shed
    kit.add_barrel(bm, (-0.42, 1.55, 0.08), mat_wood=1, mat_iron=9, scale=0.85)

    kit.bmesh_to_object(bm, "Orchard", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_sheep_pasture(out_path: str):
    """Build sheep_pasture.glb: 5x5m fenced pasture, dairy/cheese shelter, hay manger, cheese rack."""
    kit.reset_scene()
    pal = kit.create_palette()
    cheese_gold = kit.make_pbr_material("mat_cheese_wheel", "#F2BE49", roughness=0.58, noise_scale=18.0)
    cheese_rind = kit.make_pbr_material("mat_cheese_rind", "#D1932C", roughness=0.72)
    straw_gold = kit.make_pbr_material("mat_straw_hay", "#D9B452", roughness=0.90, noise_scale=30.0)
    mats = [
        pal["plaster_cream"],   # 0
        pal["oak_dark"],        # 1
        pal["wood_warm"],       # 2
        pal["stone_cobble"],    # 3
        pal["stone_dark"],      # 4
        pal["wheat_stalk"],     # 5
        pal["iron_dark"],       # 6
        pal["iron_dark"],       # 7
        cheese_gold,            # 8
        cheese_rind,            # 9
        straw_gold,             # 10
        pal["window_glow"],     # 11
    ]

    bm = bmesh.new()
    _add_fence_perimeter(bm, 2.35, 2.35, mat_post=1, mat_rail=2, gate_front=True)

    # Dairy & cheese-making cottage in the back-left
    kit.add_stone_plinth(bm, 2.6, 2.1, 0.35, mat_cobble=3, mat_dark=4, seed=71)
    # Offset the shelter to (-0.85, 1.15, 0.0)
    bm_shelter = bmesh.new()
    kit.add_stone_plinth(bm_shelter, 2.5, 2.0, 0.35, mat_cobble=3, mat_dark=4, seed=72)
    kit.add_fachwerk_box(bm_shelter, 2.35, 1.85, 1.75, base_z=0.35, bays_x=2, bays_y=2, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm_shelter, 2.35, 1.85, 1.75, base_z=2.10, tile_rows=6,
                             mat_plaster=0, mat_oak=1, mat_tiles=(5, 5, 10), mat_moss=4, seed=73)
    kit.add_arched_door(bm_shelter, (0.0, -0.94, 0.35), 0.0, 1, 2, 6, 7)
    kit.add_glowing_window(bm_shelter, (1.19, 0.0, 1.25), -math.pi * 0.5, 0.65, 0.65, 1, 11, 2, 1, 5, flower_box=False)

    # Translate shelter vertices into main bm
    for v in bm_shelter.verts:
        v.co += Vector((-0.90, 1.15, 0.0))
    mesh_tmp = bpy.data.meshes.new("_tmp_shelter")
    bm_shelter.to_mesh(mesh_tmp)
    bm_shelter.free()
    bm.from_mesh(mesh_tmp)
    bpy.data.meshes.remove(mesh_tmp)

    # Open side lean-to cheese aging rack on the right of shelter (x = 0.85, y = 1.15)
    for sx in (0.45, 1.45):
        for sy in (0.65, 1.75):
            kit.add_box(bm, (0.09, 0.09, 1.65), (sx, sy, 0.825), mat_idx=1, bevel=0.01)
    kit.add_box(bm, (1.35, 1.35, 0.10), (0.95, 1.20, 1.68), (0.0, 0.20, 0.0), mat_idx=5, bevel=0.02)

    # 3 shelves with golden cheese wheels
    for sz in (0.45, 0.85, 1.25):
        kit.add_box(bm, (0.92, 0.42, 0.04), (0.95, 1.25, sz), mat_idx=2, bevel=0.008)
        for cx in (0.65, 0.95, 1.25):
            kit.add_cylinder(bm, 0.12, 0.12, 0.09, 14, (cx, 1.25, sz + 0.065), mat_idx=8, smooth=True)
            kit.add_cylinder(bm, 0.122, 0.122, 0.02, 14, (cx, 1.25, sz + 0.10), mat_idx=9, smooth=True)

    # Hay manger & water trough in front-right
    kit.add_box(bm, (1.15, 0.55, 0.42), (1.15, -1.25, 0.21), mat_idx=1, bevel=0.015)
    kit.add_icosphere(bm, 0.38, 2, (1.15, -1.25, 0.46), (1.35, 0.65, 0.55), jitter=0.18, seed=74, mat_idx=10, smooth=True)
    # Milking bucket + barrel
    kit.add_cylinder(bm, 0.14, 0.11, 0.28, 12, (0.35, 0.25, 0.14), mat_idx=2, smooth=True)
    kit.add_barrel(bm, (-1.85, -0.45, 0.0), mat_wood=2, mat_iron=6, scale=0.85)

    kit.bmesh_to_object(bm, "SheepPasture", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_fishery(out_path: str):
    """Build fishery.glb: 5x4m riverside fisherman's hut on timber pilings, pier, rowboat & fish racks."""
    kit.reset_scene()
    pal = kit.create_palette()
    fish_silver = kit.make_pbr_material("mat_fish_silver", "#8FA5B8", roughness=0.35, metallic=0.25)
    net_rope = kit.make_pbr_material("mat_net_rope", "#B59C72", roughness=0.90, noise_scale=24.0)
    mats = [
        pal["plaster_cream"],   # 0
        pal["oak_dark"],        # 1
        pal["wood_warm"],       # 2
        pal["stone_cobble"],    # 3
        pal["stone_dark"],      # 4
        pal["roof_tile_a"],     # 5
        pal["roof_tile_b"],     # 6
        pal["roof_tile_c"],     # 7
        pal["roof_moss"],       # 8
        pal["iron_dark"],       # 9
        pal["window_glow"],     # 10
        fish_silver,            # 11
        net_rope,               # 12
    ]

    bm = bmesh.new()
    # Timber dock deck & pilings (extends from y=-1.8 to y=+1.8)
    for px in (-2.0, -0.7, 0.7, 2.0):
        for py in (-1.6, -0.4, 0.8, 1.6):
            kit.add_cylinder(bm, 0.09, 0.10, 0.65, 10, (px, py, 0.25), mat_idx=1, smooth=True)
    # Planked dock platform
    for i in range(14):
        py = -1.65 + i * 0.25
        kit.add_box(bm, (4.35, 0.22, 0.07), (0.0, py, 0.52), mat_idx=2, bevel=0.008)

    # Pier walkway jutting out to the front-right (river side)
    for px in (0.7, 1.65):
        kit.add_cylinder(bm, 0.08, 0.09, 0.65, 10, (px, -2.15, 0.25), mat_idx=1, smooth=True)
    for i in range(5):
        py = -1.78 - i * 0.24
        kit.add_box(bm, (1.30, 0.21, 0.07), (1.18, py, 0.52), mat_idx=2, bevel=0.008)

    # Fisherman's hut on left-back of dock
    bm_hut = bmesh.new()
    kit.add_fachwerk_box(bm_hut, 2.75, 2.35, 1.95, base_z=0.55, bays_x=2, bays_y=2, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm_hut, 2.75, 2.35, 1.95, base_z=2.50, tile_rows=6,
                             mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 7), mat_moss=8, seed=82)
    kit.add_arched_door(bm_hut, (0.0, -1.19, 0.55), 0.0, 1, 2, 9, 9)
    kit.add_glowing_window(bm_hut, (1.39, 0.0, 1.55), -math.pi * 0.5, 0.72, 0.68, 1, 10, 2, 1, 1, flower_box=False)
    smoke_pos = kit.add_stone_chimney(bm_hut, (-0.75, 0.55, 2.75), 1.55, mat_cobble=3, mat_dark=4)

    hut_offset = Vector((-0.65, 0.35, 0.0))
    for v in bm_hut.verts:
        v.co += hut_offset
    mesh_tmp = bpy.data.meshes.new("_tmp_hut")
    bm_hut.to_mesh(mesh_tmp)
    bm_hut.free()
    bm.from_mesh(mesh_tmp)
    bpy.data.meshes.remove(mesh_tmp)
    smoke_pos = (smoke_pos[0] + hut_offset.x, smoke_pos[1] + hut_offset.y, smoke_pos[2] + hut_offset.z)

    # Drying fish rack on the right side of dock (x = 1.45, y = 0.35)
    for ry in (-0.35, 0.95):
        kit.add_box(bm, (0.08, 0.08, 1.35), (1.45, ry, 1.22), mat_idx=1, bevel=0.01)
    kit.add_box(bm, (0.07, 1.45, 0.07), (1.45, 0.30, 1.85), mat_idx=1, bevel=0.01)
    for fi in range(5):
        fy = -0.15 + fi * 0.24
        kit.add_icosphere(bm, 0.14, 2, (1.45, fy, 1.56), (0.35, 0.45, 1.35), mat_idx=11, smooth=True)

    # Moored wooden rowboat beside pier (x = -0.55, y = -2.15)
    kit.add_box(bm, (1.55, 0.62, 0.10), (-0.55, -2.15, 0.14), (0.0, 0.0, 0.12), mat_idx=1, bevel=0.03)
    for sy in (-0.28, 0.28):
        kit.add_box(bm, (1.48, 0.07, 0.26), (-0.55, -2.15 + sy, 0.28), (0.0, 0.0, 0.12), mat_idx=2, bevel=0.01)
    # Boat benches & oars
    kit.add_box(bm, (0.18, 0.56, 0.04), (-0.55, -2.15, 0.32), (0.0, 0.0, 0.12), mat_idx=2)
    kit.add_cylinder(bm, 0.025, 0.025, 1.45, 8, (-0.50, -2.15, 0.36), (0.0, math.pi * 0.5, 0.22), mat_idx=1)

    # Barrels & coiled net on dock
    kit.add_barrel(bm, (1.55, 1.25, 0.55), mat_wood=2, mat_iron=9, scale=0.88)
    kit.add_cylinder(bm, 0.28, 0.32, 0.18, 14, (1.15, -1.20, 0.64), mat_idx=12, smooth=True)

    obj = kit.bmesh_to_object(bm, "Fishery", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_orchard(os.path.join(OUT_DIR, "orchard.glb"))
    build_sheep_pasture(os.path.join(OUT_DIR, "sheep_pasture.glb"))
    build_fishery(os.path.join(OUT_DIR, "fishery.glb"))
    print("Generated 3 food/craft building GLBs ->", OUT_DIR)


if __name__ == "__main__":
    main()
