"""Generate tavern.glb, market_stall.glb, and village_well.glb -> game/assets/models/gebaeude/."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Vector
import medieval_kit as kit


def add_smoke_anchor(parent_obj, pos_blender):
    anchor = bpy.data.objects.new("SmokeAnchor", None)
    anchor.empty_display_type = "PLAIN_AXES"
    anchor.empty_display_size = 0.25
    anchor.location = Vector(pos_blender)
    kit.link_obj(anchor)
    anchor.parent = parent_obj


def build_tavern(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], pal["roof_tile_a"], pal["roof_tile_b"], pal["roof_tile_c"],
        pal["roof_moss"], pal["iron_dark"], pal["brass"], pal["window_glow"],
        pal["flower_leaf"], pal["flower_red"], pal["awning_ochre"],
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 5.8, 4.6, 0.50, mat_cobble=3, mat_dark=4, seed=51)
    kit.add_fachwerk_box(bm, 5.6, 4.4, 2.45, base_z=0.50, bays_x=4, bays_y=3, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm, 5.6, 4.4, 2.45, base_z=2.95, tile_rows=8, mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 7), mat_moss=8, seed=52)

    kit.add_arched_door(bm, (-0.8, -2.22, 0.50), 0.0, 1, 2, 9, 10)
    kit.add_glowing_window(bm, (1.1, -2.22, 1.75), 0.0, 1.05, 0.95, 1, 11, 2, 12, 13, flower_box=True)
    kit.add_glowing_window(bm, (-2.82, 0.0, 1.75), math.pi * 0.5, 0.95, 0.95, 1, 11, 2, 12, 13, flower_box=True)

    # Hanging tavern sign
    kit.add_box(bm, (0.08, 0.75, 0.08), (-0.8, -2.6, 2.65), mat_idx=9)
    kit.add_box(bm, (0.65, 0.05, 0.45), (-0.8, -2.85, 2.30), mat_idx=14, bevel=0.01)

    # Outdoor drinking tables & barrels
    for tx in (0.9, 2.1):
        kit.add_box(bm, (0.95, 0.65, 0.06), (tx, -2.75, 0.68), mat_idx=2, bevel=0.01)
        for lx in (-0.38, 0.38):
            kit.add_box(bm, (0.08, 0.55, 0.66), (tx + lx, -2.75, 0.33), mat_idx=1)
        kit.add_box(bm, (0.95, 0.25, 0.06), (tx, -3.22, 0.40), mat_idx=2, bevel=0.01)
    kit.add_barrel(bm, (-2.35, -2.35, 0.0), mat_wood=2, mat_iron=9, scale=1.05)
    kit.add_barrel(bm, (-1.80, -2.50, 0.0), mat_wood=2, mat_iron=9, scale=0.95)

    smoke_pos = kit.add_stone_chimney(bm, (1.7, 1.1, 3.6), 1.95, mat_cobble=3, mat_dark=4)
    obj = kit.bmesh_to_object(bm, "Tavern", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def build_market_stall(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["oak_dark"], pal["wood_warm"], pal["awning_cream"], pal["awning_ochre"],
        pal["bread_crust"], pal["apple_red"], pal["sack_linen"], pal["iron_dark"],
    ]

    bm = bmesh.new()
    # Counter & 4 corner posts
    kit.add_box(bm, (2.4, 1.2, 0.85), (0.0, 0.0, 0.425), mat_idx=1, bevel=0.02)
    kit.add_box(bm, (2.55, 1.35, 0.08), (0.0, 0.0, 0.88), mat_idx=0, bevel=0.015)
    for sx in (-1.15, 1.15):
        for sy in (-0.58, 0.58):
            h = 2.35 if sy > 0 else 2.05
            kit.add_box(bm, (0.12, 0.12, h), (sx, sy, h * 0.5), mat_idx=0, bevel=0.01)

    # Striped awning canopy
    for i in range(6):
        ax = -1.10 + i * 0.44
        mat = 2 if i % 2 == 0 else 3
        kit.add_box(bm, (0.44, 1.65, 0.06), (ax, -0.05, 2.22), (0.24, 0.0, 0.0), mat_idx=mat, bevel=0.01)

    # Goods display: bread loaves, apples, flour sack
    for bx in (-0.7, -0.35, 0.0):
        kit.add_icosphere(bm, 0.13, 2, (bx, -0.15, 0.98), (1.2, 1.0, 0.7), 0.03, int(abs(bx * 10)) + 2, 4, smooth=True)
    for ax in (0.45, 0.65, 0.85):
        kit.add_icosphere(bm, 0.07, 2, (ax, -0.15, 0.98), (1, 1, 1), 0.05, int(ax * 10), 5, smooth=True)
    kit.add_flour_sack(bm, (-0.85, -0.95, 0.0), 0.2, mat_sack=6, mat_tie=7)

    kit.bmesh_to_object(bm, "MarketStall", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_village_well(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    water_mat = kit.make_pbr_material("mat_well_water", "#1F5D73", roughness=0.12)
    mats = [
        pal["stone_cobble"], pal["stone_dark"], pal["oak_dark"], pal["wood_warm"],
        pal["roof_tile_a"], pal["roof_tile_b"], pal["iron_dark"], water_mat,
    ]

    bm = bmesh.new()
    # Ring of 16 fieldstones
    n_stones = 16
    r_ring = 0.76
    for i in range(n_stones):
        ang = (i / n_stones) * math.tau
        for row in (0, 1):
            z = 0.18 + row * 0.34
            kit.add_box(
                bm,
                (0.34, 0.30, 0.33),
                (math.cos(ang) * r_ring, math.sin(ang) * r_ring, z),
                (0.0, 0.0, ang),
                mat_idx=0 if (i + row) % 2 == 0 else 1,
                bevel=0.04,
            )
    # Dark water disk inside
    kit.add_cylinder(bm, 0.65, 0.65, 0.06, 16, (0.0, 0.0, 0.42), mat_idx=7)

    # Roof posts + pitched tile roof + windlass + bucket
    for sx in (-0.76, 0.76):
        kit.add_box(bm, (0.14, 0.14, 2.05), (sx, 0.0, 1.025), mat_idx=2, bevel=0.01)
    for sy in (-1.0, 1.0):
        kit.add_box(bm, (1.95, 0.92, 0.09), (0.0, sy * 0.38, 2.38), (-sy * 0.52, 0.0, 0.0), mat_idx=4 if sy < 0 else 5, bevel=0.01)
    kit.add_cylinder(bm, 0.09, 0.09, 1.48, 12, (0.0, 0.0, 1.65), (0.0, math.pi * 0.5, 0.0), mat_idx=3)
    kit.add_box(bm, (0.18, 0.05, 0.22), (0.86, 0.0, 1.65), mat_idx=6)
    kit.add_cylinder(bm, 0.16, 0.13, 0.28, 12, (0.0, 0.0, 1.15), mat_idx=3)
    kit.add_cylinder(bm, 0.018, 0.018, 0.50, 8, (0.0, 0.0, 1.42), mat_idx=6)

    kit.bmesh_to_object(bm, "VillageWell", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "gebaeude")
    os.makedirs(out_dir, exist_ok=True)
    build_tavern(os.path.join(out_dir, "tavern.glb"))
    build_market_stall(os.path.join(out_dir, "market_stall.glb"))
    build_village_well(os.path.join(out_dir, "village_well.glb"))
