"""Generate 8 high-poly resource & carry props -> game/assets/models/props/."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
from mathutils import Vector
import medieval_kit as kit

OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "props")


def _add_slatted_crate(bm: bmesh.types.BMesh, w: float, d: float, h: float, mat_frame: int, mat_slat: int):
    kit.add_box(bm, (w, d, 0.035), (0, 0, 0.0175), mat_idx=mat_frame, bevel=0.004)
    for sx in (-w * 0.46, w * 0.46):
        for sy in (-d * 0.44, d * 0.44):
            kit.add_box(bm, (0.04, 0.04, h), (sx, sy, h * 0.5), mat_idx=mat_frame, bevel=0.004)
    for rz in (h * 0.30, h * 0.72):
        for sy in (-d * 0.48, d * 0.48):
            kit.add_box(bm, (w, 0.025, h * 0.28), (0, sy, rz), mat_idx=mat_slat, bevel=0.004)
        for sx in (-w * 0.48, w * 0.48):
            kit.add_box(bm, (0.025, d, h * 0.28), (sx, 0, rz), mat_idx=mat_slat, bevel=0.004)


def build_apple_basket(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    wicker = kit.make_pbr_material("mat_wicker_warm", "#B88946", roughness=0.84, noise_scale=24.0)
    wicker_rim = kit.make_pbr_material("mat_wicker_rim", "#8C622B", roughness=0.82)
    apple_gold = kit.make_pbr_material("mat_apple_gold", "#DFAD35", roughness=0.35)
    mats = [wicker, wicker_rim, pal["berry_red"], apple_gold, pal["foliage_a"]]

    bm = bmesh.new()
    kit.add_cylinder(bm, 0.24, 0.18, 0.24, 16, (0, 0, 0.12), mat_idx=0, smooth=True)
    kit.add_cylinder(bm, 0.255, 0.245, 0.04, 16, (0, 0, 0.23), mat_idx=1, smooth=True)
    # Mound of apples
    rng = random.Random(11)
    for i in range(10):
        ang = i * math.tau / 7.0
        r = 0.0 if i >= 7 else 0.11
        z = 0.28 if i >= 7 else 0.22
        if i == 8:
            ang, r, z = 1.0, 0.06, 0.29
        elif i == 9:
            ang, r, z = 4.1, 0.06, 0.29
        m = 3 if i % 4 == 0 else 2
        kit.add_icosphere(bm, 0.055, 2, (math.cos(ang) * r, math.sin(ang) * r, z),
                          (1.0, 1.0, 0.92), jitter=0.04, seed=20 + i, mat_idx=m, smooth=True)
    kit.add_box(bm, (0.06, 0.03, 0.01), (0.03, 0.02, 0.33), (0.2, 0.3, 0.5), mat_idx=4)
    kit.bmesh_to_object(bm, "AppleBasket", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_pumpkin_crate(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["pumpkin_orange"], pal["cabbage_outer"], pal["foliage_c"]]
    bm = bmesh.new()
    _add_slatted_crate(bm, 0.56, 0.40, 0.24, mat_frame=0, mat_slat=1)
    # 2 ribbed pumpkins + 1 cabbage
    for px, py, rad in ((-0.13, -0.02, 0.11), (0.14, 0.04, 0.10)):
        kit.add_icosphere(bm, rad, 3, (px, py, 0.16), (1.05, 1.05, 0.78), jitter=0.06, seed=31, mat_idx=2, smooth=True)
        kit.add_cylinder(bm, 0.014, 0.022, 0.05, 8, (px, py, 0.25), (0.15, 0.1, 0), mat_idx=4)
    kit.add_icosphere(bm, 0.09, 2, (0.02, -0.09, 0.15), (1.0, 1.0, 0.88), jitter=0.08, seed=32, mat_idx=3, smooth=True)
    kit.bmesh_to_object(bm, "PumpkinCrate", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_cheese_wheel_tray(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    cheese_gold = kit.make_pbr_material("mat_cheese_wheel", "#F2BE49", roughness=0.55, noise_scale=18.0)
    cheese_rind = kit.make_pbr_material("mat_cheese_rind", "#D1932C", roughness=0.72)
    mats = [pal["wood_warm"], pal["oak_dark"], cheese_gold, cheese_rind]
    bm = bmesh.new()
    # Wooden carrying board with handles
    kit.add_box(bm, (0.52, 0.36, 0.03), (0, 0, 0.015), mat_idx=0, bevel=0.005)
    for sx in (-0.28, 0.28):
        kit.add_box(bm, (0.05, 0.14, 0.03), (sx, 0, 0.025), mat_idx=1, bevel=0.005)
    # 3 cheese wheels (2 bottom, 1 stacked)
    for cx, cy, cz in ((-0.12, 0.0, 0.08), (0.12, 0.02, 0.08), (0.0, -0.01, 0.18)):
        kit.add_cylinder(bm, 0.105, 0.105, 0.09, 16, (cx, cy, cz), mat_idx=2, smooth=True)
        kit.add_cylinder(bm, 0.107, 0.107, 0.02, 16, (cx, cy, cz + 0.04), mat_idx=3, smooth=True)
    kit.bmesh_to_object(bm, "CheeseWheelTray", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_fish_crate(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    fish_silver = kit.make_pbr_material("mat_fish_silver", "#8FA5B8", roughness=0.35, metallic=0.25)
    fish_belly = kit.make_pbr_material("mat_fish_belly", "#D5DFE8", roughness=0.40)
    mats = [pal["oak_dark"], pal["wood_warm"], fish_silver, fish_belly]
    bm = bmesh.new()
    _add_slatted_crate(bm, 0.58, 0.38, 0.22, mat_frame=0, mat_slat=1)
    # 5 silver fish nestled in crate
    for i, (fx, fy, yaw) in enumerate(((-0.14, -0.06, 0.2), (-0.04, 0.05, -0.15), (0.08, -0.04, 0.3),
                                       (0.16, 0.06, -0.25), (0.0, 0.0, 0.05))):
        fz = 0.16 if i < 4 else 0.21
        kit.add_icosphere(bm, 0.11, 2, (fx, fy, fz), (1.35, 0.36, 0.28), mat_idx=2, smooth=True)
        kit.add_box(bm, (0.05, 0.02, 0.07), (fx - 0.15, fy, fz), (0, 0, yaw), mat_idx=3)
    kit.bmesh_to_object(bm, "FishCrate", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_plank_stack(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_light"], pal["wood_warm"], pal["iron_dark"]]
    bm = bmesh.new()
    for layer in range(3):
        lz = 0.04 + layer * 0.09
        for col in (-0.13, 0.0, 0.13):
            mat = 0 if (layer + int(abs(col * 10))) % 2 == 0 else 1
            kit.add_box(bm, (0.11, 0.95, 0.055), (col, 0.0, lz), mat_idx=mat, bevel=0.004)
        if layer < 2:
            for sy in (-0.30, 0.30):
                kit.add_box(bm, (0.40, 0.04, 0.03), (0.0, sy, lz + 0.045), mat_idx=1)
    for by in (-0.24, 0.24):
        kit.add_box(bm, (0.42, 0.03, 0.28), (0.0, by, 0.14), mat_idx=2)
    kit.bmesh_to_object(bm, "PlankStack", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_coal_pile(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    coal_black = kit.make_pbr_material("mat_coal_lump", "#222225", roughness=0.58, metallic=0.12, noise_scale=20.0)
    mats = [pal["oak_dark"], pal["wood_warm"], coal_black]
    bm = bmesh.new()
    _add_slatted_crate(bm, 0.56, 0.44, 0.20, mat_frame=0, mat_slat=1)
    rng = random.Random(55)
    for i in range(14):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.0, 0.17)
        z = rng.uniform(0.14, 0.27)
        kit.add_icosphere(bm, rng.uniform(0.05, 0.085), 1,
                          (math.cos(ang) * r, math.sin(ang) * r, z),
                          (1.2, 0.9, 0.8), jitter=0.22, seed=60 + i, mat_idx=2, smooth=False)
    kit.bmesh_to_object(bm, "CoalPile", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_iron_ingot_stack(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    ingot_steel = kit.make_pbr_material("mat_ingot_steel", "#58606A", roughness=0.38, metallic=0.88)
    mats = [pal["oak_dark"], pal["wood_warm"], ingot_steel]
    bm = bmesh.new()
    kit.add_box(bm, (0.52, 0.40, 0.04), (0, 0, 0.02), mat_idx=0, bevel=0.005)
    for row_z, count in ((0.08, 3), (0.15, 2)):
        for i in range(count):
            ix = (i - (count - 1) * 0.5) * 0.14
            kit.add_box(bm, (0.11, 0.28, 0.065), (ix, 0.0, row_z), mat_idx=2, bevel=0.01)
    kit.bmesh_to_object(bm, "IronIngotStack", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_stone_pallet(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["stone_cobble"], pal["stone_quarry"], pal["iron_dark"]]
    bm = bmesh.new()
    # Heavy timber pallet
    kit.add_box(bm, (0.64, 0.52, 0.05), (0, 0, 0.025), mat_idx=0, bevel=0.006)
    # 6 dressed ashlar stone blocks
    for i, (sx, sy, sz) in enumerate((
        (-0.15, -0.11, 0.13), (0.15, -0.11, 0.13),
        (-0.15, 0.11, 0.13), (0.15, 0.11, 0.13),
        (-0.10, 0.0, 0.28), (0.14, 0.02, 0.28),
    )):
        kit.add_box(bm, (0.24, 0.19, 0.14), (sx, sy, sz), mat_idx=1 if i % 2 == 0 else 2, bevel=0.015)
    # Iron chisel resting on top
    kit.add_cylinder(bm, 0.015, 0.018, 0.22, 8, (0.0, -0.05, 0.365), (0, math.pi * 0.5, 0.4), mat_idx=3)
    kit.bmesh_to_object(bm, "StonePallet", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_apple_basket(os.path.join(OUT_DIR, "apple_basket.glb"))
    build_pumpkin_crate(os.path.join(OUT_DIR, "pumpkin_crate.glb"))
    build_cheese_wheel_tray(os.path.join(OUT_DIR, "cheese_wheel_tray.glb"))
    build_fish_crate(os.path.join(OUT_DIR, "fish_crate.glb"))
    build_plank_stack(os.path.join(OUT_DIR, "plank_stack.glb"))
    build_coal_pile(os.path.join(OUT_DIR, "coal_pile.glb"))
    build_iron_ingot_stack(os.path.join(OUT_DIR, "iron_ingot_stack.glb"))
    build_stone_pallet(os.path.join(OUT_DIR, "stone_pallet.glb"))
    print("Generated 8 resource prop GLBs ->", OUT_DIR)


if __name__ == "__main__":
    main()
