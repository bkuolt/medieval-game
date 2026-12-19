"""Generate rock_01.glb, rock_cluster.glb, iron_vein.glb, tree_stump.glb, hedge_row.glb -> game/assets/models/natur/."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import medieval_kit as kit


def build_rock_01(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_quarry"], pal["stone_dark"], pal["roof_moss"]]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.65, 2, (0, 0, 0.42), (1.25, 1.05, 0.72), jitter=0.16, seed=11, mat_idx=0)
    kit.add_icosphere(bm, 0.38, 2, (-0.35, 0.25, 0.26), (1.1, 0.9, 0.7), jitter=0.14, seed=12, mat_idx=1)
    kit.add_icosphere(bm, 0.36, 2, (0.05, 0.0, 0.80), (1.2, 1.0, 0.35), jitter=0.12, seed=13, mat_idx=2)
    kit.bmesh_to_object(bm, "Rock01", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_rock_cluster(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_quarry"], pal["stone_dark"], pal["roof_moss"]]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.75, 2, (-0.4, 0.1, 0.62), (1.1, 1.0, 0.88), jitter=0.18, seed=21, mat_idx=0)
    kit.add_icosphere(bm, 0.58, 2, (0.55, -0.25, 0.50), (1.2, 0.95, 0.75), jitter=0.16, seed=22, mat_idx=1)
    kit.add_icosphere(bm, 0.42, 2, (0.1, 0.55, 0.38), (1.15, 1.1, 0.65), jitter=0.14, seed=23, mat_idx=0)
    kit.add_icosphere(bm, 0.42, 2, (-0.38, 0.12, 1.12), (1.1, 1.0, 0.32), jitter=0.14, seed=24, mat_idx=2)
    kit.bmesh_to_object(bm, "RockCluster", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_iron_vein(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    ore_mat = kit.make_pbr_material("mat_iron_ore", "#546273", roughness=0.34, metallic=0.84)
    mats = [pal["stone_dark"], pal["stone_quarry"], ore_mat]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.78, 2, (0, 0, 0.54), (1.2, 1.05, 0.92), jitter=0.18, seed=31, mat_idx=0)
    kit.add_icosphere(bm, 0.45, 2, (0.5, 0.3, 0.32), (1.1, 1.0, 0.75), jitter=0.15, seed=32, mat_idx=1)
    for ox, oy, oz, rz in ((-0.35, -0.45, 0.55, 0.4), (0.35, -0.35, 0.68, -0.5), (0.0, 0.45, 0.72, 0.8), (-0.45, 0.2, 0.42, 0.2)):
        kit.add_box(bm, (0.24, 0.22, 0.38), (ox, oy, oz), (0.35, rz, rz), mat_idx=2, bevel=0.03)
    kit.bmesh_to_object(bm, "IronVein", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_tree_stump(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["wood_light"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.28, 0.34, 0.48, 16, (0, 0, 0.24), mat_idx=0, smooth=True)
    kit.add_cylinder(bm, 0.26, 0.26, 0.04, 16, (0, 0, 0.48), mat_idx=1)
    for i in range(4):
        ang = i * (math.pi * 0.5) + 0.3
        kit.add_box(bm, (0.32, 0.14, 0.18), (math.cos(ang) * 0.28, math.sin(ang) * 0.28, 0.09), (0, 0.25, ang), mat_idx=0, bevel=0.03)
    kit.bmesh_to_object(bm, "TreeStump", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_hedge_row(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["flower_white"], pal["flower_red"]]
    bm = bmesh.new()
    rng = random.Random(77)
    for i in range(5):
        x = -0.76 + i * 0.38
        kit.add_icosphere(bm, 0.34, 2, (x, 0.0, 0.36), (1.05, 0.95, 1.15), jitter=0.14, seed=70 + i, mat_idx=i % 2, smooth=True)
        for _ in range(3):
            fx = x + rng.uniform(-0.22, 0.22)
            fy = rng.choice([-0.24, 0.24])
            fz = rng.uniform(0.28, 0.62)
            kit.add_icosphere(bm, 0.045, 1, (fx, fy, fz), (1, 1, 1), mat_idx=2 if rng.random() > 0.35 else 3)
    kit.bmesh_to_object(bm, "HedgeRow", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "natur")
    os.makedirs(out_dir, exist_ok=True)
    build_rock_01(os.path.join(out_dir, "rock_01.glb"))
    build_rock_cluster(os.path.join(out_dir, "rock_cluster.glb"))
    build_iron_vein(os.path.join(out_dir, "iron_vein.glb"))
    build_tree_stump(os.path.join(out_dir, "tree_stump.glb"))
    build_hedge_row(os.path.join(out_dir, "hedge_row.glb"))
