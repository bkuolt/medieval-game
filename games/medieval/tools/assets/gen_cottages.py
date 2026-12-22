"""Generate cottage_thatch.glb, cottage_tile.glb, and manor_house.glb -> game/assets/models/gebaeude/."""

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


def add_thatch_roof(bm, w: float, d: float, ridge_h: float, base_z: float, mat_plaster: int, mat_oak: int, mat_thatch_a: int, mat_thatch_b: int, mat_moss: int):
    """Build a thick layered straw thatch gable roof."""
    half_d = d * 0.5
    ov_x, ov_y = 0.42, 0.48
    slope_len = math.hypot(half_d + ov_y, ridge_h * ((half_d + ov_y) / half_d))
    pitch = math.atan2(ridge_h, half_d)
    roof_w = w + ov_x * 2.0

    for side in (-1.0, 1.0):
        gx = side * (w * 0.5 - 0.05)
        v1 = bm.verts.new((gx, -half_d + 0.04, base_z))
        v2 = bm.verts.new((gx, half_d - 0.04, base_z))
        v3 = bm.verts.new((gx, 0.0, base_z + ridge_h))
        verts = [v1, v2, v3] if side > 0 else [v3, v2, v1]
        f = bm.faces.new(verts)
        f.material_index = mat_plaster
        kit.add_box(bm, (0.14, 0.14, ridge_h * 0.9), (side * w * 0.5, 0.0, base_z + ridge_h * 0.45), mat_idx=mat_oak, bevel=0.01)

    rng = random.Random(42)
    for sy in (-1.0, 1.0):
        # Thick rounded straw slab + overlapping reed layers
        mid_s = slope_len * 0.5
        cy = sy * (mid_s * math.cos(pitch))
        cz = base_z + ridge_h - mid_s * math.sin(pitch) + 0.06
        kit.add_box(bm, (roof_w, slope_len, 0.24), (0.0, cy, cz), (-sy * pitch, 0, 0), mat_idx=mat_thatch_a, bevel=0.06)
        for row in range(6):
            frac = (row + 0.5) / 6.0
            s = frac * (slope_len - 0.18)
            ry = sy * (s * math.cos(pitch))
            rz = base_z + ridge_h - s * math.sin(pitch) + 0.18
            mat = mat_thatch_b if (row % 2 == 0) else mat_thatch_a
            kit.add_box(bm, (roof_w + 0.04, slope_len / 5.5, 0.11), (0.0, ry, rz), (-sy * pitch + sy * 0.05, 0, 0), mat_idx=mat, bevel=0.03)
            if rng.random() < 0.35:
                kit.add_icosphere(bm, 0.14, 1, (rng.uniform(-w * 0.4, w * 0.4), ry, rz + 0.05), (1.3, 1.0, 0.4), 0.2, row + 7, mat_moss)

    # Thick ridge cap
    kit.add_cylinder(bm, 0.22, 0.22, roof_w + 0.06, 12, (0.0, 0.0, base_z + ridge_h + 0.18), (0.0, math.pi * 0.5, 0.0), mat_idx=mat_thatch_b, smooth=True)


def add_smoke_anchor(parent_obj, pos_blender):
    anchor = bpy.data.objects.new("SmokeAnchor", None)
    anchor.empty_display_type = "PLAIN_AXES"
    anchor.empty_display_size = 0.25
    anchor.location = Vector(pos_blender)
    kit.link_obj(anchor)
    anchor.parent = parent_obj


def build_cottage_thatch(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    thatch_a = kit.make_pbr_material("mat_thatch_a", "#B58E46", roughness=0.88)
    thatch_b = kit.make_pbr_material("mat_thatch_b", "#9A7535", roughness=0.90)
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], thatch_a, thatch_b, pal["roof_moss"],
        pal["iron_dark"], pal["brass"], pal["window_glow"], pal["flower_leaf"], pal["flower_red"],
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 4.6, 3.6, 0.45, mat_cobble=3, mat_dark=4, seed=11)
    kit.add_fachwerk_box(bm, 4.4, 3.4, 2.2, base_z=0.45, bays_x=3, bays_y=2, mat_plaster=0, mat_oak=1)
    add_thatch_roof(bm, 4.4, 3.4, 2.1, base_z=2.65, mat_plaster=0, mat_oak=1, mat_thatch_a=5, mat_thatch_b=6, mat_moss=7)

    # Door + windows + barrel + side firewood shed
    kit.add_arched_door(bm, (-0.7, -1.72, 0.45), 0.0, mat_oak=1, mat_wood=2, mat_iron=8, mat_brass=9)
    kit.add_glowing_window(bm, (0.9, -1.72, 1.55), 0.0, 0.78, 0.85, 1, 10, 2, 11, 12, flower_box=True)
    kit.add_glowing_window(bm, (0.0, 1.72, 1.55), math.pi, 0.78, 0.85, 1, 10, 2, 11, 12, flower_box=True)
    kit.add_barrel(bm, (1.85, -1.45, 0.0), mat_wood=2, mat_iron=8, scale=0.95)

    # Side lean-to firewood shed
    kit.add_box(bm, (1.1, 1.6, 0.10), (-2.75, 0.0, 1.75), (0.0, -0.25, 0.0), mat_idx=2, bevel=0.01)
    for sx in (-3.20, -3.20):
        for sy in (-0.72, 0.72):
            kit.add_box(bm, (0.12, 0.12, 1.62), (sx, sy, 0.81), mat_idx=1, bevel=0.01)
    for row in range(3):
        for col in range(4):
            kit.add_cylinder(bm, 0.09, 0.09, 0.75, 10, (-2.65, -0.35 + col * 0.22, 0.12 + row * 0.17), (0.0, math.pi * 0.5, 0.0), mat_idx=2)

    smoke_pos = kit.add_stone_chimney(bm, (1.25, 0.75, 3.2), 1.65, mat_cobble=3, mat_dark=4)
    obj = kit.bmesh_to_object(bm, "CottageThatch", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def build_cottage_tile(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], pal["roof_tile_a"], pal["roof_tile_b"], pal["roof_tile_c"],
        pal["roof_moss"], pal["iron_dark"], pal["brass"], pal["window_glow"],
        pal["flower_leaf"], pal["flower_red"],
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 4.7, 3.7, 0.48, mat_cobble=3, mat_dark=4, seed=22)
    kit.add_fachwerk_box(bm, 4.5, 3.5, 2.35, base_z=0.48, bays_x=3, bays_y=2, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm, 4.5, 3.5, 2.15, base_z=2.83, tile_rows=7, mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 7), mat_moss=8, seed=23)

    # Stone step + porch awning
    kit.add_box(bm, (1.3, 0.65, 0.22), (-0.7, -2.05, 0.11), mat_idx=3, bevel=0.02)
    kit.add_box(bm, (1.45, 0.75, 0.10), (-0.7, -2.08, 2.45), (0.30, 0.0, 0.0), mat_idx=5, bevel=0.015)
    kit.add_arched_door(bm, (-0.7, -1.77, 0.48), 0.0, mat_oak=1, mat_wood=2, mat_iron=9, mat_brass=10)
    kit.add_glowing_window(bm, (0.95, -1.77, 1.65), 0.0, 0.85, 0.90, 1, 11, 2, 12, 13, flower_box=True)
    kit.add_glowing_window(bm, (0.0, 1.77, 1.65), math.pi, 0.85, 0.90, 1, 11, 2, 12, 13, flower_box=True)
    kit.add_barrel(bm, (1.85, -1.45, 0.0), mat_wood=2, mat_iron=9, scale=1.0)
    kit.add_barrel(bm, (2.25, -1.05, 0.0), mat_wood=2, mat_iron=9, scale=0.88)

    smoke_pos = kit.add_stone_chimney(bm, (-1.2, 0.7, 3.3), 1.85, mat_cobble=3, mat_dark=4)
    obj = kit.bmesh_to_object(bm, "CottageTile", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


def build_manor_house(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    banner_red = kit.make_pbr_material("mat_banner_red", "#9B2B26", roughness=0.78)
    mats = [
        pal["plaster_cream"], pal["oak_dark"], pal["wood_warm"], pal["stone_cobble"],
        pal["stone_dark"], pal["roof_tile_a"], pal["roof_tile_b"], pal["roof_tile_c"],
        pal["roof_moss"], pal["iron_dark"], pal["brass"], pal["window_glow"],
        pal["flower_leaf"], pal["flower_yellow"], banner_red,
    ]

    bm = bmesh.new()
    kit.add_stone_plinth(bm, 6.6, 5.4, 0.55, mat_cobble=3, mat_dark=4, seed=31)
    # Two-story fachwerk with slight jetty overhang on floor 2
    kit.add_fachwerk_box(bm, 6.3, 5.1, 2.35, base_z=0.55, bays_x=4, bays_y=3, mat_plaster=0, mat_oak=1)
    kit.add_fachwerk_box(bm, 6.7, 5.5, 2.25, base_z=2.90, bays_x=4, bays_y=3, mat_plaster=0, mat_oak=1)
    kit.add_gable_roof_tiled(bm, 6.7, 5.5, 2.55, base_z=5.15, tile_rows=9, mat_plaster=0, mat_oak=1, mat_tiles=(5, 6, 7), mat_moss=8, seed=33)

    # Grand entrance + upper balconies/windows + heraldic banners
    kit.add_box(bm, (2.2, 1.0, 0.28), (0.0, -2.95, 0.14), mat_idx=3, bevel=0.03)
    kit.add_arched_door(bm, (0.0, -2.57, 0.55), 0.0, mat_oak=1, mat_wood=2, mat_iron=9, mat_brass=10)
    for wx in (-1.8, 1.8):
        kit.add_glowing_window(bm, (wx, -2.57, 1.75), 0.0, 0.90, 0.95, 1, 11, 2, 12, 13, flower_box=True)
    for wx in (-2.0, 0.0, 2.0):
        kit.add_glowing_window(bm, (wx, -2.77, 4.05), 0.0, 0.90, 1.00, 1, 11, 2, 12, 13, flower_box=True)
        kit.add_glowing_window(bm, (wx, 2.77, 4.05), math.pi, 0.90, 1.00, 1, 11, 2, 12, 13, flower_box=False)

    # Hanging heraldic banners on front posts
    for bx in (-1.05, 1.05):
        kit.add_box(bm, (0.52, 0.04, 1.25), (bx, -2.84, 3.75), mat_idx=14, bevel=0.005)
        kit.add_box(bm, (0.58, 0.06, 0.08), (bx, -2.84, 4.38), mat_idx=10)

    smoke_pos = kit.add_stone_chimney(bm, (2.1, 1.3, 5.8), 2.1, mat_cobble=3, mat_dark=4)
    obj = kit.bmesh_to_object(bm, "ManorHouse", mats)
    add_smoke_anchor(obj, smoke_pos)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "gebaeude")
    os.makedirs(out_dir, exist_ok=True)
    build_cottage_thatch(os.path.join(out_dir, "cottage_thatch.glb"))
    build_cottage_tile(os.path.join(out_dir, "cottage_tile.glb"))
    build_manor_house(os.path.join(out_dir, "manor_house.glb"))
