"""Generate woodcutter_shed.glb, quarry.glb, blacksmith.glb, charcoal_kiln.glb, warehouse.glb, construction_site.glb."""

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


def build_woodcutter_shed(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["wood_light"], pal["bark_brown"], pal["iron_dark"], pal["roof_tile_c"]]

    bm = bmesh.new()
    # Open-sided timber shelter
    for sx in (-1.6, 1.6):
        for sy in (-1.4, 1.4):
            h = 2.6 if sy > 0 else 2.1
            kit.add_box(bm, (0.18, 0.18, h), (sx, sy, h * 0.5), mat_idx=0, bevel=0.015)
    kit.add_box(bm, (3.8, 3.4, 0.14), (0.0, 0.0, 2.42), (0.16, 0.0, 0.0), mat_idx=5, bevel=0.02)

    # Stacked logs under shed + chopping block with axe
    for row in range(3):
        for col in range(5):
            kit.add_cylinder(bm, 0.14, 0.14, 1.6, 12, (-0.75 + col * 0.28, 0.2, 0.14 + row * 0.24), (math.pi * 0.5, 0.0, 0.0), mat_idx=3, smooth=True)
    kit.add_cylinder(bm, 0.28, 0.30, 0.55, 16, (1.15, -0.85, 0.275), mat_idx=3, smooth=True)
    kit.add_box(bm, (0.05, 0.22, 0.14), (1.15, -0.85, 0.58), (0.2, 0.0, 0.3), mat_idx=4)
    kit.add_box(bm, (0.04, 0.05, 0.65), (1.15, -0.75, 0.85), (0.2, 0.0, 0.3), mat_idx=1)

    kit.bmesh_to_object(bm, "WoodcutterShed", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_quarry(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_quarry"], pal["stone_dark"], pal["oak_dark"], pal["wood_warm"], pal["iron_dark"]]

    bm = bmesh.new()
    # Stepped rock face & stone blocks
    kit.add_box(bm, (6.4, 2.4, 2.6), (0.0, 1.8, 1.3), mat_idx=0, bevel=0.12)
    kit.add_box(bm, (5.2, 1.8, 1.4), (-0.4, 0.6, 0.7), mat_idx=1, bevel=0.08)
    for bx in (-1.8, -0.9, 1.4, 2.2):
        kit.add_box(bm, (0.65, 0.55, 0.48), (bx, -1.5, 0.24), (0.0, 0.0, bx * 0.15), mat_idx=0, bevel=0.03)
    # Timber scaffolding
    for sx in (-2.2, 2.2):
        kit.add_box(bm, (0.18, 0.18, 3.0), (sx, 0.2, 1.5), mat_idx=2, bevel=0.01)
    kit.add_box(bm, (4.8, 0.9, 0.10), (0.0, 0.2, 1.8), mat_idx=3, bevel=0.01)
    # Crane mast base
    kit.add_cylinder(bm, 0.22, 0.26, 3.4, 12, (-1.6, -1.4, 1.7), mat_idx=2)
    kit.bmesh_to_object(bm, "QuarryBase", mats)

    # Separate rotating CraneArm node
    bm_crane = bmesh.new()
    kit.add_box(bm_crane, (2.6, 0.16, 0.16), (1.1, 0.0, 0.0), (0.0, -0.28, 0.0), mat_idx=3, bevel=0.01)
    kit.add_cylinder(bm_crane, 0.025, 0.025, 1.3, 8, (2.1, 0.0, -0.35), mat_idx=4)
    kit.add_box(bm_crane, (0.45, 0.40, 0.35), (2.1, 0.0, -1.0), mat_idx=0, bevel=0.02)
    crane_obj = kit.bmesh_to_object(bm_crane, "CraneArm", mats)
    crane_obj.location = Vector((-1.6, -1.4, 3.25))

    kit.finalize_and_export(out_path, include_animations=False)


def build_blacksmith(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], pal["roof_tile_c"], pal["roof_tile_a"], pal["roof_moss"],
        pal["iron_dark"], pal["oven_embers"], pal["window_glow"], pal["brick_oven"],
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 4.6, 4.2, 0.48, mat_cobble=3, mat_dark=4, seed=61)
    kit.add_fachwerk_box(bm, 4.4, 4.0, 2.30, base_z=0.48, bays_x=3, bays_y=2, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm, 4.4, 4.0, 2.05, base_z=2.78, tile_rows=7, mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 5), mat_moss=7, seed=62)

    # Open front forge + glowing embers + anvil
    kit.add_box(bm, (1.45, 1.1, 1.15), (-1.1, -2.1, 0.575), mat_idx=11, bevel=0.04)
    kit.add_box(bm, (0.75, 0.65, 0.16), (-1.1, -2.1, 1.18), mat_idx=9, bevel=0.02)
    kit.add_box(bm, (0.55, 0.28, 0.35), (0.65, -2.25, 0.58), mat_idx=8, bevel=0.02)
    kit.add_cylinder(bm, 0.22, 0.26, 0.42, 12, (0.65, -2.25, 0.21), mat_idx=1)

    smoke_pos = kit.add_stone_chimney(bm, (-1.1, -1.5, 3.2), 1.9, mat_cobble=3, mat_dark=4)
    obj = kit.bmesh_to_object(bm, "Blacksmith", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def build_charcoal_kiln(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    coal_mat = kit.make_pbr_material("mat_coal_dark", "#242220", roughness=0.92)
    mats = [pal["brick_oven"], pal["stone_dark"], pal["bark_brown"], pal["oven_embers"], coal_mat]

    bm = bmesh.new()
    kit.add_cylinder(bm, 1.55, 1.45, 0.45, 18, (0.0, 0.0, 0.225), mat_idx=1)
    kit.add_icosphere(bm, 1.40, 3, (0.0, 0.0, 1.25), (1.0, 1.0, 0.85), 0.03, 7, mat_idx=0, smooth=True)
    # Glowing kiln hatch & stacked logs/coal pile
    kit.add_box(bm, (0.65, 0.35, 0.65), (0.0, -1.35, 0.45), mat_idx=3, bevel=0.03)
    kit.add_icosphere(bm, 0.55, 2, (1.65, -0.8, 0.32), (1.2, 1.0, 0.55), 0.12, 9, mat_idx=4)
    for row in range(3):
        kit.add_cylinder(bm, 0.11, 0.11, 1.1, 10, (-1.65, -0.7, 0.12 + row * 0.20), (math.pi * 0.5, 0.0, 0.0), mat_idx=2)

    smoke_pos = (0.0, 0.0, 2.45)
    obj = kit.bmesh_to_object(bm, "CharcoalKiln", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def build_warehouse(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], pal["roof_tile_a"], pal["roof_tile_b"], pal["roof_moss"],
        pal["iron_dark"], pal["sack_linen"],
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 5.6, 4.6, 0.45, mat_cobble=3, mat_dark=4, seed=71)
    kit.add_fachwerk_box(bm, 5.4, 4.4, 2.55, base_z=0.45, bays_x=4, bays_y=3, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm, 5.4, 4.4, 2.35, base_z=3.00, tile_rows=8, mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 5), mat_moss=7, seed=72)

    # Large double barn doors & gable hoist beam
    for sx in (-0.62, 0.62):
        kit.add_box(bm, (1.15, 0.12, 2.10), (sx, -2.22, 1.50), mat_idx=2, bevel=0.015)
    kit.add_box(bm, (0.20, 1.15, 0.20), (0.0, -2.55, 4.35), mat_idx=1, bevel=0.015)
    kit.add_barrel(bm, (2.1, -2.3, 0.0), mat_wood=2, mat_iron=8, scale=1.0)
    kit.add_flour_sack(bm, (-2.1, -2.3, 0.0), 0.3, mat_sack=9, mat_tie=8)

    kit.bmesh_to_object(bm, "Warehouse", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_construction_site(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["wood_light"], pal["stone_cobble"], pal["awning_cream"]]

    bm = bmesh.new()
    # Corner stakes + scaffolding frame + planks + stone pile
    for sx in (-1.8, 1.8):
        for sy in (-1.8, 1.8):
            kit.add_box(bm, (0.14, 0.14, 2.45), (sx, sy, 1.225), mat_idx=0, bevel=0.01)
    for z in (1.15, 2.15):
        kit.add_box(bm, (3.8, 0.10, 0.10), (0.0, -1.8, z), mat_idx=1)
        kit.add_box(bm, (3.8, 0.10, 0.10), (0.0, 1.8, z), mat_idx=1)
        kit.add_box(bm, (0.10, 3.8, 0.10), (-1.8, 0.0, z), mat_idx=1)
        kit.add_box(bm, (0.10, 3.8, 0.10), (1.8, 0.0, z), mat_idx=1)
    kit.add_box(bm, (3.4, 0.55, 0.07), (0.0, -1.65, 1.20), mat_idx=2, bevel=0.01)
    # Ladder
    for lx in (-0.22, 0.22):
        kit.add_box(bm, (0.07, 0.07, 2.4), (lx, -1.95, 1.15), (-0.22, 0.0, 0.0), mat_idx=1)
    for r in range(6):
        kit.add_box(bm, (0.48, 0.05, 0.05), (0.0, -2.14 + r * 0.075, 0.35 + r * 0.34), mat_idx=2)
    # Supply stacks inside site
    kit.add_box(bm, (0.9, 0.65, 0.45), (-0.7, 0.4, 0.225), mat_idx=3, bevel=0.03)
    kit.add_box(bm, (1.1, 0.75, 0.35), (0.7, -0.3, 0.175), mat_idx=4, bevel=0.05)

    kit.bmesh_to_object(bm, "ConstructionSite", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "gebaeude")
    os.makedirs(out_dir, exist_ok=True)
    build_woodcutter_shed(os.path.join(out_dir, "woodcutter_shed.glb"))
    build_quarry(os.path.join(out_dir, "quarry.glb"))
    build_blacksmith(os.path.join(out_dir, "blacksmith.glb"))
    build_charcoal_kiln(os.path.join(out_dir, "charcoal_kiln.glb"))
    build_warehouse(os.path.join(out_dir, "warehouse.glb"))
    build_construction_site(os.path.join(out_dir, "construction_site.glb"))
